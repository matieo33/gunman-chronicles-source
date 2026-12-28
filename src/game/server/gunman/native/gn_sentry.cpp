// monster_sentry: CSentry and the parts of CBaseTurret that it uses, turret.cpp of the original. It stands still and thinks by its own
// rules, without Source's AI. Its angles are reckoned as in the original, where a positive pitch lifts the gun.
#include "cbase.h"
#include "ai_hull.h"
#include "func_break.h"
#include "gn_bandit.h"
#include "gn_explosive.h"
#include "gn_gauss.h"
#include "gn_monster.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

class CGnSentry : public CGnMonster
{
	DECLARE_CLASS( CGnSentry, CGnMonster );
	DECLARE_DATADESC();
public:
	enum { AUTOACTIVATE = 32, START_INACTIVE = 64, RANGE = 2400, TURN_RATE = 90, MIN_PITCH = -60 };
	enum { NONE, FIRE, SPIN, DEPLOY, RETIRE, DIE };				// the sequences

	virtual GnKind Kind() { return m_on || m_auto ? GN_MACHINE : GN_NONE; }
	virtual Vector EyePosition() { return GetAbsOrigin() + Vector( 0, 0, 48 ); }
	virtual void Precache()
	{
		PrecacheModel( "models/sentry.mdl" );
		PrecacheSound( "sentry/sentry_fire.wav" );
		PrecacheSound( "sentry/sentry_die.wav" );
		GN_PrecacheExplosion();
		GN_PrecacheBullets();
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/sentry.mdl", HULL_LARGE_CENTERED );
		SetMoveType( MOVETYPE_FLY );
		AddFlag( FL_NPC );
		UTIL_SetSize( this, Vector( -32, -32, 0 ), Vector( 32, 32, 64 ) );
		m_takedamage = DAMAGE_YES;
		m_iHealth = m_iMaxHealth = 1000;
		SetBloodColor( DONT_BLEED );
		SetViewOffset( Vector( 0, 0, 48 ) );
		m_flFieldOfView = -1;
		m_auto = HasSpawnFlags( AUTOACTIVATE ) && !HasSpawnFlags( START_INACTIVE );
		SetSequence( 0 );
		ResetSequenceInfo();
		Center();
		SetThink( &CGnSentry::Begin );
		SetNextThink( gpGlobals->curtime + 0.3f );
	}
	virtual void Think() { CBaseEntity::Think(); }				// not that of Source's NPCs
	virtual void Touch( CBaseEntity * ) {}						// SentryTouch: hurts itself with 0
	virtual int OnTakeDamage( const CTakeDamageInfo &info );
	virtual void TraceAttack( const CTakeDamageInfo &info, const Vector &, trace_t *, CDmgAccumulator * ) { AddMultiDamage( info, this ); }
	void InputToggle( inputdata_t &data ) { Switch( !m_on, data.pActivator ); }	// TurretUse
	void InputTurnOn( inputdata_t &data ) { Switch( true, data.pActivator ); }
	void InputTurnOff( inputdata_t &data ) { Switch( false, data.pActivator ); }

protected:
	void Center()
	{
		GN_SetController( this, 0, 0 );
		GN_SetController( this, 1, 0 );
	}
	void Switch( bool on, CBaseEntity *by );
	void Animate( int sequence );
	virtual bool Move();
	bool Sees( CBaseEntity *enemy );
	virtual void Shoot( const Vector &from, const Vector &dir );
	void Fire( const Vector &from, const Vector &dir, float damage );
	void Fall();
	void Begin();
	void AutoSearch();
	void Deploy();
	void Search();
	void Active();
	void Retire();
	void Die();

