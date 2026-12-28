// monster_rustbit (rustbit.cpp of the original) and monster_rustbot (rustbot.cpp), with what all rust robots share (rust.cpp).
// "sic" marks what looks like a mistake there.
#include "cbase.h"
#include "ai_hull.h"
#include "ai_motor.h"
#include "ai_senses.h"
#include "ai_squad.h"
#include "ai_squadslot.h"
#include "beam_shared.h"
#include "gamerules.h"
#include "npcevent.h"
#include "player.h"
#include "soundent.h"
#include "gn_bandit.h"
#include "gn_decore.h"
#include "gn_gauss.h"
#include "gn_rust.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

BEGIN_DATADESC( CGnRust )
	DEFINE_FIELD( m_pitch, FIELD_INTEGER ),
	DEFINE_FIELD( m_seen, FIELD_TIME ),
END_DATADESC()

void CGnRust::PrescheduleThink()
{
	BaseClass::PrescheduleThink();
	if ( !GetEnemy() || !HasCondition( COND_SEE_ENEMY ) )
		return;
	m_seen = gpGlobals->curtime;								// and the squad's last enemy sighting time
	CGnRust *leader = m_pSquad ? dynamic_cast<CGnRust *>( m_pSquad->GetLeader() ) : NULL;
	if ( leader )
		leader->m_seen = m_seen;
}

void CGnRust::Ambient( const char *file, float attenuation, int pitch )
{
	UTIL_EmitAmbientSound( entindex(), GetAbsOrigin(), file, 1, ATTN_TO_SNDLVL( attenuation ), 0, pitch );
}

//-----------------------------------------------------------------------------
// CGnHoming
//-----------------------------------------------------------------------------
BEGIN_DATADESC( CGnHoming )
	DEFINE_FIELD( m_enemy, FIELD_EHANDLE ),
	DEFINE_FIELD( m_flame, FIELD_EHANDLE ),
END_DATADESC()

static void Face( CBaseEntity *rocket )
{
	QAngle angles;
	VectorAngles( rocket->GetAbsVelocity(), angles );
	rocket->SetAbsAngles( angles );
}

void CGnHoming::Launch( const char *model, float size, float damage, float side, float height )
{
	SetModel( model );
	SetSolid( SOLID_BBOX );
	SetMoveType( MOVETYPE_FLY );
	SetCollisionGroup( COLLISION_GROUP_PROJECTILE );
	UTIL_SetSize( this, Vector( -size, -size, -size ), Vector( size, size, size ) );
	m_takedamage = DAMAGE_NO;
	SetDamage( damage );
	Vector forward, right, up;
	AngleVectors( GetOwnerEntity() ? GetOwnerEntity()->GetAbsAngles() : GetAbsAngles(), &forward, &right, &up );
	Vector way = forward * 64 + right * random->RandomFloat( -side, side ) + up * random->RandomFloat( -height, height );
	VectorNormalize( way );
	SetAbsVelocity( way * 500 );
	Face( this );
}

void CGnHoming::Stop()
{
	if ( m_flame )
		UTIL_Remove( m_flame );
	m_flame = NULL;
	GN_StopSound( this, CHAN_VOICE );
}

Vector CGnHoming::Target()
{
	if ( m_enemy )
		return m_enemy->IsPlayer() ? GN_PevOrigin( m_enemy ) : GN_BodyOf( m_enemy );
	Vector way = GetAbsVelocity();								// sic: a direction, not a spot ahead of the rocket
	VectorNormalize( way );
	return way * 1024;
}

void CGnHoming::Steer( const Vector &target, float most, bool always, float top )
{
	Vector now = GetAbsVelocity(), to = target - GetAbsOrigin();
	const float speed = VectorNormalize( now );
	VectorNormalize( to );
	Vector turn = ( to - now ) * 128;
	if ( always || turn.Length() > most )
	{
		VectorNormalize( turn );
		turn *= most;
	}
	now = now * 128 + turn;
	VectorNormalize( now );
	SetAbsVelocity( now * MIN( speed + 50, top ) );
	Face( this );
}

bool CGnHoming::Burst( CBaseEntity *other, float scale, float radius, float smokes )
{
	if ( m_exploded || other == GetOwnerEntity() || ( other->IsSolidFlagSet( FSOLID_TRIGGER | FSOLID_VOLUME_CONTENTS ) && other->IsSolidFlagSet( FSOLID_NOT_SOLID ) ) )
		return false;
	m_exploded = true;
	Stop();
	Vector way = GetAbsVelocity();
	VectorNormalize( way );
	trace_t tr;
	const Vector from = GetAbsOrigin() - way * 32;
	UTIL_TraceLine( from, from + way * 64, MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
	AddEffects( EF_NODRAW );
	AddSolidFlags( FSOLID_NOT_SOLID );
	SetTouch( NULL );
	if ( tr.fraction != 1 )										// Pull out of the wall a bit
		SetAbsOrigin( tr.endpos + tr.plane.normal * ( GetDamage() - 24 ) * 0.6f );
	const Vector at = GetAbsOrigin();
	GN_ShowFireball( at, UTIL_VarArgs( "sprites/explosion%d.vmt", random->RandomInt( 1, 4 ) ), scale, 15, GN_NOSOUND );
	CSoundEnt::InsertSound( SOUND_COMBAT, at, 1024, 3 );
	GN_RadiusDamage( CTakeDamageInfo( this, GetOwnerEntity() ? GetOwnerEntity() : this, GetDamage(), DMG_BLAST ), at, radius );
	if ( random->RandomInt( 0, 1 ) )							// sic: the other one is {scorch2, which decals.wad has not got
		GN_ShowScorch( tr );
	GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "weapons/debris%d.wav", random->RandomInt( 1, 3 ) ), 0.55f );
	SetMoveType( MOVETYPE_NONE );
	SetAbsVelocity( vec3_origin );
	SetThink( &CGnExplosive::Smoke );
	SetNextThink( gpGlobals->curtime + smokes );
	if ( !( UTIL_PointContents( at ) & MASK_WATER ) )
	{
		QAngle angles;
		VectorAngles( tr.plane.normal, angles );
		for ( int i = random->RandomInt( 0, 3 ); i > 0; i-- )
			CBaseEntity::Create( "gn_spark_shower", at, angles, NULL );
	}
	return true;
}

