// What flies along a path without much of a mind: decore_eagle (bird.cpp of the original), monster_manta with its bombs (chopper.cpp) and
// target_rocket with its launcher and the darts with theirs (darttrap.cpp), monster_rustflier (rustflier.cpp). Angles are reckoned as in gn_chopper.cpp.
#include "cbase.h"
#include "ai_hull.h"
#include "scripted.h"
#include "soundent.h"
#include "Sprite.h"
#include "IEffects.h"
#include "gn_decore.h"
#include "gn_explosive.h"
#include "gn_flight.h"
#include "gn_gauss.h"
#include "gn_monster.h"
#include "gn_rust.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static QAngle Other( const QAngle &angles ) { return QAngle( -angles.x, angles.y, angles.z ); }

//-----------------------------------------------------------------------------
// What both have in common: the way from corner to corner
//-----------------------------------------------------------------------------
class CGnFlyer : public CGnMonster
{
	DECLARE_CLASS( CGnFlyer, CGnMonster );
	DECLARE_DATADESC();
public:
	virtual Vector EyePosition() { return GetAbsOrigin(); }
	virtual void Think()
	{
		if ( !IsMarkedForDeletion() )
			Fly();
	}
protected:
	virtual void Fly() = 0;
	void Start( const char *model, const Vector &mins, const Vector &maxs )
	{
		Precache();
		Prepare( model, HULL_LARGE_CENTERED );
		SetMoveType( MOVETYPE_FLY );
		AddFlag( FL_NPC );
		UTIL_SetSize( this, mins, maxs );
		SetBloodColor( DONT_BLEED );
		SetViewOffset( vec3_origin );
		m_flFieldOfView = -0.7f;
		SetSequence( 0 );
		ResetSequenceInfo();
		SetCycle( random->RandomFloat( 0, 1 ) );
		m_due = gpGlobals->curtime;
		Again( 1 );
	}
	void Again( float seconds )									// as CGnChopper::Again
	{
		m_due = MAX( m_due, gpGlobals->curtime - 0.1f ) + seconds;
		SetNextThink( m_due + gpGlobals->interval_per_tick * 0.49f );
	}
	bool Head( CBaseEntity *goal )
	{
		m_goal = goal;
		if ( !goal )
			return false;
		m_place = goal->GetAbsOrigin();
		AngleVectors( Other( goal->GetAbsAngles() ), &m_goalWay );
		return true;
	}
	CBaseEntity *Next( string_t name ) { return name == NULL_STRING ? NULL : gEntList.FindEntityByName( NULL, name ); }
	EHANDLE m_goal;
	Vector m_place, m_goalWay;									// m_posDesired, m_vecGoal
	float m_due;
};
BEGIN_DATADESC( CGnFlyer )
	DEFINE_FIELD( m_goal, FIELD_EHANDLE ),
	DEFINE_FIELD( m_place, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_goalWay, FIELD_VECTOR ),
	DEFINE_FIELD( m_due, FIELD_TIME ),
END_DATADESC()

//-----------------------------------------------------------------------------
// decore_eagle, decore_pteradon: CBaseBird
//-----------------------------------------------------------------------------
class CGnBird : public CGnFlyer
{
	DECLARE_CLASS( CGnBird, CGnFlyer );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( Model() );
		for ( int i = 1; i <= 3 && !Silent(); i++ )
		{
			PrecacheSound( UTIL_VarArgs( "eagle/eagle_cry%d.wav", i ) );
			PrecacheSound( UTIL_VarArgs( "eagle/eagle_flap%d.wav", i ) );
		}
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		// 64 x 64 x 32, which the original's engine moves through the world as a cube of 64 (hull 2)
		Start( Model(), Vector( -32, -32, -16 ), Vector( 32, 32, 48 ) );
		m_takedamage = DAMAGE_YES;
		m_iHealth = m_iMaxHealth = 10;
		m_nextFlap = m_nextCry = gpGlobals->curtime;
	}
	virtual void Touch( CBaseEntity *other )
	{
		if ( other->IsSolidFlagSet( FSOLID_TRIGGER ) || m_lifeState == LIFE_DEAD )
			return;
		if ( m_lifeState == LIFE_ALIVE )						// FlyTouch
		{
			if ( other->IsBSPModel() )
				SetAbsVelocity( GetAbsVelocity() + GetTouchTrace().plane.normal * ( GetAbsVelocity().Length() + 200 ) );
			return;
		}
		Play( "dead" );											// CrashTouch
		if ( !other->IsBSPModel() )
			return;
		m_lifeState = LIFE_DEAD;
		SetThink( NULL );
		SetNextThink( TICK_NEVER_THINK );
		SetAbsAngles( vec3_angle );
		SetAbsVelocity( vec3_origin );
		SetLocalAngularVelocity( vec3_angle );
		SetMoveType( MOVETYPE_NONE );
	}
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		if ( m_takedamage == DAMAGE_NO || ( info.GetInflictor() && info.GetInflictor()->GetOwnerEntity() == this ) )
			return 0;
		m_iHealth -= info.GetDamage();
		if ( m_iHealth > 0 )
			return 1;
		m_iHealth = 0;											// Killed
		m_lifeState = LIFE_DYING;
		m_takedamage = DAMAGE_NO;
		SetMoveType( MOVETYPE_FLYGRAVITY );
		SetGravity( 0.5f );
		SetCollisionGroup( COLLISION_GROUP_DEBRIS );
		UTIL_SetSize( this, Vector( -16, -16, 0 ), Vector( 16, 16, 16 ) );
		Play( "falling" );
		Again( 0.1f );
		return 1;
	}

