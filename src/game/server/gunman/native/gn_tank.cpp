// vehicle_tank, its brush parts, its shell, its rocket and its triggers: vehicletank.cpp and vehicletankbsp.cpp of the original.
// The tank moves by the rules of the original's engine and not by Source's. m_angles and m_spin are reckoned as in the original, where a
// positive pitch lifts the nose of a model; those of the brush parts are the same in both.
#include "cbase.h"
#include "baseanimating.h"
#include "collisionutils.h"
#include "func_break.h"
#include "in_buttons.h"
#include "player.h"
#include "npcevent.h"
#include "soundent.h"
#include "Sprite.h"
#include "triggers.h"
#include "gn_bandit.h"
#include "gn_explosive.h"
#include "gn_gauss.h"
#include "gn_tank.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static const char MODEL[] = "models/tank.mdl", STONE[] = "models/rockgibs.mdl", METAL[] = "models/metalgibs.mdl", WOOD[] = "models/woodgibs.mdl";
static const Vector MINS( -64, -64, 12 ), MAXS( 64, 64, 48 );
static const int LENGTH = 116, WIDTH = 78;

//-----------------------------------------------------------------------------
// The original's arithmetic
//-----------------------------------------------------------------------------
static QAngle Other( const QAngle &angles ) { return QAngle( -angles.x, angles.y, angles.z ); }

static Vector Unit( Vector v )
{
	const float length = v.Length();
	return length == 0 ? Vector( 0, 0, 1 ) : v * ( 1 / length );	// sic: Vector::Normalize gives up for nothing
}

static float Normal( float angle )								// UTIL_AngleNormalize of the tank
{
	if ( angle < 0 )
		angle += 360 * ( 1 - (int)( -angle / 360 ) );
	else if ( angle >= 360 )
		angle -= 360 * (int)( angle / 360 );
	if ( angle > 180 )
		angle -= 360;
	if ( angle <= -180 )
		angle += 360;
	return angle;
}

static float Difference( float to, float from )					// UTIL_AngleDiff
{
	float delta = to - from;
	if ( to > from )
	{
		if ( delta >= 180 )
			delta -= 360;
	}
	else if ( delta <= -180 )
		delta += 360;
	return delta;
}

static QAngle Angles( const Vector &way )						// UTIL_VecToAngles: up is positive
{
	if ( !way.x && !way.y )
		return QAngle( way.z > 0 ? 90 : 270, 0, 0 );
	float yaw = RAD2DEG( atan2( way.y, way.x ) ), pitch = RAD2DEG( atan2( way.z, way.Length2D() ) );
	return QAngle( pitch < 0 ? pitch + 360 : pitch, yaw < 0 ? yaw + 360 : yaw, 0 );
}

static bool Solid( const Vector &at ) { return GN_Contents( at ) == GN_SOLID; }

static void Pieces( const Vector &at, const Vector &velocity, const char *model, int count, float life, int kind )	// TE_BREAKMODEL, 20 of randomness
{
	CPVSFilter all( at );
	for ( ; count > 0; count -= 15 )							// func_break_max_pieces: Source throws no more than 15 at once
		te->BreakModel( all, 0, at, vec3_angle, Vector( 1, 1, 1 ), velocity, modelinfo->GetModelIndex( model ), 20, MIN( count, 15 ), life, kind );
}

static void PuffOfSmoke( const Vector &at, float framerate )
{
	CSprite *smoke = CSprite::SpriteCreate( "sprites/part2.vmt", at + Vector( 0, 0, 16 ), true );
	smoke->SetScale( 7 );
	smoke->AnimateAndDie( framerate );
	smoke->SetTransparency( kRenderTransAlpha, 255, 255, 255, 255, kRenderFxNoDissipation );
}

static bool FarOut( const Vector &at ) { return fabs( at.x ) > 4096 || fabs( at.y ) > 4096 || fabs( at.z ) > 4096; }

static bool IsUpperPart( CBaseEntity *entity ) { return FClassnameIs( entity, "vehicle_tank_turret" ) || FClassnameIs( entity, "vehicle_tank_barrel" ); }

//-----------------------------------------------------------------------------
// What it fires
//-----------------------------------------------------------------------------
class CGnTankShot : public CGnExplosive
{
	DECLARE_CLASS( CGnTankShot, CGnExplosive );
	DECLARE_DATADESC();
public:
	virtual void Hit( CBaseEntity *other ) = 0;
	void Meet( CBaseEntity *other )
	{
		if ( !other->IsSolidFlagSet( FSOLID_TRIGGER ) )			// a trigger_tankshell calls Hit itself
			Hit( other );
	}
protected:
	void Prepare( const char *model )
	{
		SetModel( model );
		SetSolid( SOLID_BBOX );
		UTIL_SetSize( this, vec3_origin, vec3_origin );
		SetCollisionGroup( COLLISION_GROUP_PROJECTILE );
		m_slip = 1;
		m_takedamage = DAMAGE_NO;
		SetTouch( &CGnTankShot::Meet );
	}
	void Ahead( trace_t &tr )									// from 32 units before it to 32 behind
	{
		const Vector way = Unit( GetAbsVelocity() ), from = GetAbsOrigin() - way * 32;
		UTIL_TraceLine( from, from + way * 64, MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
	}
	bool InSky( const trace_t &tr ) { return GN_Contents( GetAbsOrigin() ) == -6 || tr.surface.flags & SURF_SKY; }
	void Hurt( const Vector &at, float reach = 2.5f )
	{
		CSoundEnt::InsertSound( SOUND_COMBAT, at, 1024, 3 );
		CBaseEntity *owner = GetOwnerEntity();
		SetOwnerEntity( NULL );									// can't traceline attack owner if this is set
		GN_RadiusDamage( CTakeDamageInfo( this, owner ? owner : this, GetDamage(), DMG_BLAST ), at, GetDamage() * reach );
	}
	void Rest()
	{
		AddEffects( EF_NODRAW );
		SetMoveType( MOVETYPE_NONE );
		SetAbsVelocity( vec3_origin );
		SetTouch( NULL );
	}
};
BEGIN_DATADESC( CGnTankShot )
	DEFINE_ENTITYFUNC( Meet ),
END_DATADESC()

class CGnTankShell : public CGnTankShot							// CVehicleTankShell
{
	DECLARE_CLASS( CGnTankShell, CGnTankShot );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "models/artillary.mdl" );
		PrecacheModel( "sprites/tank1.vmt" );
		PrecacheModel( "sprites/part2.vmt" );
		PrecacheModel( STONE );
		PrecacheModel( METAL );
		PrecacheModel( WOOD );
		PrecacheSound( "weapons/rocket1.wav" );
		PrecacheSound( "tank/firering.wav" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/artillary.mdl" );
		SetMoveType( MOVETYPE_FLYGRAVITY, MOVECOLLIDE_FLY_CUSTOM );
		SetGravity( 0.5f );
		GN_Sound( this, CHAN_VOICE, "weapons/rocket1.wav", 1, 0.5f );
		GN_Sound( this, CHAN_WEAPON, "tank/firering.wav" );
		GN_ShowTrail( this, GN_TRAIL_SHELL );
		Vector forward;
		GetVectors( &forward, NULL, NULL );
		SetAbsVelocity( forward * 1800 );
		QAngle angles = Other( Angles( forward ) );
		angles.y += 90;											// sic: for the first tenth of a second
		SetAbsAngles( angles );
		SetThink( &CGnTankShell::Orient );
		SetNextThink( gpGlobals->curtime + 0.1f );
		SetDamage( 300 );
	}
	void Orient()
	{
		if ( FarOut( GetAbsOrigin() ) )
		{
			UTIL_Remove( this );
			return;
		}
		SetNextThink( gpGlobals->curtime + 0.1f );
		SetAbsAngles( Other( Angles( GetAbsVelocity() ) ) );
	}
	virtual void Hit( CBaseEntity *other )						// ShellTouch
	{
		if ( IsUpperPart( other ) || m_exploded )
			return;
		m_exploded = true;
		trace_t tr;
		Ahead( tr );
		if ( InSky( tr ) )
		{
			UTIL_Remove( this );
			return;
		}
		GN_StopSound( this, CHAN_VOICE );
		Debris( tr );
		AddSolidFlags( FSOLID_NOT_SOLID );
		if ( tr.fraction != 1 )
			SetAbsOrigin( tr.endpos + tr.plane.normal * 12 );	// pull out of the wall a bit
		GN_ShowEffect( GN_TANKSHELL, GetAbsOrigin() );
		GN_ShowScorch( tr );
		Hurt( GetAbsOrigin() );
		Rest();
		SetThink( &CGnTankShell::Later );
		SetNextThink( gpGlobals->curtime + 0.3f );
	}
	void Later()
	{
		PuffOfSmoke( GetAbsOrigin(), 20 );
		UTIL_Remove( this );
	}
private:
	void Debris( const trace_t &tr )
	{
		if ( tr.fraction == 1 || !tr.m_pEnt || !tr.m_pEnt->IsBSPModel() )
			return;
		const char type = GN_TextureType( tr.surface.name );
		const char *model = type == 'V' || type == 'T' ? STONE : type == 'M' ? METAL : type == 'G' ? WOOD : NULL;
		if ( model )
			Pieces( tr.endpos, tr.plane.normal * 50, model, 24, 3, model == STONE ? BREAK_CONCRETE : model == METAL ? BREAK_METAL : BREAK_WOOD );
	}
};
LINK_ENTITY_TO_CLASS( vehicle_tank_shell, CGnTankShell );
PRECACHE_REGISTER( vehicle_tank_shell );
BEGIN_DATADESC( CGnTankShell )
	DEFINE_FUNCTION( Orient ),
	DEFINE_FUNCTION( Later ),
