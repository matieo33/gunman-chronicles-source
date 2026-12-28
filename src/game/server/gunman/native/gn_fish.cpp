// monster_hatchetfish: CHatchetFish, hatchetfish.cpp of the original, made from Half-Life's leech. It thinks by its own rules, without Source's AI.
// Pitch is reckoned as in the original, where a positive one points up.
#include "cbase.h"
#include "ai_hull.h"
#include "npcevent.h"
#include "gn_level.h"
#include "gn_monster.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

class CGnFish : public CGnMonster
{
	DECLARE_CLASS( CGnFish, CGnMonster );
	DECLARE_DATADESC();
public:
	enum { AHEAD = 45, SPEED = 75, SPEED_UP = 80, SLOW_DOWN = 10, TURN = 90, SIDE = 10, SIGHT = 750 };	// HATCHETFISH_...
	virtual GnKind Kind() { return GN_ALIEN_PREY; }
	virtual int Relation( CBaseEntity *other ) { return other->IsPlayer() ? GN_DISLIKE : BaseClass::Relation( other ); }
	virtual Vector EyePosition() { return GetAbsOrigin(); }
	virtual void Precache()
	{
		static const char *const sounds[] = { "bite1", "bite2", "splash1", "splash2", "sight1", "sight2" };
		PrecacheModel( "models/hatchet.mdl" );
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( UTIL_VarArgs( "hatchet/hatchet_%s.wav", sounds[i] ) );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/hatchet.mdl", HULL_TINY_CENTERED );
		SetMoveType( MOVETYPE_FLY );
		AddFlag( FL_NPC | FL_SWIM );
		SetBloodColor( DONT_BLEED );
		m_iHealth = m_iMaxHealth = GN_Skill( "sk_hatchetfish_h" );
		m_takedamage = DAMAGE_YES;
		UTIL_SetSize( this, Vector( -1, -1, 0 ), Vector( 1, 1, 2 ) );	// it is really point-sized: with a lower one the water check fails
		const Vector mins( -8, -8, 0 ), maxs( 8, 8, 2 );
		CollisionProp()->SetSurroundingBoundsType( USE_SPECIFIED_BOUNDS, &mins, &maxs );
		SetViewOffset( vec3_origin );
		m_flFieldOfView = -0.5f;
		m_does = NOTHING;
		Do( SWIM );
		m_stateTime = gpGlobals->curtime + random->RandomFloat( 1, 5 );
		SetNextThink( gpGlobals->curtime + random->RandomFloat( 0.1f, 0.5f ) );
	}
	virtual void Think()
	{
		if ( m_lifeState == LIFE_ALIVE )
			Swim();
		else if ( !IsMarkedForDeletion() )
			Sink();
	}
	virtual void Touch( CBaseEntity *other )					// if the client is pushing me, give me some base velocity
	{
		if ( !other->IsPlayer() || other->GetTouchTrace().m_pEnt != this )
			return;
		SetBaseVelocity( other->GetAbsVelocity() * 2 );
		AddFlag( FL_BASEVELOCITY );
	}
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		if ( m_takedamage == DAMAGE_NO || m_lifeState != LIFE_ALIVE )
			return 0;
		Vector away = vec3_origin;								// nudge the fish away from the damage
		if ( info.GetInflictor() )
			away = GetAbsOrigin() - GN_PevOrigin( info.GetInflictor() );
		VectorNormalize( away );
		SetAbsVelocity( away * 25 );
		m_iHealth -= info.GetDamage();
		if ( m_iHealth <= 0 )
			Die();
		return 1;
	}
	virtual void HandleAnimEvent( animevent_t *event )
	{
		if ( event->event != BITE )
		{
			if ( event->event != FLOP )
				BaseClass::HandleAnimEvent( event );
			return;
		}
		if ( m_foe )
		{
			Vector to = m_foe->GetAbsOrigin() - GetAbsOrigin(), face = Ahead();
			to.z = face.z = 0;
			VectorNormalize( to );
			VectorNormalize( face );
			if ( DotProduct( to, face ) > 0.9f )
				m_foe->TakeDamage( CTakeDamageInfo( this, this, GN_Skill( "sk_hatchetfish_d" ), DMG_SLASH ) );
		}
		m_stateTime -= 2;
	}