protected:
	virtual void Fly()
	{
		StudioFrameAdvance();
		Again( 0.1f );
		if ( m_lifeState != LIFE_ALIVE )						// DyingThink
		{
			if ( IsSequenceFinished() )
				Play( "falling" );
			if ( !GN_InRange( GetAbsOrigin() ) )
				UTIL_Remove( this );
			SetLocalAngularVelocity( GetLocalAngularVelocity() * 1.03f );
			return;
		}
		if ( m_speed < 600 )
			m_speed += 10;
		if ( m_nextCry < gpGlobals->curtime )
		{
			m_nextCry = gpGlobals->curtime + random->RandomInt( 20, 30 );
			if ( !Silent() )
				GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "eagle/eagle_cry%d.wav", random->RandomInt( 1, 3 ) ), 1, 0.3f );
		}
		if ( IsSequenceFinished() )
		{
			if ( m_nextFlap < gpGlobals->curtime && random->RandomInt( 0, 99 ) < 5 )
				Flap();
			else
				Play( "glide" );
		}
		if ( !m_goal )
			Head( Next( m_target ) );
		const Vector here = GetAbsOrigin();
		float length = ( here - m_place ).Length();
		if ( !m_goal )
			m_place = here;
		else if ( length < 100 && Head( Next( m_goal->m_target ) ) )
		{
			m_aim = m_place;
			length = ( here - m_place ).Length();
		}
		Vector desired = m_goalWay;
		if ( length > 100 )
		{
			Vector aim = m_aim - here;
			desired = m_place - here;
			VectorNormalize( aim );
			VectorNormalize( desired );
			if ( gpGlobals->curtime < 90 && DotProduct( aim, desired ) > 0.25f )	// sic: nothing sets m_flLastSeen
				desired = aim;
		}
		if ( GN_Fly( this, m_place, desired, m_force, m_speed, 1 ) < 400 && m_nextFlap < gpGlobals->curtime )
			Flap();
	}

private:
	bool Silent() { return FClassnameIs( this, "decore_pteradon" ); }
	const char *Model() { return Silent() ? "models/pteradon2.mdl" : "models/eagle.mdl"; }
	void Play( const char *name )								// SetSequenceByName
	{
		const int sequence = LookupSequence( name );
		if ( sequence < 0 )
			return;
		if ( GetSequence() != sequence || !SequenceLoops() )
			SetCycle( 0 );
		SetSequence( sequence );
		ResetSequenceInfo();
	}
	void Flap()
	{
		m_nextFlap = gpGlobals->curtime + random->RandomInt( 3, 4 );
		Play( "glideflap" );
		if ( !Silent() )
			GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "eagle/eagle_flap%d.wav", random->RandomInt( 1, 3 ) ), 1, 0.3f );
	}
	Vector m_aim;												// m_posTarget
	float m_force, m_speed, m_nextFlap, m_nextCry;
};
LINK_ENTITY_TO_CLASS( decore_eagle, CGnBird );
LINK_ENTITY_TO_CLASS( decore_pteradon, CGnBird );
BEGIN_DATADESC( CGnBird )
	DEFINE_FIELD( m_aim, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_force, FIELD_FLOAT ),
	DEFINE_FIELD( m_speed, FIELD_FLOAT ),
	DEFINE_FIELD( m_nextFlap, FIELD_TIME ),
	DEFINE_FIELD( m_nextCry, FIELD_TIME ),
END_DATADESC()