END_DATADESC()

class CGnTankRocket : public CGnTankShot						// CVehicleTankRocket, and CMonsterTankRocket (monstertank.cpp), its copy for the tank of the scripts
{
	DECLARE_CLASS( CGnTankRocket, CGnTankShot );
	DECLARE_DATADESC();
public:
	virtual GnKind Kind() { return Scripted() ? GN_ALIEN_BIOWEAPON : GN_PLAYER_ALLY; }
	virtual void Precache()
	{
		PrecacheModel( "models/dmlrocket.mdl" );
		PrecacheModel( "sprites/smokering.vmt" );
		PrecacheModel( "sprites/flame.vmt" );
		PrecacheModel( "sprites/part2.vmt" );
		PrecacheSound( "tank/firering.wav" );
		PrecacheSound( "ambience/flameburst1.wav" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/dmlrocket.mdl" );
		SetMoveType( MOVETYPE_FLY, MOVECOLLIDE_FLY_CUSTOM );
		GN_Sound( this, CHAN_WEAPON, "tank/firering.wav" );
		Vector forward, up;
		GetVectors( &forward, NULL, &up );
		SetAbsVelocity( forward * ( Scripted() ? 2000 : 1000 ) + up * 50 );
		SetThink( &CGnTankRocket::Seek );
		SetNextThink( gpGlobals->curtime + ( Scripted() ? 0.1f : 0.45f ) );
		SetDamage( 200 );
		if ( Scripted() )
			GN_Sound( this, CHAN_VOICE, "ambience/flameburst1.wav", 1, 0.5f );
		GN_ShowTrail( this, GN_TRAIL_FIRE );
		GN_ShowTrail( this, GN_TRAIL_WHITE );
		CSprite *flame = CSprite::SpriteCreate( "sprites/flame.vmt", GetAbsOrigin(), true );
		flame->SetTransparency( kRenderTransAdd, 255, 255, 255, 255, kRenderFxNoDissipation );
		flame->SetAttachment( this, 1 );
		flame->SetScale( 1 );
		flame->m_flSpriteFramerate = 15;
		flame->TurnOn();
		m_flame = flame;
	}
	virtual void Stop()
	{
		if ( m_flame )
			UTIL_Remove( m_flame );
		m_flame = NULL;
	}
	virtual void UpdateOnRemove()
	{
		Stop();
		if ( m_ring )
			UTIL_Remove( m_ring );
		BaseClass::UpdateOnRemove();
	}
	void Seek()													// RocketThink
	{
		SetNextThink( gpGlobals->curtime + 0.1f );
		if ( FarOut( GetAbsOrigin() ) )
		{
			UTIL_Remove( this );
			return;
		}
		if ( !m_enemy )
			m_enemy = GN_BestInSight( this, 700 );
		if ( m_enemy )
		{
			const float speed = GetAbsVelocity().Length();
			const Vector now = Unit( GetAbsVelocity() ) * 128;
			Vector turn = Unit( GN_BodyOf( m_enemy ) - GetAbsOrigin() ) * 128 - now;
			if ( turn.Length() > 20 )
				turn = Unit( turn ) * 20;
			SetAbsVelocity( Unit( turn + now ) * speed );
		}
		SetAbsAngles( Other( Angles( GetAbsVelocity() ) ) );
	}
	virtual void Hit( CBaseEntity *other )						// RocketTouch
	{
		if ( IsUpperPart( other ) || m_exploded )
			return;
		m_exploded = true;
		trace_t tr;
		Ahead( tr );
		Stop();
		if ( InSky( tr ) )
		{
			UTIL_Remove( this );
			return;
		}
		AddSolidFlags( FSOLID_NOT_SOLID );
		if ( tr.fraction != 1 )
			SetAbsOrigin( GetAbsOrigin() + tr.plane.normal * 20 );
		GN_ShowEffect( GN_TANKROCKET, GetAbsOrigin() );
		GN_ShowScorch( tr );
		Hurt( GetAbsOrigin(), Scripted() ? 1.8f : 2.5f );
		Rest();
		PuffOfSmoke( GetAbsOrigin(), 10 );
		SetThink( &CGnTankRocket::Ring );
		SetNextThink( gpGlobals->curtime );
	}
	void Ring()													// RocketSmokeThink
	{
		CSprite *ring = dynamic_cast<CSprite *>( m_ring.Get() );
		if ( !ring )
		{
			m_ring = ring = CSprite::SpriteCreate( "sprites/smokering.vmt", GetAbsOrigin(), false );
			ring->SetTransparency( kRenderTransAlpha, 255, 255, 255, 255, kRenderFxNoDissipation );
			m_scale = 0;
		}
		m_scale += 0.2f;
		ring->SetScale( m_scale );
		SetNextThink( gpGlobals->curtime + 0.1f );
		if ( m_scale > 3 )
			UTIL_Remove( this );
	}
	EHANDLE m_enemy;
private:
	bool Scripted() { return FClassnameIs( this, "monster_tank_rocket" ); }
	EHANDLE m_flame, m_ring;
	float m_scale;
};
LINK_ENTITY_TO_CLASS( vehicle_tank_rocket, CGnTankRocket );
LINK_ENTITY_TO_CLASS( monster_tank_rocket, CGnTankRocket );
PRECACHE_REGISTER( vehicle_tank_rocket );
BEGIN_DATADESC( CGnTankRocket )
	DEFINE_FIELD( m_enemy, FIELD_EHANDLE ),
	DEFINE_FIELD( m_flame, FIELD_EHANDLE ),
	DEFINE_FIELD( m_ring, FIELD_EHANDLE ),
	DEFINE_FIELD( m_scale, FIELD_FLOAT ),
	DEFINE_FUNCTION( Seek ),
	DEFINE_FUNCTION( Ring ),
END_DATADESC()

CBaseEntity *GN_TankRocketEnemy( CBaseEntity *rocket )
{
	CGnTankRocket *shot = dynamic_cast<CGnTankRocket *>( rocket );
	return shot ? shot->m_enemy.Get() : NULL;
}

void GN_AimTankRocket( CBaseEntity *rocket, CBaseEntity *enemy )
{
	CGnTankRocket *shot = dynamic_cast<CGnTankRocket *>( rocket );
	if ( shot )
		shot->m_enemy = enemy;
}

//-----------------------------------------------------------------------------
// monster_tank: CMonsterTank, monstertank.cpp: a figure for the scripts whose sequences fire rockets at its target
//-----------------------------------------------------------------------------
class CGnScriptTank : public CGnMonster
{
	DECLARE_CLASS( CGnScriptTank, CGnMonster );
public:
	enum { FLAG_NOTSOLID = 4, FLAG_POINT = 32 };
	enum { ROCKET = 1, ROCKET_FOR_SHOW };						// events
	virtual void Precache()
	{
		PrecacheModel( "models/script_tank.mdl" );
		UTIL_PrecacheOther( "monster_tank_rocket" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		const bool point = HasSpawnFlags( FLAG_POINT ), solid = !point && !HasSpawnFlags( FLAG_NOTSOLID );
		RemoveSpawnFlags( ~3 );									// the others mean something else in Source
		CGnMonster::Prepare( "models/script_tank.mdl", HULL_HUMAN );
		SetBloodColor( BLOOD_COLOR_RED );
		m_iHealth = 8;
		m_flFieldOfView = 0.5f;
		CapabilitiesAdd( bits_CAP_MOVE_GROUND );
		NPCInit();
		if ( point )
			SetMoveType( MOVETYPE_FLY );
		UTIL_SetSize( this, point ? vec3_origin : Vector( -16, -16, 0 ), point ? vec3_origin : Vector( 16, 16, 72 ) );
		if ( !solid )
			AddSolidFlags( FSOLID_NOT_SOLID );
		m_takedamage = DAMAGE_NO;
	}
	virtual int GetSoundInterests() { return SOUND_NONE; }
	virtual float MaxYawSpeed() { return 45; }
	virtual void HandleAnimEvent( animevent_t *event )
	{
		if ( event->event != ROCKET && event->event != ROCKET_FOR_SHOW )
		{
			BaseClass::HandleAnimEvent( event );
			return;
		}
		Vector from;											// FireRocket
		QAngle angles;
		UTIL_ScreenShake( GetAbsOrigin(), 25, 150, 0.75f, 2000, SHAKE_START );
		GetAttachment( 2, from, angles );
		CGnTankRocket *rocket = dynamic_cast<CGnTankRocket *>( CBaseEntity::Create( "monster_tank_rocket", from, GetAbsAngles(), this ) );
		if ( !rocket )
			return;
		rocket->m_enemy = m_target == NULL_STRING ? NULL : gEntList.FindEntityByName( NULL, m_target );
		rocket->SetDamage( event->event == ROCKET ? 300 : 0 );
	}
};
LINK_ENTITY_TO_CLASS( monster_tank, CGnScriptTank );

//-----------------------------------------------------------------------------
// vehicle_tank_barrel, vehicle_tank_turret, vehicle_tank_body: CVehicleTankBSP. Invisible, but what one meets, uses and shoots at
//-----------------------------------------------------------------------------
class CGnTank;
class CGnTankPart : public CBaseEntity
{
	DECLARE_CLASS( CGnTankPart, CBaseEntity );
	DECLARE_DATADESC();
public:
	CGnTankPart() { m_id = 1; }
	virtual int ObjectCaps() { return FCAP_ONOFF_USE; }			// these stay in their map; the tank finds those of the next one
	virtual void Spawn()
	{
		SetModel( STRING( GetModelName() ) );
		SetSolid( SOLID_BSP );
		SetMoveType( MOVETYPE_PUSH );
		SetMoveDoneTime( 1e6f );
		m_takedamage = DAMAGE_YES;
	}
	virtual int OnTakeDamage( const CTakeDamageInfo & ) { return 0; }	// CVehicleTank::TakeDamage: only counts in multiplayer
	virtual void Use( CBaseEntity *activator, CBaseEntity *caller, USE_TYPE type, float value );
	virtual void Blocked( CBaseEntity *other )
	{
		m_blocked = true;
		other->TakeDamage( CTakeDamageInfo( this, this, 1000, DMG_CRUSH ) );
	}
	int m_id;
	bool m_blocked;
	Vector m_validPlace;
	QAngle m_validAngles;
};
LINK_ENTITY_TO_CLASS( vehicle_tank_barrel, CGnTankPart );
LINK_ENTITY_TO_CLASS( vehicle_tank_turret, CGnTankPart );
LINK_ENTITY_TO_CLASS( vehicle_tank_body, CGnTankPart );
BEGIN_DATADESC( CGnTankPart )
	DEFINE_KEYFIELD( m_id, FIELD_INTEGER, "vehicle_id" ),
	DEFINE_FIELD( m_validPlace, FIELD_VECTOR ),
	DEFINE_FIELD( m_validAngles, FIELD_VECTOR ),
END_DATADESC()

//-----------------------------------------------------------------------------
// vehicle_tank: CVehicleTank
//-----------------------------------------------------------------------------
class CGnTank : public CBaseAnimating
{
	DECLARE_CLASS( CGnTank, CBaseAnimating );
	DECLARE_DATADESC();
public:
	enum { OFFLINE, ENGINE, BUMPFRONT, BUMPBACK, BUMPLEFT, BUMPRIGHT, BUMPFRONTLEFT, BUMPFRONTRIGHT, BUMPBACKLEFT, BUMPBACKRIGHT, MINGUNS, TURRET };
	enum { EMPTY, NONE, FULL, REFUEL };							// m_iGasState
	enum { NO_CANNONS = 1, NO_GUNS = 2 };

