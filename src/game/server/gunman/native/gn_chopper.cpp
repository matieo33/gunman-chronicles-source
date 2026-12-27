// monster_human_chopper: CChopper, chopper.cpp of the original. It flies by its own rules and uses nothing of Source's AI.
// Its angles are reckoned as in the original, where a positive pitch lifts the nose; an entity of Source has it the other way round.
#include "cbase.h"
#include "ai_hull.h"
#include "func_break.h"
#include "player.h"
#include "scripted.h"
#include "gn_explosive.h"
#include "gn_gauss.h"
#include "gn_monster.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static const char ROTOR[] = "apache/ap_rotor2.wav", BOOM[] = "weapons/explode5.wav", PIECES[] = "models/metalplategibs_green.mdl";

static QAngle Other( const QAngle &angles ) { return QAngle( -angles.x, angles.y, angles.z ); }	// from one reckoning to the other
static void Aim( const QAngle &angles, Vector *forward, Vector *right = NULL, Vector *up = NULL )		// UTIL_MakeAimVectors
{
	AngleVectors( Other( angles ), forward, right, up );
}
static Vector Way( const Vector &from, const Vector &to )
{
	Vector way = to - from;
	VectorNormalize( way );
	return way;
}

class CGnChopper : public CGnMonster
{
	DECLARE_CLASS( CGnChopper, CGnMonster );
	DECLARE_DATADESC();
public:
	virtual GnKind Kind() { return GN_HUMAN_MILITARY; }
	virtual Vector Core() { return GetAbsOrigin() + Vector( 0, 0, -82 ); }	// sic: of the box below, which hangs under it
	virtual Vector BodyTarget( const Vector &, bool ) { return Core(); }
	virtual Vector EyePosition() { return GetAbsOrigin(); }
	virtual void Precache()
	{
		PrecacheModel( "models/chopper.mdl" );
		PrecacheModel( "models/choppergibs.mdl" );
		PrecacheModel( "models/chopperblade.mdl" );
		PrecacheModel( PIECES );
		PrecacheModel( "sprites/fexplo.vmt" );
		PrecacheModel( "sprites/smokepuff.vmt" );
		PrecacheSound( ROTOR );
		PrecacheSound( BOOM );
		PrecacheSound( "weapons/hks2.wav" );
		PrecacheSound( "player/pl_wade1.wav" );
		PrecacheSound( "player/pl_wade2.wav" );
		GN_PrecacheExplosion();
		GN_PrecacheBullets();
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/chopper.mdl", HULL_LARGE_CENTERED );
		SetMoveType( MOVETYPE_FLY );
		AddFlag( FL_NPC );
		UTIL_SetSize( this, MINS, MAXS );
		const Vector mins( -300, -300, -172 ), maxs( 300, 300, 8 );		// SetObjectCollisionBox: shots meet its parts in here
		CollisionProp()->SetSurroundingBoundsType( USE_SPECIFIED_BOUNDS, &mins, &maxs );
		m_takedamage = DAMAGE_YES;
		m_iHealth = m_iMaxHealth = GN_Skill( "sk_chopper_h" );
		SetBloodColor( DONT_BLEED );
		SetViewOffset( vec3_origin );
		m_flFieldOfView = -0.7f;
		SetSequence( 0 );
		ResetSequenceInfo();
		SetCycle( random->RandomFloat( 0, 1 ) );
		Turn( 0, 0 );
		Turn( 1, 0 );
		m_due = gpGlobals->curtime;
		Again( 1 );
		StartBurst();
	}
	virtual void Think()
	{
		if ( IsMarkedForDeletion() )
			return;
		if ( m_lifeState == LIFE_ALIVE )
			Hunt();
		else if ( m_lifeState == LIFE_DYING )
			Fall();
		else
			UTIL_Remove( this );
	}
	// SV_CheckWaterTransition of the original's engine, after each move: the sky counts as water there, and going in takes half the climb
	virtual void PhysicsSimulate()
	{
		const bool flies = m_lifeState != LIFE_DEAD && !( GetFlags() & FL_ONGROUND && GetAbsVelocity() == vec3_origin );
		BaseClass::PhysicsSimulate();
		if ( !flies || IsMarkedForDeletion() || m_lifeState == LIFE_DEAD )
			return;
		const int contents = GN_Contents( GetAbsOrigin() + Vector( 0, 0, -171 ) );	// the bottom of the box that SetObjectCollisionBox gives it
		const bool wet = contents <= -3 && contents > -15;		// CONTENTS_WATER, CONTENTS_TRANSLUCENT
		if ( m_wet == UNKNOWN )									// just spawned here
		{
			m_wet = wet ? WET : contents == -1 ? DRY : SOLID;
			return;
		}
		if ( wet && m_wet == DRY )
		{
			GN_Sound( this, CHAN_AUTO, "player/pl_wade1.wav", 1, 1 );
			SetAbsVelocity( GetAbsVelocity() * Vector( 1, 1, 0.5f ) );
		}
		else if ( !wet && m_wet != DRY )
			GN_Sound( this, CHAN_AUTO, "player/pl_wade2.wav", 1, 1 );
		m_wet = wet ? WET : DRY;
	}
	virtual void Touch( CBaseEntity *other )
	{
		if ( other->IsSolidFlagSet( FSOLID_TRIGGER ) )
			return;
		if ( m_lifeState == LIFE_DYING )
			Crash();											// sic: whatever it touches
		else if ( m_lifeState == LIFE_ALIVE && other->IsBSPModel() )	// FlyTouch. UNDONE, do a real bounce
			SetAbsVelocity( GetAbsVelocity() + GetTouchTrace().plane.normal * ( GetAbsVelocity().Length() + 200 ) );
	}
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		if ( m_takedamage == DAMAGE_NO || ( info.GetInflictor() && info.GetInflictor()->GetOwnerEntity() == this ) )
			return 0;
		m_rest += info.GetDamage();								// health is a whole number here
		const int damage = m_rest;
		m_rest -= damage;
		m_iHealth -= damage;
		if ( m_iHealth <= 0 )
			Event_Killed( info );
		return 1;
	}
	virtual void TraceAttack( const CTakeDamageInfo &info, const Vector &, trace_t *, CDmgAccumulator * )	// every part is worth the same
	{
		AddMultiDamage( info, this );
		if ( random->RandomInt( 0, 99 ) < 10 )
			m_puffs = 3 + info.GetDamage() / 5;
	}
	virtual void Event_Killed( const CTakeDamageInfo & )
	{
		SetMoveType( MOVETYPE_FLYGRAVITY );
		SetGravity( 0.3f );
		StopSound( entindex(), CHAN_STATIC, ROTOR );
		UTIL_SetSize( this, Vector( -32, -32, -64 ), Vector( 32, 32, 0 ) );
		SetGroundEntity( NULL );
		m_iHealth = 0;
		m_takedamage = DAMAGE_NO;
		m_lifeState = LIFE_DYING;
		m_due = gpGlobals->curtime;
		Again( 0.1f );
		if ( GetOwnerEntity() )									// who made it
		{
			GetOwnerEntity()->DeathNotice( this );
			SetOwnerEntity( NULL );
		}
	}
	virtual void UpdateOnRemove()								// PreRemove
	{
		StopSound( entindex(), CHAN_STATIC, ROTOR );
		BaseClass::UpdateOnRemove();
	}

