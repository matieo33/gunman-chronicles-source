#include "cbase.h"
#include "gm_proxy.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

LINK_ENTITY_TO_CLASS( gunman_proxy, CGmProxy );

IMPLEMENT_SERVERCLASS_ST( CGmProxy, DT_GmProxy )
	SendPropFloat( SENDINFO( m_flScroll ), 0, SPROP_NOSCALE ),
END_SEND_TABLE()

CGmProxy::CGmProxy()
{
	m_flScroll = 0;
	m_submodel = 0;
	m_isView = false;
}

int CGmProxy::UpdateTransmitState()
{
	if ( m_isView )
		return SetTransmitState( FL_EDICT_ALWAYS );
	return BaseClass::UpdateTransmitState();
}

void CGmProxy::Update( const GmEntityInfo &info, bool isView )
{
	const Vector origin( info.origin[0], info.origin[1], info.origin[2] );
	const QAngle angles( info.angles[0], info.angles[1], info.angles[2] );
	const bool visible = IsVisible( info );

	if ( info.submodel && info.submodel != m_submodel )
	{
		m_submodel = info.submodel;
		SetModel( UTIL_VarArgs( "*%d", m_submodel ) );
		SetSolid( SOLID_BSP );			// for the size of its rotated bounds; nothing in Source touches it
		AddSolidFlags( FSOLID_NOT_SOLID );
	}
	if ( isView != m_isView )
	{
		m_isView = isView;
		DispatchUpdateTransmitState();
	}

	const MoveType_t moveType = info.pusher ? MOVETYPE_PUSH : MOVETYPE_NONE;	// the client's view asks for this
	if ( GetMoveType() != moveType )
		SetMoveType( moveType );
	if ( ( origin != GetAbsOrigin() || angles != GetAbsAngles() ) && IsEntityPositionReasonable( origin ) && IsEntityQAngleReasonable( angles ) )
	{
		if ( info.jumped )
			IncrementInterpolationFrame();
		SetAbsOrigin( origin );
		SetAbsAngles( angles );
		SetSimulationTime( gpGlobals->curtime );
	}

	// As hw.dll draws brush entities (10031B30): modes 0 and 4 are opaque, 1 is a plain colour, 5 adds, the others blend.
	// The materials of the converted map take care of the kind of blending.
	bool shown = visible;
	int amount = clamp( info.renderamt, 0, 255 );
	RenderMode_t mode = kRenderTransTexture;
	int fx = info.renderfx;
	if ( info.rendermode == 0 || info.rendermode == 4 )
	{
		if ( info.rendermode == 4 && !amount && !fx )
			shown = false;
		mode = kRenderNormal;
		amount = 255;
		fx = kRenderFxNone;
	}
	color32 color = { 255, 255, 255, (byte)amount };
	if ( info.rendermode == 1 )
	{
		color.r = info.color[0];
		color.g = info.color[1];
		color.b = info.color[2];
	}
	const color32 old = GetRenderColor();
	if ( GetRenderMode() != mode )
		SetRenderMode( mode );
	if ( old.r != color.r || old.g != color.g || old.b != color.b || old.a != color.a )
		SetRenderColor( color.r, color.g, color.b, color.a );
	if ( m_nRenderFX != fx )
		m_nRenderFX = fx;
	if ( shown == IsEffectActive( EF_NODRAW ) )
	{
		if ( shown )
			RemoveEffects( EF_NODRAW );
		else
			AddEffects( EF_NODRAW );
	}

	// The rest is for the material proxies in client/gunman/gm_materials.cpp
	const int frame = info.frame != 0;
	if ( GetTextureFrameIndex() != frame )
		SetTextureFrameIndex( frame );
	float scroll = ( info.color[1] * 256 + info.color[2] ) / 16.0f;	// 100311E0: conveyors keep their speed in the colour
	if ( !info.color[0] )
		scroll = -scroll;
	if ( m_flScroll != scroll )
		m_flScroll = scroll;
}