	CGnTank()
	{
		m_id = 1;
		m_first = true;
		m_gas = FULL;
		m_volume = 1;
	}
	virtual int ObjectCaps() { return FCAP_ACROSS_TRANSITION; }
	virtual int UpdateTransmitState() { return SetTransmitState( FL_EDICT_ALWAYS ); }
	virtual void Precache();
	virtual void Spawn();
	virtual void OnRestore()									// Precache does this in the original, after loading and in the next map
	{
		BaseClass::OnRestore();
		m_told = 0;
		m_stop = true;
	}
	virtual void PhysicsSimulate()
	{
		BaseClass::PhysicsSimulate();
		if ( !IsMarkedForDeletion() )
			Step( gpGlobals->frametime );
	}
	void Build();
	void Parked();
	void Driven();
	void GetIn( CBasePlayer *player );
	void GetOut();
	void RunDry();
	CBasePlayer *Driver() { return ToBasePlayer( m_driver ); }
	int m_id;

private:
	CGnTankPart *Body() { return (CGnTankPart *)m_body.Get(); }
	CGnTankPart *Turret() { return (CGnTankPart *)m_turret.Get(); }
	CGnTankPart *Barrel() { return (CGnTankPart *)m_barrel.Get(); }
	CGnTankPart *Find( const char *name );
	void Step( float time );
	void TouchTriggers();
	void Noise( int channel, const char *file, float volume, int flags = 0, int pitch = 100, float attenuation = 0.8f );
	bool Controls();
	void Animate( int sequence );
	void Move( float time );
	void Drive( float time );
	void Camera();
	void Crush();
	void Point();
	void Spin( const QAngle &spin );
	void Velocity( const Vector &velocity );
	void Rise( float z );
	void Face();
	Vector Corner( const Vector &place, int ahead, int aside, float wider, const Vector &forward, const Vector &right, const Vector &up )
	{
		return place + forward * ( ahead * ( LENGTH + wider ) ) + right * ( aside * ( WIDTH + wider ) ) + up * 32;
	}
	bool SideBlocked( int ahead, int toAhead, int aside, int toAside );
	bool CornerBlocked( int ahead, int toAhead, int aside, int toAside, const Vector &velocity, float time, float wider );
	Vector PushAway();
	Vector Slide( const Vector &velocity, const Vector &normal );
	Vector Ground();
	Vector Lean( float yaw, const Vector &ground, float pitch, float roll, float sign );
	void Restore_();
	void Save_();
	bool CanExit();
	void Debris( const Vector &at );
	void FireShell();
	void FireRocket();
	void FireGuns();