private:
	enum { UNKNOWN, DRY, WET, SOLID };
	int m_wet;													// watertype
	static const Vector MINS, MAXS;
	void Hunt();
	CBaseEntity *Look();
	void Head( CBaseEntity *goal );
	void Fly();
	void Sound( const Vector &velocity );
	bool Fire();
	void Fall();
	void Crash();
	void Pieces( const Vector &at, const Vector &size, const Vector &velocity, int random, int count, float time );
	void StartBurst()											// ResetStrafe: twelve rounds, three seconds from now
	{
		m_nextBurst = gpGlobals->curtime + 3;
		m_rounds = 12;
	}
	float Turn( int controller, float value );
	void Again( float seconds )									// the original counts on from when it was due, not from the tick it came in
	{															// (hw.dll, SV_RunThink). Each think speeds it up, so the average matters
		m_due = MAX( m_due, gpGlobals->curtime - 0.1f ) + seconds;
		SetNextThink( m_due + gpGlobals->interval_per_tick * 0.49f );	// never too early, where Source would take the nearest tick
	}
	float m_due;
	EHANDLE m_goal, m_script;
	Vector m_aim, m_desired, m_place, m_goalWay;				// m_posTarget, m_vecDesired, m_posDesired, m_vecGoal
	float m_force, m_speed, m_lastSeen, m_firstSeen, m_nextBurst, m_rest;
	Vector m_gun;												// m_angGun: x and y
	int m_puffs, m_rounds, m_shots;
};
// Its box is 192 x 192 x 96, but the original's engine moves anything that wide through the world as a cube of 64 at the box's corner
// (hull 2). The world matters more to something that flies than whom it can touch.
const Vector CGnChopper::MINS( -96, -96, 0 ), CGnChopper::MAXS( -32, -32, 64 );
LINK_ENTITY_TO_CLASS( monster_apache, CGnChopper );
LINK_ENTITY_TO_CLASS( monster_human_chopper, CGnChopper );
BEGIN_DATADESC( CGnChopper )
	DEFINE_FIELD( m_goal, FIELD_EHANDLE ),
	DEFINE_FIELD( m_script, FIELD_EHANDLE ),
	DEFINE_FIELD( m_aim, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_desired, FIELD_VECTOR ),
	DEFINE_FIELD( m_place, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_goalWay, FIELD_VECTOR ),
	DEFINE_FIELD( m_force, FIELD_FLOAT ),
	DEFINE_FIELD( m_speed, FIELD_FLOAT ),
	DEFINE_FIELD( m_lastSeen, FIELD_TIME ),
	DEFINE_FIELD( m_firstSeen, FIELD_TIME ),
	DEFINE_FIELD( m_nextBurst, FIELD_TIME ),
	DEFINE_FIELD( m_rest, FIELD_FLOAT ),
	DEFINE_FIELD( m_due, FIELD_TIME ),
	DEFINE_FIELD( m_gun, FIELD_VECTOR ),
	DEFINE_FIELD( m_puffs, FIELD_INTEGER ),
	DEFINE_FIELD( m_rounds, FIELD_INTEGER ),
	DEFINE_FIELD( m_shots, FIELD_INTEGER ),
	DEFINE_FIELD( m_wet, FIELD_INTEGER ),