private:
	enum { BITE = 1, FLOP };									// events
	enum { NOTHING, SWIM, LEFT, RIGHT, ATTACK, TWITCH, DEATH, DEATH_END };	// the activities
	void Do( int what )											// SetActivity
	{
		static const char *const names[] = { "", "swim", "turnleft", "turnright", "attack", "hover", "death", "death_end" };
		m_does = what;
		const int sequence = LookupSequence( what == SWIM && random->RandomInt( 0, 1 ) ? "swim2" : names[what] );
		if ( sequence != GetSequence() || !SequenceLoops() )
			SetCycle( 0 );
		SetSequence( sequence );
		ResetSequenceInfo();
	}
	Vector Ahead()
	{
		Vector forward;
		AngleVectors( GetLocalAngles(), &forward );
		return forward;
	}
	bool InWater() { return Wet( GetAbsOrigin().z + 1 ); }
	bool Wet( float z )
	{
		const int contents = GN_Contents( Vector( GetAbsOrigin().x, GetAbsOrigin().y, z ) );
		return contents <= -3 && contents >= -5;				// CONTENTS_WATER, SLIME, LAVA
	}
	float Way( const Vector &way )								// how much of it is free
	{
		trace_t tr;
		UTIL_TraceLine( GetAbsOrigin(), GetAbsOrigin() + way, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
		m_met = tr.m_pEnt;
		m_stuck = tr.startsolid;
		return tr.fraction;
	}
	void MeasureWater();
	void ChangeMind();
	float Obstacle( CBaseEntity *target );
	void Swim();
	void Move();
	void Die();
	void Sink();
	EHANDLE m_foe;
	CBaseEntity *m_met;
	bool m_stuck, m_blocked, m_bites;
	int m_does;
	float m_turning, m_steer, m_speed, m_accelerate, m_obstacle, m_top, m_bottom, m_height;
	float m_waterTime, m_sideTime, m_zTime, m_stateTime;
	Vector m_was;												// pev->oldorigin
};
LINK_ENTITY_TO_CLASS( monster_hatchetfish, CGnFish );
BEGIN_DATADESC( CGnFish )
	DEFINE_FIELD( m_foe, FIELD_EHANDLE ),
	DEFINE_FIELD( m_blocked, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_bites, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_does, FIELD_INTEGER ),
	DEFINE_FIELD( m_turning, FIELD_FLOAT ),
	DEFINE_FIELD( m_steer, FIELD_FLOAT ),
	DEFINE_FIELD( m_speed, FIELD_FLOAT ),
	DEFINE_FIELD( m_accelerate, FIELD_FLOAT ),
	DEFINE_FIELD( m_obstacle, FIELD_FLOAT ),
	DEFINE_FIELD( m_top, FIELD_FLOAT ),
	DEFINE_FIELD( m_bottom, FIELD_FLOAT ),
	DEFINE_FIELD( m_height, FIELD_FLOAT ),
	DEFINE_FIELD( m_waterTime, FIELD_TIME ),
	DEFINE_FIELD( m_sideTime, FIELD_TIME ),
	DEFINE_FIELD( m_zTime, FIELD_TIME ),
	DEFINE_FIELD( m_stateTime, FIELD_TIME ),
	DEFINE_FIELD( m_was, FIELD_POSITION_VECTOR ),
END_DATADESC()

void CGnFish::MeasureWater()									// RecalculateWaterlevel
{
	const float here = GetAbsOrigin().z;
	const float down = Way( Vector( 0, 0, -400 ) );
	m_bottom = here - 400 * down + ( down != 1 ? 1 : 0 );
	float low = here, high = here + 400;						// UTIL_WaterLevel
	if ( !Wet( low ) )
		high = low;
	else if ( Wet( high ) )
		low = high;
	while ( high - low > 1 )
	{
		const float middle = ( low + high ) / 2;
		( Wet( middle ) ? low : high ) = middle;
	}
	m_top = ( low + high ) / 2 - 1;

	const float bottom = m_bottom * 0.8f + m_top * 0.2f;		// chop off 20% of the outside range
	m_top = m_bottom * 0.2f + m_top * 0.8f;
	m_bottom = bottom;
	m_height = random->RandomFloat( m_bottom, m_top );
	m_waterTime = gpGlobals->curtime + random->RandomFloat( 5, 7 );
}

