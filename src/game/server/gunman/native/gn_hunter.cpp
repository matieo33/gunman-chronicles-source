// Those that leap and bite: monster_beak and monster_beakbirther (beak.cpp of the original), monster_xenome (xenome.cpp) and monster_ourano
// (ourano.cpp). They share most of their schedules. "sic" marks what looks like a mistake there.
#include "cbase.h"
#include "ai_hull.h"
#include "ai_motor.h"
#include "ai_senses.h"
#include "ai_squad.h"
#include "movevars_shared.h"
#include "npcevent.h"
#include "player.h"
#include "soundent.h"
#include "gn_bandit.h"
#include "gn_explosive.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static int ACT_EAT, ACT_THREAT_DISPLAY;							// Source has no such activities of its own

enum
{
	TASK_GNH_EAT = LAST_SHARED_TASK,							// face the food and chew
	TASK_GNH_THREAT,											// roar, if it hasn't for a while
	TASK_GNH_LEAP_AWAY,											// a short hop in a random direction
	TASK_GNH_TO_LEADER,
	TASK_GNH_POUNCE,											// the beak's leap
	TASK_GNH_LEAP_START, TASK_GNH_LEAP_FLY, TASK_GNH_LEAP_LAND,	// slJumpAir, defaultai.cpp
};
enum
{
	SCHED_GNH_ROAR = LAST_SHARED_SCHEDULE, SCHED_GNH_URGENT, SCHED_GNH_EAT, SCHED_GNH_PRETEND_EAT, SCHED_GNH_LOOK_AROUND, SCHED_GNH_COMBAT_FAIL, SCHED_GNH_FAIL,
	SCHED_GNH_POUNCE, SCHED_GNH_LEAP, SCHED_GNH_LEAP_NOW, SCHED_GNH_BITE, SCHED_GNH_OURANO_ROAR, SCHED_GNH_OURANO_COMBAT_FAIL, SCHED_GNH_OURANO_FAIL,
};

class CGnHunter : public CGnMonster
{
	DECLARE_CLASS( CGnHunter, CGnMonster );
	DECLARE_DATADESC();
	DEFINE_CUSTOM_AI;
public:
	virtual int GetSoundInterests() { return SOUND_WORLD | SOUND_COMBAT | SOUND_CARCASS | SOUND_MEAT | SOUND_GARBAGE | SOUND_DANGER | SOUND_PLAYER; }
	virtual float MaxYawSpeed()
	{
		switch ( GetActivity() )
		{
		case ACT_CROUCHIDLE:
			return 0;
		case ACT_IDLE:
		case ACT_WALK:
		case ACT_TURN_LEFT:
		case ACT_TURN_RIGHT:
			return 90;
		case ACT_LEAP:
			return 30;
		default:
			return 120;
		}
	}
	virtual bool CanFlinch() { return false; }					// SelectSchedule says when
	virtual void StartTask( const Task_t *task );
	virtual void RunTask( const Task_t *task );

protected:
	virtual void Threat() {}									// what is heard with it
	virtual void Chew() {}
	void Thrown( const Vector &velocity )
	{
		SetGroundEntity( NULL );
		SetAbsVelocity( velocity );
	}
	void Fits( const Vector &mins, const Vector &maxs, float eyes )	// it finds its way like a man: the original's hull 1 is 72 high
	{
		UTIL_SetSize( this, mins, maxs );
		SetViewOffset( Vector( 0, 0, eyes ) );
		m_eyes = eyes;
	}
	virtual Vector EyeOffset( Activity ) { return Vector( 0, 0, m_eyes ); }
	int Startled();												// what it does in alert state about noise and pain, or SCHED_NONE
	int Flinches() { return random->RandomInt( 0, 99 ) >= 10 ? SCHED_NONE : random->RandomInt( 0, 99 ) < 30 ? SCHED_SMALL_FLINCH : SCHED_BIG_FLINCH; }
	int m_pitch;
	bool m_relaxed;												// no enemy since the last one died: it may go after food
	float m_nextSound;											// pain, chewing and roars wait until then
	float m_eyes;
};
LINK_ENTITY_TO_CLASS( gn_hunter, CGnHunter );
BEGIN_DATADESC( CGnHunter )
	DEFINE_FIELD( m_pitch, FIELD_INTEGER ),
	DEFINE_FIELD( m_relaxed, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_nextSound, FIELD_TIME ),
	DEFINE_FIELD( m_eyes, FIELD_FLOAT ),
END_DATADESC()

int CGnHunter::Startled()
{
	if ( HasCondition( COND_HEAR_COMBAT ) || HasCondition( COND_HEAR_DANGER ) || HasCondition( COND_HEAR_BULLET_IMPACT ) )
	{
		CSound *sound = GetBestSound();
		if ( sound && sound->SoundType() & ( SOUND_COMBAT | SOUND_DANGER ) )
		{
			m_relaxed = false;
			GetMotor()->SetIdealYawToTarget( sound->GetSoundOrigin() );
			return SCHED_GNH_URGENT;
		}
	}
	if ( !HasCondition( COND_LIGHT_DAMAGE ) && !HasCondition( COND_HEAVY_DAMAGE ) )
		return SCHED_NONE;
	m_relaxed = false;
	const int flinch = Flinches();
	return flinch ? flinch : SCHED_TAKE_COVER_FROM_ORIGIN;
}

