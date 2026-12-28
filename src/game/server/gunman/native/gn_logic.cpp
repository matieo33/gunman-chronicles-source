// The logic of the maps: triggers.cpp, buttons.cpp (multisource) and monstermaker.cpp of the original.
// The converter gives every firer outputs for the inputs that "being used" means to its targets, by the way they are used: on, off or toggle.
#include "cbase.h"
#include "globalstate.h"
#include "itempents.h"
#include "player.h"
#include "Sprite.h"
#include "te_effect_dispatch.h"
#include "triggers.h"
#include "gn_logic.h"
#include "gn_monster.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

//-----------------------------------------------------------------------------
// multi_manager: CMultiManager. Unlike Source's relays it cannot be used again before it is through, and what it has not yet fired is
// lost when it is removed.
//-----------------------------------------------------------------------------
class CGnManager : public CPointEntity
{
	DECLARE_CLASS( CGnManager, CPointEntity );
	DECLARE_DATADESC();
public:
	enum { TARGETS = 16, THREAD = 1 };							// MAX_MULTI_TARGETS

	void InputTrigger( inputdata_t &data )						// ManagerUse
	{
		if ( HasSpawnFlags( THREAD ) )							// a copy for each use
		{
			for ( int i = 0; i < TARGETS; i++ )
				m_onTime[i].FireOutput( data.pActivator, this, m_delay[i] );
			return;
		}
		if ( m_running || m_end == gpGlobals->curtime )			// what it fires last does not start it again
			return;
		m_running = true;
		m_activator = data.pActivator;
		m_index = 0;
		m_start = gpGlobals->curtime;
		SetThink( &CGnManager::Fire );
		SetNextThink( gpGlobals->curtime );
	}
	void Fire()													// ManagerThink
	{
		for ( ; m_index < TARGETS && m_delay[m_index] <= gpGlobals->curtime - m_start; m_index++ )
			m_onTime[m_index].FireOutput( m_activator, this );
		if ( m_index < TARGETS && m_delay[m_index] < NEVER )
		{
			SetNextThink( m_start + m_delay[m_index] );
			return;
		}
		m_running = false;
		m_end = gpGlobals->curtime;
		SetThink( NULL );
	}
	virtual void Spawn()
	{
		BaseClass::Spawn();
		for ( int i = m_count; i < TARGETS; i++ )
			m_delay[i] = NEVER;
	}

private:
	static const int NEVER = 1 << 20;
	COutputEvent m_onTime[TARGETS];								// by time; the converter has sorted them
	float m_delay[TARGETS], m_start, m_end;
	int m_count, m_index;
	bool m_running;
	EHANDLE m_activator;
};
LINK_ENTITY_TO_CLASS( multi_manager, CGnManager );
#define GN_TIME( i ) DEFINE_OUTPUT( m_onTime[i], "OnTime" #i ), DEFINE_KEYFIELD( m_delay[i], FIELD_FLOAT, "delay" #i )
BEGIN_DATADESC( CGnManager )
	GN_TIME( 0 ), GN_TIME( 1 ), GN_TIME( 2 ), GN_TIME( 3 ), GN_TIME( 4 ), GN_TIME( 5 ), GN_TIME( 6 ), GN_TIME( 7 ),
	GN_TIME( 8 ), GN_TIME( 9 ), GN_TIME( 10 ), GN_TIME( 11 ), GN_TIME( 12 ), GN_TIME( 13 ), GN_TIME( 14 ), GN_TIME( 15 ),
	DEFINE_KEYFIELD( m_count, FIELD_INTEGER, "count" ),
	DEFINE_FIELD( m_start, FIELD_TIME ),
	DEFINE_FIELD( m_end, FIELD_TIME ),
	DEFINE_FIELD( m_index, FIELD_INTEGER ),
	DEFINE_FIELD( m_running, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_activator, FIELD_EHANDLE ),
	DEFINE_FUNCTION( Fire ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Trigger", InputTrigger ),
END_DATADESC()

//-----------------------------------------------------------------------------
// gn_choice: the "target" of an entity that a trigger_changetarget can change. The converter puts one behind each of those: the entity
// fires this one, and this one what the target is at that moment.
//-----------------------------------------------------------------------------
class CGnChoice : public CPointEntity
{
	DECLARE_CLASS( CGnChoice, CPointEntity );
	DECLARE_DATADESC();
public:
	enum { CHOICES = 8 };
	void InputFire( inputdata_t &data )
	{
		for ( int i = 0; i < CHOICES; i++ )
			if ( m_name[i] != NULL_STRING && FStrEq( STRING( m_name[i] ), STRING( m_target ) ) )
				m_onFire[i].FireOutput( data.pActivator, data.pCaller );
	}
	void InputTarget( inputdata_t &data ) { m_target = data.value.StringID(); }

private:
	string_t m_name[CHOICES];
	COutputEvent m_onFire[CHOICES];
};
LINK_ENTITY_TO_CLASS( gn_choice, CGnChoice );
#define GN_CHOICE( i ) DEFINE_OUTPUT( m_onFire[i], "OnFire" #i ), DEFINE_KEYFIELD( m_name[i], FIELD_STRING, "choice" #i )
BEGIN_DATADESC( CGnChoice )
	GN_CHOICE( 0 ), GN_CHOICE( 1 ), GN_CHOICE( 2 ), GN_CHOICE( 3 ), GN_CHOICE( 4 ), GN_CHOICE( 5 ), GN_CHOICE( 6 ), GN_CHOICE( 7 ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Fire", InputFire ),
	DEFINE_INPUTFUNC( FIELD_STRING, "GunmanTarget", InputTarget ),
END_DATADESC()

//-----------------------------------------------------------------------------
// multisource: CMultiSource. Each of those that fire it has a switch of its own; the converter has numbered them as Register does.
//-----------------------------------------------------------------------------
class CGnMultiSource : public CPointEntity
{
	DECLARE_CLASS( CGnMultiSource, CPointEntity );
	DECLARE_DATADESC();
public:
	virtual void Spawn()
	{
		BaseClass::Spawn();
		m_ready = gpGlobals->curtime + 0.1f;					// SF_MULTI_INIT
	}
	void InputSwitch( inputdata_t &data )						// Use
	{
		const int i = data.value.Int();
		if ( i >= 0 && i < 32 )									// less: nobody has registered
			m_on ^= 1 << i;
		if ( IsTriggered( NULL ) )
			m_onTrigger.FireOutput( NULL, this );
	}
	virtual int ObjectCaps() { return BaseClass::ObjectCaps() | FCAP_MASTER; }
	virtual bool IsTriggered( CBaseEntity * )
	{
		const unsigned int all = m_total >= 32 ? ~0u : ( 1u << m_total ) - 1;
		return gpGlobals->curtime >= m_ready && ( m_on & all ) == all && ( m_state == NULL_STRING || GlobalEntity_GetState( m_state ) == GLOBAL_ON );
	}

private:
	int m_total;
	unsigned int m_on;
	float m_ready;
	string_t m_state;
	COutputEvent m_onTrigger;
};
LINK_ENTITY_TO_CLASS( gn_multisource, CGnMultiSource );
BEGIN_DATADESC( CGnMultiSource )
	DEFINE_KEYFIELD( m_total, FIELD_INTEGER, "total" ),
	DEFINE_KEYFIELD( m_state, FIELD_STRING, "globalstate" ),
	DEFINE_FIELD( m_on, FIELD_INTEGER ),
	DEFINE_FIELD( m_ready, FIELD_TIME ),
	DEFINE_INPUTFUNC( FIELD_INTEGER, "Switch", InputSwitch ),
	DEFINE_OUTPUT( m_onTrigger, "OnTrigger" ),
END_DATADESC()

//-----------------------------------------------------------------------------
// trigger_auto: CAutoTrigger. Source's logic_auto is later. Precache also runs after loading, and then it fires again, as in the original.
//-----------------------------------------------------------------------------
class CGnAuto : public CPointEntity
{
	DECLARE_CLASS( CGnAuto, CPointEntity );
	DECLARE_DATADESC();
public:
	virtual void Spawn() { Precache(); }
	virtual void Precache()
	{
		SetThink( &CGnAuto::Fire );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	void Fire()
	{
		if ( m_state != NULL_STRING && GlobalEntity_GetState( m_state ) != GLOBAL_ON )
			return;
		m_onTrigger.FireOutput( this, this );
		UTIL_Remove( this );									// CAutoTrigger::Think: whatever its flags say. It must not fire again after loading
	}
private:
	string_t m_state;
	COutputEvent m_onTrigger;
};
LINK_ENTITY_TO_CLASS( trigger_auto, CGnAuto );
BEGIN_DATADESC( CGnAuto )
	DEFINE_KEYFIELD( m_state, FIELD_STRING, "globalstate" ),
	DEFINE_FUNCTION( Fire ),
	DEFINE_OUTPUT( m_onTrigger, "OnTrigger" ),
END_DATADESC()

//-----------------------------------------------------------------------------
// trigger_multiple and trigger_once: CTriggerMultiple, with the original's flags and masters
//-----------------------------------------------------------------------------
class CGnTriggerMultiple : public CTriggerMultiple
{
	DECLARE_CLASS( CGnTriggerMultiple, CTriggerMultiple );
public:
	enum { MONSTERS = 1, NO_CLIENTS = 2, PUSHABLES = 4 };
	virtual bool PassesTriggerFilters( CBaseEntity *other ) { return Admits( this, other ) && UTIL_IsMasterTriggered( m_sMaster, other ); }
	static bool Admits( const CBaseEntity *trigger, CBaseEntity *other )		// MultiTouch
	{
		return ( other->IsPlayer() && !trigger->HasSpawnFlags( NO_CLIENTS ) ) || ( other->GetFlags() & FL_NPC && trigger->HasSpawnFlags( MONSTERS ) ) ||
			( trigger->HasSpawnFlags( PUSHABLES ) && FClassnameIs( other, "gn_pushable" ) );
	}
};
LINK_ENTITY_TO_CLASS( gn_trigger, CGnTriggerMultiple );

//-----------------------------------------------------------------------------
// trigger_counter: CTriggerCounter
//-----------------------------------------------------------------------------
class CGnCounter : public CPointEntity
{
	DECLARE_CLASS( CGnCounter, CPointEntity );
	DECLARE_DATADESC();
public:
	virtual void Spawn()
	{
		BaseClass::Spawn();
		if ( !m_left )
			m_left = 2;
	}
	void InputCount( inputdata_t &data )
	{
		if ( --m_left )
			return;
		m_onTrigger.FireOutput( data.pActivator, this );
		SetThink( &CBaseEntity::SUB_Remove );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
private:
	int m_left;
	COutputEvent m_onTrigger;
};
LINK_ENTITY_TO_CLASS( trigger_counter, CGnCounter );
BEGIN_DATADESC( CGnCounter )
	DEFINE_KEYFIELD( m_left, FIELD_INTEGER, "count" ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Count", InputCount ),
	DEFINE_OUTPUT( m_onTrigger, "OnTrigger" ),
END_DATADESC()

//-----------------------------------------------------------------------------
// The triggers that do something to who touches them
//-----------------------------------------------------------------------------
class CGnTouch : public CBaseTrigger
{
	DECLARE_CLASS( CGnTouch, CBaseTrigger );
	DECLARE_DATADESC();
public:
	virtual void Spawn()
	{
		m_way = Way( GetAbsAngles() );
		SetAbsAngles( vec3_angle );								// they were only the direction
		BaseClass::Spawn();
		InitTrigger();
	}
	virtual bool PassesTriggerFilters( CBaseEntity * ) { return true; }
protected:
	static Vector Way( const QAngle &angles )					// SetMovedir
	{
		Vector way;
		if ( angles == QAngle( 0, -1, 0 ) )
			return Vector( 0, 0, 1 );
		if ( angles == QAngle( 0, -2, 0 ) )
			return Vector( 0, 0, -1 );
		AngleVectors( angles, &way );
		return way;
	}
	Vector m_way;
};
BEGIN_DATADESC( CGnTouch )
	DEFINE_FIELD( m_way, FIELD_VECTOR ),
END_DATADESC()

class CGnPush : public CGnTouch									// trigger_push: CTriggerPush
{
	DECLARE_CLASS( CGnPush, CGnTouch );
	DECLARE_DATADESC();
public:
	enum { ONCE = 1, START_OFF = 2 };
	virtual void Spawn()
	{
		BaseClass::Spawn();
		if ( !m_flSpeed )
			m_flSpeed = 100;
		if ( HasSpawnFlags( START_OFF ) )
			Disable();
	}
	virtual void Touch( CBaseEntity *other )
	{
		const int type = other->GetMoveType();
		if ( type == MOVETYPE_NONE || type == MOVETYPE_PUSH || type == MOVETYPE_NOCLIP || !other->IsSolid() || other->GetSolid() == SOLID_BSP || other->GetMoveParent() )
			return;
		if ( HasSpawnFlags( ONCE ) )
		{
			const Vector velocity = other->GetAbsVelocity() + m_way * m_flSpeed;
			if ( velocity.z > 0 )
				other->SetGroundEntity( NULL );
			other->SetAbsVelocity( velocity );
			UTIL_Remove( this );
			return;
		}
		other->SetBaseVelocity( m_way * m_flSpeed + ( other->GetFlags() & FL_BASEVELOCITY ? other->GetBaseVelocity() : vec3_origin ) );
		other->AddFlag( FL_BASEVELOCITY );
	}
};
LINK_ENTITY_TO_CLASS( gn_push, CGnPush );
BEGIN_DATADESC( CGnPush )
END_DATADESC()

// Before he is put somewhere else, because Teleport touches the triggers that are there, and these can give him a new velocity
static void Still( CBaseEntity *entity )
{
	entity->SetGroundEntity( NULL );
	entity->SetAbsVelocity( vec3_origin );
	entity->SetBaseVelocity( vec3_origin );
}

class CGnTeleport : public CGnTouch								// trigger_teleport: TeleportTouch
{
	DECLARE_CLASS( CGnTeleport, CGnTouch );
public:
	virtual void Touch( CBaseEntity *other )
	{
		if ( !( other->GetFlags() & ( FL_CLIENT | FL_NPC ) ) || !UTIL_IsMasterTriggered( m_sMaster, other ) || !CGnTriggerMultiple::Admits( this, other ) )
			return;
		CBaseEntity *to = gEntList.FindEntityByName( NULL, m_target );
		if ( !to )
			return;
		const Vector place = to->GetAbsOrigin() + Vector( 0, 0, 1 );		// the feet
		const QAngle angles = to->GetAbsAngles();
		Still( other );
		other->Teleport( &place, &angles, NULL );
	}
};
LINK_ENTITY_TO_CLASS( gn_teleport, CGnTeleport );

class CGnGravity : public CGnTouch								// trigger_gravity: CTriggerGravity
{
	DECLARE_CLASS( CGnGravity, CGnTouch );
public:
	virtual void Touch( CBaseEntity *other )
	{
		if ( other->IsPlayer() )
			other->SetGravity( GetGravity() );
	}
};
LINK_ENTITY_TO_CLASS( gn_gravity, CGnGravity );

//-----------------------------------------------------------------------------
// trigger_gunmanteleport: CGunmanTriggerTeleport, and trigger_kill: CGunmanTriggerKill
//-----------------------------------------------------------------------------
class CGnTeleportPlayer : public CPointEntity
{
	DECLARE_CLASS( CGnTeleportPlayer, CPointEntity );
	DECLARE_DATADESC();
public:
	void InputTrigger( inputdata_t & )
	{
		CBasePlayer *player = UTIL_GetLocalPlayer();
		if ( !player )
			return;
		const Vector place = GetAbsOrigin() - Vector( 0, 0, player->GetFlags() & FL_DUCKING ? 18 : 36 );	// the original's origin is his middle
		Still( player );
		player->Teleport( &place, NULL, NULL );
	}
};
LINK_ENTITY_TO_CLASS( trigger_gunmanteleport, CGnTeleportPlayer );
BEGIN_DATADESC( CGnTeleportPlayer )
	DEFINE_INPUTFUNC( FIELD_VOID, "Trigger", InputTrigger ),
END_DATADESC()

class CGnKill : public CPointEntity
{
	DECLARE_CLASS( CGnKill, CPointEntity );
	DECLARE_DATADESC();
public:
	void InputTrigger( inputdata_t &data )
	{
		CBaseEntity *victim = gEntList.FindEntityByName( NULL, m_target ), *by = data.pActivator ? data.pActivator : this;
		if ( victim && victim->m_takedamage != DAMAGE_NO )
			victim->TakeDamage( CTakeDamageInfo( by, by, victim->GetHealth() + 1, DMG_CRUSH | ( m_gib ? DMG_ALWAYSGIB : 0 ) ) );
	}
private:
	bool m_gib;
};
LINK_ENTITY_TO_CLASS( trigger_kill, CGnKill );
BEGIN_DATADESC( CGnKill )
	DEFINE_KEYFIELD( m_gib, FIELD_BOOLEAN, "shouldgib" ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Trigger", InputTrigger ),
END_DATADESC()

//-----------------------------------------------------------------------------
// trigger_camera: CTriggerCamera
//-----------------------------------------------------------------------------
class CGnCamera : public CBaseEntity
{
	DECLARE_CLASS( CGnCamera, CBaseEntity );
	DECLARE_DATADESC();
public:
	enum { PLAYER_POSITION = 1, PLAYER_TARGET = 2, TAKE_CONTROL = 4 };

	virtual int ObjectCaps() { return BaseClass::ObjectCaps() & ~FCAP_ACROSS_TRANSITION; }
	virtual int UpdateTransmitState() { return SetTransmitState( FL_EDICT_ALWAYS ); }	// one can look through it at any moment
	virtual void Precache() { PrecacheModel( "models/player.mdl" ); }
	virtual void Spawn()
	{
		SetMoveType( MOVETYPE_NOCLIP );
		SetSolid( SOLID_NONE );
		SetRenderMode( kRenderTransTexture );
		SetRenderColorA( 0 );
		m_first = m_flSpeed;
		if ( !m_acceleration )
			m_acceleration = 500;
		if ( !m_deceleration )
			m_deceleration = 500;
	}
	void Use( CBaseEntity *activator, CBaseEntity *, USE_TYPE type, float );
	void InputToggle( inputdata_t &data ) { Use( data.pActivator, data.pCaller, USE_TOGGLE, 0 ); }
	void InputTurnOn( inputdata_t &data ) { Use( data.pActivator, data.pCaller, USE_ON, 0 ); }
	void InputTurnOff( inputdata_t &data ) { Use( data.pActivator, data.pCaller, USE_OFF, 0 ); }
	void Follow();

private:
	Vector Target()												// where the original's origin is: a brush's is mostly 0 0 0
	{
		return m_to->GetAbsOrigin() + Vector( 0, 0, !m_to->IsPlayer() ? 0 : m_to->GetFlags() & FL_DUCKING ? 18 : 36 );
	}
	void Move();
	CGnCorner *Corner( string_t name ) { return name == NULL_STRING ? NULL : dynamic_cast<CGnCorner *>( gEntList.FindEntityByName( NULL, name ) ); }
	CHandle<CBasePlayer> m_player;
	EHANDLE m_to;
	CHandle<CGnCorner> m_corner;
	string_t m_path;
	Vector m_way;
	float m_wait, m_return, m_stop, m_distance, m_wanted, m_first, m_acceleration, m_deceleration;
	bool m_on, m_atOnce;
	int m_keeps;												// "overridehack" 1: never gives the view back
	COutputEvent m_onEnd;
};
LINK_ENTITY_TO_CLASS( trigger_camera, CGnCamera );
BEGIN_DATADESC( CGnCamera )
	DEFINE_FIELD( m_player, FIELD_EHANDLE ),
	DEFINE_FIELD( m_to, FIELD_EHANDLE ),
	DEFINE_FIELD( m_corner, FIELD_EHANDLE ),
	DEFINE_KEYFIELD( m_path, FIELD_STRING, "moveto" ),
	DEFINE_FIELD( m_way, FIELD_VECTOR ),
	DEFINE_KEYFIELD( m_wait, FIELD_FLOAT, "wait" ),
	DEFINE_FIELD( m_return, FIELD_TIME ),
	DEFINE_FIELD( m_stop, FIELD_TIME ),
	DEFINE_FIELD( m_distance, FIELD_FLOAT ),
	DEFINE_FIELD( m_wanted, FIELD_FLOAT ),
	DEFINE_FIELD( m_first, FIELD_FLOAT ),
	DEFINE_KEYFIELD( m_acceleration, FIELD_FLOAT, "acceleration" ),
	DEFINE_KEYFIELD( m_deceleration, FIELD_FLOAT, "deceleration" ),
	DEFINE_FIELD( m_on, FIELD_BOOLEAN ),
	DEFINE_KEYFIELD( m_atOnce, FIELD_BOOLEAN, "instantangle" ),
	DEFINE_KEYFIELD( m_keeps, FIELD_INTEGER, "overridehack" ),
	DEFINE_FUNCTION( Follow ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Toggle", InputToggle ),
	DEFINE_INPUTFUNC( FIELD_VOID, "TurnOn", InputTurnOn ),
	DEFINE_INPUTFUNC( FIELD_VOID, "TurnOff", InputTurnOff ),
	DEFINE_OUTPUT( m_onEnd, "OnEnd" ),
END_DATADESC()

void CGnCamera::Use( CBaseEntity *activator, CBaseEntity *, USE_TYPE type, float )
{
	if ( !ShouldToggle( type, m_on ) )
		return;
	m_on = !m_on;
	if ( !m_on )
	{
		m_return = gpGlobals->curtime;
		return;
	}
	m_player = activator && activator->IsPlayer() ? ToBasePlayer( activator ) : UTIL_GetLocalPlayer();
	if ( !m_player )
		return;
	m_return = gpGlobals->curtime + m_wait;
	m_flSpeed = m_wanted = m_first;
	m_to = HasSpawnFlags( PLAYER_TARGET ) ? m_player.Get() : gEntList.FindEntityByName( NULL, m_target );
	if ( !m_to )
		return;
	if ( HasSpawnFlags( TAKE_CONTROL ) )
		m_player->EnableControl( false );
	m_corner = Corner( m_path );
	m_stop = gpGlobals->curtime;
	m_distance = 0;
	if ( m_corner )												// sic: which way it goes is only set at the first point
	{
		if ( m_corner->m_speed )
			m_wanted = m_corner->m_speed;
		m_stop += m_corner->m_wait;
		m_distance = ( m_corner->GetAbsOrigin() - GetAbsOrigin() ).Length();
	}
	if ( HasSpawnFlags( PLAYER_POSITION ) )
	{
		SetAbsOrigin( m_player->EyePosition() );
		SetAbsAngles( QAngle( m_player->GetAbsAngles().x, m_player->GetAbsAngles().y, 0 ) );
		SetAbsVelocity( m_player->GetAbsVelocity() );
	}
	else
		SetAbsVelocity( vec3_origin );
	m_player->SetViewEntity( this );
	SetThink( &CGnCamera::Follow );
	SetNextThink( gpGlobals->curtime );
	if ( m_atOnce )
	{
		QAngle angles;
		VectorAngles( Target() - GetAbsOrigin(), angles );
		SetAbsAngles( angles );
		SetLocalAngularVelocity( vec3_angle );
		m_atOnce = false;										// sic: only the first time
	}
	Move();
}

void CGnCamera::Follow()										// FollowTarget
{
	if ( !m_player )
		return;
	if ( m_keeps != 1 && ( !m_to || m_return < gpGlobals->curtime ) )
	{
		if ( m_player->IsAlive() )
		{
			m_player->SetViewEntity( m_player );
			m_player->EnableControl( true );
		}
		m_onEnd.FireOutput( this, this );
		SetLocalAngularVelocity( vec3_angle );
		m_on = false;
		return;
	}
	if ( !m_to )
		return;
	QAngle to, angles = GetLocalAngles();
	VectorAngles( Target() - GetAbsOrigin(), to );
	if ( angles.y > 360 )
		angles.y -= 360;
	if ( angles.y < 0 )
		angles.y += 360;
	SetLocalAngles( angles );
	const float speed = 40 * gpGlobals->frametime;
	SetLocalAngularVelocity( QAngle( AngleNormalize( to.x - angles.x ) * speed, AngleNormalize( to.y - angles.y ) * speed, GetLocalAngularVelocity().z ) );
	if ( !HasSpawnFlags( TAKE_CONTROL ) )
	{
		const Vector velocity = GetAbsVelocity() * 0.8f;
		SetAbsVelocity( velocity.Length() < 10 ? vec3_origin : velocity );
	}
	SetNextThink( gpGlobals->curtime );
	Move();
}

void CGnCamera::Move()
{
	if ( !m_corner )
		return;
	const float time = gpGlobals->frametime;
	m_distance -= m_flSpeed * time;
	if ( m_distance <= 0 )
	{
		m_corner->Pass( this );
		m_corner = Corner( m_corner->m_target );
		if ( !m_corner )
			SetAbsVelocity( vec3_origin );
		else
		{
			if ( m_corner->m_speed )
				m_wanted = m_corner->m_speed;
			m_way = m_corner->GetAbsOrigin() - GetAbsOrigin();
			m_distance = VectorNormalize( m_way );
			m_stop = gpGlobals->curtime + m_corner->m_wait;
		}
	}
	m_flSpeed = m_stop > gpGlobals->curtime ? UTIL_Approach( 0, m_flSpeed, m_deceleration * time ) : UTIL_Approach( m_wanted, m_flSpeed, m_acceleration * time );
	const float part = 2 * time;
	SetAbsVelocity( m_way * m_flSpeed * part + GetAbsVelocity() * ( 1 - part ) );
}

//-----------------------------------------------------------------------------
// monstermaker: CMonsterMaker
//-----------------------------------------------------------------------------
class CGnMaker : public CPointEntity
{
	DECLARE_CLASS( CGnMaker, CPointEntity );
	DECLARE_DATADESC();
public:
	enum { START_ON = 1, CYCLIC = 4, MONSTERCLIP = 8, WARP = 16, DONT_FALL = 32 };

	virtual void Precache()
	{
		UTIL_PrecacheOther( STRING( m_type ) );
		PrecacheModel( "sprites/warpin.vmt" );
		PrecacheModel( "native/xbeam1.vmt" );
		PrecacheSound( "ambience/ammo_respawn.wav" );
	}
	virtual void Spawn()
	{
		Precache();
		SetSolid( SOLID_NONE );
		m_on = GetEntityName() == NULL_STRING || HasSpawnFlags( START_ON );
		if ( m_on )
		{
			SetThink( &CGnMaker::Think_ );
			SetNextThink( gpGlobals->curtime + m_delay );
		}
	}
	void Use( CBaseEntity *, CBaseEntity *, USE_TYPE type, float )
	{
		if ( m_over )
			return;
		if ( HasSpawnFlags( CYCLIC ) )							// CyclicUse: one each time
		{
			if ( HasSpawnFlags( WARP ) )
				Warp();
			else
				Make();
			return;
		}
		if ( !ShouldToggle( type, m_on ) )
			return;
		m_on = !m_on;
		SetThink( m_on ? &CGnMaker::Think_ : NULL );
		SetNextThink( gpGlobals->curtime );
	}
	void InputToggle( inputdata_t &data ) { Use( data.pActivator, data.pCaller, USE_TOGGLE, 0 ); }
	void InputTurnOn( inputdata_t &data ) { Use( data.pActivator, data.pCaller, USE_ON, 0 ); }
	void InputTurnOff( inputdata_t &data ) { Use( data.pActivator, data.pCaller, USE_OFF, 0 ); }
	virtual void DeathNotice( CBaseEntity *child )
	{
		if ( !child->IsAlive() )								// Source also tells of those that are removed alive
			m_living--;
	}
	void Think_()												// MakerThink
	{
		if ( HasSpawnFlags( WARP ) )
		{
			Warp();
			return;
		}
		SetNextThink( gpGlobals->curtime + m_delay );
		Make();
	}
	void WarpThink();
	int Living() const { return m_living; }
	int Left() const { return m_count; }

private:
	void Warp()
	{
		SetThink( &CGnMaker::WarpThink );
		m_warpTime = gpGlobals->curtime + 1.67f;
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	void Make();
	void Lightning( float right, float upLow, float upHigh );
	string_t m_type, m_childName;
	int m_count, m_most, m_skin, m_fades, m_living;
	float m_delay, m_ground, m_warpTime;
	bool m_on, m_over, m_sprite;
	COutputEvent m_onMake;
};
LINK_ENTITY_TO_CLASS( monstermaker, CGnMaker );
BEGIN_DATADESC( CGnMaker )
	DEFINE_KEYFIELD( m_type, FIELD_STRING, "monstertype" ),
	DEFINE_KEYFIELD( m_childName, FIELD_STRING, "netname" ),
	DEFINE_KEYFIELD( m_count, FIELD_INTEGER, "monstercount" ),
	DEFINE_KEYFIELD( m_most, FIELD_INTEGER, "m_imaxlivechildren" ),
	DEFINE_KEYFIELD( m_skin, FIELD_INTEGER, "_skin" ),
	DEFINE_KEYFIELD( m_fades, FIELD_INTEGER, "fades" ),
	DEFINE_KEYFIELD( m_delay, FIELD_FLOAT, "delay" ),
	DEFINE_FIELD( m_living, FIELD_INTEGER ),
	DEFINE_FIELD( m_ground, FIELD_FLOAT ),
	DEFINE_FIELD( m_warpTime, FIELD_TIME ),
	DEFINE_FIELD( m_on, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_over, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_sprite, FIELD_BOOLEAN ),
	DEFINE_FUNCTION( Think_ ),
	DEFINE_FUNCTION( WarpThink ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Toggle", InputToggle ),
	DEFINE_INPUTFUNC( FIELD_VOID, "TurnOn", InputTurnOn ),
	DEFINE_INPUTFUNC( FIELD_VOID, "TurnOff", InputTurnOff ),
	DEFINE_OUTPUT( m_onMake, "OnMake" ),
END_DATADESC()

void CGnMaker::Make()											// MakeMonster
{
	if ( m_most > 0 && m_living >= m_most )
		return;
	const Vector at = GetAbsOrigin();
	if ( !m_ground )											// now that it is on, what can break is gone from below it
	{
		trace_t tr;
		UTIL_TraceLine( at, at - Vector( 0, 0, 2048 ), MASK_NPCSOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
		m_ground = tr.endpos.z;
	}
	CBaseEntity *there[1];
	if ( UTIL_EntitiesInBox( there, 1, Vector( at.x - 34, at.y - 34, m_ground ), at + Vector( 34, 34, 0 ), FL_CLIENT | FL_NPC ) && !( HasSpawnFlags( WARP ) && m_most == 1 ) )
		return;													// don't build a stack of monsters
	CBaseEntity *child = CreateNoSpawn( STRING( m_type ), at, GetAbsAngles(), NULL );
	if ( !child )
	{
		SetThink( &CBaseEntity::SUB_Remove );
		SetNextThink( gpGlobals->curtime );
		return;
	}
	m_onMake.FireOutput( this, this );
	CGnMonster *monster = dynamic_cast<CGnMonster *>( child );
	if ( monster )
	{
		monster->m_nSkin = m_skin;
		if ( m_fades )
			monster->AddSpawnFlags( SF_NPC_FADE_CORPSE );
		if ( !HasSpawnFlags( DONT_FALL ) )
			monster->AddSpawnFlags( SF_NPC_FALL_TO_GROUND );
		if ( HasSpawnFlags( MONSTERCLIP ) )
			monster->SetHitClip();
	}
	DispatchSpawn( child );
	child->SetOwnerEntity( this );
	child->Activate();
	if ( HasSpawnFlags( WARP ) )
	{
		GN_Sound( this, CHAN_VOICE, "ambience/ammo_respawn.wav" );
		CBroadcastRecipientFilter all;
		te->DynamicLight( all, 0, &at, 0, 180, 0, 0, 160, 1.6f, 100 );
	}
	if ( m_childName != NULL_STRING )
		child->SetName( m_childName );
	m_living++;
	if ( --m_count == 0 )										// for good. It stays, for its children's deaths
	{
		m_over = true;
		SetThink( NULL );
	}
	if ( !HasSpawnFlags( DONT_FALL ) )
		UTIL_DropToFloor( child, MASK_NPCSOLID );
}

void CGnMaker::WarpThink()										// MakerWarpThink
{
	const float time = gpGlobals->curtime;
	SetNextThink( time + 0.1f );
	if ( m_most > 0 && m_living >= m_most )
	{
		m_warpTime = time + 1.77f;
		return;
	}
	if ( m_warpTime < time && m_sprite )
	{
		m_warpTime = time + m_delay + 1.67f;
		m_sprite = false;
		Make();
		SetThink( HasSpawnFlags( CYCLIC ) ? NULL : &CGnMaker::Think_ );	// sic: also after the last one, which Make has just switched off
		SetNextThink( time + m_delay );
		return;
	}
	if ( !m_sprite )
	{
		CSprite *sprite = CSprite::SpriteCreate( "sprites/warpin.vmt", GetAbsOrigin(), true );
		if ( sprite )
		{
			sprite->SetScale( 0.5f );
			sprite->SetTransparency( kRenderTransAdd, 255, 255, 0, 200, kRenderFxNoDissipation );
			sprite->AddSpawnFlags( SF_SPRITE_TEMPORARY );
			sprite->AnimateAndDie( 15 );
		}
		m_sprite = true;
	}
	if ( m_warpTime - 0.1f >= time )
	{
		Lightning( -1, 12, 27 );
		Lightning( 1, 12, 27 );
		Lightning( 1, -27, -12 );
		Lightning( -1, -27, -12 );
	}
}

void CGnMaker::Lightning( float side, float low, float high )
{
	Vector forward, right, up;
	GetVectors( &forward, &right, &up );
	const Vector from = GetAbsOrigin(), to = from + forward * random->RandomFloat( -30, 30 ) + up * random->RandomFloat( low, high ) + right * ( side * random->RandomFloat( 12, 27 ) );
	CPVSFilter all( from );
	te->BeamPoints( all, 0, &from, &to, modelinfo->GetModelIndex( "native/xbeam1.vmt" ), 0, 0, 0, 0.1f, 2.4f, 2.4f, 0, 0.5f, 80, 255, 120, 100, 5 );
}