END_DATADESC()

// Look( 4092 ) and BestVisibleEnemy: whom it dislikes most, then the nearest
CBaseEntity *CGnChopper::Look()
{
	CBaseEntity *best = NULL;
	int relation = GN_INDIFFERENT, nearest = 8192;
	const Vector here = GetAbsOrigin();
	CBaseEntity *all[128];
	const Vector reach( 4092, 4092, 4092 );
	const int count = IsPrisoner() ? 0 : UTIL_EntitiesInBox( all, ARRAYSIZE( all ), here - reach, here + reach, FL_CLIENT | FL_NPC );
	for ( int i = 0; i < count; i++ )
	{
		CBaseEntity *other = all[i];
		CGnMonster *monster = dynamic_cast<CGnMonster *>( other );
		const int now = GN_Relation( this, other );
		if ( other == this || !other->IsAlive() || other->GetFlags() & FL_NOTARGET || ( monster && monster->IsPrisoner() ) || now < relation || now <= GN_INDIFFERENT
			|| !FInViewCone( other ) || !FVisible( other ) )
			continue;
		const int distance = ( other->GetAbsOrigin() - here ).Length();
		if ( now == relation && distance > nearest )
			continue;
		best = other;
		relation = now;
		nearest = distance;
	}
	return best;
}