void CGnHunter::StartTask( const Task_t *task )
{
	switch ( task->iTask )
	{
	case TASK_GNH_EAT:
		SetIdealActivity( (Activity)ACT_EAT );
		break;
	case TASK_GNH_THREAT:
		if ( m_nextSound < gpGlobals->curtime )
		{
			SetIdealActivity( (Activity)ACT_THREAT_DISPLAY );
			m_nextSound = gpGlobals->curtime + 9;
			Threat();
		}
		else
			TaskFail( "Not again so soon" );
		break;
	case TASK_GNH_LEAP_AWAY:
		{
			GetMotor()->SetIdealYaw( UTIL_AngleMod( GetMotor()->GetIdealYaw() + random->RandomFloat( -20, 20 ) ) );
			if ( HasCondition( COND_SEE_ENEMY ) )
			{
				TaskFail( "Sees its enemy" );
				break;
			}
			SetIdealActivity( ACT_LEAP );
			Vector velocity;
			GetVectors( &velocity, NULL, NULL );
			velocity *= 100 * random->RandomFloat( -1, 1 );
			velocity.z += random->RandomFloat( 0.1f, 0.4f ) * sv_gravity.GetFloat() * 0.5f;
			velocity.x += random->RandomFloat( -0.4f, 0.4f ) * sv_gravity.GetFloat() * 0.5f;
			Thrown( velocity );
		}
		break;
	case TASK_GNH_TO_LEADER:
		SetTarget( m_pSquad && m_pSquad->GetLeader() ? m_pSquad->GetLeader() : this );
		TaskComplete();
		break;
	case TASK_GNH_LEAP_START:
		SetIdealActivity( ACT_HOP );
		break;
	case TASK_GNH_LEAP_FLY:
		SetIdealActivity( ACT_FLY );
		break;
	case TASK_GNH_LEAP_LAND:
		SetIdealActivity( ACT_LAND );
		break;
	default:
		BaseClass::StartTask( task );
	}
}

void CGnHunter::RunTask( const Task_t *task )
{
	switch ( task->iTask )
	{
	case TASK_GNH_THREAT:
	case TASK_GNH_LEAP_START:
		if ( IsActivityFinished() )
			TaskComplete();
		break;
	case TASK_GNH_EAT:											// sic: it eats until something interrupts it
		if ( IsActivityFinished() && m_nextSound < gpGlobals->curtime )
		{
			m_nextSound = gpGlobals->curtime + 9;
			Chew();
		}
		break;
	case TASK_GNH_LEAP_AWAY:
		GetMotor()->UpdateYaw();
		if ( GetFlags() & FL_ONGROUND || IsActivityFinished() )
			TaskComplete();
		break;
	case TASK_GNH_POUNCE:
		if ( GetFlags() & FL_ONGROUND || GetAbsVelocity() == vec3_origin )
			TaskComplete();
		break;
	case TASK_GNH_LEAP_FLY:
		GetMotor()->UpdateYaw();
		if ( GetFlags() & FL_ONGROUND )
			TaskComplete();
		break;
	case TASK_GNH_LEAP_LAND:
		GetMotor()->SetIdealYawToTargetAndUpdate( GetEnemyLKP() );
		if ( IsActivityFinished() )
			TaskComplete();
		break;
	default:
		BaseClass::RunTask( task );
	}
}

AI_BEGIN_CUSTOM_NPC( gn_hunter, CGnHunter )
	DECLARE_ACTIVITY( ACT_EAT )
	DECLARE_ACTIVITY( ACT_THREAT_DISPLAY )
	DECLARE_TASK( TASK_GNH_EAT )
	DECLARE_TASK( TASK_GNH_THREAT )
	DECLARE_TASK( TASK_GNH_LEAP_AWAY )
	DECLARE_TASK( TASK_GNH_TO_LEADER )
	DECLARE_TASK( TASK_GNH_POUNCE )
	DECLARE_TASK( TASK_GNH_LEAP_START )
	DECLARE_TASK( TASK_GNH_LEAP_FLY )
	DECLARE_TASK( TASK_GNH_LEAP_LAND )

	DEFINE_SCHEDULE( SCHED_GNH_ROAR,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_GNH_THREAT					0"
		"		TASK_SET_SCHEDULE				SCHEDULE:SCHED_CHASE_ENEMY"
		"	Interrupts"
		"		COND_LIGHT_DAMAGE"
		"		COND_HEAVY_DAMAGE" )
	DEFINE_SCHEDULE( SCHED_GNH_URGENT,
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_CHASE_ENEMY_FAILED"
		"		TASK_GNH_LEAP_AWAY				0"
		"		TASK_SET_SCHEDULE				SCHEDULE:SCHED_TAKE_COVER_FROM_ORIGIN"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GNH_EAT,
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_GNH_PRETEND_EAT"
		"		TASK_STOP_MOVING				0"
		"		TASK_STORE_LASTPOSITION			0"
		"		TASK_GET_PATH_TO_BESTSCENT		0"
		"		TASK_WALK_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"		TASK_GNH_EAT					0"
		"	Interrupts"
		"		COND_LIGHT_DAMAGE"
		"		COND_HEAVY_DAMAGE"
		"		COND_HEAR_COMBAT"
		"		COND_HEAR_DANGER" )
	DEFINE_SCHEDULE( SCHED_GNH_PRETEND_EAT,						// the food can't be reached: go stand by the squad leader and chew
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_IDLE_STAND"
		"		TASK_STOP_MOVING				0"
		"		TASK_STORE_LASTPOSITION			0"
		"		TASK_GNH_TO_LEADER				0"
		"		TASK_MOVE_TO_TARGET_RANGE		100"
		"		TASK_GNH_EAT					0"
		"	Interrupts"
		"		COND_LIGHT_DAMAGE"
		"		COND_HEAVY_DAMAGE"
		"		COND_HEAR_COMBAT"
		"		COND_HEAR_DANGER" )
	DEFINE_SCHEDULE( SCHED_GNH_LOOK_AROUND,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_PLAY_SEQUENCE				ACTIVITY:ACT_SPECIAL_ATTACK1"
		"		TASK_FACE_ENEMY					0"
		"	Interrupts"
		"		COND_LIGHT_DAMAGE"
		"		COND_HEAVY_DAMAGE"
		"		COND_PROVOKED"
		"		COND_NEW_ENEMY"
		"		COND_HEAR_COMBAT"
		"		COND_HEAR_PLAYER"
		"		COND_HEAR_DANGER" )
	DEFINE_SCHEDULE( SCHED_GNH_COMBAT_FAIL,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_FACE_ENEMY					0"
		"		TASK_GNH_THREAT					0"
		"		TASK_FACE_ENEMY					0"
		"	Interrupts"
		"		COND_NEW_ENEMY"
		"		COND_CAN_MELEE_ATTACK1"
		"		COND_CAN_MELEE_ATTACK2"
		"		COND_HEAVY_DAMAGE" )
	DEFINE_SCHEDULE( SCHED_GNH_FAIL,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_GNH_THREAT					0"
		"		TASK_WAIT_FACE_ENEMY			1"
		"		TASK_WAIT_PVS					0"
		"	Interrupts"
		"		COND_NEW_ENEMY"
		"		COND_CAN_MELEE_ATTACK1"
		"		COND_CAN_MELEE_ATTACK2"
		"		COND_LIGHT_DAMAGE"
		"		COND_HEAVY_DAMAGE"
		"		COND_HEAR_DANGER"
		"		COND_HEAR_PLAYER" )
	DEFINE_SCHEDULE( SCHED_GNH_POUNCE,							// slBeakJumpMelee
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_CHASE_ENEMY_FAILED"
		"		TASK_FACE_ENEMY					0"
		"		TASK_STOP_MOVING				0"
		"		TASK_GNH_POUNCE					0"
		"		TASK_SET_SCHEDULE				SCHEDULE:SCHED_CHASE_ENEMY"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GNH_LEAP,							// slXenomeJumpMelee
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_CHASE_ENEMY_FAILED"
		"		TASK_FACE_ENEMY					0"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_SCHEDULE				SCHEDULE:SCHED_GNH_LEAP_NOW"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GNH_LEAP_NOW,						// slJumpAir
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_GNH_LEAP_START				0"
		"		TASK_GNH_LEAP_FLY				0"
		"		TASK_STOP_MOVING				0"
		"		TASK_GNH_LEAP_LAND				0"
		"		TASK_FACE_ENEMY					0"
		"	Interrupts"
		"		COND_LIGHT_DAMAGE"
		"		COND_HEAVY_DAMAGE" )
	DEFINE_SCHEDULE( SCHED_GNH_BITE,							// slOuranoMeleeAttack
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_FACE_ENEMY					0"
		"		TASK_MELEE_ATTACK1				0"
		"	Interrupts"
		"		COND_NEW_ENEMY"
		"		COND_ENEMY_DEAD"
		"		COND_LIGHT_DAMAGE"
		"		COND_HEAVY_DAMAGE"
		"		COND_ENEMY_OCCLUDED" )
	DEFINE_SCHEDULE( SCHED_GNH_OURANO_COMBAT_FAIL,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_FACE_ENEMY					0"
		"		TASK_GNH_THREAT					0"
		"		TASK_WAIT_RANDOM				7"
		"	Interrupts"
		"		COND_NEW_ENEMY"
		"		COND_CAN_MELEE_ATTACK1"
		"		COND_HEAVY_DAMAGE" )
	DEFINE_SCHEDULE( SCHED_GNH_OURANO_FAIL,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_GNH_THREAT					0"
		"		TASK_WAIT_FACE_ENEMY			1"
		"		TASK_WAIT_RANDOM				2"
		"		TASK_WAIT_PVS					0"
		"	Interrupts"
		"		COND_NEW_ENEMY"
		"		COND_CAN_MELEE_ATTACK1"
		"		COND_LIGHT_DAMAGE"
		"		COND_HEAVY_DAMAGE"
		"		COND_HEAR_DANGER"
		"		COND_HEAR_PLAYER" )