//-----------------------------------------------------------------------------
// grenade_mantabomb: CMantaBomb
//-----------------------------------------------------------------------------
class CGnMantaBomb : public CGnExplosive
{
	DECLARE_CLASS( CGnMantaBomb, CGnExplosive );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "models/chopperbomb.mdl" );
		for ( int i = 1; i <= 3; i++ )
			PrecacheSound( UTIL_VarArgs( "manta/bomb_falls%d.wav", i ) );
		UTIL_PrecacheOther( "dml_cluster" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/chopperbomb.mdl" );
		SetSolid( SOLID_BBOX );
		SetMoveType( MOVETYPE_FLYGRAVITY, MOVECOLLIDE_FLY_CUSTOM );
		SetCollisionGroup( COLLISION_GROUP_PROJECTILE );
		UTIL_SetSize( this, vec3_origin, vec3_origin );
		SetGravity( 1 );
		m_slip = 1;
		SetDamage( 240 );
		m_takedamage = DAMAGE_NO;
		SetTouch( &CGnMantaBomb::Meet );
		GN_Sound( this, CHAN_BODY, UTIL_VarArgs( "manta/bomb_falls%d.wav", random->RandomInt( 1, 3 ) ), 1, 1 );
	}
	void Meet( CBaseEntity *other )								// MantaBombTouch
	{
		if ( other->IsSolidFlagSet( FSOLID_TRIGGER ) || m_exploded )
			return;
		m_exploded = true;
		GN_StopSound( this, CHAN_BODY );
		Vector way = GetAbsVelocity();
		VectorNormalize( way );
		trace_t tr;
		const Vector from = GetAbsOrigin() - way * 32;
		UTIL_TraceLine( from, from + way * 64, MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
		AddSolidFlags( FSOLID_NOT_SOLID );
		const Vector at = GetAbsOrigin() + ( tr.fraction < 1 ? tr.plane.normal * 20 : vec3_origin );
		SetAbsOrigin( at );
		GN_ShowEffect( GN_EXPLOSION, at, 3.5f, 20 );
		if ( random->RandomInt( 0, 1 ) )						// sic: the other one is {scorch2, which decals.wad has not got
			GN_ShowScorch( tr );
		CSoundEnt::InsertSound( SOUND_COMBAT, at, 1024, 3 );
		CBaseEntity *owner = GetOwnerEntity();
		SetOwnerEntity( NULL );
		GN_RadiusDamage( CTakeDamageInfo( this, owner ? owner : this, GetDamage(), DMG_BLAST ), at, GetDamage() * 2.5f );
		// the clusters fly up and out from the bomb
		const Vector up( 0, 0, 1 );
		Vector forward, right;
		AngleVectors( QAngle( 0, 0, 1 ), &forward, &right, NULL );
		for ( int i = 0; i < 3; i++ )
		{
			CGnExplosive *cluster = dynamic_cast<CGnExplosive *>( CBaseEntity::Create( "dml_cluster",
				at + forward * random->RandomInt( 5, 20 ) + right * random->RandomInt( -15, 15 ), vec3_angle ) );
			if ( !cluster )
				return;
			cluster->SetAbsVelocity( up * random->RandomInt( 200, 400 ) + right * random->RandomInt( -400, 400 ) );
			cluster->SetDamage( 200 );
		}
		UTIL_Remove( this );
	}
};
LINK_ENTITY_TO_CLASS( grenade_mantabomb, CGnMantaBomb );
BEGIN_DATADESC( CGnMantaBomb )
	DEFINE_ENTITYFUNC( Meet ),
END_DATADESC()

//-----------------------------------------------------------------------------
// monster_manta: CMantaShip
//-----------------------------------------------------------------------------
class CGnManta : public CGnFlyer
{
	DECLARE_CLASS( CGnManta, CGnFlyer );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "models/mantadock.mdl" );
		PrecacheSound( "manta/manta_idle2.wav" );
		UTIL_PrecacheOther( "grenade_mantabomb" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Start( "models/mantadock.mdl", Vector( -96, -96, 0 ), Vector( -32, -32, 64 ) );	// see CGnChopper::MINS
		m_takedamage = DAMAGE_NO;
		m_iHealth = GN_Skill( "sk_chopper_h" );						// never less: nothing hurts it
		m_goal = Next( m_target );
		if ( m_goal )											// sic: it does not note where that is
			Go( 400, true );
	}
	virtual int OnTakeDamage( const CTakeDamageInfo & ) { return 0; }
	virtual void Touch( CBaseEntity *other )
	{
		if ( other->IsBSPModel() && !other->IsSolidFlagSet( FSOLID_TRIGGER ) )
			SetAbsVelocity( GetAbsVelocity() + GetTouchTrace().plane.normal * ( GetAbsVelocity().Length() + 200 ) );
	}
	virtual void UpdateOnRemove()
	{
		GN_StopSound( this, CHAN_STATIC, "manta/manta_idle2.wav" );
		BaseClass::UpdateOnRemove();
	}
	void InputDropBomb( inputdata_t & )
	{
		m_nextBomb = gpGlobals->curtime;
		m_bombs = 0;
	}

protected:
	virtual void Fly()											// MantaThink
	{
		if ( m_nextBomb != 0 && m_nextBomb < gpGlobals->curtime )
		{
			CBaseEntity *bomb = CBaseEntity::Create( "grenade_mantabomb", GetAbsOrigin(), GetAbsAngles(), this );
			if ( bomb )
				bomb->SetAbsVelocity( GetAbsVelocity() );
			m_nextBomb = ++m_bombs < 3 ? gpGlobals->curtime + 0.5f : 0;
		}
		GN_Loop( this, "manta/manta_idle2.wav", 1, 0.3f, 100 );
		Again( 0.1f );
		if ( m_hCine != m_script )								// as with the chopper: a script leads it to the script's target
		{
			m_script = m_hCine.Get();
			if ( m_hCine )
				m_goal = m_hCine.Get();
		}
		if ( !m_goal && Head( Next( m_target ) ) )
			Go( 300, true );
		if ( !m_goal )
			m_place = GetAbsOrigin();
		else if ( ( GetAbsOrigin() - m_place ).Length() < 128 && Head( Next( m_goal->m_target ) ) )
			Go( 300, false );
		if ( !m_goal )
			return;

		// turn to face the path entity, faster the more it is off
		QAngle angles = GetLocalAngles(), spin = GetLocalAngularVelocity();
		const float wanted = Yaw();
		angles.y = fabs( angles.y );
		const float off = fabs( angles.y - wanted ), side = angles.y < wanted ? 1 : -1;
		if ( off > 165 )
			angles.y = wanted;
		else if ( off > 100 )
			spin.y = side > 0 ? 120 : -100;						// sic
		else if ( off > 40 )
			spin.y = side * 37;
		else if ( off > 15 )
			spin.y = side * 12;
		else if ( off > 5 )
			spin.y = side;
		else
			spin.Init();
		SetLocalAngles( angles );
		SetLocalAngularVelocity( spin );
	}