void CGnChopper::Head( CBaseEntity *goal )
{
	m_goal = goal;
	if ( !goal )
		return;
	m_place = goal->GetAbsOrigin();
	Aim( goal->GetAbsAngles(), &m_goalWay );					// those of the map's text, in the original's reckoning
}

float CGnChopper::Turn( int controller, float value )			// SetBoneController: 256 steps
{
	static const float range[2][2] = { { -90, 90 }, { -10, 55 } };
	const float from = range[controller][0], size = range[controller][1] - from;
	const int step = clamp( (int)( ( value - from ) * 255 / size ), 0, 255 );
	value = from + step * size / 255;
	SetPoseParameter( controller ? "controller1" : "controller0", value );
	return value;
}

void CGnChopper::Hunt()
{
	StudioFrameAdvance();
	Again( 0.1f );
	const Vector here = GetAbsOrigin();
	if ( m_puffs > 0 || random->RandomInt( 0, 99 ) > m_iHealth )	// ShowDamage
		GN_Smoke( here - Vector( 0, 0, 32 ), ( random->RandomInt( 0, 9 ) + 10 ) * 0.1f, 12 );
	if ( m_puffs > 0 )
		m_puffs--;

	// A script that takes hold of it becomes its goal and is left at once, as it is where the chopper is: so it leads to the first corner
	if ( m_hCine != m_script )
	{
		m_script = m_hCine.Get();
		if ( m_hCine )
			m_goal = m_hCine.Get();
	}
	if ( !m_goal && m_target != NULL_STRING )
		Head( gEntList.FindEntityByName( NULL, m_target ) );

	CBaseEntity *enemy = Look();
	if ( m_speed < 600 )										// generic speed up
		m_speed += 10;
	if ( enemy )
	{
		if ( m_lastSeen < gpGlobals->curtime - 5 )
			m_firstSeen = gpGlobals->curtime;
		m_lastSeen = gpGlobals->curtime;
		CGnMonster *monster = dynamic_cast<CGnMonster *>( enemy );
		m_aim = monster ? monster->Core() : enemy->WorldSpaceCenter();
	}

	float length = ( here - m_place ).Length();
	if ( !m_goal )
		m_place = here;											// sic: how far it was from the last one still counts below
	else if ( length < 128 )
	{
		Head( gEntList.FindEntityByName( NULL, m_goal->m_target ) );
		if ( m_goal )
			length = ( here - m_place ).Length();
	}
	if ( length <= 250 )
		m_desired = m_goalWay;
	else if ( m_lastSeen + 90 > gpGlobals->curtime && DotProduct( Way( here, m_aim ), Way( here, m_place ) ) > 0.25f )
		m_desired = Way( here, m_aim );
	else
		m_desired = Way( here, m_place );
	Fly();

	if ( !m_rounds )
		StartBurst();
	else if ( m_nextBurst <= gpGlobals->curtime && m_lastSeen + 1 > gpGlobals->curtime && m_firstSeen + 2 < gpGlobals->curtime && Fire() )
		m_speed = MIN( m_speed, 150 );							// slow down if we're firing
}