AI_END_CUSTOM_NPC()

//-----------------------------------------------------------------------------
// monster_beak: CBeak. Each is born with its own strength and stamina
//-----------------------------------------------------------------------------
class CGnBeak : public CGnHunter
{
	DECLARE_CLASS( CGnBeak, CGnHunter );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		static const char *const sounds[] = { "attack1", "attack2", "suffer", "alert1", "pain1", "pain2", "die1", "die2", "eating", "roar" };
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( UTIL_VarArgs( "beak/%s.wav", sounds[i] ) );
		PrecacheModel( "models/beak.mdl" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/beak.mdl", HULL_HUMAN );
		m_iHealth = GN_RandomHealth( "sk_tube_h" );				// sic: skill.cfg has no health for the beak
		m_relaxed = true;
		const float strength = random->RandomFloat( 0, 1 );
		m_stamina = 1 - strength;
		m_pitch = 60 + (int)( strength * 15 );
		CapabilitiesAdd( bits_CAP_MOVE_GROUND | bits_CAP_SQUAD | bits_CAP_INNATE_MELEE_ATTACK1 | bits_CAP_INNATE_MELEE_ATTACK2 );
		NPCInit();
		Fits( Vector( -16, -16, 0 ), Vector( 16, 16, 40 ), 40 );
	}
	virtual GnKind Kind() { return GN_ALIEN_BEAK; }
	virtual int Species() { return 15; }
	virtual float Rate()										// RunAI: running at a near enemy, those with stamina speed up
	{
		if ( !GetEnemy() || GetActivity() != ACT_RUN )
			return 1;
		const int range = m_stamina * 400 + 400;
		const float distance = ( GetAbsOrigin() - GetEnemy()->WorldSpaceCenter() ).Length2D();
		return distance < range ? ( range - distance ) / range + 1 : 1;
	}
	virtual int MeleeAttack1Conditions( float, float distance )
	{
		return GetIdealActivity() != ACT_MELEE_ATTACK2 && GetEnemy() && GetEnemy()->GetGroundEntity() != this && distance <= 48 ? COND_CAN_MELEE_ATTACK1 : COND_NONE;
	}
	virtual int MeleeAttack2Conditions( float, float distance )
	{
		return m_nextLeap <= gpGlobals->curtime && distance <= 240 && GetEnemy() ? COND_CAN_MELEE_ATTACK2 : COND_NONE;
	}
	virtual int OnTakeDamage( const CTakeDamageInfo &info )		// beaks don't hurt each other
	{
		return info.GetAttacker() && FClassnameIs( info.GetAttacker(), "monster_beak" ) ? 0 : BaseClass::OnTakeDamage( info );
	}
	virtual Activity GetDeathActivity() { return ACT_DIEVIOLENT; }
	virtual void Touch( CBaseEntity *other );
	virtual void HandleAnimEvent( animevent_t *event );
	virtual void StartTask( const Task_t *task );
	virtual int SelectSchedule();
	virtual int TranslateSchedule( int schedule );
	virtual void IdleSound()
	{
		if ( !random->RandomInt( 0, 5 ) )
			Say( "suffer" );
	}
	virtual void AlertSound() { Say( "alert1" ); }
	virtual void DeathSound( const CTakeDamageInfo & ) { Say( random->RandomInt( 0, 1 ) ? "die1" : "die2" ); }
	virtual void PainSound( const CTakeDamageInfo & )
	{
		if ( m_nextSound >= gpGlobals->curtime )
			return;
		Say( random->RandomInt( 0, 1 ) ? "pain1" : "pain2" );
		m_nextSound = gpGlobals->curtime + 1;
	}

protected:
	virtual void Threat() { Say( "roar" ); }
	virtual void Chew() { Say( "eating" ); }

private:
	enum { BITE = 4, BITE2, BITE3, SCRAPE, SCRAPE2 = 9 };		// events
	void Say( const char *what, int channel = CHAN_VOICE, float volume = 1 ) { GN_Sound( this, channel, UTIL_VarArgs( "beak/%s.wav", what ), volume, 0.8f, m_pitch ); }
	float m_nextLeap, m_stamina;
	bool m_scrapes;												// whoever it touches in the air is hurt
};
LINK_ENTITY_TO_CLASS( monster_beak, CGnBeak );
BEGIN_DATADESC( CGnBeak )
	DEFINE_FIELD( m_nextLeap, FIELD_TIME ),
	DEFINE_FIELD( m_stamina, FIELD_FLOAT ),
	DEFINE_FIELD( m_scrapes, FIELD_BOOLEAN ),
