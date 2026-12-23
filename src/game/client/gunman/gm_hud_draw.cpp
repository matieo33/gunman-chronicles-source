// Draws the pictures of the original HUD. The original blended the colours as they are on the screen, so no sRGB
// conversion anywhere: $gammacolorread and $linearwrite.
#include "cbase.h"
#include "gm_hud.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/imesh.h"
#include "materialsystem/itexture.h"
#include "pixelwriter.h"
#include "vtf/vtf.h"
#include "ienginevgui.h"
#include "vgui_controls/Panel.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

enum { LOOK_SOLID, LOOK_BLEND, LOOK_ADD, LOOK_ADD_ALPHA, LOOKS };

class CGmTexture : public ITextureRegenerator
{
public:
	CGmTexture( const unsigned char *rgba, int wide, int tall, bool smooth );
	virtual ~CGmTexture();
	virtual void RegenerateTextureBits( ITexture *texture, IVTFTexture *vtf, Rect_t *rect );
	virtual void Release() {}
	IMaterial *Look( int look );

private:
	CUtlVector<unsigned char> m_rgba;
	int m_wide, m_tall, m_number, m_flags;
	ITexture *m_textures[2];			// the second one without its alpha: for adding colours as they are
	IMaterial *m_looks[LOOKS];
};

static CUtlVector<CGmTexture *> s_textures;

CGmTexture::CGmTexture( const unsigned char *rgba, int wide, int tall, bool smooth )
{
	static int number;
	m_number = number++;
	m_wide = wide;
	m_tall = tall;
	m_flags = TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_NOMIP | TEXTUREFLAGS_NOLOD | TEXTUREFLAGS_EIGHTBITALPHA;
	if ( !smooth )
		m_flags |= TEXTUREFLAGS_POINTSAMPLE;
	m_rgba.CopyArray( rgba, wide * tall * 4 );
	V_memset( m_textures, 0, sizeof( m_textures ) );
	V_memset( m_looks, 0, sizeof( m_looks ) );
}

CGmTexture::~CGmTexture()
{
	for ( int i = 0; i < LOOKS; i++ )
	{
		if ( m_looks[i] )
		{
			m_looks[i]->DecrementReferenceCount();
			m_looks[i]->DeleteIfUnreferenced();
		}
	}
	for ( int i = 0; i < 2; i++ )
	{
		if ( m_textures[i] )
		{
			m_textures[i]->SetTextureRegenerator( NULL );
			m_textures[i]->DecrementReferenceCount();
			m_textures[i]->DeleteIfUnreferenced();
		}
	}
}

void CGmTexture::RegenerateTextureBits( ITexture *texture, IVTFTexture *vtf, Rect_t * )
{
	CPixelWriter writer;
	writer.SetPixelMemory( vtf->Format(), vtf->ImageData( 0, 0, 0 ), vtf->RowSizeInBytes( 0 ) );
	const unsigned char *p = m_rgba.Base();
	for ( int y = 0; y < MIN( m_tall, vtf->Height() ); y++ )
	{
		writer.Seek( 0, y );
		for ( int x = 0; x < m_wide; x++, p += 4 )
			writer.WritePixel( p[0], p[1], p[2], texture == m_textures[1] ? 255 : p[3] );
	}
}

IMaterial *CGmTexture::Look( int look )
{
	if ( m_looks[look] )
		return m_looks[look];
	const int kind = look == LOOK_ADD || look == LOOK_SOLID;
	char name[64];
	Q_snprintf( name, sizeof( name ), "__gunman_hud%d_%d", m_number, kind );
	if ( !m_textures[kind] )
	{
		ITexture *texture = g_pMaterialSystem->CreateProceduralTexture( name, TEXTURE_GROUP_VGUI, m_wide, m_tall, IMAGE_FORMAT_BGRA8888, m_flags );
		m_textures[kind] = texture;
		texture->SetTextureRegenerator( this );
		texture->Download();
	}
	KeyValues *values = new KeyValues( "UnlitGeneric" );
	values->SetString( "$basetexture", name );
	values->SetInt( "$gammacolorread", 1 );
	values->SetInt( "$linearwrite", 1 );
	values->SetInt( "$vertexcolor", 1 );
	values->SetInt( "$vertexalpha", look != LOOK_SOLID );
	values->SetInt( "$translucent", look != LOOK_SOLID );
	values->SetInt( "$additive", look == LOOK_ADD || look == LOOK_ADD_ALPHA );
	values->SetInt( "$ignorez", 1 );
	values->SetInt( "$nocull", 1 );
	values->SetInt( "$nofog", 1 );
	Q_snprintf( name, sizeof( name ), "__gunman_look%d_%d", m_number, look );
	m_looks[look] = g_pMaterialSystem->CreateMaterial( name, values );
	return m_looks[look];
}

