// What flies along a path without much of a mind: decore_eagle (bird.cpp of the original), monster_manta with its bombs (chopper.cpp) and
// target_rocket with its launcher (darttrap.cpp). Angles are reckoned as in gn_chopper.cpp.
#include "cbase.h"
#include "ai_hull.h"
#include "scripted.h"
#include "soundent.h"
#include "Sprite.h"
#include "gn_explosive.h"
#include "gn_flight.h"
#include "gn_gauss.h"
#include "gn_monster.h"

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
		PrecacheModel( "models/eagle.mdl" );
		for ( int i = 1; i <= 3; i++ )
		{
			PrecacheSound( UTIL_VarArgs( "eagle/eagle_cry%d.wav", i ) );
			PrecacheSound( UTIL_VarArgs( "eagle/eagle_flap%d.wav", i ) );
		}
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		// 64 x 64 x 32, which the original's engine moves through the world as a cube of 64 (hull 2)
		Start( "models/eagle.mdl", Vector( -32, -32, -16 ), Vector( 32, 32, 48 ) );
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
		GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "eagle/eagle_flap%d.wav", random->RandomInt( 1, 3 ) ), 1, 0.3f );
	}
	Vector m_aim;												// m_posTarget
	float m_force, m_speed, m_nextFlap, m_nextCry;
};
LINK_ENTITY_TO_CLASS( decore_eagle, CGnBird );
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
		GN_StopSound( this, CHAN_STATIC );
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
