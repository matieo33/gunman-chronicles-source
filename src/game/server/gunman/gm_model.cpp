#include "cbase.h"
#include "gm_model.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

LINK_ENTITY_TO_CLASS( gunman_model, CGmModel );

IMPLEMENT_SERVERCLASS_ST( CGmModel, DT_GmModel )
	SendPropExclude( "DT_BaseAnimating", "m_flPoseParameter" ),
	SendPropExclude( "DT_BaseAnimating", "m_flEncodedController" ),
	SendPropExclude( "DT_ServerAnimationData", "m_flCycle" ),
	SendPropFloat( SENDINFO( m_flGmFrame ), 0, SPROP_NOSCALE ),
	SendPropFloat( SENDINFO( m_flGmFrameRate ), 0, SPROP_NOSCALE ),
	SendPropFloat( SENDINFO( m_flGmAnimTime ), 0, SPROP_NOSCALE ),
	SendPropInt( SENDINFO( m_controllers ), 32, SPROP_UNSIGNED ),
	SendPropInt( SENDINFO( m_blending ), 16, SPROP_UNSIGNED ),
	SendPropInt( SENDINFO( m_transform ), 5, SPROP_UNSIGNED ),
	SendPropInt( SENDINFO( m_shell ), 32, SPROP_UNSIGNED ),
	SendPropBool( SENDINFO( m_lightFromAbove ) ),
	SendPropInt( SENDINFO( m_glide ), 2, SPROP_UNSIGNED ),
	SendPropBool( SENDINFO( m_dead ) ),
END_SEND_TABLE()

CGmModel::CGmModel()
{
	m_flGmFrame = 0;
	m_flGmFrameRate = 0;
	m_flGmAnimTime = 0;
	m_controllers = 0;
	m_blending = 0;
	m_transform = 0;
	m_shell = 0;
	m_lightFromAbove = false;
	m_glide = 0;
	m_dead = false;
	m_animtime = -1;
	m_model = 0;
	m_isView = false;
}

int CGmModel::UpdateTransmitState()
{
	if ( m_isView )
		return SetTransmitState( FL_EDICT_ALWAYS );
	return BaseClass::UpdateTransmitState();
}

template <class T, class V> static void Set( T &var, V value )		// sends it only if it is another value
{
	if ( var.Get() != value )
		var = value;
}

void CGmModel::Update( const GmEntityInfo &info, bool isView )
{
	if ( info.kind == GM_MODEL_STUDIO && info.model != m_model )
	{
		m_model = info.model;
		char name[MAX_PATH];
		Q_strncpy( name, GM_ModelName( m_model ), sizeof( name ) );
		Q_strlower( name );
		SetModel( name );
		SetSolid( SOLID_BBOX );			// only to have a size; nothing in Source touches it
		AddSolidFlags( FSOLID_NOT_SOLID );
	}
	if ( isView != m_isView )
	{
		m_isView = isView;
		DispatchUpdateTransmitState();
	}

	const Vector mins( info.mins[0], info.mins[1], info.mins[2] ), maxs( info.maxs[0], info.maxs[1], info.maxs[2] );
	if ( ( mins != CollisionProp()->OBBMins() || maxs != CollisionProp()->OBBMaxs() )
		&& mins.x <= maxs.x && mins.y <= maxs.y && mins.z <= maxs.z )
		UTIL_SetSize( this, mins, maxs );

	// Attached models take over the bones of the other one
	CBaseEntity *follow = info.follow ? GM_ShownEntity( info.follow ) : NULL;
	if ( !dynamic_cast<CGmModel *>( follow ) || follow == this )
		follow = NULL;
	if ( follow != GetFollowedEntity() )
	{
		StopFollowingEntity();
		if ( follow )
			FollowEntity( follow );
		AddSolidFlags( FSOLID_NOT_SOLID );
	}
	const bool newer = info.animtime != m_animtime;
	if ( IsSimulatedEveryTick() == info.step )
		SetSimulatedEveryTick( !info.step );
	if ( !follow )
		GM_Place( this, info, newer && info.step );

	// The time of the animation is sent again only when it changes: the clocks of the two engines run side by side.
	CStudioHdr *hdr = GetModelPtr();
	const int sequence = hdr && info.sequence >= 0 && info.sequence < hdr->GetNumSeq() ? info.sequence : 0;	// 1006F3C0
	const float frame = info.frame, framerate = info.framerate;
	if ( newer || m_flGmFrame != frame || m_flGmFrameRate != framerate || GetSequence() != sequence )
	{
		if ( newer )							// only then: the client glides over the time between two of these
			Set( m_flGmAnimTime, gpGlobals->curtime - info.age );
		m_animtime = info.animtime;
		Set( m_flGmFrame, frame );
		Set( m_flGmFrameRate, framerate );
	}
	if ( GetSequence() != sequence )
		SetSequence( sequence );
	Set( m_controllers, info.controller[0] | info.controller[1] << 8 | info.controller[2] << 16 | info.controller[3] << 24 );
	Set( m_blending, info.blending[0] | info.blending[1] << 8 );
	const bool shell = info.renderfx == 19;
	Set( m_transform, info.renderfx == 15 || info.renderfx == 16 || info.renderfx == 18 || shell ? info.renderfx : 0 );
	Set( m_shell, shell ? info.color[0] & 255 | ( info.color[1] & 255 ) << 8 | ( info.color[2] & 255 ) << 16 | clamp( info.renderamt, 0, 255 ) << 24 : 0 );
	Set( m_lightFromAbove, info.lightFromAbove );
	Set( m_glide, info.carried ? 2 : info.step ? 1 : 0 );
	Set( m_dead, info.dead );
	Set( m_nBody, info.body );

	// A skin that the model does not have is skin 0 (1007342F); the bandits ask for one. Only the first third of the skins are
	// the original's. The second has the same pictures, added to what is behind instead of covering it; the last is the glow shell.
	const int families = hdr ? hdr->numskinfamilies() : 0, skins = families > 2 ? families / 3 : 1;
	int skin = info.skin >= 0 && info.skin < skins ? info.skin : 0;
	if ( info.rendermode == 5 && families > 2 )
		skin += skins;
	Set( m_nSkin, skin );

	// Without a render mode the model is solid, whatever the effect and the amount say.
	if ( info.rendermode == 0 )
		GM_Color( this, kRenderNormal, kRenderFxNone, 255, 255, 255, 255 );
	else
		GM_Color( this, kRenderTransTexture, GM_SourceRenderFx( info.renderfx ), 255, 255, 255, clamp( info.renderamt, 0, 255 ) );
	GM_SetVisible( this, info.kind == GM_MODEL_STUDIO && !info.nodraw && !info.beam );
}