private:
	float Yaw()
	{
		const Vector way = GetAbsOrigin() - m_goal->GetAbsOrigin();
		const float yaw = way.x || way.y ? RAD2DEG( atan2( way.y, way.x ) ) : 0;
		return ( yaw < 0 ? yaw + 360 : yaw ) + 180;
	}
	void Go( float speed, bool turn )
	{
		Vector way = m_goal->GetAbsOrigin() - GetAbsOrigin();
		VectorNormalize( way );
		SetAbsVelocity( way * speed );
		if ( turn )
			SetLocalAngles( QAngle( GetLocalAngles().x, Yaw(), GetLocalAngles().z ) );
	}
	EHANDLE m_script;
	float m_nextBomb;
	int m_bombs;
};
LINK_ENTITY_TO_CLASS( monster_manta, CGnManta );
BEGIN_DATADESC( CGnManta )
	DEFINE_FIELD( m_script, FIELD_EHANDLE ),
	DEFINE_FIELD( m_nextBomb, FIELD_TIME ),
	DEFINE_FIELD( m_bombs, FIELD_INTEGER ),
	DEFINE_INPUTFUNC( FIELD_VOID, "DropBomb", InputDropBomb ),
END_DATADESC()

//-----------------------------------------------------------------------------
// target_rocket: CTargetRocket
//-----------------------------------------------------------------------------
class CGnTargetRocket : public CGnExplosive
{
	DECLARE_CLASS( CGnTargetRocket, CGnExplosive );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "models/rocket.mdl" );
		PrecacheModel( "sprites/flame.vmt" );
		PrecacheSound( "weapons/rocket1.wav" );
		PrecacheSound( "gunner/gunner_boom1.wav" );
		PrecacheSound( "gunner/gunner_boom2.wav" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/rocket.mdl" );
		SetSolid( SOLID_BBOX );
		SetMoveType( MOVETYPE_FLY, MOVECOLLIDE_FLY_CUSTOM );
		SetCollisionGroup( COLLISION_GROUP_PROJECTILE );
		UTIL_SetSize( this, vec3_origin, vec3_origin );
		m_slip = 1;
		m_takedamage = DAMAGE_NO;
		GetVectors( &m_way, NULL, NULL );						// its angles are turned round already
		SetDamage( 80 );
		SetTouch( &CGnTargetRocket::Meet );
		SetThink( &CGnTargetRocket::Ignite );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	void Aim( CBaseEntity *target ) { m_aim = target; }
	virtual void Stop()
	{
		if ( m_flame )
			UTIL_Remove( m_flame );
		m_flame = NULL;
		GN_StopSound( this, CHAN_VOICE );
	}
	virtual void UpdateOnRemove()
	{
		Stop();
		BaseClass::UpdateOnRemove();
	}
	void Meet( CBaseEntity *other )								// RocketExplodeTouch
	{
		if ( other->IsSolidFlagSet( FSOLID_TRIGGER ) )
			return;
		const int boom = random->RandomInt( 0, 2 );				// sic: a third of the explosions are without it
		if ( boom )
			GN_Sound( this, CHAN_WEAPON, UTIL_VarArgs( "gunner/gunner_boom%d.wav", boom ) );
		Vector way = GetAbsVelocity();
		VectorNormalize( way );
		trace_t tr;
		const Vector from = GetAbsOrigin() - way * 32;
		UTIL_TraceLine( from, from + way * 64, MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
		Explode( tr );
	}
	void Ignite()
	{
		CSprite *flame = CSprite::SpriteCreate( "sprites/flame.vmt", GetAbsOrigin(), true );
		flame->SetTransparency( kRenderTransAdd, 255, 255, 255, 255, kRenderFxNone );
		flame->SetAttachment( this, 1 );
		flame->TurnOn();
		m_flame = flame;
		GN_Sound( this, CHAN_VOICE, "weapons/rocket1.wav", 0.5f, 0.5f );
		GN_ShowTrail( this, GN_TRAIL_TARGET );
		SetThink( &CGnTargetRocket::Speed );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	void Speed()												// AccelerateThink
	{
		if ( !GN_InRange( GetAbsOrigin() ) )
		{
			UTIL_Remove( this );
			return;
		}
		Vector velocity = GetAbsVelocity();
		if ( m_aim )											// sic: the whole distance and not the way
			velocity += ( m_aim->GetAbsOrigin() - GetAbsOrigin() ) * Vector( 0.7f, 0.7f, 1 );
		if ( velocity.Length() < 1800 )
			velocity += m_way * 200;
		SetAbsVelocity( velocity );
		QAngle angles;
		VectorAngles( velocity, angles );
		SetAbsAngles( angles );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
private:
	EHANDLE m_aim, m_flame;
	Vector m_way;
};
LINK_ENTITY_TO_CLASS( target_rocket, CGnTargetRocket );
BEGIN_DATADESC( CGnTargetRocket )
	DEFINE_FIELD( m_aim, FIELD_EHANDLE ),
	DEFINE_FIELD( m_flame, FIELD_EHANDLE ),
	DEFINE_FIELD( m_way, FIELD_VECTOR ),
	DEFINE_ENTITYFUNC( Meet ),
	DEFINE_FUNCTION( Ignite ),
	DEFINE_FUNCTION( Speed ),
END_DATADESC()

//-----------------------------------------------------------------------------
// monster_targetrocket: CTargetRocketLauncher
//-----------------------------------------------------------------------------
class CGnRocketLauncher : public CPointEntity
{
	DECLARE_CLASS( CGnRocketLauncher, CPointEntity );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		UTIL_PrecacheOther( "target_rocket" );
		GN_PrecacheExplosion();
	}
	virtual void Spawn() { Precache(); }
	void InputLaunch( inputdata_t & )
	{
		SetThink( &CGnRocketLauncher::Launch );
		SetNextThink( gpGlobals->curtime );
	}
	void Launch()												// RocketShootThink
	{
		CBaseEntity *target = m_target == NULL_STRING ? NULL : gEntList.FindEntityByName( NULL, m_target );
		UTIL_Remove( this );
		if ( !target )
			return;
		Vector forward;
		GetVectors( &forward, NULL, NULL );						// sic: the rocket itself turns the pitch round
		CGnTargetRocket *rocket = (CGnTargetRocket *)CBaseEntity::Create( "target_rocket", GetAbsOrigin(), Other( GetAbsAngles() ) );
		if ( !rocket )
			return;
		rocket->SetAbsVelocity( forward * 100 );
		rocket->Aim( target );
		GN_Smoke( GetAbsOrigin(), 1.8f, 12 );
	}
};
LINK_ENTITY_TO_CLASS( monster_targetrocket, CGnRocketLauncher );
BEGIN_DATADESC( CGnRocketLauncher )
	DEFINE_FUNCTION( Launch ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Launch", InputLaunch ),
END_DATADESC()

//-----------------------------------------------------------------------------
// monster_dart: CDart
//-----------------------------------------------------------------------------
class CGnTrapDart : public CGnExplosive								// for how it meets figures: it doesn't explode
{
	DECLARE_CLASS( CGnTrapDart, CGnExplosive );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "models/dart.mdl" );
		for ( int i = 1; i <= 3; i++ )
			PrecacheSound( UTIL_VarArgs( "darts/blowdartimpact%d.wav", i ) );
		PrecacheSound( "darts/blowdart2.wav" );
		PrecacheSound( "darts/blowdart3.wav" );
		PrecacheSound( "debris/flesh1.wav" );
	}
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/dart.mdl" );
		SetSolid( SOLID_BBOX );
		SetMoveType( MOVETYPE_FLY );
		SetCollisionGroup( COLLISION_GROUP_PROJECTILE );
		UTIL_SetSize( this, vec3_origin, vec3_origin );
		m_takedamage = DAMAGE_NO;
		SetLocalAngularVelocity( QAngle( 0, 0, random->RandomInt( -200, 200 ) ) );
		SetTouch( &CGnTrapDart::Hit );
		GN_Sound( this, CHAN_VOICE, random->RandomInt( 0, 99 ) < 85 ? "darts/blowdart3.wav" : "darts/blowdart2.wav" );
	}
	void Hit( CBaseEntity *other )								// ShotTouch
	{
		if ( other == GetOwnerEntity() || ( other->IsSolidFlagSet( FSOLID_TRIGGER | FSOLID_VOLUME_CONTENTS ) && other->IsSolidFlagSet( FSOLID_NOT_SOLID ) ) )
			return;
		SetTouch( NULL );
		SetLocalAngularVelocity( vec3_angle );
		SetThink( &CBaseEntity::SUB_Remove );
		SetNextThink( gpGlobals->curtime );
		if ( other->m_takedamage != DAMAGE_NO )
		{
			other->TakeDamage( CTakeDamageInfo( this, this, 8, DMG_BULLET ) );
			if ( other->IsPlayer() )
				GN_Sound( this, CHAN_VOICE, "debris/flesh1.wav", 1, 0.8f, 110 );
			return;
		}
		if ( !other->IsWorld() )
			return;
		Vector way = GetAbsVelocity();							// stick in the wall
		VectorNormalize( way );
		SetAbsOrigin( GetAbsOrigin() - way * 12 );
		AddSolidFlags( FSOLID_NOT_SOLID );
		SetAbsVelocity( vec3_origin );
		SetNextThink( gpGlobals->curtime + 10 );
		GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "darts/blowdartimpact%d.wav", random->RandomInt( 1, 3 ) ), 0.7f );
	}
};
LINK_ENTITY_TO_CLASS( monster_dart, CGnTrapDart );
BEGIN_DATADESC( CGnTrapDart )
	DEFINE_ENTITYFUNC( Hit ),