	EHANDLE m_foe;
	bool m_on, m_auto, m_spins, m_unused, m_dead;				// m_iOn, m_iAutoStart, m_iSpin, SetUse( NULL )
	float m_startYaw, m_turnRate, m_lastSight, m_died;
	Vector m_now, m_goal;										// m_vecCurAngles, m_vecGoalAngles: x and y
	COutputEvent m_onDeploy, m_onRetire, m_onDeath;				// its target, used on, off and on again
};
LINK_ENTITY_TO_CLASS( monster_sentry, CGnSentry );
BEGIN_DATADESC( CGnSentry )
	DEFINE_FIELD( m_foe, FIELD_EHANDLE ),
	DEFINE_FIELD( m_on, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_auto, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_spins, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_unused, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_dead, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_startYaw, FIELD_FLOAT ),
	DEFINE_FIELD( m_turnRate, FIELD_FLOAT ),
	DEFINE_FIELD( m_lastSight, FIELD_TIME ),
	DEFINE_FIELD( m_died, FIELD_TIME ),
	DEFINE_FIELD( m_now, FIELD_VECTOR ),
	DEFINE_FIELD( m_goal, FIELD_VECTOR ),
	DEFINE_THINKFUNC( Begin ),
	DEFINE_THINKFUNC( AutoSearch ),
	DEFINE_THINKFUNC( Deploy ),
	DEFINE_THINKFUNC( Search ),
	DEFINE_THINKFUNC( Active ),
	DEFINE_THINKFUNC( Retire ),
	DEFINE_THINKFUNC( Die ),
	DEFINE_OUTPUT( m_onDeploy, "OnDeploy" ),
	DEFINE_OUTPUT( m_onRetire, "OnRetire" ),
	DEFINE_OUTPUT( m_onDeath, "OnSentryDeath" ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Toggle", InputToggle ),
	DEFINE_INPUTFUNC( FIELD_VOID, "TurnOn", InputTurnOn ),
	DEFINE_INPUTFUNC( FIELD_VOID, "TurnOff", InputTurnOff ),
END_DATADESC()

static const float LONG = 1e6f;									// m_flMaxWait: it never gives up

void CGnSentry::Switch( bool on, CBaseEntity * )
{
	if ( on == m_on || m_unused )
		return;
	if ( m_on )
	{
		m_foe = NULL;
		m_auto = false;											// switching off a turret disables autostart
		SetThink( &CGnSentry::Retire );
		SetNextThink( gpGlobals->curtime + 0.1f );
		return;
	}
	m_auto |= HasSpawnFlags( AUTOACTIVATE );
	SetThink( &CGnSentry::Deploy );
	SetNextThink( gpGlobals->curtime + 0.1f );
}

void CGnSentry::Begin()											// Initialize
{
	m_on = m_spins = false;
	Center();
	m_startYaw = GetAbsAngles().y;
	m_goal.x = 0;
	if ( !m_auto )
	{
		SetThink( NULL );
		return;
	}
	m_lastSight = gpGlobals->curtime + LONG;
	SetThink( &CGnSentry::AutoSearch );
	SetNextThink( gpGlobals->curtime + 0.1f );
}

void CGnSentry::Animate( int sequence )							// SetTurretAnim
{
	const int now = GetSequence();
	if ( now == sequence )
		return;
	if ( ( sequence != FIRE && sequence != SPIN ) || ( now != FIRE && now != SPIN ) )
		SetCycle( 0 );
	SetSequence( sequence );
	ResetSequenceInfo();
	if ( sequence == RETIRE )
	{
		SetCycle( 1 );
		SetPlaybackRate( -1 );
	}
}

void CGnSentry::AutoSearch()
{
	StudioFrameAdvance();
	SetNextThink( gpGlobals->curtime + 0.3f );
	if ( m_foe && !m_foe->IsAlive() )
		m_foe = NULL;
	if ( !m_foe )
		m_foe = BestInSight( RANGE );
	if ( m_foe )
		SetThink( &CGnSentry::Deploy );
}

void CGnSentry::Deploy()
{
	StudioFrameAdvance();
	m_on = true;
	m_onDeploy.FireOutput( this, this );
	UTIL_SetSize( this, Vector( -32, -32, -64 ), Vector( 32, 32, 64 ) );
	m_now.x = 0;
	m_now.y = anglemod( GetAbsAngles().y );
	Animate( SPIN );
	SetPlaybackRate( 0 );
	m_lastSight = gpGlobals->curtime + LONG;
	SetThink( &CGnSentry::Search );
	SetNextThink( gpGlobals->curtime + 0.1f );
}

void CGnSentry::Search()
{
	Animate( SPIN );
	StudioFrameAdvance();
	SetNextThink( gpGlobals->curtime + 0.1f );
	if ( m_foe && !m_foe->IsAlive() )
		m_foe = NULL;
	if ( !m_foe )
		m_foe = BestInSight( RANGE );
	if ( m_foe )
	{
		m_lastSight = 0;
		SetThink( &CGnSentry::Active );
		return;
	}
	if ( gpGlobals->curtime > m_lastSight )
	{
		m_lastSight = 0;
		SetThink( &CGnSentry::Retire );
	}
	Move();
}

bool CGnSentry::Sees( CBaseEntity *enemy )						// FBoxVisible: one of five places in his box
{
	if ( ( GetWaterLevel() != 3 && enemy->GetWaterLevel() == 3 ) || ( GetWaterLevel() == 3 && enemy->GetWaterLevel() == 0 ) )
		return false;
	const Vector mins = enemy->WorldAlignMins(), maxs = enemy->WorldAlignMaxs();
	for ( int i = 0; i < 5; i++ )
	{
		const Vector at = enemy->GetAbsOrigin() + Vector( random->RandomFloat( mins.x, maxs.x ), random->RandomFloat( mins.y, maxs.y ), random->RandomFloat( mins.z, maxs.z ) );
		trace_t tr;
		UTIL_TraceLine( EyePosition(), at, MASK_SOLID_BRUSHONLY & ~CONTENTS_WINDOW, this, COLLISION_GROUP_NONE, &tr );
		if ( tr.fraction == 1 )
			return true;
	}
	return false;
}

void CGnSentry::Active()
{
	const float time = gpGlobals->curtime;
	SetNextThink( time + 0.1f );
	StudioFrameAdvance();
	bool lost = !m_on || !m_foe;
	if ( !lost && !m_foe->IsAlive() )
	{
		if ( !m_lastSight )
			m_lastSight = time + 0.5f;							// goes on firing until then
		else
			lost = time > m_lastSight;
	}
	const Vector eyes = EyePosition(), middle = lost ? eyes : GN_BodyOf( m_foe );
	Vector way = middle - eyes;
	const float distance = VectorNormalize( way );
	bool seen = !lost && Sees( m_foe );
	if ( !lost && ( !seen || distance > RANGE ) )
	{
		seen = false;
		if ( !m_lastSight )
			m_lastSight = time + 0.5f;
		else
			lost = time > m_lastSight;
	}
	if ( lost )
	{
		m_foe = NULL;
		m_lastSight = time + LONG;
		SetThink( &CGnSentry::Search );
		return;
	}

	Vector forward, gun;
	QAngle angles;
	AngleVectors( QAngle( -m_now.x, m_now.y, 0 ), &forward );
	bool fired = false;
	if ( m_spins && DotProduct( way, forward ) > 0.5f )
	{
		GetAttachment( random->RandomInt( 0, 99 ) < 50 ? 1 : 2, gun, angles );
		const Vector place = GN_BodyOf( m_foe ) - Vector( 0, 0, 16 );		// m_vecEnemyLKP
		Vector to = place - gun;
		VectorNormalize( to );
		fired = DotProduct( to, forward ) > 0.95f;
		if ( fired )
			Shoot( gun, GN_ShootAt( m_foe, place + ( m_foe->IsPlayer() ? m_foe->GetAbsOrigin() - m_foe->WorldSpaceCenter() : vec3_origin ), gun ) );
	}
	Animate( fired ? FIRE : SPIN );
	if ( seen )
	{
		VectorAngles( way, angles );
		m_goal.y = angles.y < 0 ? angles.y + 360 : angles.y;
		m_goal.x = clamp( -AngleNormalize( angles.x ), (float)MIN_PITCH, 90.0f );
	}
	m_spins = true;
	Move();
}

void CGnSentry::Shoot( const Vector &from, const Vector &dir )
{
	Fire( from, dir, GN_Skill( "sk_9mmAR_bullet" ) );			// BULLET_PLAYER_MP5
	GN_Sound( this, CHAN_WEAPON, "sentry/sentry_fire.wav", 1, 0 );
}

void CGnSentry::Fire( const Vector &from, const Vector &dir, float damage )
{
	GN_ShowBullet( this, from, from + dir * 2048, true, false );
	trace_t tr;
	UTIL_TraceLine( from, from + dir * RANGE, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction != 1 && tr.m_pEnt )
	{
		CTakeDamageInfo info( this, this, damage, DMG_BULLET );
		CalculateBulletDamageForce( &info, 0, dir, tr.endpos );
		ClearMultiDamage();
		tr.m_pEnt->DispatchTraceAttack( info, dir, &tr );
		ApplyMultiDamage();
	}
}

bool CGnSentry::Move()											// MoveTurret
{
	bool moved = false;
	if ( m_now.x != m_goal.x )
	{
		const float step = 0.1f * m_turnRate;
		m_now.x = m_goal.x > m_now.x ? MIN( m_now.x + step, m_goal.x ) : MAX( m_now.x - step, m_goal.x );
		GN_SetController( this, 1, -m_now.x );
		moved = true;
	}
	if ( m_now.y != m_goal.y )
	{
		float way = m_goal.y > m_now.y ? 1 : -1, distance = fabs( m_goal.y - m_now.y );
		if ( distance > 180 )
		{
			distance = 360 - distance;
			way = -way;
		}
		if ( distance > 30 )
		{
			if ( m_turnRate < TURN_RATE * 10 )
				m_turnRate += TURN_RATE;
		}
		else
			m_turnRate += m_turnRate > 45 ? -TURN_RATE : TURN_RATE;
		m_now.y += 0.1f * m_turnRate * way;
		if ( m_now.y < 0 )
			m_now.y += 360;
		else if ( m_now.y >= 360 )
			m_now.y -= 360;
		if ( distance < 0.05f * TURN_RATE )
			m_now.y = m_goal.y;
		GN_SetController( this, 0, m_now.y - GetAbsAngles().y );
		moved = true;
	}
	if ( !moved )
		m_turnRate = TURN_RATE;
	return moved;
}

void CGnSentry::Retire()
{
	m_goal.x = 0;
	m_goal.y = m_startYaw;
	SetNextThink( gpGlobals->curtime + 0.1f );
	StudioFrameAdvance();
	if ( Move() )
		Animate( SPIN );
	else if ( m_spins )
		m_spins = false;
	else if ( GetSequence() != RETIRE )
	{
		Animate( RETIRE );
		m_onRetire.FireOutput( this, this );
	}
	else if ( IsSequenceFinished() )
	{
		m_on = false;
		m_lastSight = 0;
		Animate( NONE );
		if ( m_auto )
		{
			SetThink( &CGnSentry::AutoSearch );
			SetNextThink( gpGlobals->curtime + 0.1f );
		}
		else
			SetThink( NULL );
	}
}

int CGnSentry::OnTakeDamage( const CTakeDamageInfo &info )
{
	CBaseEntity *by = info.GetInflictor();
	if ( m_takedamage == DAMAGE_NO || !by || ( !FClassnameIs( by, "vehicle_tank_rocket" ) && !FClassnameIs( by, "vehicle_tank_shell" ) ) )
		return 0;												// only the tank's guns hurt it
	if ( !m_on )
	{
		m_unused = true;
		SetThink( &CGnSentry::Deploy );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	m_iHealth -= info.GetDamage();
	if ( m_iHealth > 0 )
		return 1;
	Fall();
	return 0;
}

void CGnSentry::Fall()
{
	m_iHealth = 0;
	m_takedamage = DAMAGE_NO;
	m_died = gpGlobals->curtime;
	RemoveFlag( FL_NPC );
	m_unused = true;
	m_onDeath.FireOutput( this, this );
	SetThink( &CGnSentry::Die );
	SetNextThink( gpGlobals->curtime + 0.1f );
}

void CGnSentry::Die()											// SentryDeath
{
	StudioFrameAdvance();
	SetNextThink( gpGlobals->curtime + 0.1f );
	if ( !m_dead )
	{
		m_dead = true;
		m_lifeState = LIFE_DEAD;
		GN_Sound( this, CHAN_BODY, "sentry/sentry_die.wav" );
		Center();
		Animate( DIE );
		AddSolidFlags( FSOLID_NOT_SOLID );
		SetAbsAngles( QAngle( 0, anglemod( GetAbsAngles().y + random->RandomInt( 0, 2 ) * 120 ), 0 ) );
	}
	Vector at;
	QAngle angles;
	GetAttachment( 2, at, angles );
	if ( m_died + random->RandomFloat( 0, 2 ) > gpGlobals->curtime )
		GN_Smoke( at + Vector( random->RandomFloat( -16, 16 ), random->RandomFloat( -16, 16 ), -32 ), 1.5f, 8 );
	if ( m_died + random->RandomFloat( 0, 8 ) > gpGlobals->curtime )
		GN_Sparks( at );
	if ( IsSequenceFinished() && m_died + 5 < gpGlobals->curtime )
	{
		SetPlaybackRate( 0 );
		SetThink( NULL );
	}
}

//-----------------------------------------------------------------------------
// monster_sentry_mini: CSentryMini. Everything hurts it, and it only turns to its sides
//-----------------------------------------------------------------------------
class CGnSentryMini : public CGnSentry
{
	DECLARE_CLASS( CGnSentryMini, CGnSentry );
public:
	virtual void Precache()
	{
		PrecacheModel( "models/small_sentry.mdl" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		BaseClass::Spawn();
		m_iHealth = m_iMaxHealth = 50;
		SetModel( "models/small_sentry.mdl" );
		UTIL_SetSize( this, Vector( -16, -16, 0 ), Vector( 16, 16, 32 ) );
		SetSequence( 0 );
		ResetSequenceInfo();
	}
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		if ( m_takedamage == DAMAGE_NO )
			return 0;
		m_iHealth -= info.GetDamage();
		if ( m_iHealth > 0 )
			return 1;
		Fall();
		return 0;
	}
protected:
	virtual void Shoot( const Vector &from, const Vector &dir )
	{
		QAngle angles;
		Vector right, up;
		VectorAngles( dir, angles );
		AngleVectors( angles, NULL, &right, &up );
		Fire( from, GN_Spread( dir, right, up, 0.08716f ), 4 );	// VECTOR_CONE_10DEGREES
		GN_Sound( this, CHAN_WEAPON, "sentry/sentry_fire.wav", 0.4f, 0 );
	}
	virtual bool Move()											// MoveTurret
	{
		if ( m_goal.y > m_startYaw + 90 )						// sic: as this comes first, what is right of a full turn goes to the left side
			m_goal.y = m_startYaw + 90;
		if ( m_goal.y < m_startYaw - 90 )
			m_goal.y = m_startYaw - 90;
		return BaseClass::Move();
	}
};
LINK_ENTITY_TO_CLASS( monster_sentry_mini, CGnSentryMini );