END_DATADESC()

void CGnBeak::Touch( CBaseEntity *other )						// LeapTouch
{
	BaseClass::Touch( other );
	if ( !m_scrapes || other->IsSolidFlagSet( FSOLID_TRIGGER ) || other->m_takedamage == DAMAGE_NO || GN_KindOf( other ) == Kind() || GetFlags() & FL_ONGROUND )
		return;													// sic: it goes on being dangerous
	const float damage = GN_Skill( "sk_beak_scrape_d" );
	other->TakeDamage( CTakeDamageInfo( this, this, damage, DMG_SLASH ) );
	if ( other->IsPlayer() || other->IsNPC() )
	{
		Bleed( other, damage );
		HitSound( other );
	}
	m_scrapes = false;
}

void CGnBeak::HandleAnimEvent( animevent_t *event )				// Attack
{
	const int what = event->event;
	const bool scrapes = what == SCRAPE || what == SCRAPE2;
	if ( !scrapes && ( what < BITE || what > BITE3 ) )
	{
		BaseClass::HandleAnimEvent( event );
		return;
	}
	CSoundEnt::InsertSound( SOUND_COMBAT, GetAbsOrigin(), 1024, 0.2f );
	m_scrapes |= scrapes;
	CBaseEntity *victim = Blow( what == BITE2 || what == BITE3 ? 70 : 60, (int)GN_Skill( scrapes ? "sk_beak_scrape_d" : "sk_beak_bite_d" ), 5 );
	if ( victim )
		HitSound( victim );
}

void CGnBeak::StartTask( const Task_t *task )
{
	if ( task->iTask == TASK_MELEE_ATTACK1 )
		Say( "attack1", CHAN_WEAPON );
	if ( task->iTask != TASK_GNH_POUNCE )
	{
		BaseClass::StartTask( task );
		return;
	}
	m_nextLeap = gpGlobals->curtime + 3;
	SetIdealActivity( ACT_MELEE_ATTACK2 );
	Say( "attack2", CHAN_WEAPON, 0.7f );
	const float up = sv_gravity.GetFloat() * 0.625f;
	Vector jump;
	if ( !GetEnemy() )
	{
		GetVectors( &jump, NULL, NULL );
		Thrown( jump * 500 + Vector( 0, 0, up * 0.4f ) );
		return;
	}
	jump = GN_BodyOf( GetEnemy() ) - GetAbsOrigin();
	float lead = jump.Length();
	// It doesn't lead a far enemy that isn't running the same way
	const Vector moves = GetEnemy()->GetAbsVelocity();
	if ( DotProduct( moves.Normalized(), jump.Normalized() ) < 0.4f && lead > 100 )
		lead = 0;
	jump += moves * lead;										// sic: its speed times its distance
	const float speed = MIN( jump.Length() * 2.5f, 500 );
	Thrown( jump.Normalized() * speed + Vector( 0, 0, up * 0.3f ) );
}

int CGnBeak::SelectSchedule()									// GetSchedule
{
	if ( m_NPCState == NPC_STATE_ALERT )
	{
		const int startled = Startled();
		if ( startled )
			return startled;
		if ( m_relaxed && SmellsFood() )
			return SCHED_GNH_EAT;
	}
	else if ( m_NPCState == NPC_STATE_COMBAT )
	{
		if ( HasCondition( COND_ENEMY_DEAD ) )
		{
			m_relaxed = true;
			return BaseClass::SelectSchedule();
		}
		if ( HasCondition( COND_LIGHT_DAMAGE ) || HasCondition( COND_HEAVY_DAMAGE ) )
		{
			m_relaxed = false;
			const int flinch = Flinches();
			if ( flinch )
				return flinch;
		}
		if ( HasCondition( COND_CAN_MELEE_ATTACK1 ) )
			return SCHED_MELEE_ATTACK1;
		if ( HasCondition( COND_CAN_MELEE_ATTACK2 ) )
			return SCHED_MELEE_ATTACK2;
	}
	return BaseClass::SelectSchedule();
}