END_DATADESC()

//-----------------------------------------------------------------------------
// monster_darttrap: CDartTrap, a dart after another from the first use on
//-----------------------------------------------------------------------------
class CGnDartTrap : public CPointEntity
{
	DECLARE_CLASS( CGnDartTrap, CPointEntity );
	DECLARE_DATADESC();
public:
	virtual void Precache() { UTIL_PrecacheOther( "monster_dart" ); }
	virtual void Spawn() { Precache(); }
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float )
	{
		SetThink( &CGnDartTrap::Shoot );
		SetNextThink( gpGlobals->curtime + m_pause );
	}
private:
	void Shoot()												// DartShootThink
	{
		if ( m_darts != -1 && m_darts-- == 0 )
		{
			UTIL_Remove( this );
			return;
		}
		Vector forward, right, up;
		GetVectors( &forward, &right, &up );
		Vector way = GN_Spread( forward, right, up, m_spread * 0.00873f );	// VECTOR_CONE_1DEGREES
		VectorNormalize( way );
		QAngle angles;
		VectorAngles( way, angles );
		CBaseEntity *dart = CBaseEntity::Create( "monster_dart", GetAbsOrigin(), angles, this );
		if ( dart )
			dart->SetAbsVelocity( way * 800 );
		SetNextThink( gpGlobals->curtime + m_pause );
	}
	int m_darts, m_spread;
	float m_pause;
};
LINK_ENTITY_TO_CLASS( monster_darttrap, CGnDartTrap );
BEGIN_DATADESC( CGnDartTrap )
	DEFINE_KEYFIELD( m_darts, FIELD_INTEGER, "dartcount" ),
	DEFINE_KEYFIELD( m_spread, FIELD_INTEGER, "spread" ),
	DEFINE_KEYFIELD( m_pause, FIELD_FLOAT, "timebetweenshots" ),
	DEFINE_FUNCTION( Shoot ),