	EHANDLE m_driver, m_barrel, m_turret, m_body;
	QAngle m_angles, m_spin;									// pev->angles, pev->avelocity
	Vector m_velocity;
	Vector m_validPlace;
	QAngle m_validAngles;
	float m_volume, m_speed, m_yaw, m_last;						// m_fTankSoundAdj, m_flSpeed, m_fYawAccel, m_flTimeHolder
	bool m_met;													// m_bCollisionLastFrame
	Vector m_normal, m_collision;
	float m_nextAccel, m_nextShell, m_nextRocket, m_nextGun, m_nextRam, m_nextBounce, m_nextDebris, m_nextCrush;
	float m_lastSpeed;
	int m_gas, m_hudTurret, m_told, m_side, m_stuck, m_tracers;
	bool m_canBounce, m_first, m_stop, m_grounded;
	COutputEvent m_onFirstUse;									// its target
};
LINK_ENTITY_TO_CLASS( vehicle_tank, CGnTank );
BEGIN_DATADESC( CGnTank )
	DEFINE_KEYFIELD( m_id, FIELD_INTEGER, "vehicle_id" ),
	DEFINE_KEYFIELD( m_volume, FIELD_FLOAT, "vehicle_volume" ),
	DEFINE_FIELD( m_driver, FIELD_EHANDLE ),
	DEFINE_FIELD( m_barrel, FIELD_EHANDLE ),
	DEFINE_FIELD( m_turret, FIELD_EHANDLE ),
	DEFINE_FIELD( m_body, FIELD_EHANDLE ),
	DEFINE_FIELD( m_angles, FIELD_VECTOR ),
	DEFINE_FIELD( m_spin, FIELD_VECTOR ),
	DEFINE_FIELD( m_velocity, FIELD_VECTOR ),
	DEFINE_FIELD( m_validPlace, FIELD_VECTOR ),					// sic: not moved along into the next map
	DEFINE_FIELD( m_validAngles, FIELD_VECTOR ),
	DEFINE_FIELD( m_speed, FIELD_FLOAT ),
	DEFINE_FIELD( m_yaw, FIELD_FLOAT ),
	DEFINE_FIELD( m_last, FIELD_TIME ),
	DEFINE_FIELD( m_met, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_normal, FIELD_VECTOR ),
	DEFINE_FIELD( m_nextAccel, FIELD_TIME ),
	DEFINE_FIELD( m_nextShell, FIELD_TIME ),
	DEFINE_FIELD( m_nextRocket, FIELD_TIME ),
	DEFINE_FIELD( m_nextGun, FIELD_TIME ),
	DEFINE_FIELD( m_nextRam, FIELD_TIME ),
	DEFINE_FIELD( m_nextBounce, FIELD_TIME ),
	DEFINE_FIELD( m_nextDebris, FIELD_TIME ),
	DEFINE_FIELD( m_nextCrush, FIELD_TIME ),
	DEFINE_FIELD( m_lastSpeed, FIELD_FLOAT ),
	DEFINE_FIELD( m_gas, FIELD_INTEGER ),
	DEFINE_FIELD( m_hudTurret, FIELD_INTEGER ),
	DEFINE_FIELD( m_first, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_grounded, FIELD_BOOLEAN ),
	DEFINE_FUNCTION( Build ),
	DEFINE_FUNCTION( Parked ),
	DEFINE_FUNCTION( Driven ),
	DEFINE_OUTPUT( m_onFirstUse, "OnFirstUse" ),
END_DATADESC()

void CGnTank::Precache()
{
	static const char *const sounds[] = { "scrapewall", "glug", "startup", "turn", "ramwall", "outofgas", "powerdown", "engineidle" };
	PrecacheModel( MODEL );
	PrecacheModel( STONE );
	PrecacheModel( METAL );
	PrecacheModel( WOOD );
	for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
		PrecacheSound( UTIL_VarArgs( "tank/%s.wav", sounds[i] ) );
	for ( int i = 1; i <= 3; i++ )
		PrecacheSound( UTIL_VarArgs( "weapons/hks%d.wav", i ) );
	PrecacheSound( "weapons/explode4.wav" );
	PrecacheSound( "common/null.wav" );
	UTIL_PrecacheOther( "vehicle_tank_shell" );
	UTIL_PrecacheOther( "vehicle_tank_rocket" );
	GN_PrecacheBullets();
	BaseClass::Precache();
	m_told = 0;
	m_stop = true;
}

void CGnTank::Spawn()
{
	Precache();
	SetBoneCacheFlags( BCF_NO_ANIMATION_SKIP );
	SetModel( MODEL );
	SetMoveType( MOVETYPE_NONE );								// Step moves it
	SetSolid( SOLID_BBOX );
	AddSolidFlags( FSOLID_NOT_SOLID );
	UTIL_SetSize( this, MINS, MAXS );
	m_takedamage = DAMAGE_NO;
	m_angles = Other( GetAbsAngles() );							// the angles of a map's text count for a model, which shows them the other way round
	Face();
	m_last = m_nextShell = m_nextRocket = m_nextGun = m_nextRam = m_nextDebris = m_nextCrush = m_nextAccel = gpGlobals->curtime;
	m_gas = FULL;
	ResetSequenceInfo();
	SetThink( &CGnTank::Build );
	SetNextThink( gpGlobals->curtime + 0.1f );
}

void CGnTank::Face() { SetAbsAngles( Other( m_angles ) ); }

CGnTankPart *CGnTank::Find( const char *name )
{
	for ( CBaseEntity *it = NULL; ( it = gEntList.FindEntityByClassname( it, name ) ) != NULL; )
		if ( ( (CGnTankPart *)it )->m_id == m_id )
			return (CGnTankPart *)it;
	return NULL;
}

void CGnTank::Build()											// BuildVehicleThink
{
	m_barrel = Find( "vehicle_tank_barrel" );
	m_turret = Find( "vehicle_tank_turret" );
	m_body = Find( "vehicle_tank_body" );
	if ( !m_barrel || !m_turret || !m_body )
	{
		Warning( "vehicle_tank %d has not got all its parts\n", m_id );
		SetNextThink( gpGlobals->curtime + 0.5f );
		return;
	}
	SetNextThink( gpGlobals->curtime + 0.1f );
	if ( Driver() )
	{
		GN_BoardTank( Driver(), this );
		SetThink( &CGnTank::Driven );
	}
	else
		SetThink( &CGnTank::Parked );
	CGnTankPart *const parts[] = { Body(), Turret(), Barrel() };
	static const float heights[] = { 0, 70, 82 };
	for ( int i = 0; i < 3; i++ )
	{
		parts[i]->SetAbsOrigin( GetAbsOrigin() + Vector( 0, 0, heights[i] ) );
		parts[i]->SetAbsAngles( m_angles );						// sic: not turned round, but it stands on level ground
		parts[i]->SetOwnerEntity( this );
	}
	GN_SetController( this, 3, m_angles.x );
}

void CGnTank::Parked()											// WithoutPlayerThink
{
	SetNextThink( gpGlobals->curtime + gpGlobals->interval_per_tick );
	if ( !m_body || !m_turret || !m_barrel )
	{
		SetThink( &CGnTank::Build );
		return;
	}
	Vector up;
	AngleVectors( Body()->GetAbsAngles(), NULL, NULL, &up );
	Body()->SetAbsOrigin( GetAbsOrigin() );
	Turret()->SetAbsOrigin( GetAbsOrigin() + up * 70 );
	Barrel()->SetAbsOrigin( GetAbsOrigin() + up * 82 );
}

void CGnTank::Driven()											// WithPlayerThink
{
	SetNextThink( gpGlobals->curtime + gpGlobals->interval_per_tick );
	CBasePlayer *player = Driver();
	if ( !player )
	{
		SetThink( &CGnTank::Parked );
		return;
	}
	player->PhysicsSimulate();									// the original reads his keys before anything moves; this does nothing if he had his turn
	if ( Driver() != player )
		return;
	CBaseEntity *const parts[] = { m_body, m_barrel, m_turret };	// and the parts have moved before it thinks: they come first in all maps
	for ( int i = 0; i < 3; i++ )
		if ( parts[i] )
			parts[i]->PhysicsSimulate();
	if ( m_stop )
	{
		m_speed = 0;
		Velocity( vec3_origin );
		GN_BoardTank( player, this );							// Source gives him his size back after loading
		m_stop = false;
	}
	if ( m_told < 2 )
	{
		GN_ShowTank( player, m_gas == EMPTY ? 2 : 1 );
		m_told++;
	}
	if ( m_gas == REFUEL )
	{
		Noise( CHAN_STATIC, "tank/startup.wav", m_volume );
		m_gas = FULL;
		player->SetViewOffset( Vector( 0, 0, 36 ) );				// view_ofs is nothing then
	}
	StudioFrameAdvance();
	if ( IsSequenceFinished() )
		Animate( ENGINE );
	if ( !m_body || !m_turret || !m_barrel )
	{
		SetThink( &CGnTank::Build );
		return;
	}
	if ( !Controls() )
		return;
	CSoundEnt::InsertSound( SOUND_DANGER, GetAbsOrigin(), 400, 0.1f, this );
	const float time = gpGlobals->curtime - m_last;
	m_last = gpGlobals->curtime;
	Move( time );
	Camera();
	if ( gpGlobals->curtime > m_nextCrush )
	{
		m_nextCrush = gpGlobals->curtime + 0.1f;
		Crush();
	}
	m_angles = Other( Body()->GetAbsAngles() );
	m_spin = Other( Body()->GetLocalAngularVelocity() );
	Face();
	Velocity( m_velocity );
	// the parts move with velocities that carry them onto the tank
	const Vector here = GetAbsOrigin();
	Body()->SetAbsVelocity( here - Body()->GetAbsOrigin() + m_velocity );
	Turret()->SetAbsVelocity( here + Vector( 0, 0, 70 ) - Turret()->GetAbsOrigin() + m_velocity );
	Barrel()->SetAbsVelocity( here + Vector( 0, 0, 82 ) - Barrel()->GetAbsOrigin() + m_velocity );
}

//-----------------------------------------------------------------------------
// SV_Physics_Toss for MOVETYPE_FLYMISSILE (gm_physics.cpp has it for the hosted maps)
//-----------------------------------------------------------------------------
void CGnTank::Step( float time )
{
	if ( m_velocity.z > 0 )
		m_grounded = false;
	if ( m_grounded && m_velocity == vec3_origin )
	{
		m_spin.Init();
		if ( Driver() )
			TouchTriggers();
		return;
	}
	const Vector from = GetAbsOrigin(), to = from + m_velocity * time;
	m_angles += m_spin * time;
	trace_t tr;
	GN_TraceBig( from, to, MINS, this, tr );
	CBaseEntity *others[64];									// and who stands in the way; a monster is 15 units wider for it
	Vector low, high;
	VectorMin( from, to, low );
	VectorMax( from, to, high );
	const Vector wider( 15, 15, 15 );
	const int count = UTIL_EntitiesInBox( others, ARRAYSIZE( others ), low + MINS - wider, high + MAXS + wider, 0 );
	for ( int i = 0; i < count; i++ )
	{
		CBaseEntity *other = others[i];
		if ( other == this || other->GetSolid() != SOLID_BBOX || !other->IsSolid() || other->GetOwnerEntity() == this || other->CollisionProp()->OBBSize() == vec3_origin )
			continue;
		const Vector more = other->GetFlags() & FL_NPC ? wider : vec3_origin, at = other->GetAbsOrigin();
		CBaseTrace hit;
		if ( IntersectRayWithBox( from, to - from, at + other->WorldAlignMins() - MAXS - more, at + other->WorldAlignMaxs() - MINS + more, 0, &hit )
			&& ( hit.fraction < tr.fraction || ( hit.startsolid && !tr.startsolid ) ) )
		{
			tr.fraction = hit.fraction;
			tr.endpos = from + ( to - from ) * hit.fraction;
			tr.plane = hit.plane;
			tr.startsolid = hit.startsolid;
			tr.allsolid = hit.allsolid;
			tr.m_pEnt = other;
		}
	}
	if ( tr.fraction != 0 )
		SetAbsOrigin( tr.endpos );
	Face();
	if ( Driver() )
		TouchTriggers();
	if ( tr.m_pEnt && !tr.m_pEnt->IsWorld() )
		tr.m_pEnt->Touch( this );
	if ( tr.allsolid )
	{
		m_velocity.Init();
		m_spin.Init();
	}
	else if ( tr.fraction < 1 )
	{
		m_velocity -= tr.plane.normal * DotProduct( m_velocity, tr.plane.normal );
		for ( int i = 0; i < 3; i++ )
			if ( fabs( m_velocity[i] ) < 0.1f )
				m_velocity[i] = 0;
		if ( tr.plane.normal.z > 0.7f )
		{
			m_grounded = true;
			m_velocity.Init();
			m_spin.Init();
		}
	}
}

// It stands for its driver, whom no trigger meets
void CGnTank::TouchTriggers()
{
	static const char *const names[] = { "trigger_changelevel", "trigger_autosave", "trigger_tank", "trigger_tankoutofgas" };
	const Vector here = GetAbsOrigin(), low = here + MINS - Vector( 1, 1, 1 ), high = here + MAXS + Vector( 1, 1, 1 );
	for ( int i = 0; i < ARRAYSIZE( names ); i++ )
		for ( CBaseEntity *it = NULL; ( it = gEntList.FindEntityByClassname( it, names[i] ) ) != NULL; )
		{
			Vector mins, maxs;
			it->CollisionProp()->WorldSpaceAABB( &mins, &maxs );
			if ( !it->IsMarkedForDeletion() && IsBoxIntersectingBox( low, high, mins, maxs ) && GN_InBrush( it, here, MINS ) )
			{
				it->Touch( Driver() );
				if ( !Driver() )
					return;
			}
		}
}

void CGnTank::Velocity( const Vector &velocity )				// SetVelocity
{
	m_velocity = velocity;
	EHANDLE *const parts[] = { &m_barrel, &m_turret, &m_body };
	for ( int i = 0; i < 3; i++ )
		if ( *parts[i] )
			( *parts[i] )->SetAbsVelocity( velocity );
}

void CGnTank::Rise( float z )									// SetVelocityZ
{
	m_velocity.z = z;
	CGnTankPart *const parts[] = { Barrel(), Turret(), Body() };
	for ( int i = 0; i < 3; i++ )
	{
		const Vector now = parts[i]->GetAbsVelocity();
		parts[i]->SetAbsVelocity( Vector( now.x, now.y, z ) );
	}
}

void CGnTank::Spin( const QAngle &spin )						// SetAvelocity
{
	m_spin = spin;
	EHANDLE *const parts[] = { &m_barrel, &m_turret, &m_body };
	for ( int i = 0; i < 3; i++ )
		if ( *parts[i] )
			( *parts[i] )->SetLocalAngularVelocity( spin );
}

void CGnTank::Noise( int channel, const char *file, float volume, int flags, int pitch, float attenuation )
{
	CBasePlayer *player = Driver();
	if ( !player )
		return;
	CPASAttenuationFilter filter( player, attenuation );
	filter.AddRecipient( player );
	EmitSound_t sound;
	sound.m_nChannel = channel;
	sound.m_pSoundName = file;
	sound.m_flVolume = clamp( volume, 0.0f, 1.0f );
	sound.m_SoundLevel = ATTN_TO_SNDLVL( attenuation );
	sound.m_nPitch = pitch;
	sound.m_nFlags = flags;
	EmitSound( filter, player->entindex(), sound );
}

//-----------------------------------------------------------------------------
// TankControls: the driver's keys. False when he got out
//-----------------------------------------------------------------------------
bool CGnTank::Controls()
{
	const float time = gpGlobals->curtime;
	const int keys = Driver()->m_nButtons;
	if ( ( keys & IN_JUMP ) && CanExit() )
	{
		GetOut();
		return false;
	}
	if ( ( keys & IN_ATTACK ) && !HasSpawnFlags( NO_CANNONS ) && time > m_nextShell )
	{
		Animate( TURRET );
		FireShell();
		m_nextShell = time + 0.8f;
	}
	if ( ( keys & IN_ATTACK2 ) && !HasSpawnFlags( NO_CANNONS ) && time > m_nextRocket )
	{
		FireRocket();
		m_nextRocket = time + 3;
	}
	if ( m_nextAccel >= time )
		return true;
	m_nextAccel = time + 0.1f;

	const float speed = fabs( m_speed ) / 250, turn = MIN( MAX( fabs( m_yaw / 100 ), speed ), 1.0f );
	Noise( CHAN_VOICE, "tank/engineidle.wav", ( speed * 0.3f + ( m_gas ? 0.3f : 0 ) ) * m_volume, SND_CHANGE_VOL );
	Noise( CHAN_BODY, "tank/turn.wav", turn * m_volume, SND_CHANGE_VOL );
	if ( !m_met )
		Noise( CHAN_ITEM, "tank/scrapewall.wav", 0, SND_CHANGE_VOL );
	else if ( m_speed != 0 )
		Noise( CHAN_ITEM, "tank/scrapewall.wav", speed * m_volume, SND_CHANGE_VOL | SND_CHANGE_PITCH, 60 - (int)( speed * -40 ) );

	if ( m_nextGun < time )
	{
		m_nextGun = time + 0.1f;
		if ( ( keys & IN_DUCK ) && !HasSpawnFlags( NO_GUNS ) )
		{
			Animate( MINGUNS );
			FireGuns();
		}
		else
			Animate( ENGINE );
	}

	if ( m_gas == FULL )
		m_speed += ( keys & IN_FORWARD ? 40 : 0 ) - ( keys & IN_BACK ? 40 : 0 );
	if ( !( keys & ( IN_FORWARD | IN_BACK ) ) || m_gas < FULL )	// roll to a stop
		m_speed = m_speed > 25 ? m_speed - 25 : m_speed < -25 ? m_speed + 25 : 0;
	if ( m_speed != 0 )
		m_lastSpeed = m_speed;
	m_speed = clamp( m_speed, -250.0f, 250.0f );

	if ( m_gas == FULL )
		m_yaw += ( keys & IN_MOVELEFT ? 15 : 0 ) - ( keys & IN_MOVERIGHT ? 15 : 0 );
	if ( !( keys & ( IN_MOVELEFT | IN_MOVERIGHT ) ) || m_gas < FULL )
		m_yaw = m_yaw > 25 ? m_yaw - 25 : m_yaw < -25 ? m_yaw + 25 : 0;
	m_yaw = clamp( m_yaw, -100.0f, 100.0f );
	return true;
}

void CGnTank::Animate( int sequence )							// SetTankAnim
{
	const float time = gpGlobals->curtime;
	if ( m_gas == EMPTY || m_gas == NONE )
	{
		SetSequence( OFFLINE );
		ResetSequenceInfo();
		return;
	}
	if ( GetSequence() == sequence )
		return;
	if ( sequence >= BUMPFRONT && sequence <= BUMPBACKRIGHT )
	{
		if ( m_nextRam >= time )
			return;
		Noise( CHAN_STATIC, "tank/ramwall.wav", ( abs( (int)( m_lastSpeed / 250 ) ) * 0.5f + 0.3f ) * m_volume );
		m_nextGun = time + 0.8f;
		if ( Driver() && sequence != BUMPLEFT && sequence != BUMPRIGHT )
			GN_ShowTankBody( Driver(), sequence == BUMPFRONT || sequence == BUMPFRONTLEFT || sequence == BUMPFRONTRIGHT ? 1 : 2 );
		m_nextRam = time + 2;
	}
	if ( sequence == MINGUNS )
		m_side = 0;
	SetSequence( sequence );
	if ( sequence != OFFLINE && sequence != ENGINE && sequence != TURRET )
		SetCycle( 0 );
	ResetSequenceInfo();
}

//-----------------------------------------------------------------------------
// MoveTank: turns and tilts it to the ground, then drives
//-----------------------------------------------------------------------------
void CGnTank::Move( float time )
{
	CGnTankPart *body = Body(), *turret = Turret(), *barrel = Barrel();
	bool back = false;
	m_angles.y = Normal( m_angles.y );
	CGnTankPart *const parts[] = { body, turret, barrel };
	for ( int i = 0; i < 3; i++ )
	{
		QAngle angles = parts[i]->GetAbsAngles();
		angles.y = Normal( angles.y );
		parts[i]->SetAbsAngles( angles );
	}
	m_spin.y = m_yaw;
	Vector ground = Ground();
	ground.x = Normal( ground.x );
	ground.y = Normal( ground.y );

	Vector lean = Lean( Difference( m_angles.y, ground.y ), ground, m_angles.x, m_angles.z, 1 );	// BodyAvelocity
	m_spin.x = lean.x;
	m_spin.z = lean.z;
	body->SetLocalAngularVelocity( Other( m_spin ) );
	const QAngle top = turret->GetAbsAngles();					// TurretAvelocity
	lean = Lean( Difference( top.y, ground.y ), ground, top.x, top.z, -1 );
	turret->SetLocalAngularVelocity( QAngle( lean.x, turret->GetLocalAngularVelocity().y, lean.z ) );
	barrel->SetLocalAngularVelocity( QAngle( lean.x, barrel->GetLocalAngularVelocity().y, lean.z ) );

	if ( barrel->m_blocked || turret->m_blocked || body->m_blocked )
	{
		Velocity( vec3_origin );
		Spin( vec3_angle );
		back = true;
		barrel->m_blocked = turret->m_blocked = body->m_blocked = false;
	}
	if ( SideBlocked( -1, 1, -1, -1 ) || SideBlocked( 1, -1, 1, 1 ) || SideBlocked( 1, 1, -1, 1 ) || SideBlocked( -1, -1, -1, 1 ) )	// SidesBlocked
	{
		if ( ++m_stuck > 10 )
		{
			m_stuck = 0;
			Velocity( vec3_origin );
			m_speed = 0;
		}
		Rise( 0 );
		back = m_met = true;
	}
	else
		m_stuck = 0;

	Drive( time );
	const int height = (int)( ( ground.z - 32 ) * -2 );			// float back to the ground
	Rise( height > 0 ? ( height / 3 + 1 ) * height : ( 1 - height / 3 ) * height );
	body->SetAbsVelocity( m_velocity );
	Vector up;													// the turret and barrel sit on the body, along its up vector
	AngleVectors( m_angles, NULL, NULL, &up );
	turret->SetAbsVelocity( GetAbsOrigin() + up * 70 - turret->GetAbsOrigin() + m_velocity );
	barrel->SetAbsVelocity( GetAbsOrigin() + up * 82 - barrel->GetAbsOrigin() + m_velocity );
	if ( back )
		Restore_();
	else
		Save_();
	Point();
}

void CGnTank::Drive( float time )
{
	Vector forward, velocity = vec3_origin;
	AngleVectors( m_angles, &forward );
	if ( m_speed != 0 )
		velocity = Vector( forward.x, forward.y, 0 ) * m_speed;
	else if ( m_velocity.Length2D() >= 5 )
		velocity = Vector( forward.x, forward.y, 0 );
	m_collision = vec3_origin;
	m_canBounce = true;
	if ( !( CornerBlocked( -1, 1, -1, -1, velocity, time, 18 ) || CornerBlocked( 1, -1, 1, 1, velocity, time, 18 )		// CornersBlocked
		|| CornerBlocked( 1, 1, -1, 1, velocity, time, 18 ) || CornerBlocked( -1, -1, -1, 1, velocity, time, 18 ) ) )
	{
		m_met = false;
		m_velocity = velocity;
		return;
	}
	if ( !m_met )
	{
		m_velocity = velocity;
		return;
	}
	const Vector here = GetAbsOrigin();
	const float dot = DotProduct( Unit( velocity ), m_normal );
	bool turned = false;
	if ( m_spin.y != 0 && m_velocity.Length() < 10 )
	{
		const Vector push = PushAway();
		if ( push != vec3_origin )								// turning in place against a wall: push off it
		{
			velocity = Unit( here - m_collision ) * 128 + push;
			turned = true;
		}
	}
	if ( !turned && m_canBounce && dot >= -0.8f && dot < 0 && m_spin.y == 0 )
	{
		Vector slide = Slide( velocity, m_normal );				// glancing blow: slide along the wall
		if ( slide.Length() > 50 && ( m_speed > 50 || m_speed < -50 ) )
		{
			velocity = m_speed < 0 ? slide * -1 : slide;
			if ( m_collision != vec3_origin && m_nextDebris < gpGlobals->curtime )
			{
				Debris( here + Unit( m_collision - here ) * 0.7f * ( m_collision - here ).Length() );
				m_nextDebris = gpGlobals->curtime + 0.2f;
			}
			turned = true;
		}
	}
	if ( !turned && m_nextBounce < gpGlobals->curtime )			// rammed something: bounce back
	{
		const bool left = m_spin.y > 15;
		if ( DotProduct( Unit( m_collision - here ), forward ) > 0 )
			Animate( left ? BUMPFRONTLEFT : BUMPFRONT );
		else
			Animate( left ? BUMPBACKRIGHT : BUMPBACKLEFT );
		velocity = Unit( here - m_collision ) * 128;
		velocity.z = 0;
		Spin( -m_spin );
		m_speed = 0;
		m_yaw = 0;
		m_nextBounce = gpGlobals->curtime + 2;
	}
	if ( m_spin.y != 0 && velocity.Length() < 10 )
	{
		const Vector push = PushAway();
		if ( push != vec3_origin )
			velocity = push + Unit( here - m_collision ) * 128;
	}
	m_velocity = velocity;
}

//-----------------------------------------------------------------------------
// The driver looks at it from behind and above: UpdatePlayer
//-----------------------------------------------------------------------------
void CGnTank::Camera()
{
	CBasePlayer *player = Driver();
	QAngle view = player->EyeAngles();
	QAngle top = Turret()->GetAbsAngles(), gun = Barrel()->GetAbsAngles();
	top.y = gun.y = view.y;
	if ( view.x > 17 )
	{
		view.x = 17;
		player->SnapEyeAngles( view );
	}
	gun.x = view.x + top.x;
	Turret()->SetAbsAngles( top );
	Barrel()->SetAbsAngles( gun );
	Vector forward, up;
	AngleVectors( gun, &forward, NULL, &up );
	const Vector start = GetAbsOrigin() + up * 140, end = start - forward * 250, middle( 0, 0, 36 );
	trace_t tr;
	GN_TraceBrushes( start, end, NULL, tr );
	const Vector at = tr.endpos + Unit( start - end ) * 50 - middle;
	player->SetAbsVelocity( at - player->GetAbsOrigin() );
	player->SetAbsOrigin( at );
}

void CGnTank::Crush()											// HullCheck: whatever is inside its box
{
	Vector forward, right, up;
	AngleVectors( Body()->GetAbsAngles(), &forward, &right, &up );
	const Vector here = GetAbsOrigin();
	const float more = m_velocity.Length() / 5 + 16;
	const Vector back = here - forward * ( LENGTH + more );
	const struct { Vector normal, at; } planes[] = { { -forward, here + forward * ( LENGTH + more ) }, { forward, back },
		{ -right, here + right * ( WIDTH + more ) }, { right, here - right * ( WIDTH + more ) },
		{ -up, back }, { forward, back } };						// sic, both: the top and the bottom were meant
	const float radius = (int)( ( WIDTH + LENGTH ) * 1.5f );
	for ( CBaseEntity *it = NULL; ( it = gEntList.FindEntityInSphere( it, here, radius ) ) != NULL; )
	{
		if ( it == this || it == m_body || it == m_turret || it == m_barrel || it->m_takedamage == DAMAGE_NO )
			continue;
		const Vector at = it->GetAbsOrigin();
		bool inside = true;
		for ( int i = 0; i < ARRAYSIZE( planes ) && inside; i++ )
			inside = DotProduct( planes[i].normal, at ) - DotProduct( planes[i].normal, planes[i].at ) >= 0;
		if ( inside )
			it->TakeDamage( CTakeDamageInfo( this, Driver(), it->GetMaxHealth() + it->GetHealth() + 1, DMG_CRUSH | DMG_ALWAYSGIB ) );
	}
}

void CGnTank::Point()											// UpdateControllers: the model's turret and barrel, and the HUD's
{
	float turn = Normal( Barrel()->GetAbsAngles().y - m_angles.y );
	if ( turn < 0 )
		turn += 360;
	float place = turn - 11.25f;								// sixteen positions, centered on the compass points
	if ( place < 0 )
		place += 360;
	const int hud = (int)( 16 - place / 22.5f );
	if ( Driver() && hud != m_hudTurret )
	{
		m_hudTurret = hud;
		GN_ShowTurret( Driver(), hud );
	}
	for ( int i = 0; i < 3; i++ )								// three controllers of 120 degrees each
		GN_SetController( this, i, clamp( turn - i * 120, 0.0f, 120.0f ) );
	GN_SetController( this, 3, Difference( Barrel()->GetAbsAngles().x, Turret()->GetAbsAngles().x ) );
}

//-----------------------------------------------------------------------------
// What is in the way
//-----------------------------------------------------------------------------
bool CGnTank::SideBlocked( int ahead, int toAhead, int aside, int toAside )	// is anything solid along one side, between two of its corners?
{
	Vector forward, right, up;
	AngleVectors( Body()->GetAbsAngles(), &forward, &right, &up );
	const Vector here = GetAbsOrigin();
	const Vector start = Corner( here, ahead, aside, 0, forward, right, up ), end = Corner( here, toAhead, toAside, 0, forward, right, up );
	const bool startSolid = Solid( start ), endSolid = Solid( end );
	if ( startSolid && endSolid )
		return false;
	trace_t tr;
	if ( !startSolid && !endSolid )								// both corners clear: is something between them?
	{
		GN_TraceBrushes( start, end, Body(), tr );
		if ( tr.fraction == 1 )
			return false;
		m_velocity.x = m_velocity.y = 0;
		m_speed = 0;
		return true;
	}
	if ( startSolid )
		GN_TraceBrushes( end, start, Body(), tr );
	else
		GN_TraceBrushes( start, end, Body(), tr );
	if ( tr.fraction == 1 )
		return false;
	// trace from the center toward the hit instead
	Vector from = here, to = here + Unit( ( startSolid ? start : end ) - here ) * 512;
	from.z = to.z = here.z + 32;
	GN_TraceBrushes( from, to, Body(), tr );
	m_normal = tr.plane.normal;									// for sliding
	return true;
}

// Will a side, moved by this frame's velocity, end up in something solid? Pulls the side in by 2 units at a time until it fits.
bool CGnTank::CornerBlocked( int ahead, int toAhead, int aside, int toAside, const Vector &velocity, float time, float wider )
{
	if ( wider < 0 )
	{
		m_canBounce = false;
		m_collision = vec3_origin;
		return true;
	}
	Vector forward, right, up;
	AngleVectors( Body()->GetAbsAngles() + m_spin * 0.1f, &forward, &right, &up );
	const Vector place = GetAbsOrigin() + velocity * time;
	const Vector start = Corner( place, ahead, aside, wider, forward, right, up ), end = Corner( place, toAhead, toAside, wider, forward, right, up );
	const bool startSolid = Solid( start ), endSolid = Solid( end );
	if ( startSolid && endSolid )
		return CornerBlocked( ahead, toAhead, aside, toAside, velocity, time, wider - 2 );
	if ( startSolid || endSolid )
	{
		m_collision = startSolid ? start : end;
		return true;
	}
	trace_t tr;
	GN_TraceBrushes( start, end, Body(), tr );
	if ( tr.fraction == 1 )
		return false;
	m_canBounce = false;
	m_collision = end;
	CornerBlocked( ahead, toAhead, aside, toAside, velocity, time, wider - 2 );
	return true;
}

Vector CGnTank::PushAway()										// turning in place against a wall: the push that moves it off
{
	if ( m_collision == vec3_origin )
		return vec3_origin;
	const Vector push = m_spin.y < 0 ? m_collision - GetAbsOrigin() : GetAbsOrigin() - m_collision;
	Vector right;
	AngleVectors( Angles( Unit( push ) ), NULL, &right, NULL );
	Spin( m_spin * 0.25f );
	return right * ( push.Length() / -4 );
}

Vector CGnTank::Slide( const Vector &velocity, const Vector &normal )	// the part of the velocity along a wall
{
	const float dot = DotProduct( Unit( velocity ), Unit( normal ) );
	const Vector less = Unit( velocity ) * velocity.Length() * ( 1 - dot );
	const Vector side = Unit( CrossProduct( Vector( 0, 0, 1 ), normal ) );
	const float into = DotProduct( less, normal );
	const Vector along = less - normal * into - CrossProduct( normal, side ) * into;
	const float speed = m_speed > 0 ? along.Length() : m_speed < 0 ? -along.Length() : velocity.Length();
	return Unit( along ) * clamp( speed, -125.0f, 125.0f );
}

Vector CGnTank::Ground()										// GroundAngles: its pitch and yaw, and the height above it
{
	trace_t tr;
	const Vector here = GetAbsOrigin();
	GN_TraceBrushes( here, here - Vector( 0, 0, 2048 ), Body(), tr );
	Vector up;
	AngleVectors( Angles( tr.plane.normal ), NULL, NULL, &up );
	const QAngle angles = Angles( up );
	return Vector( -angles.x, angles.y, here.z - tr.endpos.z );
}

// BodyAvelocity and TurretAvelocity: how much of the slope's pitch is pitch and how much is roll
Vector CGnTank::Lean( float yaw, const Vector &ground, float pitch, float roll, float sign )
{
	const float along = 2 - fabs( yaw / 180 ) * 2 - 1, across = 2 - fabs( Normal( yaw - 90 ) / 180 ) * 2 - 1;
	float x = Difference( along * ground.x * sign, pitch ), z = Difference( across * ground.x * -1, roll );
	if ( x > 2 || x < -2 )
		x *= 2;
	if ( z > 2 || z < -2 )
		z *= 2;
	return Vector( x, 0, z );
}

void CGnTank::Restore_()										// RestoreLastValid
{
	m_velocity.Init();
	m_angles = m_validAngles;
	SetAbsOrigin( m_validPlace );
	Barrel()->SetAbsOrigin( Barrel()->m_validPlace );
	Turret()->SetAbsOrigin( Turret()->m_validPlace );
	Body()->SetAbsAngles( Body()->m_validAngles );
	Body()->SetAbsOrigin( Body()->m_validPlace );
	m_nextBounce = gpGlobals->curtime;
}

void CGnTank::Save_()											// SaveLastValid
{
	m_validPlace = GetAbsOrigin();
	m_validAngles = m_angles;
	CGnTankPart *const parts[] = { Body(), Turret(), Barrel() };
	for ( int i = 0; i < 3; i++ )
	{
		parts[i]->m_validPlace = parts[i]->GetAbsOrigin();
		parts[i]->m_validAngles = parts[i]->GetAbsAngles();
	}
}

//-----------------------------------------------------------------------------
// In and out
//-----------------------------------------------------------------------------
void CGnTank::GetIn( CBasePlayer *player )						// UseVehicle
{
	if ( !m_body || !m_turret || !m_barrel )
		return;
	if ( m_first )
	{
		m_onFirstUse.FireOutput( this, this );
		m_first = false;
	}
	m_driver = player;
	GN_ShowTank( player, m_gas == EMPTY ? 2 : 1 );
	m_told = 1;
	SetThink( &CGnTank::Driven );
	SetNextThink( gpGlobals->curtime );
	GN_BoardTank( player, this );
	if ( m_gas == EMPTY && GN_UseGas( player ) )				// he brought a gas can
	{
		Noise( CHAN_STATIC, "tank/glug.wav", m_volume );
		m_gas = REFUEL;
		SetNextThink( gpGlobals->curtime + 5 );
	}
	else if ( m_gas == FULL )
		Noise( CHAN_STATIC, "tank/startup.wav", m_volume * 0.4f, 0, 100, 1 );
	Noise( CHAN_VOICE, "tank/engineidle.wav", 0 );
	Noise( CHAN_BODY, "tank/turn.wav", 0 );
	Noise( CHAN_ITEM, "tank/scrapewall.wav", 0 );
}

bool CGnTank::CanExit()											// sic: the sweep goes 32 units to the side
{
	const Vector top = GetAbsOrigin() + Vector( 0, 0, 180 - 36 );
	trace_t tr;
	GN_TracePlayer( top + Vector( 16, 16, 36 ), top + Vector( 16, 16, 36 ), 1, this, tr );
	return !tr.startsolid && tr.fraction >= 1;
}

void CGnTank::GetOut()											// EjectPlayer
{
	CBasePlayer *player = Driver();
	if ( !player )
		return;
	GN_ShowTank( player, 0 );
	m_told = 0;
	GN_LeaveTank( player, GetAbsOrigin() + Vector( 0, 0, 180 - 36 ) );
	if ( m_gas == FULL )
		Noise( CHAN_STATIC, "tank/powerdown.wav", m_volume );
	Noise( CHAN_VOICE, "common/null.wav", 0 );
	Noise( CHAN_BODY, "common/null.wav", 0 );
	Noise( CHAN_ITEM, "common/null.wav", 0 );
	SetThink( &CGnTank::Parked );
	m_driver = NULL;
	Animate( OFFLINE );
	Velocity( vec3_origin );
	Spin( vec3_angle );
	m_speed = 0;
	m_yaw = 0;
}

void CGnTank::RunDry()
{
	m_gas = EMPTY;
	GN_ShowTank( Driver(), 2 );
	Animate( OFFLINE );
	GN_Sound( this, CHAN_STATIC, "tank/outofgas.wav" );
}

void CGnTankPart::Use( CBaseEntity *activator, CBaseEntity *, USE_TYPE, float )	// TankBSPUse
{
	CBasePlayer *player = ToBasePlayer( activator );
	for ( CBaseEntity *it = NULL; player && ( it = gEntList.FindEntityByClassname( it, "vehicle_tank" ) ) != NULL; )
		if ( ( (CGnTank *)it )->m_id == m_id )
		{
			( (CGnTank *)it )->GetIn( player );
			return;
		}
}

//-----------------------------------------------------------------------------
// The guns, and what it scrapes off the walls
//-----------------------------------------------------------------------------
void CGnTank::Debris( const Vector &at )
{
	trace_t tr;
	UTIL_TraceLine( GetAbsOrigin(), m_collision, MASK_SOLID_BRUSHONLY, Body(), COLLISION_GROUP_NONE, &tr );
	const char type = tr.fraction < 1 ? GN_TextureType( tr.surface.name ) : 0;
	const bool stone = type == 'C' || type == 'D' || type == 'T' || type == 'V';
	Pieces( at, Vector( random->RandomInt( -25, 25 ), random->RandomInt( -25, 25 ), random->RandomInt( 0, 25 ) ), stone ? STONE : type == 'G' ? WOOD : METAL, 8, 0.1f, BREAK_CONCRETE );
}

void CGnTank::FireShell()
{
	Vector at, forward;
	QAngle angles;
	GetAttachment( 1, at, angles );
	CBaseEntity *shell = CBaseEntity::Create( "vehicle_tank_shell", at, Barrel()->GetAbsAngles(), Driver() );
	AngleVectors( Barrel()->GetAbsAngles(), &forward );
	if ( shell )
		shell->SetAbsVelocity( forward * 1800 );
	Noise( CHAN_WEAPON, "weapons/explode4.wav", m_volume );
	GN_Smoke( at, 2, 12 );
	UTIL_ScreenShake( GetAbsOrigin(), 30, 175, 0.75f, 600, SHAKE_START );
}

void CGnTank::FireRocket()
{
	Vector at;
	QAngle angles;
	GetAttachment( 2, at, angles );
	CBaseEntity::Create( "vehicle_tank_rocket", at, Barrel()->GetAbsAngles(), Barrel() );
}

void CGnTank::FireGuns()										// FireMachineGuns and EV_TankMGuns
{
	Vector at, forward, right, up;
	QAngle angles;
	GetAttachment( m_side ? 3 : 4, at, angles );				// the guns take turns
	m_side = !m_side;
	angles = Body()->GetAbsAngles();
	angles.x += 4;
	AngleVectors( angles, &forward, &right, &up );
	at += forward * 32;
	forward = Unit( forward * 2048 - up * 16 );

	const float CONE = 0.03490f;								// VECTOR_CONE_4DEGREES
	GN_Sound( this, CHAN_WEAPON, UTIL_VarArgs( "weapons/hks%d.wav", random->RandomInt( 1, 3 ) ), MIN( m_volume, 1.0f ) );
	for ( int i = 0; i < 2; i++ )
		GN_ShowBullet( this, at, at + GN_Spread( forward, right, up, CONE ) * 8192, m_tracers++ % 3 == 0 );
	const Vector dir = GN_Spread( forward, right, up, CONE );
	trace_t tr;
	UTIL_TraceLine( at, at + dir * 8192, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction == 1 || !tr.m_pEnt )
		return;
	CTakeDamageInfo info( this, Body(), 50, DMG_BULLET | DMG_ALWAYSGIB );
	CalculateBulletDamageForce( &info, 0, dir, tr.endpos );
	ClearMultiDamage();
	tr.m_pEnt->DispatchTraceAttack( info, dir, &tr );
	ApplyMultiDamage();
}

int GN_TankHit( CBaseEntity *part )								// CEndBossKataball::KataTouch
{
	CGnTankPart *piece = dynamic_cast<CGnTankPart *>( part );
	CGnTank *whole = dynamic_cast<CGnTank *>( part );
	if ( !piece && !whole )
		return 0;
	const int id = piece ? piece->m_id : whole->m_id;
	for ( CBaseEntity *it = NULL; ( it = gEntList.FindEntityByClassname( it, "vehicle_tank" ) ) != NULL; )
		if ( ( (CGnTank *)it )->m_id == id )
			return ( (CGnTank *)it )->Driver() ? 2 : 1;
	return 0;
}

//-----------------------------------------------------------------------------
// trigger_tankshell, trigger_tank, trigger_tankoutofgas and trigger_tankeject
//-----------------------------------------------------------------------------
class CGnTankTrigger : public CBaseTrigger
{
	DECLARE_CLASS( CGnTankTrigger, CBaseTrigger );
	DECLARE_DATADESC();
public:
	virtual void Spawn()
	{
		BaseClass::Spawn();
		InitTrigger();
	}
	virtual void Touch( CBaseEntity *other )
	{
		if ( IsMarkedForDeletion() )
			return;
		if ( FClassnameIs( this, "trigger_tankshell" ) )
		{
			CGnTankShot *shot = dynamic_cast<CGnTankShot *>( other );
			if ( !shot )
				return;
			shot->Hit( this );
		}
		else
		{
			CGnTank *tank = (CGnTank *)GN_TankOf( other );
			if ( !tank )
				return;
			if ( FClassnameIs( this, "trigger_tankoutofgas" ) )
				tank->RunDry();
		}
		m_onTrigger.FireOutput( this, this );
		UTIL_Remove( this );
	}
private:
	COutputEvent m_onTrigger;
};
LINK_ENTITY_TO_CLASS( trigger_tankshell, CGnTankTrigger );
LINK_ENTITY_TO_CLASS( trigger_tank, CGnTankTrigger );
LINK_ENTITY_TO_CLASS( trigger_tankoutofgas, CGnTankTrigger );
BEGIN_DATADESC( CGnTankTrigger )
	DEFINE_OUTPUT( m_onTrigger, "OnTrigger" ),
END_DATADESC()

class CGnTankEject : public CPointEntity
{
	DECLARE_CLASS( CGnTankEject, CPointEntity );
	DECLARE_DATADESC();
public:
	void InputTrigger( inputdata_t & )
	{
		CGnTank *tank = dynamic_cast<CGnTank *>( gEntList.FindEntityByName( NULL, m_target ) );
		if ( tank )
			tank->GetOut();
	}
};
LINK_ENTITY_TO_CLASS( trigger_tankeject, CGnTankEject );
BEGIN_DATADESC( CGnTankEject )
	DEFINE_INPUTFUNC( FIELD_VOID, "Trigger", InputTrigger ),
END_DATADESC()