//-----------------------------------------------------------------------------
// rustbitshot: CRustbitShot, a small bolt
//-----------------------------------------------------------------------------
class CGnRustBolt : public CSprite
{
	DECLARE_CLASS( CGnRustBolt, CSprite );
public:
	virtual void Precache()
	{
		PrecacheModel( "sprites/bitboltsmall.vmt" );
		PrecacheSound( "rustbit/RustBit_Projectile1.wav" );
		PrecacheSound( "rustbit/RustBit_Projectile2.wav" );
		engine->PrecacheDecal( "decals/gunman/pulse" );
	}
	virtual void Spawn()
	{
		Precache();
		SetModelName( AllocPooledString( "sprites/bitboltsmall.vmt" ) );
		CSprite::Spawn();
		SetTransparency( kRenderTransAdd, 255, 255, 255, 255, kRenderFxNone );
		SetScale( 0.5f );
		SetMoveType( MOVETYPE_FLY );
		SetSolid( SOLID_BBOX );
		SetCollisionGroup( COLLISION_GROUP_PROJECTILE );
		UTIL_SetSize( this, Vector( -1, -1, -1 ), Vector( 1, 1, 1 ) );
		m_takedamage = DAMAGE_NO;
	}
	virtual void Touch( CBaseEntity *other )					// ShotTouch
	{
		CBaseEntity *owner = GetOwnerEntity();
		if ( IsSolidFlagSet( FSOLID_NOT_SOLID ) || other == owner || ( owner && other->GetOwnerEntity() == owner )
			|| ( other->IsSolidFlagSet( FSOLID_TRIGGER | FSOLID_VOLUME_CONTENTS ) && other->IsSolidFlagSet( FSOLID_NOT_SOLID ) ) )
			return;
		if ( other->m_takedamage == DAMAGE_NO )
		{
			trace_t tr;
			UTIL_TraceLine( GetAbsOrigin(), GetAbsOrigin() + GetAbsVelocity() * 8, MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
			GN_ShowBloodDecal( tr, "pulse" );
		}
		else
			other->TakeDamage( CTakeDamageInfo( this, this, GN_Skill( "sk_rustbit_shot_d" ), DMG_GENERIC ) );
		if ( other->IsPlayer() )
			GN_Sound( other, CHAN_VOICE, "rustbit/RustBit_Projectile1.wav", 1, 0.8f, 130 );
		else
			GN_Sound( this, CHAN_VOICE, "rustbit/RustBit_Projectile2.wav", 0.3f );
		AddSolidFlags( FSOLID_NOT_SOLID );
		if ( other->m_takedamage == DAMAGE_NO )
			AddEffects( EF_NODRAW );
		SetThink( &CBaseEntity::SUB_Remove );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
};
LINK_ENTITY_TO_CLASS( rustbitshot, CGnRustBolt );

void GN_ShootRustBolt( CBaseEntity *owner, const Vector &from, const Vector &dir, float cone, float speed )
{
	Vector right, up;
	owner->GetVectors( NULL, &right, &up );
	CBaseEntity *bolt = CBaseEntity::Create( "rustbitshot", from, vec3_angle, owner );
	if ( bolt )
		bolt->SetAbsVelocity( GN_Spread( dir, right, up, cone ) * speed );
}

//-----------------------------------------------------------------------------
// monster_rustbit: CRustbit
//-----------------------------------------------------------------------------
enum
{
	SCHED_GNR_FAIL = LAST_SHARED_SCHEDULE, SCHED_GNR_EXPOSED, SCHED_GNR_COVER_FAILED, SCHED_GNR_COVER, SCHED_GNR_COVER_HURT, SCHED_GNR_COVER_FROM_SOUND, SCHED_GNR_HIDE,
	SCHED_GNR_HUNT, SCHED_GNR_VOLLEYS,
};

class CGnRustbit : public CGnRust
{
	DECLARE_CLASS( CGnRustbit, CGnRust );
	DECLARE_DATADESC();
	DEFINE_CUSTOM_AI;
public:
	virtual GnKind Kind() { return FClassnameIs( this, "monster_rustbit_friendly" ) ? GN_PLAYER_ALLY : GN_ROBOT_GUNNER; }
	virtual int Species() { return 12; }
	virtual void Precache()
	{
		static const char *const sounds[] = { "Rustbit_Clawing_F0", "Rustbit_Death_F0", "Rustbit_Flinch_F0", "Rustbit_Idle_F0", "RustBit_Walk_LeftFoot_F11",
			"RustBit_Walk_RightFoot_F35", "RustBit_Run_LeftFoot_F0", "RustBit_Run_RightFoot_F17", "Rustbit_SeePlayer", "Rustbit_RapidFire_FirstShot_F0",
			"Rustbit_RapidFire_SecondShot_F1" };
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( UTIL_VarArgs( "rustbit/%s.wav", sounds[i] ) );
		PrecacheSound( "debris/bustflesh2.wav" );
		PrecacheModel( "models/rustbit.mdl" );
		PrecacheModel( "sprites/rustbitglow.vmt" );
		UTIL_PrecacheOther( "rustbitshot" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/rustbit.mdl", HULL_HUMAN );
		m_iHealth = GN_RandomHealth( "sk_rustbit_h" );
		m_pitch = random->RandomInt( 70, 90 );
		CapabilitiesAdd( bits_CAP_MOVE_GROUND | bits_CAP_SQUAD | bits_CAP_INNATE_RANGE_ATTACK1 | bits_CAP_INNATE_MELEE_ATTACK1 );
		NPCInit();
		UTIL_SetSize( this, Vector( -16, -16, 0 ), Vector( 16, 16, 42 ) );
		SetViewOffset( EyeOffset( ACT_IDLE ) );
	}
	virtual Vector EyeOffset( Activity ) { return Vector( 0, 0, 40 ); }
	virtual float MaxYawSpeed() { return 360; }
	virtual float Rate()
	{
		const Activity now = GetActivity();
		return now == ACT_WALK || now == ACT_RUN ? 1.7f : now == ACT_ARM ? 1.4f : 1;
	}
	virtual void RunAI()
	{
		if ( ( m_spin += 15 ) > 359 )							// its turning parts
			m_spin -= 359;
		GN_SetController( this, 0, m_spin );
		GN_SetController( this, 1, m_spin );
		BaseClass::RunAI();
	}
	virtual int MeleeAttack1Conditions( float dot, float distance )
	{
		return distance <= 64 && dot >= 0.7f && GetEnemy() && GetEnemy()->GetFlags() & FL_ONGROUND ? COND_CAN_MELEE_ATTACK1 : COND_NONE;
	}
	virtual int RangeAttack1Conditions( float, float distance )	// a clear shot from either hand
	{
		if ( !GetEnemy() || distance <= 64 || distance > 2048 )
			return COND_NONE;
		Vector right, up;
		GetVectors( NULL, &right, &up );
		for ( int side = 10; side >= -10; side -= 20 )
		{
			trace_t tr;
			UTIL_TraceLine( GetAbsOrigin() + right * side + up * 20, GN_BodyOf( GetEnemy() ), MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
			if ( tr.fraction == 1 || tr.m_pEnt == GetEnemy() )
				return COND_CAN_RANGE_ATTACK1;
		}
		return COND_NONE;
	}
	virtual void PrescheduleThink();
	virtual void HandleAnimEvent( animevent_t *event );
	virtual int SelectSchedule();
	virtual int TranslateSchedule( int schedule );
	virtual void Event_Killed( const CTakeDamageInfo &info )
	{
		NoGlow();
		BaseClass::Event_Killed( info );
	}
	virtual void UpdateOnRemove()
	{
		NoGlow();
		BaseClass::UpdateOnRemove();
	}
	virtual void AlertSound()
	{
		if ( !HasSpawnFlags( SF_NPC_GAG ) )
			Say( CHAN_VOICE, "Rustbit_SeePlayer" );
	}
	virtual void DeathSound( const CTakeDamageInfo & ) { Say( CHAN_BODY, "Rustbit_Death_F0" ); }
	virtual void PainSound( const CTakeDamageInfo & ) {}
	virtual void IdleSound()
	{
		if ( !random->RandomInt( 0, 3 ) && !HasSpawnFlags( SF_NPC_GAG ) )
			Say( CHAN_VOICE, "Rustbit_Idle_F0", 0.7f );
	}

private:
	enum { SHOOT_RIGHT = 1, SHOOT_LEFT, SHOOT_RIGHT2, SHOOT_LEFT2, CLAW, CLAW2 };	// events
	enum { SLOT_COVER = SQUAD_SLOT_PICKUP_WEAPON1, SLOT_COVER2 };	// bits_SLOTS_RUSTBIT_COVER; nobody of these squads picks up weapons
	void Say( int channel, const char *what, float volume = 1 ) { GN_Sound( this, channel, UTIL_VarArgs( "rustbit/%s.wav", what ), volume, 0.8f, m_pitch ); }
	void Shoot( const Vector &from );
	void NoGlow()
	{
		for ( int i = 0; i < 2; i++ )
			if ( m_glow[i] )
				UTIL_Remove( m_glow[i] );
	}
	CHandle<CSprite> m_glow[2];									// m_pRightHand, m_pLeftHand
	float m_lastShot, m_strays;									// m_flDiviation
	int m_covers, m_spin;
};
LINK_ENTITY_TO_CLASS( monster_rustbit, CGnRustbit );
LINK_ENTITY_TO_CLASS( monster_rustbit_friendly, CGnRustbit );
BEGIN_DATADESC( CGnRustbit )
	DEFINE_ARRAY( m_glow, FIELD_EHANDLE, 2 ),
	DEFINE_FIELD( m_lastShot, FIELD_TIME ),
	DEFINE_FIELD( m_strays, FIELD_FLOAT ),
	DEFINE_FIELD( m_covers, FIELD_INTEGER ),
	DEFINE_FIELD( m_spin, FIELD_INTEGER ),
END_DATADESC()

void CGnRustbit::PrescheduleThink()
{
	BaseClass::PrescheduleThink();
	for ( int i = 0; i < 2; i++ )
	{
		if ( !m_glow[i] )
			continue;
		const int light = MAX( m_glow[i]->GetRenderColor().a - 4, 0 );
		m_glow[i]->SetBrightness( light );
		if ( light )
			m_glow[i]->RemoveEffects( EF_NODRAW );
		else
			m_glow[i]->AddEffects( EF_NODRAW );
	}
}

void CGnRustbit::Shoot( const Vector &from )					// those that follow each other stray less and less, those after a pause more
{
	if ( !GetEnemy() )
		return;
	const int skill = g_pGameRules->GetSkillLevel();
	if ( m_lastShot + 0.5f < gpGlobals->curtime )
		m_strays += skill == SKILL_MEDIUM ? 0.05f : skill == SKILL_HARD ? 0.03f : 0.1f;
	else
		m_strays -= skill == SKILL_MEDIUM ? 0.02f : skill == SKILL_HARD ? 0.03f : 0.01f;
	m_strays = clamp( m_strays, 0.01f, 0.15f );
	m_lastShot = gpGlobals->curtime;
	GN_ShootRustBolt( this, from, GN_ShootAt( GetEnemy(), GetEnemyLKP(), from ), m_strays, 1000 );
	Say( CHAN_WEAPON, random->RandomInt( 0, 1 ) ? "Rustbit_RapidFire_FirstShot_F0" : "Rustbit_RapidFire_SecondShot_F1", 0.7f );
}

void CGnRustbit::HandleAnimEvent( animevent_t *event )
{
	switch ( event->event )
	{
	case SHOOT_RIGHT:
	case SHOOT_RIGHT2:
	case SHOOT_LEFT:
	case SHOOT_LEFT2:
		{
			const int left = event->event == SHOOT_LEFT || event->event == SHOOT_LEFT2;
			Vector from;
			QAngle angles;
			GetAttachment( left + 1, from, angles );
			Shoot( from );
			if ( !m_glow[left] )								// sic: on the other hand
				m_glow[left] = GN_AttachSprite( this, 2 - left, "sprites/rustbitglow.vmt", 0.5f, 0, kRenderGlow );
			if ( m_glow[left] )
			{
				m_glow[left]->SetBrightness( 200 );
				m_glow[left]->RemoveEffects( EF_NODRAW );
			}
		}
		break;
	case CLAW:
	case CLAW2:
		{
			CBaseEntity *victim = Blow( 80, GN_Skill( "sk_rustbit_claw_d" ), 10 );
			if ( !victim )
				break;
			Vector forward, up;
			GetVectors( &forward, NULL, &up );
			victim->SetAbsVelocity( victim->GetAbsVelocity() - forward * 20 + up * 20 );
			if ( victim->IsPlayer() )
				GN_Sound( victim, CHAN_WEAPON, "debris/bustflesh2.wav", 1, 0.8f, 50 );
		}
		break;
	default:
		BaseClass::HandleAnimEvent( event );
	}
}

int CGnRustbit::SelectSchedule()								// GetSchedule
{
	if ( m_NPCState == NPC_STATE_IDLE || m_NPCState == NPC_STATE_ALERT )
	{
		if ( HasCondition( COND_HEAR_DANGER ) )
			return SCHED_TAKE_COVER_FROM_BEST_SOUND;
		if ( HasCondition( COND_HEAR_COMBAT ) )
			return SCHED_INVESTIGATE_SOUND;
	}
	else if ( m_NPCState == NPC_STATE_COMBAT && !HasCondition( COND_ENEMY_DEAD ) && !HasCondition( COND_NEW_ENEMY ) )
	{
		if ( HasCondition( COND_HEAR_DANGER ) )
		{
			m_covers++;
			return SCHED_TAKE_COVER_FROM_BEST_SOUND;
		}
		if ( HasCondition( COND_CAN_MELEE_ATTACK1 ) )
			return SCHED_MELEE_ATTACK1;
		if ( HasCondition( COND_LIGHT_DAMAGE ) && !HasMemory( bits_MEMORY_FLINCHED ) )
		{
			m_covers++;
			Remember( bits_MEMORY_FLINCHED );
			return SCHED_SMALL_FLINCH;
		}
		const bool sees = HasCondition( COND_SEE_ENEMY );
		if ( sees && HasCondition( COND_ENEMY_FACING_ME ) && OccupyStrategySlotRange( SLOT_COVER, SLOT_COVER2 ) && m_covers < 3 )
		{
			m_covers++;
			return SCHED_GNR_EXPOSED;
		}
		if ( HasCondition( COND_CAN_RANGE_ATTACK1 ) && ( m_covers > 3 || OccupyStrategySlotRange( SQUAD_SLOT_ATTACK1, SQUAD_SLOT_ATTACK2 ) ) )
		{
			m_covers = 0;
			return SCHED_RANGE_ATTACK1;
		}
		if ( sees )
			return SCHED_COMBAT_FACE;
		if ( OccupyStrategySlotRange( SLOT_COVER, SLOT_COVER2 ) )
			return SCHED_TAKE_COVER_FROM_ENEMY;
	}
	return BaseClass::SelectSchedule();
}

int CGnRustbit::TranslateSchedule( int schedule )				// GetScheduleOfType
{
	switch ( schedule )
	{
	case SCHED_GNR_COVER_FAILED:
		return Unseen() > 10 ? SCHED_GNR_VOLLEYS : SCHED_GNR_FAIL;
	case SCHED_RANGE_ATTACK1:
		return SCHED_GNR_VOLLEYS;
	case SCHED_TAKE_COVER_FROM_ENEMY:
		return m_iHealth > 30 ? SCHED_GNR_COVER : SCHED_GNR_COVER_HURT;
	case SCHED_TAKE_COVER_FROM_BEST_SOUND:
		return SCHED_GNR_COVER_FROM_SOUND;
	case SCHED_CHASE_ENEMY:
		return SCHED_GNR_HUNT;
	case SCHED_FAIL:
		if ( m_NPCState == NPC_STATE_COMBAT )
			return SCHED_GNR_FAIL;
		break;
	case SCHED_ALERT_STAND:
		if ( m_NPCState == NPC_STATE_COMBAT )
			return SCHED_GNR_HIDE;
		break;
	}
	return BaseClass::TranslateSchedule( schedule );
}

AI_BEGIN_CUSTOM_NPC( monster_rustbit, CGnRustbit )
	DEFINE_SCHEDULE( SCHED_GNR_FAIL,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"		TASK_WAIT_FACE_ENEMY			2"
		"		TASK_SET_SCHEDULE				SCHEDULE:SCHED_CHASE_ENEMY"
		"	Interrupts"
		"		COND_LIGHT_DAMAGE"
		"		COND_HEAVY_DAMAGE"
		"		COND_CAN_RANGE_ATTACK1"
		"		COND_CAN_MELEE_ATTACK1"
		"		COND_PROVOKED" )
	DEFINE_SCHEDULE( SCHED_GNR_EXPOSED,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_SCHEDULE				SCHEDULE:SCHED_TAKE_COVER_FROM_ENEMY"
		"	Interrupts"
		"		COND_CAN_MELEE_ATTACK1" )
	DEFINE_SCHEDULE( SCHED_GNR_COVER_FAILED,					// TranslateSchedule never lets it through
		"	Tasks"
		"		TASK_SET_SCHEDULE				SCHEDULE:SCHED_GNR_FAIL"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GNR_COVER,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_WAIT						0.2"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_GNR_COVER_FAILED"
		"		TASK_FIND_COVER_FROM_ENEMY		0"
		"		TASK_RUN_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"		TASK_REMEMBER					MEMORY:INCOVER"
		"		TASK_FACE_ENEMY					0"
		"	Interrupts"
		"		COND_CAN_MELEE_ATTACK1"
		"		COND_NEW_ENEMY" )
	DEFINE_SCHEDULE( SCHED_GNR_COVER_HURT,						// slRustbitTakeCoverFromEnemy2: fire once, then run far away
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_WAIT						0.2"
		"		TASK_FACE_ENEMY					0"
		"		TASK_RANGE_ATTACK2				0"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_GNR_COVER_FAILED"
		"		TASK_FIND_FAR_NODE_COVER_FROM_ENEMY	384"
		"		TASK_RUN_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"		TASK_REMEMBER					MEMORY:INCOVER"
		"		TASK_FACE_ENEMY					0"
		"	Interrupts"
		"		COND_NEW_ENEMY" )
	DEFINE_SCHEDULE( SCHED_GNR_COVER_FROM_SOUND,
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_GNR_COVER_FAILED"
		"		TASK_STOP_MOVING				0"
		"		TASK_FIND_COVER_FROM_BEST_SOUND	0"
		"		TASK_RUN_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"		TASK_REMEMBER					MEMORY:INCOVER"
		"		TASK_TURN_LEFT					179"
		"	Interrupts"
		"		COND_NEW_ENEMY" )
	DEFINE_SCHEDULE( SCHED_GNR_HIDE,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"		TASK_WAIT						2"
		"		TASK_SET_SCHEDULE				SCHEDULE:SCHED_CHASE_ENEMY"
		"	Interrupts"
		"		COND_SEE_FEAR"
		"		COND_SEE_ENEMY"
		"		COND_LIGHT_DAMAGE"
		"		COND_HEAVY_DAMAGE"
		"		COND_PROVOKED"
		"		COND_NEW_ENEMY"
		"		COND_HEAR_DANGER" )
	DEFINE_SCHEDULE( SCHED_GNR_HUNT,
		"	Tasks"
		"		TASK_GET_PATH_TO_ENEMY			0"
		"		TASK_RUN_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"	Interrupts"
		"		COND_CAN_RANGE_ATTACK1"
		"		COND_CAN_MELEE_ATTACK1"
		"		COND_NEW_ENEMY"
		"		COND_HEAR_DANGER" )
	DEFINE_SCHEDULE( SCHED_GNR_VOLLEYS,							// slRustbitRange1
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_FACE_IDEAL					0"
		"		TASK_FACE_ENEMY					0"
		"		TASK_RANGE_ATTACK2				0"
		"		TASK_FACE_ENEMY					0"
		"		TASK_RANGE_ATTACK2				0"
		"	Interrupts"
		"		COND_CAN_MELEE_ATTACK1"
		"		COND_NEW_ENEMY" )
AI_END_CUSTOM_NPC()

//-----------------------------------------------------------------------------
// monster_rustbot: CRustbot. It punches, or charges up and sweeps a beam with its head; both frustrate it
//-----------------------------------------------------------------------------
enum { TASK_GNO_CHARGE = LAST_SHARED_TASK, TASK_GNO_FIRE };
enum
{
	SCHED_GNO_FAIL = LAST_SHARED_SCHEDULE, SCHED_GNO_COMBAT_FAIL, SCHED_GNO_BORG, SCHED_GNO_LINE_FAILED, SCHED_GNO_LINE_OF_FIRE, SCHED_GNO_CHARGE, SCHED_GNO_COMBAT_FACE,
	SCHED_GNO_WAIT_IN_COVER, SCHED_GNO_COVER_FAILED, SCHED_GNO_COVER, SCHED_GNO_SWEEP, SCHED_GNO_BEAM,
};

class CGnRustbot : public CGnRust
{
	DECLARE_CLASS( CGnRustbot, CGnRust );
	DECLARE_DATADESC();
	DEFINE_CUSTOM_AI;
public:
	enum { FLAG_BORG = 64 };									// stands still until it is hurt
	virtual GnKind Kind() { return FClassnameIs( this, "monster_rustbot_friendly" ) ? GN_PLAYER_ALLY : GN_ROBOT; }
	virtual int Species() { return 13; }
	virtual void Precache()
	{
		static const char *const sounds[] = { "alert1", "alert2", "attack1", "attack2", "die1", "die2", "idle1", "idle2", "pain1", "pain2", "plasma1", "p-up" };
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( UTIL_VarArgs( "rustbot/%s.wav", sounds[i] ) );
		PrecacheSound( "buttons/spark6.wav" );
		PrecacheSound( "lg_scorp/lg_scorp_attackb.wav" );
		PrecacheModel( "native/xbeam1.vmt" );
		PrecacheModel( "sprites/rustbeam_end.vmt" );
		PrecacheModel( "models/rustbot.mdl" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/rustbot.mdl", HULL_HUMAN );
		m_iHealth = GN_RandomHealth( "sk_rustbot_h" );
		m_calms = gpGlobals->curtime;
		m_agility = random->RandomFloat( 0, 1 );
		m_pitch = random->RandomInt( 0, 1 ) ? random->RandomInt( 109, 116 ) : 100;
		m_borg = HasSpawnFlags( FLAG_BORG );
		GN_SetController( this, 2, 0 );
		CapabilitiesAdd( bits_CAP_MOVE_GROUND | bits_CAP_SQUAD | bits_CAP_INNATE_RANGE_ATTACK1 | bits_CAP_INNATE_MELEE_ATTACK1 );
		NPCInit();
		UTIL_SetSize( this, Vector( -32, -32, 0 ), Vector( 32, 32, 64 ) );
		const Vector mins( -40, -40, 0 ), maxs( 40, 40, 64 );
		CollisionProp()->SetSurroundingBoundsType( USE_SPECIFIED_BOUNDS, &mins, &maxs );
		SetViewOffset( EyeOffset( ACT_IDLE ) );
	}
	virtual Vector EyeOffset( Activity ) { return Vector( 0, 0, 40 ); }
	virtual float MaxYawSpeed()
	{
		const Activity now = GetActivity();
		return now == ACT_IDLE || now == ACT_RUN ? 120 : now == ACT_WALK || now == ACT_TURN_LEFT || now == ACT_TURN_RIGHT ? 150 : 100;
	}
	virtual float Rate()										// sic: frustration would make it faster, but RunAI sets this after it
	{
		const Activity now = GetActivity();
		return now == ACT_RANGE_ATTACK1 ? 2.5f : now == ACT_MELEE_ATTACK1 ? m_agility / 2 + 1.3f : now == ACT_ARM ? 1.6f : 1;
	}
	virtual int MeleeAttack1Conditions( float dot, float distance )	// close, and room to swing
	{
		if ( distance >= 85 || dot <= 0.7f )
			return COND_NONE;
		trace_t tr;
		UTIL_TraceLine( GetAbsOrigin(), GetAbsOrigin() + Vector( 0, 0, 70 ), MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
		return tr.fraction == 1 ? COND_CAN_MELEE_ATTACK1 : COND_NONE;
	}
	virtual int RangeAttack1Conditions( float dot, float distance )	// its head or its body is turned to him
	{
		if ( !GetEnemy() || ( !m_onTarget && dot <= 0.95f ) || distance <= 480 )
			return COND_NONE;
		trace_t tr;
		UTIL_TraceLine( GetAbsOrigin(), GN_BodyOf( GetEnemy() ), MASK_SOLID_BRUSHONLY & ~CONTENTS_WINDOW, this, COLLISION_GROUP_NONE, &tr );
		return tr.fraction == 1 ? COND_CAN_RANGE_ATTACK1 : COND_NONE;
	}
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		CTakeDamageInfo mine = info;
		if ( info.GetDamageType() == DMG_ENERGYBEAM )
			mine.ScaleDamage( 0.5f );
		return BaseClass::OnTakeDamage( mine );
	}
	virtual void ResolveActivityToSequence( Activity activity, int &sequence, Activity &translated, Activity &weapon )	// SetActivity: it limps
	{
		CAI_BaseNPC::ResolveActivityToSequence( ( activity == ACT_WALK || activity == ACT_RUN ) && m_iHealth <= 50 ? ACT_WALK_HURT : activity, sequence, translated, weapon );
	}
	virtual void RunAI();
	virtual void PrescheduleThink();
	virtual void HandleAnimEvent( animevent_t *event );
	virtual void StartTask( const Task_t *task );
	virtual void RunTask( const Task_t *task )
	{
		if ( task->iTask != TASK_GNO_CHARGE && task->iTask != TASK_GNO_FIRE )
			BaseClass::RunTask( task );
		else if ( IsActivityFinished() )
			TaskComplete();
	}
	virtual int SelectSchedule();
	virtual int TranslateSchedule( int schedule );
	virtual void Event_Killed( const CTakeDamageInfo &info )
	{
		NoBeam();
		BaseClass::Event_Killed( info );
	}
	virtual void UpdateOnRemove()
	{
		NoBeam();
		BaseClass::UpdateOnRemove();
	}
	virtual void PainSound( const CTakeDamageInfo & ) { Say( CHAN_VOICE, random->RandomInt( 0, 1 ) ? "pain1" : "pain2" ); }
	virtual void DeathSound( const CTakeDamageInfo & ) { Say( CHAN_WEAPON, random->RandomInt( 0, 1 ) ? "die1" : "die2" ); }
	virtual void AlertSound()
	{
		static const char *const alerts[] = { "alert1", "alert2", "attack2" };
		Say( CHAN_VOICE, alerts[random->RandomInt( 0, 2 )] );
	}
	virtual void IdleSound();

private:
	enum { PUNCH = 1, BEAM_OFF, BEAM_ON };						// events
	void Say( int channel, const char *what, float volume = 1 ) { GN_Sound( this, channel, UTIL_VarArgs( "rustbot/%s.wav", what ), volume, 0.8f, m_pitch ); }
	void Sparks( int count, int frustration );
	void Beam();
	void NoBeam();
	void TurnHead( const Vector &to );
	EHANDLE m_beam[2];											// m_pBeam, m_pNoise
	CHandle<CSprite> m_end;										// m_pSprite
	float m_frustration, m_calms, m_agility;
	int m_head;													// how far it is turned
	bool m_borg, m_onTarget;
};
LINK_ENTITY_TO_CLASS( monster_rustbot, CGnRustbot );
LINK_ENTITY_TO_CLASS( monster_rustbot_friendly, CGnRustbot );
BEGIN_DATADESC( CGnRustbot )
	DEFINE_ARRAY( m_beam, FIELD_EHANDLE, 2 ),
	DEFINE_FIELD( m_end, FIELD_EHANDLE ),
	DEFINE_FIELD( m_frustration, FIELD_FLOAT ),
	DEFINE_FIELD( m_calms, FIELD_TIME ),
	DEFINE_FIELD( m_agility, FIELD_FLOAT ),
	DEFINE_FIELD( m_head, FIELD_INTEGER ),
	DEFINE_FIELD( m_borg, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_onTarget, FIELD_BOOLEAN ),
END_DATADESC()

static int s_question;											// g_fRustbotQuestion

void CGnRustbot::IdleSound()									// what they ask and answer each other isn't heard, but takes the place of a sound
{
	if ( s_question )
		s_question = 0;
	else if ( random->RandomInt( 0, 1 ) )
		s_question = ( random->RandomInt( 0, 2 ) + 1 ) % 3;
	else
		Say( CHAN_VOICE, random->RandomInt( 0, 1 ) ? "idle1" : "idle2" );
}

void CGnRustbot::Sparks( int count, int frustration )
{
	if ( frustration > m_frustration )
		return;
	if ( !count )
		count = random->RandomInt( 0, 3 );
	while ( count-- > 0 )
		CBaseEntity::Create( "gn_spark_shower", GetAbsOrigin() + Vector( random->RandomInt( -45, 44 ), random->RandomInt( -45, 44 ), random->RandomInt( 24, 53 ) ), vec3_angle );
}

void CGnRustbot::PrescheduleThink()
{
	BaseClass::PrescheduleThink();
	m_frustration = clamp( m_frustration, 0.0f, 10.0f );
	if ( m_frustration >= 5 && random->RandomInt( 0, 39 ) < 2 )
		Sparks( 1, 0 );
}

void CGnRustbot::RunAI()
{
	BaseClass::RunAI();
	if ( !IsAlive() || IsMarkedForDeletion() )
		return;
	m_onTarget = false;
	if ( GetActivity() == ACT_RANGE_ATTACK1 )
		Beam();
	if ( !GetEnemy() && m_calms < gpGlobals->curtime )
	{
		m_frustration -= 1;
		m_calms = gpGlobals->curtime + 2;
	}
	if ( m_NPCState == NPC_STATE_COMBAT )
		TurnHead( GetEnemyLKP() );
}

void CGnRustbot::TurnHead( const Vector &to )					// AimHead
{
	const Activity now = GetActivity();
	const int skill = g_pGameRules->GetSkillLevel();
	const float most = now != ACT_RANGE_ATTACK1 && now != ACT_ARM && now != ACT_DISARM ? 10 : skill == SKILL_MEDIUM ? 7 : skill == SKILL_HARD ? 10 : 5;
	const float turn = AngleNormalize( UTIL_VecToYaw( to - GetAbsOrigin() ) - m_head - GetAbsAngles().y );
	m_onTarget = fabs( turn ) < most;
	m_head += (int)clamp( turn, -most, most );
	if ( abs( m_head ) > 75 )
	{
		m_onTarget = false;
		m_head = clamp( m_head, -75, 75 );
	}
	GN_SetController( this, 2, m_head );
}

void CGnRustbot::NoBeam()										// DestroyBeam
{
	for ( int i = 0; i < 2; i++ )
	{
		if ( m_beam[i] )
			UTIL_Remove( m_beam[i] );
		m_beam[i] = NULL;
	}
	if ( m_end )
		m_end->Expand( 10, 500 );
	m_end = NULL;
	GN_StopSound( this, CHAN_WEAPON );
}

void CGnRustbot::Beam()											// UpdateBeam: it burns whatever the head points at
{
	if ( !m_beam[0] || !m_beam[1] || !m_end )
	{															// CreateBeam
		NoBeam();
		m_end = CSprite::SpriteCreate( "sprites/rustbeam_end.vmt", GetAbsOrigin(), false );
		m_end->SetScale( 0.75f );
		m_end->SetTransparency( kRenderGlow, 255, 255, 255, 200, kRenderFxNoDissipation );
		m_end->AddSpawnFlags( SF_SPRITE_TEMPORARY );
		for ( int i = 0; i < 2; i++ )
		{
			CBeam *beam = CBeam::BeamCreate( "native/xbeam1.vmt", 2 );	// sic: 40 and 55 at first, then 10 for both
			beam->PointsInit( GetAbsOrigin(), GetAbsOrigin() );
			beam->SetColor( 80, 120, 255 );
			beam->SetBrightness( 255 );
			beam->SetScrollRate( 5 );
			beam->SetNoise( 0.1f );
			if ( !i )
				beam->SetBeamFlags( FBEAM_SINENOISE );
			beam->AddSpawnFlags( SF_BEAM_TEMPORARY );
			m_beam[i] = beam;
		}
	}
	if ( GetEnemy() )
		GetMotor()->SetIdealYawToTarget( GetEnemyLKP() );
	Vector from, aim;
	QAngle angles;
	GetAttachment( 1, from, angles );
	angles = GetAbsAngles();
	angles.y += m_head;
	AngleVectors( angles, &aim );
	if ( GetEnemy() )
		aim.z = GN_ShootAt( GetEnemy(), GetEnemyLKP(), from ).z;
	trace_t tr;
	UTIL_TraceLine( from, from + aim * 2048, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
	for ( int i = 0; i < 2; i++ )
	{
		CBeam *beam = (CBeam *)m_beam[i].Get();
		beam->SetStartPos( tr.endpos );
		beam->SetEndPos( from );
		beam->RelinkBeam();
	}
	UTIL_SetOrigin( m_end, tr.endpos );
	CBaseEntity *hit = tr.m_pEnt;
	if ( tr.allsolid || tr.fraction == 1 || !hit || hit->m_takedamage == DAMAGE_NO )
		return;
	m_frustration -= 0.1f;
	CTakeDamageInfo info( this, this, (int)GN_Skill( "sk_rustbot_long_d" ), DMG_ENERGYBEAM );
	info.SetDamagePosition( tr.endpos );
	ClearMultiDamage();
	hit->DispatchTraceAttack( info, aim, &tr );
	if ( hit->IsPlayer() )
		GN_Sound( hit, CHAN_VOICE, "buttons/spark6.wav", 0.8f, 0.8f, 120 );
	ApplyMultiDamage();
}

void CGnRustbot::HandleAnimEvent( animevent_t *event )
{
	switch ( event->event )
	{
	case PUNCH:
		{
			Sparks( random->RandomInt( 1, 3 ), 6 );
			CSoundEnt::InsertSound( SOUND_DANGER, GetAbsOrigin(), 512, 0.2f );
			Say( CHAN_WEAPON, "attack1", 0.6f );
			CBaseEntity *victim = Blow( 128, GN_Skill( "sk_rustbot_melee_d" ), 15 );
			if ( !victim )
			{
				m_frustration += random->RandomInt( 0, 2 );
				break;
			}
			Vector forward, up;
			GetVectors( &forward, NULL, &up );
			victim->SetAbsVelocity( victim->GetAbsVelocity() - forward * 30 + up * 30 );
			if ( victim->IsPlayer() )
				GN_Sound( victim, CHAN_VOICE, "lg_scorp/lg_scorp_attackb.wav", 0.7f, 2, 40 );
			m_frustration += random->RandomInt( 2, 3 );
		}
		break;
	case BEAM_OFF:
		NoBeam();
		break;
	case BEAM_ON:
		Sparks( random->RandomInt( 0, 3 ), 5 );
		NoBeam();
		m_frustration += 2;
		Beam();
		CSoundEnt::InsertSound( SOUND_COMBAT, GetAbsOrigin(), 384, 0.3f );
		break;
	default:
		BaseClass::HandleAnimEvent( event );
	}
}

void CGnRustbot::StartTask( const Task_t *task )
{
	switch ( task->iTask )
	{
	case TASK_GNO_FIRE:
		Say( CHAN_WEAPON, "plasma1", 0.6f );
		SetIdealActivity( ACT_RANGE_ATTACK1 );
		break;
	case TASK_GNO_CHARGE:
		SetIdealActivity( ACT_ARM );
		CSoundEnt::InsertSound( SOUND_DANGER, GetAbsOrigin(), 1024, 0.3f );
		Say( CHAN_VOICE, "p-up", 0.6f );
		break;
	default:
		BaseClass::StartTask( task );
	}
}

int CGnRustbot::SelectSchedule()								// GetSchedule
{
	if ( m_borg )
	{
		if ( !HasCondition( COND_LIGHT_DAMAGE ) && !HasCondition( COND_HEAVY_DAMAGE ) )
			return SCHED_GNO_BORG;
		m_borg = false;
	}
	if ( !HasCondition( COND_SEE_ENEMY ) && ( HasCondition( COND_HEAR_PLAYER ) || HasCondition( COND_HEAR_COMBAT ) ) )
	{
		CSound *sound = GetBestSound();
		if ( sound && sound->IsSoundType( SOUND_PLAYER | SOUND_COMBAT ) )
			GetMotor()->SetIdealYawToTarget( sound->GetSoundOrigin() );
	}
	if ( HasCondition( COND_HEAR_DANGER ) )						// they place HIGH priority on running away from danger sounds
		return SCHED_TAKE_COVER_FROM_BEST_SOUND;
	if ( m_NPCState != NPC_STATE_COMBAT || HasCondition( COND_ENEMY_DEAD ) )
		return BaseClass::SelectSchedule();
	if ( HasCondition( COND_CAN_MELEE_ATTACK1 ) )
		return SCHED_MELEE_ATTACK1;
	if ( HasCondition( COND_NEW_ENEMY ) )
		return SCHED_GNO_LINE_OF_FIRE;
	if ( HasCondition( COND_HEAVY_DAMAGE ) )
		return SCHED_TAKE_COVER_FROM_ENEMY;
	if ( HasCondition( COND_CAN_RANGE_ATTACK1 ) )
		return SCHED_RANGE_ATTACK1;
	if ( HasCondition( COND_ENEMY_OCCLUDED ) )
		return SCHED_GNO_CHARGE;
	return HasCondition( COND_SEE_ENEMY ) ? SCHED_GNO_LINE_OF_FIRE : BaseClass::SelectSchedule();
}

int CGnRustbot::TranslateSchedule( int schedule )				// GetScheduleOfType
{
	switch ( schedule )
	{
	case SCHED_GNO_LINE_FAILED:
		return Unseen() > 10 ? TranslateSchedule( SCHED_FAIL ) : SCHED_GNO_BEAM;
	case SCHED_GNO_COVER_FAILED:
		return HasCondition( COND_CAN_RANGE_ATTACK1 ) ? SCHED_GNO_BEAM : TranslateSchedule( SCHED_FAIL );
	case SCHED_RANGE_ATTACK1:
		return SCHED_GNO_BEAM;
	case SCHED_COMBAT_FACE:
		return SCHED_GNO_COMBAT_FACE;
	case SCHED_TAKE_COVER_FROM_ENEMY:
		return SCHED_GNO_COVER;
	case SCHED_FAIL:
		return GetEnemy() ? SCHED_GNO_COMBAT_FAIL : SCHED_GNO_FAIL;
	}
	return BaseClass::TranslateSchedule( schedule );
}

AI_BEGIN_CUSTOM_NPC( monster_rustbot, CGnRustbot )
	DECLARE_TASK( TASK_GNO_CHARGE )
	DECLARE_TASK( TASK_GNO_FIRE )
	DEFINE_SCHEDULE( SCHED_GNO_FAIL,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"		TASK_WAIT						2"
		"		TASK_WAIT_PVS					0"
		"	Interrupts"
		"		COND_CAN_RANGE_ATTACK1"
		"		COND_CAN_MELEE_ATTACK1" )
	DEFINE_SCHEDULE( SCHED_GNO_COMBAT_FAIL,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"		TASK_WAIT_FACE_ENEMY			0"
		"		TASK_WAIT_PVS					0"
		"	Interrupts"
		"		COND_SEE_ENEMY"
		"		COND_CAN_RANGE_ATTACK1"
		"		COND_CAN_MELEE_ATTACK1"
		"		COND_NEW_ENEMY" )
	DEFINE_SCHEDULE( SCHED_GNO_BORG,							// the original begins it again and again
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"		TASK_WAIT_INDEFINITE			0"
		"	Interrupts"
		"		COND_LIGHT_DAMAGE"
		"		COND_HEAVY_DAMAGE" )
	DEFINE_SCHEDULE( SCHED_GNO_LINE_FAILED,						// TranslateSchedule never lets these two through
		"	Tasks"
		"		TASK_SET_SCHEDULE				SCHEDULE:SCHED_GNO_FAIL"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GNO_COVER_FAILED,
		"	Tasks"
		"		TASK_SET_SCHEDULE				SCHEDULE:SCHED_GNO_FAIL"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GNO_LINE_OF_FIRE,
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_GNO_LINE_FAILED"
		"		TASK_GET_PATH_TO_ENEMY			0"
		"		TASK_RUN_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"	Interrupts"
		"		COND_CAN_RANGE_ATTACK1"
		"		COND_CAN_MELEE_ATTACK1"
		"		COND_NEW_ENEMY"
		"		COND_HEAR_DANGER"
		"		COND_ENEMY_DEAD" )
	DEFINE_SCHEDULE( SCHED_GNO_CHARGE,
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_COMBAT_FACE"
		"		TASK_GET_PATH_TO_ENEMY			0"
		"		TASK_RUN_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"	Interrupts"
		"		COND_CAN_RANGE_ATTACK1"
		"		COND_CAN_MELEE_ATTACK1"
		"		COND_NEW_ENEMY"
		"		COND_HEAR_DANGER"
		"		COND_ENEMY_DEAD" )
	DEFINE_SCHEDULE( SCHED_GNO_COMBAT_FACE,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"		TASK_FACE_ENEMY					0"
		"		TASK_WAIT						1.5"
		"		TASK_SET_SCHEDULE				SCHEDULE:SCHED_GNO_SWEEP"
		"	Interrupts"
		"		COND_CAN_RANGE_ATTACK1"
		"		COND_CAN_MELEE_ATTACK1"
		"		COND_NEW_ENEMY"
		"		COND_ENEMY_DEAD" )
	DEFINE_SCHEDULE( SCHED_GNO_WAIT_IN_COVER,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"		TASK_WAIT_FACE_ENEMY			0.5"
		"	Interrupts"
		"		COND_CAN_RANGE_ATTACK1"
		"		COND_CAN_MELEE_ATTACK1"
		"		COND_NEW_ENEMY"
		"		COND_HEAR_DANGER" )
	DEFINE_SCHEDULE( SCHED_GNO_COVER,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_GNO_COVER_FAILED"
		"		TASK_WAIT						0.2"
		"		TASK_FIND_COVER_FROM_ENEMY		0"
		"		TASK_RUN_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"		TASK_REMEMBER					MEMORY:INCOVER"
		"		TASK_SET_SCHEDULE				SCHEDULE:SCHED_GNO_WAIT_IN_COVER"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GNO_SWEEP,
		"	Tasks"
		"		TASK_TURN_LEFT					179"
		"		TASK_WAIT						1"
		"		TASK_TURN_LEFT					179"
		"		TASK_WAIT						1"
		"	Interrupts"
		"		COND_SEE_ENEMY"
		"		COND_LIGHT_DAMAGE"
		"		COND_HEAVY_DAMAGE"
		"		COND_CAN_RANGE_ATTACK1"
		"		COND_CAN_MELEE_ATTACK1"
		"		COND_NEW_ENEMY"
		"		COND_HEAR_WORLD"
		"		COND_HEAR_PLAYER"
		"		COND_HEAR_DANGER" )
	DEFINE_SCHEDULE( SCHED_GNO_BEAM,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_FACE_IDEAL					0"
		"		TASK_GNO_CHARGE					0"
		"		TASK_GNO_FIRE					0"
		"		TASK_PLAY_SEQUENCE				ACTIVITY:ACT_DISARM"
		"	Interrupts" )
AI_END_CUSTOM_NPC()
