// Client side of server/gunman/gm_sprite.h: draws a sprite as hw.dll did (1002D780, 10074EC0).
#include "cbase.h"
#include "gm_proxy.h"
#include "c_sprite.h"
#include "enginesprite.h"
#include "view.h"
#include "model_types.h"
#include "engine/ivmodelinfo.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

void DrawSpriteModel( IClientEntity *entity, CEngineSprite *sprite, const Vector &origin, float scale, float frame,
	int rendermode, int r, int g, int b, int a, const Vector &forward, const Vector &right, const Vector &up, float hdrScale );

class C_GmSprite : public C_BaseEntity
{
public:
	DECLARE_CLASS( C_GmSprite, C_BaseEntity );
	DECLARE_CLIENTCLASS();

	C_GmSprite();
	virtual void OnDataChanged( DataUpdateType_t type );
	virtual void ClientThink();
	virtual const Vector &GetRenderOrigin();
	virtual void GetRenderBounds( Vector &mins, Vector &maxs );
	virtual bool IsTransparent() { return true; }
	virtual ShadowType_t ShadowCastType() { return SHADOWS_NONE; }
	virtual int DrawModel( int flags );

private:
	CEngineSprite *Sprite();
	float Scale( const Vector &origin );

	float m_flGmFrame, m_flGmScale;
	int m_attachment;
	EHANDLE m_attachedTo;
	Vector m_origin;
};

IMPLEMENT_CLIENTCLASS_DT( C_GmSprite, DT_GmSprite, CGmSprite )
	RecvPropFloat( RECVINFO( m_flGmFrame ) ),
	RecvPropFloat( RECVINFO( m_flGmScale ) ),
	RecvPropInt( RECVINFO( m_attachment ) ),
	RecvPropEHandle( RECVINFO( m_attachedTo ) ),
END_RECV_TABLE()

C_GmSprite::C_GmSprite() : m_flGmFrame( 0 ), m_flGmScale( 0 ), m_attachment( 0 ), m_origin( vec3_origin ) {}

CEngineSprite *C_GmSprite::Sprite()
{
	const model_t *model = GetModel();
	return model && modelinfo->GetModelType( model ) == mod_sprite ? (CEngineSprite *)modelinfo->GetModelExtraData( model ) : NULL;
}

void C_GmSprite::OnDataChanged( DataUpdateType_t type )
{
	BaseClass::OnDataChanged( type );
	SetNextClientThink( m_attachedTo.Get() ? CLIENT_THINK_ALWAYS : CLIENT_THINK_NEVER );
}

void C_GmSprite::ClientThink()
{
	MarkRenderHandleDirty();					// it moves with the other entity's bones
}

const Vector &C_GmSprite::GetRenderOrigin()
{
	C_BaseEntity *other = m_attachedTo.Get();
	if ( !other || other->IsDormant() )
		return GetAbsOrigin();
	QAngle angles;
	if ( !m_attachment || !other->GetAttachment( m_attachment, m_origin, angles ) )
		m_origin = other->GetRenderOrigin();
	return m_origin;
}

// Glow sprites keep their size on the screen, whatever their own scale says, unless effect 14 is set (100749E0).
float C_GmSprite::Scale( const Vector &origin )
{
	if ( GetRenderMode() == kRenderGlow && m_nRenderFX != kRenderFxNoDissipation )
		return ( origin - CurrentViewOrigin() ).Length() * 0.005f;
	return m_flGmScale > 0 ? m_flGmScale : 1.0f;
}

void C_GmSprite::GetRenderBounds( Vector &mins, Vector &maxs )
{
	CEngineSprite *sprite = Sprite();
	float size = 0;
	if ( sprite )
	{
		const float x = MAX( fabsf( sprite->GetLeft() ), fabsf( sprite->GetRight() ) );
		const float y = MAX( fabsf( sprite->GetUp() ), fabsf( sprite->GetDown() ) );
		size = sqrtf( x * x + y * y ) * Scale( GetRenderOrigin() );
	}
	maxs.Init( size, size, size );
	mins = -maxs;
}

int C_GmSprite::DrawModel( int )
{
	CEngineSprite *sprite = Sprite();
	if ( !sprite )
		return 0;
	const Vector origin = GetRenderOrigin();
	const int mode = GetRenderMode(), alpha = GetFxBlend();
	float blend = alpha / 255.0f;

	if ( mode == kRenderGlow )
	{
		const float distance = ( origin - CurrentViewOrigin() ).Length();
		if ( GM_GlowBlocked( CurrentViewOrigin(), origin ) )
			return 0;
		if ( m_nRenderFX == kRenderFxNoDissipation )
			blend *= m_clrRender->a / 255.0f;
		else
			blend *= clamp( 19000.0f / MAX( distance * distance, 1.0f ), 0.05f, 1.0f );
	}
	if ( blend <= 0 )
		return 0;

	// Modes that add their colour to the picture take the strength into the colour (1001AC40).
	const bool adds = mode == kRenderGlow || mode == kRenderTransAdd;
	const int amount = (int)( blend * 255.0f ), factor = adds ? amount : 256;
	const int r = m_clrRender->r * factor >> 8, g = m_clrRender->g * factor >> 8, b = m_clrRender->b * factor >> 8;

	Vector forward( 0, 0, 0 ), right( 0, 0, 0 ), up( 0, 0, 0 );
	C_SpriteRenderer::GetSpriteAxes( (C_SpriteRenderer::SPRITETYPE)sprite->GetOrientation(), origin, GetAbsAngles(), forward, right, up );
	const int frame = m_flGmFrame >= 0 && m_flGmFrame < sprite->GetNumFrames() ? (int)m_flGmFrame : 0;
	DrawSpriteModel( this, sprite, origin, Scale( origin ), frame, mode, r, g, b, adds ? 255 : amount, forward, right, up, 1.0f );
	return 1;
}