void CGnChopper::Fly()											// Flight
{
	QAngle angles = Other( GetLocalAngles() ), spin = Other( GetLocalAngularVelocity() );
	angles.x = AngleNormalize( angles.x );
	angles.z = AngleNormalize( angles.z );
	Vector velocity = GetAbsVelocity(), forward, right, up;
	const QAngle tilt( 8, 0, 0 );								// tilt model 8 degrees

	// estimate where I'll be facing
	Aim( angles + spin * 2 + tilt, NULL, &right );
	if ( DotProduct( m_desired, right ) < 0 )
	{
		if ( spin.y < 60 )
			spin.y += 8;
	}
	else if ( spin.y > -60 )
		spin.y -= 8;
	spin.y *= 0.98f;

	// estimate where I'll be in two seconds
	Aim( angles + spin + tilt, NULL, NULL, &up );
	const Vector later = GetAbsOrigin() + velocity * 2 + up * ( m_force * 20 ) - Vector( 0, 0, 384 * 2 );

	Aim( angles + tilt, &forward, &right, &up );
	velocity += up * m_force;									// add immediate force
	velocity.z -= 38.4f;										// add gravity: 32ft/sec
	float speed = velocity.Length();
	if ( forward.x * velocity.x + forward.y * velocity.y < 0 )
		speed = -speed;
	const float ahead = DotProduct( m_place - later, forward ), slip = -DotProduct( m_place - later, right );

	// fly sideways
	if ( slip > 0 )
		spin.z += angles.z > -30 && spin.z > -15 ? -4 : 2;
	else
		spin.z += angles.z < 30 && spin.z < 15 ? 4 : -2;

	for ( int i = 0; i < 3; i++ )								// sideways drag, general drag
		velocity[i] *= ( 1 - fabs( right[i] ) * 0.05f ) * 0.995f;

	// apply power to stay correct height
	if ( m_force < 80 && later.z < m_place.z )
		m_force += 12;
	else if ( m_force > 30 && later.z > m_place.z )
		m_force -= 8;

	// pitch forward or back to get to target
	const float pitch = angles.x + spin.x;
	if ( ahead > 0 && speed < m_speed && pitch > -40 )
		spin.x -= 12;											// lean forward
	else if ( ahead < 0 && speed > -50 && pitch < 20 )
		spin.x += 12;											// lean backward
	else if ( pitch > 0 )
		spin.x -= 4;
	else if ( pitch < 0 )
		spin.x += 4;

	SetAbsVelocity( velocity );
	SetLocalAngularVelocity( Other( spin ) );
	Sound( velocity );
}

void CGnChopper::Sound( const Vector &velocity )
{
	int pitch = 110;
	CBasePlayer *player = UTIL_GetLocalPlayer();
	if ( player )
	{
		pitch = 100 + DotProduct( velocity - player->GetAbsVelocity(), Way( GetAbsOrigin(), player->GetAbsOrigin() ) ) / 50;
		pitch = clamp( pitch == 100 ? 101 : pitch, 50, 250 );
	}
	CReliableBroadcastRecipientFilter all;
	EmitSound_t sound;
	sound.m_nChannel = CHAN_STATIC;
	sound.m_pSoundName = ROTOR;
	sound.m_flVolume = 1;
	sound.m_SoundLevel = ATTN_TO_SNDLVL( 0.3f );
	sound.m_nFlags = SND_CHANGE_PITCH | SND_CHANGE_VOL;			// this also starts it where it is not heard yet
	sound.m_nPitch = pitch;
	EmitSound( all, entindex(), sound );
}

