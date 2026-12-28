// monster_endboss: CEndBoss, endboss.cpp of the original, with what it shoots, throws and leaves behind.
#include "cbase.h"
#include "ai_hull.h"
#include "func_break.h"
#include "gamerules.h"
#include "npcevent.h"
#include "player.h"
#include "soundent.h"
#include "Sprite.h"

#include "gn_bandit.h"
#include "gn_decore.h"
#include "gn_gauss.h"
#include "gn_level.h"
#include "gn_rust.h"
#include "gn_tank.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

//-----------------------------------------------------------------------------
// endboss_kataball: CEndBossKataball. It hurts nobody: the map says what comes of whom it met
//-----------------------------------------------------------------------------
class CGnKataball : public CSprite
{
	DECLARE_CLASS( CGnKataball, CSprite );
	DECLARE_DATADESC();
public:
	enum { PLAYER, GUNNER, TANK, EMPTY_TANK, HITS };
	virtual void Precache()
	{
		PrecacheModel( "sprites/kata.vmt" );
		PrecacheModel( "sprites/kataimpact.vmt" );
		for ( int i = 1; i <= 3; i++ )
			PrecacheSound( UTIL_VarArgs( "endboss/imp%d_gs.wav", i ) );
	}
	virtual void Spawn()
	{
		Precache();
		Vector forward;
		GetVectors( &forward, NULL, NULL );						// before CSprite::Spawn, which turns it to angle 0
		SetModelName( AllocPooledString( "sprites/kata.vmt" ) );
		CSprite::Spawn();
		SetTransparency( kRenderTransAdd, 255, 255, 255, 255, kRenderFxNone );
		SetScale( 1 );
		SetMoveType( MOVETYPE_FLY );
		SetSolid( SOLID_BBOX );
		SetCollisionGroup( COLLISION_GROUP_PROJECTILE );
		UTIL_SetSize( this, vec3_origin, vec3_origin );
		m_takedamage = DAMAGE_NO;
		SetAbsVelocity( forward * 400 );
		SetThink( &CGnKataball::Ignite );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	virtual unsigned int PhysicsSolidMaskForEntity() const { return BaseClass::PhysicsSolidMaskForEntity() | GN_FlyingMask( this ); }
	void Aim( CBaseEntity *enemy ) { m_enemy = enemy; }
private:
	void Ignite()
	{
		SetTouch( &CGnKataball::Hit );
		SetThink( &CGnKataball::Fly );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	void Fly();
	void Hit( CBaseEntity *other );
	EHANDLE m_enemy;
};
LINK_ENTITY_TO_CLASS( endboss_kataball, CGnKataball );
BEGIN_DATADESC( CGnKataball )
	DEFINE_FIELD( m_enemy, FIELD_EHANDLE ),
	DEFINE_FUNCTION( Ignite ),
	DEFINE_FUNCTION( Fly ),
	DEFINE_ENTITYFUNC( Hit ),
END_DATADESC()

void CGnKataball::Fly()											// AccelerateThink
{
	SetNextThink( gpGlobals->curtime + 0.1f );
	m_flFrame = (int)( m_flFrame + 1 ) % 9;
	if ( !IsInWorld() )
	{
		UTIL_Remove( this );
		return;
	}
	const int skill = g_pGameRules->GetSkillLevel();
	const bool medium = skill == SKILL_MEDIUM, hard = skill == SKILL_HARD;
	Vector way = GetAbsVelocity();
	float speed = VectorNormalize( way );
	if ( speed < ( medium ? 750 : hard ? 1000 : 500 ) )
		speed += medium ? 7 : hard ? 10 : 5;
	Vector to = ( m_enemy ? GN_BodyOf( m_enemy ) : way * 1024 ) - GetAbsOrigin();		// sic: a direction, not a spot ahead of it
	VectorNormalize( to );
	to.z *= medium ? 1.25f : hard ? 1 : 1.5f;
	VectorNormalize( to );
	way = to * ( medium ? 12 : hard ? 17 : 8 ) + way * 128;
	VectorNormalize( way );
	SetAbsVelocity( way * speed );
}

//-----------------------------------------------------------------------------
// endboss_rocket: CEndBossRocket
//-----------------------------------------------------------------------------
class CGnBossRocket : public CGnHoming
{
	DECLARE_CLASS( CGnBossRocket, CGnHoming );
	DECLARE_DATADESC();
public:
	virtual GnKind Kind() { return GN_ENDBOSS; }
	virtual void Precache()
	{
		PrecacheModel( "models/rocket.mdl" );
		for ( int i = 1; i <= 4; i++ )
			PrecacheSound( UTIL_VarArgs( "endboss/boss_boom%d.wav", i ) );
		GN_PrecacheExplosion();
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Launch( "models/rocket.mdl", 0, 50, 32, 32 );
		GN_ShowOwnTrail( this, GN_PIC_FIREBEAM, 8, 8, Vector( 180, 25, 25 ), 180 );
		SetTouch( &CGnBossRocket::Hit );
		SetThink( &CGnBossRocket::Ignite );
		SetNextThink( gpGlobals->curtime + random->RandomFloat( 0.4f, 0.8f ) );
	}
private:
	void Ignite()
	{
		GN_ShowOwnTrail( this, GN_PIC_FIREBEAM, 12, 2, Vector( 180, 25, 25 ), 180 );	// a longer, thinner trail
		Vector way = GetAbsVelocity();
		VectorNormalize( way );
		SetAbsVelocity( way * 700 );
		SetLocalAngularVelocity( QAngle( 0, 0, 200 ) );
		SetThink( &CGnBossRocket::Fly );
		SetNextThink( gpGlobals->curtime );
	}
	void Fly()													// AccelerateThink
	{
		SetNextThink( gpGlobals->curtime + 0.1f );
		if ( !IsInWorld() )
		{
			UTIL_Remove( this );
			return;
		}
		Steer( m_enemy ? GN_BodyOf( m_enemy ) : Target(), 16, true, 1000 );
	}
	void Hit( CBaseEntity *other )								// RocketTouch
	{
		if ( Burst( other, 3, GetDamage() * 2.5f, 2 ) )
			GN_Sound( this, CHAN_WEAPON, UTIL_VarArgs( "endboss/boss_boom%d.wav", random->RandomInt( 1, 4 ) ) );
	}
};
LINK_ENTITY_TO_CLASS( endboss_rocket, CGnBossRocket );
BEGIN_DATADESC( CGnBossRocket )
	DEFINE_THINKFUNC( Ignite ),
	DEFINE_THINKFUNC( Fly ),
	DEFINE_ENTITYFUNC( Hit ),
END_DATADESC()

//-----------------------------------------------------------------------------
// antirocketflare: CAntirocketflare, nothing to be seen
//-----------------------------------------------------------------------------
class CGnFlare : public CGnExplosive
{
	DECLARE_CLASS( CGnFlare, CGnExplosive );
public:
	virtual GnKind Kind() { return GN_ALIEN_TUBE; }
	virtual void Precache() {}
	virtual void Spawn()
	{
		SetSolid( SOLID_BBOX );
		SetMoveType( MOVETYPE_FLY );
		SetCollisionGroup( COLLISION_GROUP_PROJECTILE );
		UTIL_SetSize( this, vec3_origin, vec3_origin );
		AddEffects( EF_NODRAW );
		m_takedamage = DAMAGE_YES;
		m_iHealth = 1;
		SetThink( &CBaseEntity::SUB_Remove );
		SetNextThink( gpGlobals->curtime + 3 );
	}
	virtual void Event_Killed( const CTakeDamageInfo & ) { UTIL_Remove( this ); }
};
LINK_ENTITY_TO_CLASS( antirocketflare, CGnFlare );

//-----------------------------------------------------------------------------
// endboss_gib: CEndBossGib, the wreck
//-----------------------------------------------------------------------------
class CGnBossWreck : public CBaseAnimating
{
	DECLARE_CLASS( CGnBossWreck, CBaseAnimating );
public:
	virtual void Precache() { PrecacheModel( "models/endboss.mdl" ); }
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/endboss.mdl" );
		SetSolid( SOLID_NONE );
		SetMoveType( MOVETYPE_NOCLIP );
		m_takedamage = DAMAGE_NO;
		GN_PlaySequence( this, "death" );
		SetBodygroup( 1, 2 );
		SetNextThink( gpGlobals->curtime );
	}
	virtual void Think()										// FlopAnim
	{
		StudioFrameAdvance();
		if ( IsSequenceFinished() )
			SetPlaybackRate( 0 );
		else
			SetNextThink( gpGlobals->curtime + 0.1f );
	}
};
LINK_ENTITY_TO_CLASS( endboss_gib, CGnBossWreck );

//-----------------------------------------------------------------------------
// monster_endboss
//-----------------------------------------------------------------------------
enum { SCHED_GNB_GUNS = LAST_SHARED_SCHEDULE };

class CGnEndBoss : public CGnMonster
{
	DECLARE_CLASS( CGnEndBoss, CGnMonster );
	DECLARE_DATADESC();
	DEFINE_CUSTOM_AI;
public:
	virtual GnKind Kind() { return GN_ENDBOSS; }
	virtual int Species() { return 22; }
	virtual float HearingSensitivity() { return 2; }
	virtual void Precache()
	{
		PrecacheModel( "models/endboss.mdl" );
		PrecacheModel( "models/metalplategibs_green.mdl" );
		PrecacheModel( "sprites/fexplo.vmt" );
		PrecacheSound( "endboss/kata_cannon1.wav" );
		PrecacheSound( "endboss/end_stomp.wav" );
		PrecacheSound( "endboss/end_stomp2.wav" );
		for ( int i = 1; i <= 8; i++ )
			PrecacheSound( UTIL_VarArgs( "endboss/endboss_stomp%d.wav", i ) );
		for ( int i = 1; i <= 5; i++ )
			PrecacheSound( UTIL_VarArgs( "general/boss_hurt%d.wav", i ) );
		for ( int i = 1; i <= 3; i++ )
			PrecacheSound( UTIL_VarArgs( "weapons/hks%d.wav", i ) );
		UTIL_PrecacheOther( "endboss_kataball" );
		UTIL_PrecacheOther( "endboss_rocket" );
		GN_PrecacheExplosion();
		GN_PrecacheBullets();
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/endboss.mdl", HULL_WIDE_SHORT );		// for the ways: it stands on its feet. A centred one fits no node (CanFitAtNode)
		m_iHealth = 200;
		m_nextRocket = m_nextKata = m_nextGuns = m_nextSpeak = gpGlobals->curtime;
		m_katagun = true;
		CapabilitiesAdd( bits_CAP_MOVE_GROUND | bits_CAP_INNATE_RANGE_ATTACK1 | bits_CAP_INNATE_RANGE_ATTACK2 | bits_CAP_INNATE_MELEE_ATTACK1 | bits_CAP_INNATE_MELEE_ATTACK2 );
		NPCInit();
		UTIL_SetSize( this, Vector( -48, -48, 0 ), Vector( 48, 48, 300 ) );
		const Vector mins( -256, -256, 0 ), maxs( 256, 256, 400 );
		CollisionProp()->SetSurroundingBoundsType( USE_SPECIFIED_BOUNDS, &mins, &maxs );
		SetViewOffset( EyeOffset( ACT_IDLE ) );
		m_flFieldOfView = VIEW_FIELD_FULL;
		m_flDistTooFar = 4096;
	}
	virtual Vector EyeOffset( Activity ) { return Vector( 0, 0, 300 ); }
	virtual float MaxYawSpeed()
	{
		switch ( GetActivity() )
		{
		case ACT_WALK:
		case ACT_RUN:			return 60;
		case ACT_RANGE_ATTACK1:
		case ACT_RANGE_ATTACK2:	return 50;
		case ACT_MELEE_ATTACK2:	return 70;
		case ACT_IDLE:
		case ACT_TURN_LEFT:
		case ACT_TURN_RIGHT:	return 40;
		}
		return 45;
	}
	virtual bool CanFlinch() { return false; }
	virtual bool InnateWeaponLOSCondition( const Vector &, const Vector &, bool ) { return true; }
	virtual void GatherConditions()								// IgnoreConditions
	{
		BaseClass::GatherConditions();
		ClearCondition( COND_LIGHT_DAMAGE );
		ClearCondition( COND_HEAVY_DAMAGE );
	}
	virtual int RangeAttack1Conditions( float, float ) { return m_katagun && Again( m_nextKata, 2, 5 ) ? COND_CAN_RANGE_ATTACK1 : COND_NONE; }
	virtual int RangeAttack2Conditions( float, float ) { return Again( m_nextRocket, 5, 8 ) ? COND_CAN_RANGE_ATTACK2 : COND_NONE; }
	virtual int MeleeAttack1Conditions( float dot, float distance ) { return dot > 0.7f && distance < 256 ? COND_CAN_MELEE_ATTACK1 : COND_NONE; }
	virtual int MeleeAttack2Conditions( float, float ) { return Again( m_nextGuns, 5, 8 ) ? COND_CAN_MELEE_ATTACK2 : COND_NONE; }	// CheckMachinegunAttack
	virtual void ResolveActivityToSequence( Activity activity, int &sequence, Activity &translated, Activity &weapon )	// SetActivity: it never runs
	{
		BaseClass::ResolveActivityToSequence( activity == ACT_RUN ? ACT_WALK : activity, sequence, translated, weapon );
	}
	virtual int SelectSchedule();
	virtual void RunAI();
	virtual void HandleAnimEvent( animevent_t *event );
	virtual int OnTakeDamage( const CTakeDamageInfo &info );
	virtual bool ShouldGib( const CTakeDamageInfo & ) { return true; }
	virtual bool CorpseGib( const CTakeDamageInfo &info );
	virtual void PainSound( const CTakeDamageInfo & ) {}
	virtual void DeathSound( const CTakeDamageInfo & ) {}
	virtual void AlertSound() {}
	virtual void IdleSound() {}
	void KataHit( int whom, CBaseEntity *ball ) { m_onKata[whom].FireOutput( ball, ball ); }

private:
	enum { ROCKET = 3, KATAGUN, GUN_LEFT = 6, GUN_RIGHT, STOMP = 10 };	// events
	bool Again( float &next, float least, float most )
	{
		if ( next > gpGlobals->curtime )
			return false;
		next = gpGlobals->curtime + random->RandomFloat( least, most );
		return true;
	}
	void Everywhere( const char *file ) { UTIL_EmitAmbientSound( entindex(), GetAbsOrigin(), file, 1, SNDLVL_NONE, 0, 100 ); }
	Vector At( int attachment )									// 1: under the guns, 2: at them, 3: the rockets, 4: the katagun
	{
		Vector at;
		QAngle angles;
		GetAttachment( attachment, at, angles );
		return at;
	}
	void Shoot();
	void LoseKatagun();
	float m_nextRocket, m_nextKata, m_nextGuns, m_nextSpeak;
	float m_smokes;												// m_flLostKatagunTime
	bool m_katagun;
	int m_hits, m_shots, m_tracers;								// m_iEnemyHitMe, m_iKataFiring
	COutputEvent m_onKatagunLost;								// its target
	COutputEvent m_onKata[CGnKataball::HITS];					// katahitplayer and so on
};
LINK_ENTITY_TO_CLASS( monster_endboss, CGnEndBoss );
BEGIN_DATADESC( CGnEndBoss )
	DEFINE_FIELD( m_nextRocket, FIELD_TIME ),
	DEFINE_FIELD( m_nextKata, FIELD_TIME ),
	DEFINE_FIELD( m_nextGuns, FIELD_TIME ),
	DEFINE_FIELD( m_nextSpeak, FIELD_TIME ),
	DEFINE_FIELD( m_smokes, FIELD_TIME ),
	DEFINE_FIELD( m_katagun, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_hits, FIELD_INTEGER ),
	DEFINE_FIELD( m_shots, FIELD_INTEGER ),
	DEFINE_FIELD( m_tracers, FIELD_INTEGER ),
	DEFINE_OUTPUT( m_onKatagunLost, "OnKatagunLost" ),
	DEFINE_OUTPUT( m_onKata[CGnKataball::PLAYER], "OnKataHitPlayer" ),
	DEFINE_OUTPUT( m_onKata[CGnKataball::GUNNER], "OnKataHitGunner" ),
	DEFINE_OUTPUT( m_onKata[CGnKataball::TANK], "OnKataHitTank" ),
	DEFINE_OUTPUT( m_onKata[CGnKataball::EMPTY_TANK], "OnKataHitEmptyTank" ),
END_DATADESC()

void CGnKataball::Hit( CBaseEntity *other )						// KataTouch
{
	if ( other->IsSolidFlagSet( FSOLID_TRIGGER | FSOLID_VOLUME_CONTENTS ) && other->IsSolidFlagSet( FSOLID_NOT_SOLID ) )
		return;
	CGnEndBoss *boss = dynamic_cast<CGnEndBoss *>( GetOwnerEntity() );
	if ( other == boss )
		return;
	const bool gunner = FClassnameIs( other, "monster_gunner_friendly" );
	if ( other->IsPlayer() || gunner )
	{
		if ( boss )
			boss->KataHit( gunner ? GUNNER : PLAYER, this );
		UTIL_Remove( this );
		return;
	}
	const int tank = GN_TankHit( other );
	if ( tank && boss )
		boss->KataHit( tank == 2 ? TANK : EMPTY_TANK, this );
	Vector way = GetAbsVelocity();								// EV_KataImpact
	VectorNormalize( way );
	trace_t tr;
	const Vector from = GetAbsOrigin() - way * 10;
	UTIL_TraceLine( from, from + way * 2048, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
	GN_ShowHit( GN_KATAIMPACT, tr );
	GN_Sound( this, CHAN_WEAPON, UTIL_VarArgs( "endboss/imp%d_gs.wav", random->RandomInt( 1, 3 ) ) );
	SetTouch( NULL );
	AddEffects( EF_NODRAW );
	SetThink( &CBaseEntity::SUB_Remove );
	SetNextThink( gpGlobals->curtime + 0.2f );
}

int CGnEndBoss::SelectSchedule()								// GetSchedule
{
	if ( m_NPCState != NPC_STATE_COMBAT || HasCondition( COND_ENEMY_DEAD ) )
		return BaseClass::SelectSchedule();
	if ( HasCondition( COND_NEW_ENEMY ) )
		return SCHED_WAKE_ANGRY;
	if ( !HasCondition( COND_SEE_ENEMY ) )
		return HasCondition( COND_ENEMY_OCCLUDED ) ? SCHED_CHASE_ENEMY : SCHED_COMBAT_FACE;
	if ( HasCondition( COND_CAN_MELEE_ATTACK1 ) )
	{
		Everywhere( "endboss/end_stomp.wav" );
		return SCHED_MELEE_ATTACK1;
	}
	return HasCondition( COND_CAN_RANGE_ATTACK1 ) ? SCHED_RANGE_ATTACK1 : HasCondition( COND_CAN_RANGE_ATTACK2 ) ? SCHED_RANGE_ATTACK2 :
		HasCondition( COND_CAN_MELEE_ATTACK2 ) ? SCHED_GNB_GUNS : SCHED_CHASE_ENEMY;
}

void CGnEndBoss::RunAI()
{
	BaseClass::RunAI();
	if ( !IsAlive() || IsMarkedForDeletion() )
		return;
	float pitch = 0;											// the guns aim at the enemy, endboss.cpp:1313
	if ( HasCondition( COND_SEE_ENEMY ) && GetEnemy() )
	{
		const Vector from = At( 2 ) + Vector( 0, 0, 8 );
		QAngle angles;
		VectorAngles( GN_ShootAt( GetEnemy(), GetEnemyLKP(), from ), angles );
		pitch = -AngleNormalize( angles.x );
	}
	GN_SetBlending( this, pitch );

	if ( !m_katagun )
	{
		const Vector stump = At( 4 );
		if ( !random->RandomInt( 0, 99 ) )
			CBaseEntity::Create( "gn_spark_shower", stump, vec3_angle );
		if ( gpGlobals->curtime < m_smokes )
			GN_Smoke( stump, ( random->RandomInt( 0, 5 ) + 10 ) * 0.1f, 15 );
	}

	Vector forward, right, up;
	GetVectors( &forward, &right, &up );
	for ( CBaseEntity *rocket = NULL; ( rocket = gEntList.FindEntityByClassnameWithin( rocket, "vehicle_tank_rocket", GetAbsOrigin(), 800 ) ) != NULL; )
	{
		CBaseEntity *lure = NULL;								// flares; the last one lures the rocket away
		for ( int i = 5; i > 0 && GN_TankRocketEnemy( rocket ) == this; i-- )
		{
			lure = CBaseEntity::Create( "antirocketflare", At( 4 ) + forward, GetAbsAngles(), this );
			if ( lure )
				lure->SetAbsVelocity( forward * 512 + up * random->RandomInt( -128, 128 ) + right * random->RandomInt( -128, 128 ) );
		}
		if ( lure )
			GN_AimTankRocket( rocket, lure );
	}
}

void CGnEndBoss::Shoot()										// sic: both guns fire from the same barrel
{
	const Vector from = At( 2 ) + Vector( 0, 0, 8 );
	Vector dir = At( 2 ) - At( 1 );
	if ( GetEnemy() )											// aim up or down at the enemy, by a tenth of the barrel at most
	{
		const float most = dir.Length() * 0.1f;
		dir.z = clamp( GN_ShootAt( GetEnemy(), GetEnemyLKP(), from ).z, dir.z - most, dir.z + most );
	}
	VectorNormalize( dir );
	trace_t tr;
	UTIL_TraceLine( from, from + dir * 4096, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction != 1 && tr.m_pEnt )
	{
		CTakeDamageInfo info( this, this, GN_Skill( "sk_9mmAR_bullet" ), DMG_BULLET );	// BULLET_PLAYER_9MM
		CalculateBulletDamageForce( &info, 0, dir, tr.endpos );
		ClearMultiDamage();
		tr.m_pEnt->DispatchTraceAttack( info, dir, &tr );
		ApplyMultiDamage();
	}
	QAngle angles;												// EV_TankMGuns
	Vector right, up;
	VectorAngles( dir, angles );
	AngleVectors( angles, NULL, &right, &up );
	GN_Sound( this, CHAN_WEAPON, UTIL_VarArgs( "weapons/hks%d.wav", random->RandomInt( 1, 3 ) ) );
	for ( int i = 0; i < 2; i++ )
		GN_ShowBullet( this, from, from + GN_Spread( dir, right, up, 0.03490f ) * 8192, m_tracers++ % 3 == 0 );
	CSoundEnt::InsertSound( SOUND_COMBAT, GetAbsOrigin(), 2048, 0.1f );
}

void CGnEndBoss::HandleAnimEvent( animevent_t *event )
{
	switch ( event->event )
	{
	case ROCKET:
		{
			const Vector from = At( 3 );
			if ( random->RandomInt( 0, 99 ) < 50 )
				GN_Smoke( from, 2, 12 );
			CGnBossRocket *rocket = dynamic_cast<CGnBossRocket *>( CBaseEntity::Create( "endboss_rocket", from, GetAbsAngles(), this ) );
			if ( rocket )
				rocket->Aim( GetEnemy() );
			CSoundEnt::InsertSound( SOUND_COMBAT, GetAbsOrigin(), 2048, 3 );
		}
		break;
	case GUN_LEFT:
	case GUN_RIGHT:
		Shoot();
		break;
	case KATAGUN:
		{
			m_shots++;
			CGnKataball *ball = dynamic_cast<CGnKataball *>( CBaseEntity::Create( "endboss_kataball", At( 4 ), GetAbsAngles(), this ) );
			if ( ball )
				ball->Aim( GetEnemy() );
			Everywhere( "endboss/kata_cannon1.wav" );
			CSoundEnt::InsertSound( SOUND_COMBAT, GetAbsOrigin(), 2048, 3 );
		}
		break;
	case STOMP:
		{
			Vector forward;
			GetVectors( &forward, NULL, NULL );
			const Vector at = GetAbsOrigin() + forward * 64;
			const int skill = g_pGameRules->GetSkillLevel();
			GN_RadiusDamage( CTakeDamageInfo( this, this, skill == SKILL_MEDIUM ? 150 : skill == SKILL_HARD ? 200 : 130, DMG_CRUSH ), at, 300 );
			UTIL_ScreenShake( at, 12, 3, 0.5f, 600, SHAKE_START );
			Everywhere( "endboss/end_stomp2.wav" );
		}
		break;
	default:
		BaseClass::HandleAnimEvent( event );
	}
}

// It takes no damage but from the AI's gunner, once the tank has shot its katagun off
int CGnEndBoss::OnTakeDamage( const CTakeDamageInfo &info )
{
	CBaseEntity *by = info.GetInflictor(), *attacker = info.GetAttacker();
	if ( by && by->GetOwnerEntity() == this )
		return 0;
	if ( attacker && attacker->IsPlayer() && !GN_TankOf( attacker ) && m_nextSpeak < gpGlobals->curtime )
	{
		m_nextSpeak = gpGlobals->curtime + random->RandomInt( 5, 8 );
		Everywhere( UTIL_VarArgs( "general/boss_hurt%d.wav", random->RandomInt( 1, 5 ) ) );
	}
	if ( !m_katagun )
	{
		if ( attacker && FClassnameIs( attacker, "monster_gunner_friendly" ) && IsAlive() )
			BaseClass::OnTakeDamage( CTakeDamageInfo( attacker, attacker, 1, DMG_CRUSH ) );
	}
	else if ( by && ( FClassnameIs( by, "vehicle_tank_shell" ) || FClassnameIs( by, "vehicle_tank_rocket" ) ) )
	{
		if ( ++m_hits > 15 )									// past 15 hits, five turn into one more kataball
		{
			m_hits -= 5;
			m_shots++;
		}
		if ( m_shots > 4 && m_hits > 10 )
			LoseKatagun();
	}
	if ( m_iHealth <= 0 )
		SetBodygroup( 1, 2 );
	return 0;
}

void CGnEndBoss::LoseKatagun()
{
	m_katagun = false;
	m_hits = 0;
	SetBodygroup( 1, 1 );
	m_smokes = gpGlobals->curtime + 10;
	const Vector stump = At( 4 );
	GN_ShowSphere( stump, 200, 8, 255, 5, GN_TRACERS, 2.5f, 1, 0.5f );
	for ( int i = 0; i < 4; i++ )
		CBaseEntity::Create( "gn_spark_shower", stump, vec3_angle );
	m_onKatagunLost.FireOutput( this, this );
}

bool CGnEndBoss::CorpseGib( const CTakeDamageInfo &info )		// GibMonster
{
	const Vector here = GetAbsOrigin(), fire = here + Vector( 0, 0, 256 );
	CBaseEntity::Create( "endboss_gib", here, GetAbsAngles() );
	GN_ShowSphere( here + Vector( 0, 0, 128 ), 200, 8, 255, 5, GN_TRACERS, 2.5f, 1, 0.5f );
	for ( int i = 0; i < 10; i++ )								// 150 of them; Source throws no more than 15 at once
		GN_ShowBreak( here + Vector( 0, 0, 128 ), Vector( 400, 400, 400 ), GetAbsVelocity() + Vector( 0, 0, 128 ), 50, "models/metalplategibs_green.mdl", 15, 3, BREAK_METAL );
	CPVSFilter all( here );
	te->Sprite( all, 0, &fire, modelinfo->GetModelIndex( "sprites/fexplo.vmt" ), 9, 255 );
	return BaseClass::CorpseGib( info );
}

AI_BEGIN_CUSTOM_NPC( monster_endboss, CGnEndBoss )
	DEFINE_SCHEDULE( SCHED_GNB_GUNS,							// slEndBossMachinegun
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_FACE_ENEMY					0"
		"		TASK_PLAY_SEQUENCE				ACTIVITY:ACT_SPECIAL_ATTACK2"
		"		TASK_FACE_ENEMY					0"
		"	Interrupts" )
AI_END_CUSTOM_NPC()