END_DATADESC()

//-----------------------------------------------------------------------------
// monster_rustflier: CRustFlier. Only a single blow above its target damage brings it down, along its death path
//-----------------------------------------------------------------------------
class CGnRustFlier : public CGnFlyer
{
	DECLARE_CLASS( CGnRustFlier, CGnFlyer );
	DECLARE_DATADESC();
public:
	CGnRustFlier()
	{
		m_shield = true;
		m_targetDamage = 10000;
		m_crashTime = 10;
	}
	virtual GnKind Kind() { return GN_ROBOT_GUNNER; }
	virtual void Precache()
	{
		PrecacheModel( "models/rustflyer.mdl" );
		PrecacheModel( "sprites/flyball.vmt" );
		PrecacheSound( ROTOR );
		PrecacheSound( WHINE );
		PrecacheSound( SICK );
		for ( int i = 1; i <= 3; i++ )
			PrecacheSound( UTIL_VarArgs( "flier/field_impact%d.wav", i ) );
		UTIL_PrecacheOther( "ball_lightning" );
		UTIL_PrecacheOther( "rustbitshot" );
		GN_PrecacheExplosion();
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		// 128 x 128 x 64: the original's engine moves it through the world as a cube of 64, which lies to one side of it (see CGnChopper::MINS)
		Start( "models/rustflyer.mdl", Vector( -64, -64, 0 ), Vector( 0, 0, 64 ) );
		const Vector mins( -600, -600, -32 ), maxs( 600, 600, 32 );
		CollisionProp()->SetSurroundingBoundsType( USE_SPECIFIED_BOUNDS, &mins, &maxs );
		m_takedamage = DAMAGE_YES;
		m_iHealth = m_iMaxHealth = GN_Skill( "sk_chopper_h" );
		Reload();
	}
	virtual void Touch( CBaseEntity *other )					// FlyTouch
	{
		if ( other->IsBSPModel() && !other->IsSolidFlagSet( FSOLID_TRIGGER ) )
			SetAbsVelocity( GetAbsVelocity() + GetTouchTrace().plane.normal * ( GetAbsVelocity().Length() + 200 ) );
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float )	// FlierUse: the first one takes the shield down, the next removes the flier
	{
		if ( m_shield )
			m_shield = false;
		else
			UTIL_Remove( this );
	}
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		if ( info.GetAttacker() != this )
			Struck( info );
		return 0;
	}
	virtual void TraceAttack( const CTakeDamageInfo &info, const Vector &, trace_t *tr, CDmgAccumulator * )
	{
		if ( Struck( info ) )
			return;
		if ( m_shield )
			GN_ShowEffect( GN_RICOCHET, tr->endpos, 2 );
	}
	virtual void UpdateOnRemove()
	{
		if ( !HasSpawnFlags( SF_NPC_GAG ) )
		{
			StopSound( entindex(), CHAN_STATIC, ROTOR );
			StopSound( entindex(), CHAN_STATIC, WHINE );
			StopSound( entindex(), CHAN_STATIC, SICK );
		}
		if ( m_ball )
			UTIL_Remove( m_ball );
		BaseClass::UpdateOnRemove();
	}
protected:
	virtual void Fly()
	{
		if ( m_iHealth < 0 )
			Crash();
		else
			Hunt();
	}
