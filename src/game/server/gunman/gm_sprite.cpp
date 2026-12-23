#include "cbase.h"
#include "gm_sprite.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

LINK_ENTITY_TO_CLASS( gunman_sprite, CGmSprite );

IMPLEMENT_SERVERCLASS_ST( CGmSprite, DT_GmSprite )
	SendPropFloat( SENDINFO( m_flGmFrame ), 0, SPROP_NOSCALE ),
	SendPropFloat( SENDINFO( m_flGmScale ), 0, SPROP_NOSCALE ),
	SendPropInt( SENDINFO( m_attachment ), 8, SPROP_UNSIGNED ),
	SendPropEHandle( SENDINFO( m_attachedTo ) ),
END_SEND_TABLE()

CGmSprite::CGmSprite()
{
	m_flGmFrame = 0;
	m_flGmScale = 0;
	m_attachment = 0;
	m_attachedTo = NULL;
	m_model = 0;
	m_isView = false;
}

int CGmSprite::UpdateTransmitState()
{
	if ( m_isView )
		return SetTransmitState( FL_EDICT_ALWAYS );
	return BaseClass::UpdateTransmitState();
}

void CGmSprite::Update( const GmEntityInfo &info, bool isView )
{
	if ( info.kind == GM_MODEL_SPRITE && info.model != m_model )
	{
		m_model = info.model;
		char name[MAX_PATH];
		Q_strncpy( name, GM_ModelName( m_model ), sizeof( name ) );
		Q_strlower( name );
		UTIL_SetModel( this, name );		// SetModel wants a brush model
	}
	if ( isView != m_isView )
	{
		m_isView = isView;
		DispatchUpdateTransmitState();
	}
	GM_Place( this, info, false );

	// A sprite with a "body" stands at that attachment of the entity in its "skin" (10074F87).
	const bool attached = info.body > 0 && info.body < 256;
	const int entity = attached ? info.skin : info.follow;
	CBaseEntity *other = entity > 0 ? GM_ShownEntity( entity ) : NULL;
	const int attachment = other && attached ? info.body : 0;
	if ( m_attachment != attachment )
		m_attachment = attachment;
	if ( m_attachedTo.Get() != other )
		m_attachedTo = other;

	if ( m_flGmFrame != info.frame )
		m_flGmFrame = info.frame;
	if ( m_flGmScale != info.scale )
		m_flGmScale = info.scale;

	// Without a render mode the amount and the effect don't count, but the soft edges blend all the same.
	int r = info.color[0], g = info.color[1], b = info.color[2];
	if ( !r && !g && !b )
		r = g = b = 255;
	if ( info.rendermode == 0 )
		GM_Color( this, kRenderTransTexture, kRenderFxNone, r, g, b, 255 );
	else
		GM_Color( this, clamp( info.rendermode, 1, 5 ), GM_SourceRenderFx( info.renderfx ), r, g, b, clamp( info.renderamt, 0, 255 ) );
	GM_SetVisible( this, info.kind == GM_MODEL_SPRITE && !info.nodraw && !info.beam );
}