int GM_HudMakeTexture( const unsigned char *rgba, int wide, int tall, bool smooth )
{
	return s_textures.AddToTail( new CGmTexture( rgba, wide, tall, smooth ) );
}

void GM_HudFreeTexture( int texture )
{
	delete s_textures[texture];
	s_textures[texture] = NULL;
}

void GM_HudDraw( int texture, GmBlend blend, const GmQuad *quads, int count )
{
	static const int looks[] = { LOOK_SOLID, LOOK_BLEND, LOOK_BLEND, LOOK_ADD, LOOK_ADD_ALPHA };		// alpha 0 is not seen in a blend
	if ( !s_textures.IsValidIndex( texture ) || !s_textures[texture] )
		return;
	CMatRenderContextPtr context( g_pMaterialSystem );
	IMaterial *material = s_textures[texture]->Look( looks[blend] );
	while ( count > 0 )
	{
		const int now = MIN( count, 1000 );
		IMesh *mesh = context->GetDynamicMesh( true, NULL, NULL, material );
		CMeshBuilder builder;
		builder.Begin( mesh, MATERIAL_QUADS, now );
		for ( int i = 0; i < now; i++, quads++ )
		{
			const GmQuad &q = *quads;
			for ( int k = 0; k < 4; k++ )
			{
				const bool right = k == 1 || k == 2, bottom = k > 1;
				// Direct3D 9 has the middle of a pixel at a whole number, OpenGL between two
				builder.Position3f( ( right ? q.x1 : q.x0 ) - 0.5f, ( bottom ? q.y1 : q.y0 ) - 0.5f, 0 );
				builder.TexCoord2f( 0, right ? q.u1 : q.u0, bottom ? q.v1 : q.v0 );
				builder.Color4ubv( q.color );
				builder.AdvanceVertex();
			}
		}
		builder.End();
		mesh->Draw();
		count -= now;
	}
}

//-----------------------------------------------------------------------------
// Its place on the screen: above the world, below the menus and the console
//-----------------------------------------------------------------------------
class CGmHudPanel : public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CGmHudPanel, vgui::Panel );
public:
	CGmHudPanel() : BaseClass( NULL, "GunmanHud" )
	{
		SetParent( enginevgui->GetPanel( PANEL_CLIENTDLL ) );
		SetPaintBackgroundEnabled( false );
		SetMouseInputEnabled( false );
		SetKeyBoardInputEnabled( false );
		SetVisible( true );
		SetZPos( -1 );
	}
	virtual void Paint();
	virtual void OnThink()
	{
		int wide, tall, w, h;
		engine->GetScreenSize( wide, tall );
		GetSize( w, h );
		if ( w != wide || h != tall )
			SetBounds( 0, 0, wide, tall );
	}
};

void CGmHudPanel::Paint()
{
	static ConVarRef drawhud( "cl_drawhud" );
	const GmClientEngine *client = GM_Client();
	if ( !client || !engine->IsInGame() || engine->IsDrawingLoadingImage() || !drawhud.GetBool() )
		return;
	int wide, tall;
	engine->GetScreenSize( wide, tall );
	CMatRenderContextPtr context( g_pMaterialSystem );
	static const MaterialMatrixMode_t matrices[] = { MATERIAL_PROJECTION, MATERIAL_VIEW, MATERIAL_MODEL };
	for ( int i = 0; i < 3; i++ )
	{
		context->MatrixMode( matrices[i] );
		context->PushMatrix();
		context->LoadIdentity();
		if ( !i )
			context->Ortho( 0, tall, wide, 0, -1, 1 );
	}
	const Vector scale = context->GetToneMappingScaleLinear();
	context->SetToneMappingScaleLinear( Vector( 1, 1, 1 ) );
	client->Paint();
	context->SetToneMappingScaleLinear( scale );
	for ( int i = 2; i >= 0; i-- )
	{
		context->MatrixMode( matrices[i] );
		context->PopMatrix();
	}
}

static CGmHudPanel *s_panel;

void GM_HudDrawInit()
{
	const unsigned char white[4] = { 255, 255, 255, 255 };
	GM_HudMakeTexture( white, 1, 1, false );				// number 0
}

void GM_HudDrawShutdown()
{
	delete s_panel;
	s_panel = NULL;
	for ( int i = 0; i < s_textures.Count(); i++ )
		delete s_textures[i];
	s_textures.Purge();
}

void GM_HudDrawLevel()										// the panels of the engine are there by now
{
	if ( !s_panel )
		s_panel = new CGmHudPanel;
}