private:
	static const char *const ROTOR, *const WHINE, *const SICK;
	static Vector Way( const Vector &from, const Vector &to )
	{
		Vector way = to - from;
		VectorNormalize( way );
		return way;
	}
	bool Struck( const CTakeDamageInfo &info )					// true: that was the end of it
	{
		if ( info.GetDamage() > m_targetDamage && m_iHealth > 0 )
		{
			StartCrash();
			return true;
		}
		if ( !m_shield )
			return false;
		GN_Shell( this, 255 );
		m_shell = 0;
		UTIL_EmitAmbientSound( entindex(), GetAbsOrigin(), UTIL_VarArgs( "flier/field_impact%d.wav", random->RandomInt( 1, 3 ) ), 1, ATTN_TO_SNDLVL( 0.8f ), 0,
				80 + random->RandomInt( 0, 40 ) );
		return false;
	}
	void Reload()												// ResetStrafe: a new burst of 30 shots, two seconds from now
	{
		m_nextShot = gpGlobals->curtime + 0.3f;
		m_nextBurst = gpGlobals->curtime + 2;
		m_rounds = 30;
	}
	void Hunt();
	void Engine();
	bool FireGun();
	bool FireBall();
	void StartCrash();
	void Crash();
	void Hum( const char *file, float volume, float attenuation, int pitch )
	{
		CReliableBroadcastRecipientFilter all;
		EmitSound_t sound;
		sound.m_nChannel = CHAN_STATIC;
		sound.m_pSoundName = file;
		sound.m_flVolume = volume;
		sound.m_SoundLevel = ATTN_TO_SNDLVL( attenuation );
		sound.m_nFlags = SND_CHANGE_PITCH | SND_CHANGE_VOL;		// this also starts it where it is not heard yet
		sound.m_nPitch = pitch;
		EmitSound( all, entindex(), sound );
	}
	int m_shell;												// m_iShellTime
	EHANDLE m_foe, m_ball;										// m_pFlyball: the glow it carries
	Vector m_aim;												// m_posTarget
	float m_force, m_speed, m_lastSeen, m_firstSeen, m_nextBurst, m_nextShot, m_nextBall;
	int m_rounds;
	bool m_shield;
	float m_targetDamage, m_crashTime;
	string_t m_deathPath;
	QAngle m_deathAngles;
	COutputEvent m_onCorner, m_onCrash;							// the message of its first corner, and triggerondeath
};
const char *const CGnRustFlier::ROTOR = "flier/ap_rotor2.wav", *const CGnRustFlier::WHINE = "flier/ap_whine1.wav", *const CGnRustFlier::SICK = "flier/flyer_sick.wav";
LINK_ENTITY_TO_CLASS( monster_rustflier, CGnRustFlier );
BEGIN_DATADESC( CGnRustFlier )
	DEFINE_FIELD( m_foe, FIELD_EHANDLE ),
	DEFINE_FIELD( m_ball, FIELD_EHANDLE ),
	DEFINE_FIELD( m_aim, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_force, FIELD_FLOAT ),
	DEFINE_FIELD( m_speed, FIELD_FLOAT ),
	DEFINE_FIELD( m_lastSeen, FIELD_TIME ),
	DEFINE_FIELD( m_firstSeen, FIELD_TIME ),
	DEFINE_FIELD( m_nextBurst, FIELD_TIME ),
	DEFINE_FIELD( m_nextShot, FIELD_TIME ),
	DEFINE_FIELD( m_nextBall, FIELD_TIME ),
	DEFINE_FIELD( m_rounds, FIELD_INTEGER ),
	DEFINE_FIELD( m_shell, FIELD_INTEGER ),
	DEFINE_KEYFIELD( m_shield, FIELD_BOOLEAN, "startshieldstate" ),
	DEFINE_KEYFIELD( m_targetDamage, FIELD_FLOAT, "targetdamage" ),
	DEFINE_KEYFIELD( m_crashTime, FIELD_FLOAT, "timetillcrash" ),
	DEFINE_KEYFIELD( m_deathPath, FIELD_STRING, "deathpath" ),
	DEFINE_KEYFIELD( m_deathAngles, FIELD_VECTOR, "deathangle" ),
	DEFINE_OUTPUT( m_onCorner, "OnFirstCorner" ),
	DEFINE_OUTPUT( m_onCrash, "OnCrash" ),
END_DATADESC()