void CGnFish::ChangeMind()										// SwitchLeechState
{
	m_stateTime = gpGlobals->curtime + random->RandomFloat( 3, 6 );
	if ( m_foe )
	{
		m_foe = NULL;
		m_sideTime = 0;											// we may be up against the player, so redo the side checks
		return;
	}
	CBaseEntity *enemy = BestInSight( SIGHT );
	if ( enemy && enemy->GetWaterLevel() )
	{
		m_foe = enemy;
		m_stateTime = gpGlobals->curtime + random->RandomFloat( 18, 25 );
	}
}

float CGnFish::Obstacle( CBaseEntity *target )					// ObstacleDistance
{
	Vector forward, right;
	AngleVectors( GetLocalAngles(), &forward, &right, NULL );
	float free = Way( forward * AHEAD );
	if ( m_stuck )
		m_speed = SPEED * -0.5f;
	if ( free != 1 && ( !target || m_met != target || fabs( m_height - GetAbsOrigin().z ) > 10 ) )
		return free;
	if ( m_sideTime >= gpGlobals->curtime )
		return 1;
	for ( int side = 2 * SIDE; side >= -2 * SIDE; side -= 4 * SIDE )	// extra wide checks
		if ( ( free = Way( right * side + forward * AHEAD ) ) != 1 )
			return free;
	m_sideTime = gpGlobals->curtime + random->RandomFloat( 0.5f, 1 );
	return 1;
}

void CGnFish::Swim()											// SwimThink
{
	if ( !GN_InPlayersPVS( this ) )
	{
		SetNextThink( gpGlobals->curtime + random->RandomFloat( 1, 1.5f ) );
		SetAbsVelocity( vec3_origin );
		return;
	}
	SetNextThink( gpGlobals->curtime + 0.1f );
	float speed = SPEED, yaw = 0;
	if ( m_waterTime < gpGlobals->curtime )
		MeasureWater();
	if ( m_stateTime < gpGlobals->curtime )
		ChangeMind();
	m_bites = false;
	const Vector here = GetAbsOrigin();
	CBaseEntity *target = m_foe;
	if ( target )
	{
		m_height = clamp( target->EyePosition().z - 5, m_bottom, MAX( m_bottom, m_top ) );	// chase the enemy's eyes, in viable water
		Vector to = GN_PevOrigin( target ) - here;
		to.z = target->EyePosition().z - here.z;
		m_bites = to.Length() < 40;
		yaw = AngleNormalize( UTIL_VecToYaw( to ) - GetLocalAngles().y );
		if ( fabs( yaw ) > TURN * 0.75f )
			yaw = clamp( yaw, TURN * -0.75f, TURN * 0.75f );
		else
			speed *= 2;
	}
	else
	{
		if ( m_zTime < gpGlobals->curtime )
		{
			m_height = 0.5f * m_height + 0.5f * random->RandomFloat( m_bottom, m_top );
			m_zTime = gpGlobals->curtime + random->RandomFloat( 1, 4 );
		}
		if ( random->RandomInt( 0, 100 ) < 10 )
			yaw = random->RandomInt( -30, 30 );
		if ( ( here - m_was ).Length() < 1 )					// something must be blocking it, so try to turn
			m_sideTime = 0;
	}
	m_obstacle = MAX( Obstacle( target ), 0.1f );
	m_was = here;

	Vector forward, right;
	AngleVectors( GetLocalAngles(), &forward, &right, NULL );
	m_blocked = m_obstacle != 1;
	if ( !m_blocked )
	{
		m_turning = 0;
		m_speed = UTIL_Approach( speed, m_speed, SPEED_UP * 0.1f );
	}
	else
	{
		m_obstacle = 1 / m_obstacle;
		if ( !m_turning )										// turn left, right or random depending on clearance ratio
		{
			const float clear = Way( right * SIDE + forward * AHEAD ) - Way( right * -SIDE + forward * AHEAD );
			m_turning = clear > 0.1f || ( clear > -0.1f && random->RandomInt( 0, 100 ) < 50 ) ? -TURN : TURN;
		}
		m_speed = UTIL_Approach( SPEED * -0.5f, m_speed, SLOW_DOWN * 0.1f * m_obstacle );
	}
	SetAbsVelocity( forward * m_speed );
	m_steer = m_turning + yaw;
	Move();
}