int CGnBeak::TranslateSchedule( int schedule )					// GetScheduleOfType
{
	switch ( schedule )
	{
	case SCHED_IDLE_STAND:
		return IsLeader() ? SCHED_GNH_LOOK_AROUND : BaseClass::TranslateSchedule( schedule );
	case SCHED_CHASE_ENEMY_FAILED:
		return SCHED_GNH_LOOK_AROUND;
	case SCHED_MELEE_ATTACK1:
		return IsLeader() && random->RandomInt( 0, 99 ) < 5 ? SCHED_GNH_ROAR : BaseClass::TranslateSchedule( schedule );
	case SCHED_MELEE_ATTACK2:
		return SCHED_GNH_POUNCE;
	case SCHED_FAIL:
		if ( m_NPCState != NPC_STATE_COMBAT )
			return SCHED_GNH_FAIL;
		if ( GN_InPlayersPVS( this ) )
			return SCHED_GNH_COMBAT_FAIL;
	}
	return BaseClass::TranslateSchedule( schedule );
}

//-----------------------------------------------------------------------------
// monster_beakbirther: CBeakBirther, a floating sack that bursts at the first deadly hit
//-----------------------------------------------------------------------------
class CGnBirther : public CGnMonster
{
	DECLARE_CLASS( CGnBirther, CGnMonster );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "models/beakqueen.mdl" );
		PrecacheModel( "models/beakqueengib.mdl" );
		PrecacheModel( "models/beakbryo.mdl" );
		for ( int i = 1; i <= 3; i++ )
			PrecacheSound( UTIL_VarArgs( "beak/qbroar%d.wav", i ) );
		PrecacheSound( "beak/qbdie.wav" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/beakqueen.mdl", HULL_TINY_CENTERED );
		m_iHealth = 150;
		AddFlag( FL_FLY );
		NPCInit();
		SetMoveType( MOVETYPE_NONE );							// sic: MonsterInit makes it one that walks, but it never moves
		UTIL_SetSize( this, Vector( -10, -10, -10 ), Vector( 10, 10, 10 ) );
		const Vector mins( -140, -140, 0 ), maxs( 140, 140, 300 );
		CollisionProp()->SetSurroundingBoundsType( USE_SPECIFIED_BOUNDS, &mins, &maxs );
	}
	virtual GnKind Kind() { return GN_HUMAN_MILITARY; }			// sic: the bandits'
	virtual int Species() { return 16; }
	virtual float MaxYawSpeed() { return 0; }
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		CTakeDamageInfo bursts = info;
		bursts.AddDamageType( DMG_ALWAYSGIB );
		return BaseClass::OnTakeDamage( bursts );
	}
	virtual bool CorpseGib( const CTakeDamageInfo &info )		// sic: its own spray has no picture
	{
		for ( int i = random->RandomInt( 4, 8 ); i > 0; i-- )
			ThrowGib( "models/beakbryo.mdl", 1.2f, 0 );
		GN_LeaveRemains( this, "models/beakqueengib.mdl", "bodygib#start", "bodygib#idle", 0, false );
		m_onBurst.FireOutput( this, this );
		return BaseClass::CorpseGib( info );
	}
	virtual void HandleAnimEvent( animevent_t *event )
	{
		if ( event->event == ROARS )
			GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "beak/qbroar%d.wav", random->RandomInt( 1, 3 ) ) );
		else
			BaseClass::HandleAnimEvent( event );
	}
	virtual void DeathSound( const CTakeDamageInfo & ) { GN_Sound( this, CHAN_VOICE, "beak/qbdie.wav" ); }
	virtual int SelectSchedule()								// GetSchedule
	{
		if ( m_NPCState == NPC_STATE_SCRIPT )
			return BaseClass::SelectSchedule();
		if ( HasCondition( COND_LIGHT_DAMAGE ) || HasCondition( COND_HEAVY_DAMAGE ) )
			return SCHED_SMALL_FLINCH;
		return HasCondition( COND_HEAR_COMBAT ) || HasCondition( COND_HEAR_DANGER ) || HasCondition( COND_HEAR_PLAYER ) || HasCondition( COND_HEAR_WORLD )
			? SCHED_STANDOFF : SCHED_IDLE_STAND;
	}
private:
	enum { ROARS = 1 };
	COutputEvent m_onBurst;										// its "target"
};
LINK_ENTITY_TO_CLASS( monster_beakbirther, CGnBirther );
BEGIN_DATADESC( CGnBirther )
	DEFINE_OUTPUT( m_onBurst, "OnBurst" ),
END_DATADESC()

//-----------------------------------------------------------------------------
// xenomeshot: CXenomeShot, the xenome's dart, which sticks in the world
//-----------------------------------------------------------------------------
class CGnDart : public CGnExplosive
{
	DECLARE_CLASS( CGnDart, CGnExplosive );
public:
	virtual void Precache() { PrecacheModel( "models/spike.mdl" ); }
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/spike.mdl" );
		SetSolid( SOLID_BBOX );
		SetMoveType( MOVETYPE_FLY );
		UTIL_SetSize( this, vec3_origin, vec3_origin );
		m_takedamage = DAMAGE_NO;
	}
	virtual void Touch( CBaseEntity *other )					// TouchShot
	{
		if ( other->IsSolidFlagSet( FSOLID_TRIGGER ) )
			return;
		SetTouch( NULL );
		if ( other->m_takedamage != DAMAGE_NO )
			other->TakeDamage( CTakeDamageInfo( this, this, GN_Skill( "sk_xenomedart_d" ), DMG_GENERIC ) );
		else if ( other->IsWorld() )
		{
			const Vector way = GetAbsVelocity().Normalized();
			UTIL_SetOrigin( this, GetAbsOrigin() - way * 12 );
			AddSolidFlags( FSOLID_NOT_SOLID );
			SetAbsVelocity( vec3_origin );
			GN_Sparks( GetAbsOrigin() );
			GN_Sparks( GetAbsOrigin() );
			SetThink( &CBaseEntity::SUB_Remove );
			SetNextThink( gpGlobals->curtime + 10 );
			return;
		}
		UTIL_Remove( this );
	}
	virtual void Think()
	{
		if ( IsSolidFlagSet( FSOLID_NOT_SOLID ) )
			UTIL_Remove( this );
	}
};
LINK_ENTITY_TO_CLASS( xenomeshot, CGnDart );