bool CGnChopper::Fire()											// FireGun
{
	Vector forward, right, up, gun;
	QAngle angles;
	GetVectors( &forward, &right, &up );
	GetAttachment( 2, gun, angles );
	const Vector way = Way( gun, m_aim );
	VectorAngles( Vector( DotProduct( forward, way ), -DotProduct( right, way ), DotProduct( up, way ) ), angles );
	// Down is positive here, as in the original after the angles' sign was turned
	const float to[2] = { AngleNormalize( angles.x ), AngleNormalize( angles.y ) };

	// turn the gun at most 18 degrees a think; it fires only once it points at the target
	bool there = true;
	float now[2];
	for ( int i = 0; i < 2; i++ )
	{
		now[i] = clamp( to[i], m_gun[i] - 18, m_gun[i] + 18 );
		there &= now[i] == to[i];
	}
	m_gun.y = Turn( 0, now[1] );
	m_gun.x = Turn( 1, now[0] );
	if ( !there )
		return false;

	const float CONE = 0.06976f;								// VECTOR_CONE_8DEGREES
	GN_ShowShells( gun, way );
	GN_ShowBullet( this, gun, gun + GN_Spread( way, Vector( 0, -1, 0 ), Vector( 0, 0, 1 ), CONE ) * 2048, !( m_shots++ & 1 ) );
	const Vector dir = GN_Spread( way, right, up, CONE );
	trace_t tr;
	UTIL_TraceLine( gun, gun + dir * 8192, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction != 1 && tr.m_pEnt )
	{
		CTakeDamageInfo info( this, this, GN_Skill( "sk_9mmAR_bullet" ), DMG_BULLET );		// BULLET_PLAYER_9MM
		CalculateBulletDamageForce( &info, 0, dir, tr.endpos );
		ClearMultiDamage();
		tr.m_pEnt->DispatchTraceAttack( info, dir, &tr );
		ApplyMultiDamage();
		GN_ShowGunshot( tr );
	}
	m_rounds--;
	GN_Sound( this, CHAN_WEAPON, "weapons/hks2.wav" );
	return true;
}

void CGnChopper::Pieces( const Vector &at, const Vector &size, const Vector &velocity, int spread, int count, float time )	// TE_BREAKMODEL
{
	CPVSFilter all( at );
	te->BreakModel( all, 0, at, vec3_angle, size, velocity, modelinfo->GetModelIndex( PIECES ), spread, count, time, BREAK_METAL );
}

void CGnChopper::Fall()											// FallingThink
{
	StudioFrameAdvance();
	Again( 0.2f );
	QAngle spin = GetLocalAngularVelocity();
	spin.y = spin.y * 1.2f + 10;
	spin.z *= 1.05f;
	SetLocalAngularVelocity( spin );
	GN_Smoke( GetAbsOrigin() + RandomVector( -30, 30 ), 5, 10 );
	Pieces( WorldSpaceCenter(), Vector( 400, 400, 132 ), GetAbsVelocity(), 50, 4, 3 );
}

void CGnChopper::Crash()										// CrashTouch
{
	const Vector here = GetAbsOrigin(), middle = WorldSpaceCenter();
	m_lifeState = LIFE_DEAD;
	SetNextThink( gpGlobals->curtime + 0.1f );
	GN_Smoke( middle + Vector( 0, 0, 512 ), 25, 5 );
	GN_RadiusDamage( CTakeDamageInfo( this, this, 100, DMG_BLAST ), here, 250 );
	for ( int i = 0; i < 2; i++ )								// func_break_max_pieces: Source throws no more than 15 at once
		Pieces( middle + Vector( 0, 0, 64 ), Vector( 400, 400, 128 ), Vector( 0, 0, 200 ), 30, 15, 20 );
	const Vector fire = middle + Vector( 0, 0, 256 );
	CPVSFilter all( middle );
	te->Sprite( all, 0, &fire, modelinfo->GetModelIndex( "sprites/fexplo.vmt" ), 9, 255 );

	// the rotor flies off flat, then the wreckage
	CBaseEntity *blade = ThrowGib( "models/chopperblade.mdl", 2, 0 );
	blade->SetAbsAngles( GetAbsAngles() );
	blade->SetLocalAngularVelocity( QAngle( 0, blade->GetLocalAngularVelocity().y, 0 ) );
	static const int bodies[] = { 0, 0, 0, 0, 1, 2, 3, 4, 4, 4, 4, 5, 5, 5, 5 };
	for ( int i = 0; i < ARRAYSIZE( bodies ); i++ )
		ThrowGib( "models/choppergibs.mdl", 2, bodies[i], bodies[i] >= 1 && bodies[i] <= 3 );
	UTIL_EmitAmbientSound( 0, here, BOOM, 1, SNDLVL_NONE, 0, 120 );
}