void CGnFish::Move()											// UpdateMotion
{
	const float flaps = clamp( (float)fabs( ( m_speed - m_accelerate ) / 10 ) + 1, 0.5f, 1.9f );
	m_accelerate = m_accelerate * 0.8f + m_speed * 0.2f;
	QAngle angles = GetLocalAngles(), spin = GetLocalAngularVelocity();
	spin.y = m_blocked ? m_steer * m_obstacle : m_steer;
	int does = spin.y > 150 ? LEFT : spin.y < -150 ? RIGHT : SWIM;

	const float rise = m_height - GetAbsOrigin().z;				// lean
	angles.x = -UTIL_Approach( rise < -10 ? -30 : rise > 10 ? 30 : 0, -AngleNormalize( angles.x ), 6 );
	spin.z = -( AngleNormalize( angles.z ) + spin.y * 0.25f );	// bank
	if ( m_foe && m_bites )
		does = ATTACK;

	float rate = flaps;
	if ( !InWater() )
	{
		SetMoveType( MOVETYPE_FLYGRAVITY );
		does = TWITCH;
		SetAbsVelocity( vec3_origin );
		angles.x = angles.z = 0;								// the animation would intersect the floor
		rate = MAX( rate, 1.0f );
	}
	else if ( GetMoveType() == MOVETYPE_FLYGRAVITY )
	{
		SetMoveType( MOVETYPE_FLY );
		SetGroundEntity( NULL );
		MeasureWater();
		m_waterTime = gpGlobals->curtime + 2;					// again soon, water may be rising
	}
	SetLocalAngles( angles );
	SetLocalAngularVelocity( spin );
	if ( does != m_does )
	{
		Do( does );
		rate = 1;												// ResetSequenceInfo
	}
	SetPlaybackRate( rate );
	StudioFrameAdvance();
	DispatchAnimEvents( this );
}

void CGnFish::Die()												// Killed
{
	if ( GetOwnerEntity() )
		GetOwnerEntity()->DeathNotice( this );
	m_lifeState = LIFE_DYING;
	const bool wet = InWater();
	if ( wet )
	{
		SetLocalAngles( QAngle( 0, GetLocalAngles().y, 0 ) );
		SetAbsOrigin( GetAbsOrigin() + Vector( 0, 0, 1 ) );
		SetLocalAngularVelocity( QAngle( 0, random->RandomInt( 0, 99 ) < 70 ? random->RandomInt( -720, 720 ) : 0, 0 ) );
		SetGravity( 0.02f );
		SetGroundEntity( NULL );
	}
	Do( wet ? DEATH : DEATH_END );
	AddSolidFlags( FSOLID_NOT_SOLID );
	SetMoveType( MOVETYPE_FLYGRAVITY );
	m_takedamage = DAMAGE_NO;
	SetNextThink( gpGlobals->curtime + 0.1f );
}

void CGnFish::Sink()											// DeadThink
{
	if ( IsSequenceFinished() )
	{
		if ( m_does == DEATH_END )
		{
			m_lifeState = LIFE_DEAD;
			SetPlaybackRate( 0 );
			SetNextThink( TICK_NEVER_THINK );
			return;
		}
		if ( GetFlags() & FL_ONGROUND )
			Do( DEATH_END );
	}
	StudioFrameAdvance();
	SetNextThink( gpGlobals->curtime + 0.1f );
	const Vector velocity = GetAbsVelocity();					// apply damage velocity, but keep out of the walls
	if ( ( velocity.x || velocity.y ) && Way( velocity * 0.5f ) != 1 )
		SetAbsVelocity( Vector( 0, 0, velocity.z ) );
}