//-----------------------------------------------------------------------------
// monster_xenome: CXenome. It fades in and out of sight
//-----------------------------------------------------------------------------
class CGnXenome : public CGnHunter
{
	DECLARE_CLASS( CGnXenome, CGnHunter );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		static const char *const sounds[] = { "call", "clawattack_1", "clawattack_2", "diesimple", "dieviolent_1", "dieviolent_2", "foot1", "foot1a", "foot2", "foot2a",
			"pain1", "pain2", "shoot", "sight1", "sight2" };
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( UTIL_VarArgs( "xenome/xenome_%s.wav", sounds[i] ) );
		PrecacheModel( "models/xenome.mdl" );
		UTIL_PrecacheOther( "xenomeshot" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/xenome.mdl", HULL_HUMAN );
		m_iHealth = GN_Skill( "sk_xenome_h" );
		m_pitch = random->RandomInt( 80, 100 );
		SetRenderMode( kRenderTransTexture );					// it starts out of sight
		SetRenderColorA( 0 );
		CapabilitiesAdd( bits_CAP_MOVE_GROUND | bits_CAP_SQUAD | bits_CAP_INNATE_RANGE_ATTACK1 | bits_CAP_INNATE_MELEE_ATTACK1 | bits_CAP_INNATE_MELEE_ATTACK2 );
		NPCInit();
		Fits( Vector( -16, -16, 0 ), Vector( 16, 16, 48 ), 40 );
	}
	virtual GnKind Kind() { return GetRenderColor().a < 55 ? GN_ALIEN_CRITTER : GN_ALIEN_TUBE; }	// a faded one passes for a critter
	virtual int Species() { return 19; }
	virtual float Rate()
	{
		switch ( GetActivity() )
		{
		case ACT_LAND:
			return 1.8f;
		case ACT_RANGE_ATTACK1:
		case ACT_MELEE_ATTACK1:
		case ACT_WALK:
		case ACT_RUN:
			return 1.4f;
		default:
			return 1.3f;
		}
	}
	virtual bool InnateWeaponLOSCondition( const Vector &, const Vector &, bool ) { return true; }
	virtual int MeleeAttack1Conditions( float, float distance ) { return GetIdealActivity() != ACT_MELEE_ATTACK2 && distance <= 48 && GetEnemy() ? COND_CAN_MELEE_ATTACK1 : COND_NONE; }
	virtual int MeleeAttack2Conditions( float, float )			// the leap, at an enemy that faces it
	{
		return m_nextLeap <= gpGlobals->curtime && HasCondition( COND_SEE_ENEMY ) && HasCondition( COND_ENEMY_FACING_ME ) ? COND_CAN_MELEE_ATTACK2 : COND_NONE;
	}
	virtual int RangeAttack1Conditions( float, float distance )
	{
		if ( !GetEnemy() || HasCondition( COND_ENEMY_OCCLUDED ) || distance <= 84 || distance > 2048 )
			return COND_NONE;
		for ( int right = 1; right >= 0; right-- )
		{
			trace_t tr;
			UTIL_TraceLine( Side( right ), GN_BodyOf( GetEnemy() ), MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
			if ( tr.fraction == 1 || tr.m_pEnt == GetEnemy() )
				return COND_CAN_RANGE_ATTACK1;
		}
		return COND_NONE;
	}
	virtual void Think()
	{
		BaseClass::Think();
		if ( !IsMarkedForDeletion() )
			Fade();
	}
	virtual void Touch( CBaseEntity *other );
	virtual void HandleAnimEvent( animevent_t *event );
	virtual void StartTask( const Task_t *task )
	{
		if ( task->iTask == TASK_MELEE_ATTACK1 )
			Claw();
		BaseClass::StartTask( task );
	}
	virtual int SelectSchedule();
	virtual int TranslateSchedule( int schedule );
	virtual void AlertSound() { Say( CHAN_VOICE, random->RandomInt( 0, 1 ) ? "sight1" : "sight2" ); }
	virtual void PainSound( const CTakeDamageInfo & ) { Say( CHAN_BODY, random->RandomInt( 0, 1 ) ? "pain1" : "pain2" ); }

private:
	enum { SHOOT_LEFT = 2, SHOOT_RIGHT, CLAW, CLAW2, LEAP, LEAP2, LANDED };	// events
	void Say( int channel, const char *what, float volume = 1 ) { GN_Sound( this, channel, UTIL_VarArgs( "xenome/xenome_%s.wav", what ), volume, 0.8f, m_pitch ); }
	void Claw() { GN_Sound( this, CHAN_WEAPON, UTIL_VarArgs( "xenome/xenome_clawattack_%d.wav", random->RandomInt( 1, 2 ) ), 1, 0.8f, 80 ); }
	void Scratched( CBaseEntity *victim ) { GN_Sound( victim, CHAN_VOICE, "lg_scorp/lg_scorp_attackb.wav", 1, 2, 140 ); }	// AttackHitSound
	Vector Side( int right )									// GetShootPosition: a dart comes from either side of the head
	{
		Vector aside, up;
		GetVectors( NULL, &aside, &up );
		return GetAbsOrigin() + aside * ( right ? 25 : -25 ) + up * 20;
	}
	void Fade();
	float m_nextLeap, m_nextFade;
	bool m_leaps;
};
LINK_ENTITY_TO_CLASS( monster_xenome, CGnXenome );
BEGIN_DATADESC( CGnXenome )
	DEFINE_FIELD( m_nextLeap, FIELD_TIME ),
	DEFINE_FIELD( m_nextFade, FIELD_TIME ),
	DEFINE_FIELD( m_leaps, FIELD_BOOLEAN ),
END_DATADESC()

// RunAI: it fades out while it stalks and fades in when it attacks, is in the air, has no enemy or is dying
void CGnXenome::Fade()
{
	if ( gpGlobals->curtime < m_nextFade || m_lifeState == LIFE_DEAD )
		return;
	m_nextFade = gpGlobals->curtime + 0.1f;
	const int skill = g_pGameRules->GetSkillLevel();
	const Activity now = GetActivity();
	int wanted = skill == SKILL_HARD ? 0 : skill == SKILL_MEDIUM ? 15 : 45;
	if ( now == ACT_TURN_LEFT || now == ACT_TURN_RIGHT )
		wanted = 20;
	else
		wanted += now == ACT_RANGE_ATTACK1 || now == ACT_MELEE_ATTACK1 ? 255 : 10;
	if ( HasCondition( COND_ENEMY_DEAD ) )
		wanted = 255;
	if ( !GetEnemy() )
		wanted += 90;
	if ( !( GetFlags() & FL_ONGROUND ) )
		wanted += 125;
	wanted = m_lifeState != LIFE_ALIVE ? 255 : clamp( wanted, 0, 255 );
	const int light = GetRenderColor().a;
	if ( light > wanted )
	{
		SetRenderColorA( MAX( light - 30, wanted ) );
		SetRenderMode( kRenderTransTexture );
	}
	else if ( light < wanted )
	{
		SetRenderColorA( MIN( light + 50, wanted ) );
		if ( GetRenderColor().a == 255 )
		{
			SetRenderMode( kRenderNormal );
			m_nRenderFX = kRenderFxNone;
		}
	}
}

void CGnXenome::Touch( CBaseEntity *other )						// LeapTouch
{
	BaseClass::Touch( other );
	if ( !m_leaps || other->IsSolidFlagSet( FSOLID_TRIGGER ) || other->m_takedamage == DAMAGE_NO || GN_KindOf( other ) == Kind() || GetFlags() & FL_ONGROUND )
		return;
	other->TakeDamage( CTakeDamageInfo( this, this, GN_Skill( "sk_xenomemelee_d" ), DMG_SLASH ) );
	if ( other->IsPlayer() || other->IsNPC() )
	{
		Bleed( other, GN_Skill( "sk_beak_scrape_d" ) );			// sic
		Scratched( other );
	}
	m_leaps = false;
}

void CGnXenome::HandleAnimEvent( animevent_t *event )
{
	switch ( event->event )
	{
	case SHOOT_LEFT:
	case SHOOT_RIGHT:											// ShootDart
		if ( GetEnemy() )
		{
			const Vector from = Side( event->event == SHOOT_RIGHT ), way = GN_ShootAt( GetEnemy(), GetEnemyLKP(), from );
			QAngle angles;
			VectorAngles( way, angles );
			CBaseEntity::Create( "xenomeshot", from, angles, this )->SetAbsVelocity( way * 2000 );
			Say( CHAN_VOICE, "shoot", 0.5f );
		}
		break;
	case CLAW:
	case CLAW2:
		if ( CBaseEntity *victim = Blow( 64, GN_Skill( "sk_xenomemelee_d" ), 10 ) )
		{
			Claw();
			if ( victim->IsPlayer() )
				Scratched( victim );
		}
		break;
	case LEAP:
	case LEAP2:
		{
			Vector forward;
			GetVectors( &forward, NULL, NULL );
			Thrown( forward * 500 + Vector( 0, 0, sv_gravity.GetFloat() * 0.625f * 0.7f ) );
			m_nextLeap = gpGlobals->curtime + 3;
			m_leaps = true;
		}
		break;
	case LANDED:
		break;
	default:
		BaseClass::HandleAnimEvent( event );
	}
}

int CGnXenome::SelectSchedule()									// GetSchedule
{
	if ( m_NPCState == NPC_STATE_ALERT )
	{
		const int startled = Startled();
		if ( startled )
			return startled;
	}
	else if ( m_NPCState == NPC_STATE_COMBAT && !HasCondition( COND_ENEMY_DEAD ) )
	{
		if ( HasCondition( COND_LIGHT_DAMAGE ) || HasCondition( COND_HEAVY_DAMAGE ) )
		{
			const int flinch = Flinches();
			if ( flinch )
				return flinch;
			if ( HasCondition( COND_CAN_MELEE_ATTACK2 ) )
				return SCHED_MELEE_ATTACK2;
		}
		if ( HasCondition( COND_CAN_MELEE_ATTACK1 ) )
			return SCHED_MELEE_ATTACK1;
		if ( HasCondition( COND_CAN_MELEE_ATTACK2 ) )
			return SCHED_MELEE_ATTACK2;
	}
	return BaseClass::SelectSchedule();
}

int CGnXenome::TranslateSchedule( int schedule )				// GetScheduleOfType
{
	switch ( schedule )
	{
	case SCHED_MELEE_ATTACK1:
		return IsLeader() && random->RandomInt( 0, 99 ) < 5 ? SCHED_GNH_ROAR : BaseClass::TranslateSchedule( schedule );
	case SCHED_MELEE_ATTACK2:
		return SCHED_GNH_LEAP;
	case SCHED_FAIL:
		if ( m_NPCState != NPC_STATE_COMBAT )
			return SCHED_GNH_FAIL;
		if ( GN_InPlayersPVS( this ) )
			return SCHED_GNH_COMBAT_FAIL;
	}
	return BaseClass::TranslateSchedule( schedule );
}

//-----------------------------------------------------------------------------
// monster_ourano: COurano, on the player's side. It stands about until something provokes it. It is never in a squad: MonsterInit
// takes back what its Spawn says about that (sic)
//-----------------------------------------------------------------------------
class CGnOurano : public CGnHunter
{
	DECLARE_CLASS( CGnOurano, CGnHunter );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		static const char *const sounds[] = { "BigFlinch_F0", "Bite_F0", "Chew_F0", "DieDrastic_F0", "DieSimple_F0", "FootStep1", "FootStep2", "FootStep3", "FootStep4",
			"Idle_2_F0", "Idle_F0", "MoveAttack_FirstStep", "MoveAttack_JawSnap", "MoveAttack_SecondStep", "MoveAttack_Vocals", "QuickAttack_F0", "Roar_F0", "SeePlayer", "SmallFlinch_F0" };
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( UTIL_VarArgs( "ourano/Ourano_%s.wav", sounds[i] ) );
		PrecacheModel( "models/ourano.mdl" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/ourano.mdl", HULL_HUMAN );
		m_iHealth = GN_RandomHealth( "sk_ourano_h" );
		m_idles = true;
		CapabilitiesAdd( bits_CAP_MOVE_GROUND | bits_CAP_INNATE_MELEE_ATTACK1 );
		NPCInit();
		Fits( Vector( -32, -32, 0 ), Vector( 32, 32, 60 ), 40 );
		const Vector mins( -48, -48, 0 ), maxs( 48, 48, 72 );
		CollisionProp()->SetSurroundingBoundsType( USE_SPECIFIED_BOUNDS, &mins, &maxs );
	}
	virtual GnKind Kind() { return GN_PLAYER_ALLY; }
	virtual int Species() { return 7; }
	virtual int GetSoundInterests() { return SOUND_WORLD | SOUND_COMBAT | SOUND_PLAYER | SOUND_MEAT | SOUND_DANGER | SOUND_GARBAGE; }
	virtual float MaxYawSpeed()
	{
		const Activity now = GetActivity();
		return now == ACT_IDLE || now == ACT_RUN ? 40 : now == ACT_WALK ? 50 : 60;
	}
	virtual int MeleeAttack1Conditions( float, float distance ) { return distance <= 96 && GetEnemy() ? COND_CAN_MELEE_ATTACK1 : COND_NONE; }
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		CallForHelp( "monster_ourano", 512 );
		if ( random->RandomFloat( 0, 1 ) < 0.3f )
			UTIL_BloodDrips( GetAbsOrigin(), RandomVector( -1, 1 ), BLOOD_COLOR_RED, 10 );
		CTakeDamageInfo mine = info;
		if ( info.GetAttacker() && FClassnameIs( info.GetAttacker(), "monster_raptor" ) )
			mine.ScaleDamage( 3 );
		return BaseClass::OnTakeDamage( mine );
	}
	virtual void HandleAnimEvent( animevent_t *event )
	{
		if ( event->event != BITE && event->event != BITE2 )
		{
			BaseClass::HandleAnimEvent( event );
			return;
		}
		CBaseEntity *victim = Blow( 96, GN_Skill( "sk_ourano_d" ), 15 );
		if ( !victim )
			return;
		Vector forward;
		GetVectors( &forward, NULL, NULL );
		victim->SetAbsVelocity( victim->GetAbsVelocity() - forward * 30 + Vector( 0, 0, 30 ) );
		HitSound( victim );
	}
	virtual void PrescheduleThink()								// RunAI
	{
		BaseClass::PrescheduleThink();
		if ( HasMemory( bits_MEMORY_PROVOKED ) )
			m_idles = false;
	}
	virtual void RunTask( const Task_t *task )
	{
		if ( task->iTask != TASK_GNH_EAT )
			BaseClass::RunTask( task );
		else if ( IsActivityFinished() )
			TaskComplete();
	}
	virtual int SelectSchedule();
	virtual int TranslateSchedule( int schedule );
	virtual void AlertSound() { Say( CHAN_VOICE, "SeePlayer" ); }
	virtual void IdleSound()
	{
		if ( m_nextSound >= gpGlobals->curtime )
			return;
		m_nextSound = gpGlobals->curtime + 5;
		Say( CHAN_VOICE, random->RandomInt( 0, 1 ) ? "Idle_F0" : "Idle_2_F0" );
	}
	virtual void PainSound( const CTakeDamageInfo & )
	{
		if ( m_nextSound >= gpGlobals->curtime )
			return;
		m_nextSound = gpGlobals->curtime + 1;
		Say( CHAN_BODY, "SmallFlinch_F0" );
	}

private:
	enum { BITE = 1, BITE2 };									// events
	void Say( int channel, const char *what ) { GN_Sound( this, channel, UTIL_VarArgs( "ourano/Ourano_%s.wav", what ) ); }
	bool m_idles;												// m_bBorg
};
LINK_ENTITY_TO_CLASS( monster_ourano, CGnOurano );
BEGIN_DATADESC( CGnOurano )
	DEFINE_FIELD( m_idles, FIELD_BOOLEAN ),
