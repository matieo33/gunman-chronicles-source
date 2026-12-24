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

enum { LOOK_SOLID, LOOK_BLEND, LOOK_ADD, LOOK_ADD_ALPHA,
	WORLD_SOLID, WORLD_HOLES, WORLD_BLEND, WORLD_ADD, WORLD_GLOW, LOOKS };

class CGmTexture : public ITextureRegenerator
{
public:
	CGmTexture( const unsigned char *rgba, int wide, int tall, bool smooth );
	virtual ~CGmTexture();
	virtual void RegenerateTextureBits( ITexture *texture, IVTFTexture *vtf, Rect_t *rect );
	virtual void Release() {}
	IMaterial *Look( int look );
	void Change( const unsigned char *rgba );

private:
	CUtlVector<unsigned char> m_rgba;
	int m_wide, m_tall, m_number, m_flags;
	enum { AS_IS, NO_ALPHA, WORLD_AS_IS, WORLD_SOFT, WORLD_HARD, KINDS };
	// NO_ALPHA: for adding colours as they are. In the world a texture repeats, and the alpha test of the original (above 0.25,
	// 1002D780) is in it already: SOFT is empty below, HARD is also full above.
	ITexture *m_textures[KINDS];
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
	for ( int i = 0; i < KINDS; i++ )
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
		{
			int alpha = p[3];
			if ( texture == m_textures[NO_ALPHA] )
				alpha = 255;
			else if ( texture == m_textures[WORLD_SOFT] )
				alpha = alpha > 64 ? alpha : 0;
			else if ( texture == m_textures[WORLD_HARD] )
				alpha = alpha > 64 ? 255 : 0;
			writer.WritePixel( p[0], p[1], p[2], alpha );
		}
	}
}

void CGmTexture::Change( const unsigned char *rgba )
{
	V_memcpy( m_rgba.Base(), rgba, m_rgba.Count() );
	for ( int i = 0; i < KINDS; i++ )
		if ( m_textures[i] )
			m_textures[i]->Download();
}

IMaterial *CGmTexture::Look( int look )
{
	if ( m_looks[look] )
		return m_looks[look];
	static const int kinds[LOOKS] = { NO_ALPHA, AS_IS, NO_ALPHA, AS_IS, WORLD_HARD, WORLD_SOFT, WORLD_AS_IS, WORLD_HARD, WORLD_HARD };
	const int kind = kinds[look];
	char name[64];
	Q_snprintf( name, sizeof( name ), "__gunman_hud%d_%d", m_number, kind );
	if ( !m_textures[kind] )
	{
		ITexture *texture = g_pMaterialSystem->CreateProceduralTexture( name, TEXTURE_GROUP_VGUI, m_wide, m_tall, IMAGE_FORMAT_BGRA8888,
			kind >= WORLD_AS_IS ? m_flags & ~( TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT ) : m_flags );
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
	values->SetInt( "$additive", look == LOOK_ADD || look == LOOK_ADD_ALPHA || look == WORLD_ADD || look == WORLD_GLOW );
	values->SetInt( "$ignorez", look < WORLD_SOLID || look == WORLD_GLOW );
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

void GM_HudChangeTexture( int texture, const unsigned char *rgba ) { s_textures[texture]->Change( rgba ); }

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
// In the world: the effects
//-----------------------------------------------------------------------------
static Vector s_toneScale;

void GM_BeginDrawWorld()
{
	CMatRenderContextPtr context( g_pMaterialSystem );
	s_toneScale = context->GetToneMappingScaleLinear();
	context->SetToneMappingScaleLinear( Vector( 1, 1, 1 ) );
}

void GM_EndDrawWorld()
{
	CMatRenderContextPtr context( g_pMaterialSystem );
	context->SetToneMappingScaleLinear( s_toneScale );
}

void GM_DrawWorld( int texture, GmBlend blend, bool behind, const GmVertex *vertices, int count )
{
	static const int looks[] = { WORLD_SOLID, WORLD_HOLES, WORLD_BLEND, WORLD_ADD, WORLD_ADD };
	if ( !s_textures.IsValidIndex( texture ) || !s_textures[texture] )
		return;
	CMatRenderContextPtr context( g_pMaterialSystem );
	IMaterial *material = s_textures[texture]->Look( behind ? WORLD_GLOW : looks[blend] );
	while ( count >= 3 )
	{
		const int now = MIN( count / 3, 1000 );
		IMesh *mesh = context->GetDynamicMesh( true, NULL, NULL, material );
		CMeshBuilder builder;
		builder.Begin( mesh, MATERIAL_TRIANGLES, now );
		for ( int i = 0; i < now * 3; i++, vertices++ )
		{
			builder.Position3fv( vertices->pos );
			builder.TexCoord2f( 0, vertices->u, vertices->v );
			builder.Color4ubv( vertices->color );
			builder.AdvanceVertex();
		}
		builder.End();
		mesh->Draw();
		count -= now * 3;
	}
}

//-----------------------------------------------------------------------------
// Its place on the screen: above the world, below the menus and the console
//-----------------------------------------------------------------------------
class CGmScreen										// as long as it exists, things are drawn in pixels and without tone mapping
{
public:
	CGmScreen( int wide, int tall )
	{
		CMatRenderContextPtr context( g_pMaterialSystem );
		for ( int i = 0; i < 3; i++ )
		{
			context->MatrixMode( Matrix( i ) );
			context->PushMatrix();
			context->LoadIdentity();
			if ( !i )
				context->Ortho( 0, tall, wide, 0, -1, 1 );
		}
		m_scale = context->GetToneMappingScaleLinear();
		context->SetToneMappingScaleLinear( Vector( 1, 1, 1 ) );
	}
	~CGmScreen()
	{
		CMatRenderContextPtr context( g_pMaterialSystem );
		context->SetToneMappingScaleLinear( m_scale );
		for ( int i = 2; i >= 0; i-- )
		{
			context->MatrixMode( Matrix( i ) );
			context->PopMatrix();
		}
	}

private:
	static MaterialMatrixMode_t Matrix( int i ) { return i == 0 ? MATERIAL_PROJECTION : i == 1 ? MATERIAL_VIEW : MATERIAL_MODEL; }
	Vector m_scale;
};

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
	const CGmScreen screen( wide, tall );
	client->Paint();
}

void GM_HudDrawScreen( int texture, const GmQuad &quad, int wide, int tall, bool holes )
{
	const CGmScreen screen( wide, tall );
	GM_HudDraw( texture, holes ? GM_DRAW_HOLES : GM_DRAW_SOLID, &quad, 1 );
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
