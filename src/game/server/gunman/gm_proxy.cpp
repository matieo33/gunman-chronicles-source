#include "cbase.h"
#include "gm_proxy.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

LINK_ENTITY_TO_CLASS( gunman_proxy, CGmProxy );

IMPLEMENT_SERVERCLASS_ST( CGmProxy, DT_GmProxy )
	SendPropFloat( SENDINFO( m_flScroll ), 0, SPROP_NOSCALE ),
	SendPropFloat( SENDINFO( m_flWave ), 0, SPROP_NOSCALE ),
	SendPropBool( SENDINFO( m_adds ) ),
	SendPropBool( SENDINFO( m_blocksGlow ) ),
	SendPropBool( SENDINFO( m_solid ) ),
END_SEND_TABLE()

CGmProxy::CGmProxy()
{
	m_flScroll = m_flWave = 0;
	m_adds = m_blocksGlow = m_solid = false;
	m_submodel = 0;
	m_isView = false;
}

int CGmProxy::UpdateTransmitState()
{
	if ( m_isView )
		return SetTransmitState( FL_EDICT_ALWAYS );
	return BaseClass::UpdateTransmitState();
}

int GM_SourceRenderFx( int fx )
{
	switch ( fx )
	{
	case 17: return kRenderFxNone;						// a dead player, which only chooses his colours
	case 18: return kRenderFxExplode;
	case 19: return kRenderFxGlowShell;
	case 20: return kRenderFxClampMinScale;
	}
	return fx;
}

// "newer": it has a new time to glide to, even if it stayed where it was
void GM_Place( CBaseEntity *shown, const GmEntityInfo &info, bool newer )
{
	const Vector origin( info.origin[0], info.origin[1], info.origin[2] );
	const QAngle angles( info.angles[0], info.angles[1], info.angles[2] );
	if ( !IsEntityPositionReasonable( origin ) || !IsEntityQAngleReasonable( angles ) )
		return;
	// hw.dll 10009663: what stands, walks, steps or flies is drawn at its newest place, only the rest 0.1 s (ex_interp) late.
	// Source does that 0.1 s for all; with these two it is one step of the server. A shot would hang before the eye at first.
	// Doors and lifts would have the delay too, but the player rides on them and is himself drawn without one here.
	const bool prompt = info.prompt || info.pusher;
	if ( shown->IsSimulatedEveryTick() != prompt )
		shown->SetSimulatedEveryTick( prompt );
	if ( info.jumped )									// also when it comes down where it was: its animation does not fade then
		shown->IncrementInterpolationFrame();
	if ( origin != shown->GetAbsOrigin() || angles != shown->GetAbsAngles() )
	{
		shown->SetAbsOrigin( origin );
		shown->SetAbsAngles( angles );
		newer = true;
	}
	if ( newer )
		shown->SetSimulationTime( gpGlobals->curtime );
}

void GM_Color( CBaseEntity *shown, int mode, int fx, int r, int g, int b, int a )
{
	const color32 old = shown->GetRenderColor();
	if ( shown->GetRenderMode() != mode )
		shown->SetRenderMode( (RenderMode_t)mode );
	if ( old.r != r || old.g != g || old.b != b || old.a != a )
		shown->SetRenderColor( r, g, b, a );
	if ( shown->m_nRenderFX != fx )
		shown->m_nRenderFX = fx;
}

void GM_SetVisible( CBaseEntity *shown, bool visible )
{
	if ( visible != shown->IsEffectActive( EF_NODRAW ) )
		return;
	if ( visible )
		shown->RemoveEffects( EF_NODRAW );
	else
		shown->AddEffects( EF_NODRAW );
}

// The kind of blending is in the materials of a converted map, but an env_render can change it. The converter then adds the same
// brush with other materials and lists it in the worldspawn: "36l57" means that *57 is *36 when it is lit.
int GM_InThisWay( int submodel, int rendermode )
{
	static CUtlVector<int> list;							// submodel, letter, other
	static char map[MAX_PATH];
	if ( Q_strcmp( map, STRING( gpGlobals->mapname ) ) )
	{
		Q_strncpy( map, STRING( gpGlobals->mapname ), sizeof( map ) );
		list.RemoveAll();
		const char *text = engine->GetMapEntitiesString(), *key = "\"gunman_ways\" \"";
		text = text ? Q_strstr( text, key ) : NULL;
		int from, to, length;
		char way;
		for ( text = text ? text + Q_strlen( key ) : ""; sscanf( text, "%d%c%d%n", &from, &way, &to, &length ) == 3; text += length )
		{
			list.AddToTail( from );
			list.AddToTail( way );
			list.AddToTail( to );
		}
	}
	const int way = rendermode == 0 || rendermode == 4 ? 'l' : rendermode == 1 ? 'c' : rendermode == 5 ? 'a' : 'b';
	for ( int i = 0; i < list.Count(); i += 3 )
		if ( list[i] == submodel && list[i + 1] == way )
			return list[i + 2];
	return submodel;
}

void CGmProxy::Update( const GmEntityInfo &info, bool isView )
{
	const int submodel = info.submodel ? GM_InThisWay( info.submodel, info.rendermode ) : 0;
	if ( submodel && submodel != m_submodel )
	{
		m_submodel = submodel;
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
	GM_Place( this, info, false );

	// As hw.dll draws brush entities (10031B30): modes 0 and 4 are opaque, 1 is a plain colour, 5 adds, the others blend.
	// The materials of the converted map take care of the kind of blending, see GM_InThisWay.
	bool shown = info.submodel > 0 && !info.nodraw;
	int amount = clamp( info.renderamt, 0, 255 );
	RenderMode_t mode = kRenderTransTexture;
	int fx = GM_SourceRenderFx( info.renderfx );
	if ( info.rendermode == 0 || info.rendermode == 4 )
	{
		if ( info.rendermode == 4 && !amount && !fx )
			shown = false;
		mode = kRenderNormal;
		amount = 255;
		fx = kRenderFxNone;
	}
	if ( info.rendermode == 1 )
		GM_Color( this, mode, fx, info.color[0], info.color[1], info.color[2], amount );
	else
		GM_Color( this, mode, fx, 255, 255, 255, amount );
	GM_SetVisible( this, shown );
	if ( m_blocksGlow != info.blocksGlow )
		m_blocksGlow = info.blocksGlow;
	if ( m_solid != info.solid )
		m_solid = info.solid;

	if ( m_flWave != info.scale )
		m_flWave = info.scale;
	const bool adds = info.rendermode == 5;
	if ( m_adds != adds )
		m_adds = adds;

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