END_DATADESC()

int CGnOurano::SelectSchedule()									// GetSchedule
{
	if ( m_idles )
		for ( int i = COND_HEAR_DANGER; i <= COND_HEAR_SPOOKY; i++ )
			ClearCondition( i );
	const bool hurt = HasCondition( COND_LIGHT_DAMAGE ) || HasCondition( COND_HEAVY_DAMAGE );
	if ( m_NPCState == NPC_STATE_IDLE && SmellsFood() )
		return SCHED_GNH_EAT;
	if ( m_NPCState == NPC_STATE_COMBAT )
	{
		if ( HasCondition( COND_ENEMY_DEAD ) )
		{
			m_idles = true;
			return BaseClass::SelectSchedule();
		}
		if ( HasCondition( COND_CAN_MELEE_ATTACK1 ) )
			return SCHED_MELEE_ATTACK1;
	}
	if ( hurt && ( m_NPCState == NPC_STATE_COMBAT || m_NPCState == NPC_STATE_ALERT ) )
	{
		m_idles = false;
		return HasMemory( bits_MEMORY_FLINCHED ) ? SCHED_TAKE_COVER_FROM_ORIGIN : random->RandomInt( 0, 99 ) < 75 ? SCHED_SMALL_FLINCH : SCHED_BIG_FLINCH;
	}
	return m_NPCState == NPC_STATE_COMBAT ? SCHED_CHASE_ENEMY : BaseClass::SelectSchedule();
}

int CGnOurano::TranslateSchedule( int schedule )				// GetScheduleOfType
{
	if ( schedule == SCHED_MELEE_ATTACK1 )
		return SCHED_GNH_BITE;
	if ( schedule == SCHED_FAIL && m_NPCState != NPC_STATE_COMBAT )
		return SCHED_GNH_OURANO_FAIL;
	if ( schedule == SCHED_FAIL && GN_InPlayersPVS( this ) )
		return SCHED_GNH_OURANO_COMBAT_FAIL;
	return BaseClass::TranslateSchedule( schedule );
}