void CGnRustFlier::Hunt()										// HuntThink
{
	StudioFrameAdvance();
	if ( IsSequenceFinished() )
		GN_PlaySequence( this, "idle" );
	if ( !m_ball )
	{
		CSprite *ball = GN_AttachSprite( this, 2, "sprites/flyball.vmt", 2, 9, kRenderTransAdd, kRenderFxNone );
		m_ball = ball;
	}
	Again( 0.1f );
	if ( ++m_shell > 20 )										// the shield's glow goes after 20 thinks
	{
		GN_Shell( this, 0 );
		m_shell = 0;
	}
	const Vector here = GetAbsOrigin();
	if ( !m_goal && m_target != NULL_STRING && Head( Next( m_target ) ) )
		m_onCorner.FireOutput( this, this );
	m_foe = BestInSight( 4092 );
	if ( m_speed < 600 )										// generic speed up
		m_speed += 10;
	if ( m_foe )
	{
		if ( m_lastSeen < gpGlobals->curtime - 5 )
			m_firstSeen = gpGlobals->curtime;
		m_lastSeen = gpGlobals->curtime;
		CGnMonster *monster = dynamic_cast<CGnMonster *>( m_foe.Get() );
		m_aim = monster ? monster->Core() : m_foe->WorldSpaceCenter();
	}
	float length = ( here - m_place ).Length();
	if ( !m_goal )
		m_place = here;
	else if ( length < 128 && Head( Next( m_goal->m_target ) ) )
		length = ( here - m_place ).Length();
	Vector desired = m_goalWay;
	if ( length > 250 )
		desired = Way( here, m_lastSeen + 90 > gpGlobals->curtime && DotProduct( Way( here, m_aim ), Way( here, m_place ) ) > 0.25f ? m_aim : m_place );
	GN_Fly( this, m_place, desired, m_force, m_speed, 0.98f );
	if ( HasSpawnFlags( SF_NPC_GAG ) )							// a gagged flier holds its fire
		return;
	Engine();
	if ( !m_rounds )
	{
		Reload();
		return;
	}
	if ( m_nextBall < gpGlobals->curtime && FireBall() )
		m_nextBall = gpGlobals->curtime + 2.85f;
	if ( m_nextBurst <= gpGlobals->curtime && m_nextShot <= gpGlobals->curtime && m_lastSeen + 1 > gpGlobals->curtime && m_firstSeen + 2 < gpGlobals->curtime && FireGun() )
	{
		m_speed = MIN( m_speed, 75 );							// slow down if we're firing
		m_rounds--;
		m_nextShot = gpGlobals->curtime + 0.1f;
	}
}

void CGnRustFlier::Engine()										// the end of Flight
{
	CBasePlayer *player = UTIL_GetLocalPlayer();
	int pitch = 110;
	if ( player )
	{
		pitch = 100 + DotProduct( GetAbsVelocity() - player->GetAbsVelocity(), Way( GetAbsOrigin(), GN_PevOrigin( player ) ) ) / 50;
		pitch = clamp( pitch == 100 ? 101 : pitch, 50, 250 );
	}
	Hum( ROTOR, 1, 0.3f, pitch );
	Hum( WHINE, MIN( m_force / 100 + 0.1f, 1.0f ), 0.2f, pitch );
}

bool CGnRustFlier::FireGun()									// a rustbit shot, when it faces its enemy
{
	if ( !m_foe || !m_foe->IsAlive() )
		return false;
	Vector gun, forward;
	QAngle angles;
	GetAttachment( 1, gun, angles );
	const Vector way = Way( gun, m_aim );
	GetVectors( &forward, NULL, NULL );
	if ( DotProduct( forward, way ) <= 0.9f )
		return false;
	GN_ShootRustBolt( this, gun, way, 0.02618f, 1000 );			// VECTOR_CONE_3DEGREES
	return true;
}

bool CGnRustFlier::FireBall()									// ball lightning at an enemy under the flier
{
	if ( !m_foe || !m_foe->IsAlive() )
		return false;
	Vector gun, up;
	QAngle angles;
	GetAttachment( 2, gun, angles );
	const Vector way = Way( gun, m_aim );
	GetVectors( NULL, NULL, &up );
	if ( DotProduct( up, way ) >= -0.8f )
		return false;
	VectorAngles( way, angles );
	CBaseEntity *ball = CBaseEntity::Create( "ball_lightning", gun, angles, this );
	if ( ball )
		ball->SetAbsVelocity( way * 600 );
	GN_PlaySequence( this, "attack" );
	return true;
}

void CGnRustFlier::StartCrash()
{
	GN_ShowSphere( GetAbsOrigin(), 200, 8, 255, 5, GN_TRACERS, 2.5f, 1, 0.5f );
	if ( m_ball )
		UTIL_Remove( m_ball );
	m_ball = NULL;
	m_iHealth = -1;
	m_shield = false;
	m_onCrash.FireOutput( this, this );
	m_due = gpGlobals->curtime;
	Again( 0.1f );
	CBaseEntity *end = Next( m_deathPath );
	m_goal = end;
	if ( !end )
		return;
	SetAbsVelocity( ( end->GetAbsOrigin() - GetAbsOrigin() ) / m_crashTime );
	const QAngle now = Other( GetLocalAngles() );
	QAngle spin;
	for ( int i = 0; i < 3; i++ )
		spin[i] = AngleNormalize( m_deathAngles[i] - (int)now[i] % 360 ) / m_crashTime;
	SetLocalAngularVelocity( Other( spin ) );
	m_place = end->GetAbsOrigin();
}

void CGnRustFlier::Crash()										// CrashingThink: smoke all along the falling flier
{
	StudioFrameAdvance();
	Again( 0.1f );
	Vector forward, right;
	AngleVectors( Other( GetLocalAngles() ), &forward, &right, NULL );
	for ( int i = random->RandomInt( 2, 4 ); i > 0; i-- )
		GN_Smoke( GetAbsOrigin() - forward * random->RandomInt( 0, 200 ) - right * random->RandomInt( 0, 128 ), ( random->RandomInt( 0, 9 ) + 20 ) * 0.1f, random->RandomInt( 8, 16 ) );
}
