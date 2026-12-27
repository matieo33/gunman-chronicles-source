// monster_cricket: CCricket, cricket.cpp of the original, on Source's AI. It hops about when the player comes near, bursts at the first
// hit and is squashed when the player steps on it.
#include "cbase.h"
#include "ai_hull.h"
#include "ai_motor.h"
#include "player.h"
#include "gn_monster.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

enum { SCHED_GNC_JUMP = LAST_SHARED_SCHEDULE, SCHED_GNC_HOP };

class CGnCricket : public CGnMonster
{
	DECLARE_CLASS( CGnCricket, CGnMonster );
	DECLARE_DATADESC();
	DEFINE_CUSTOM_AI;
public:
	virtual void Precache()
	{
		static const char *const sounds[] = { "angry", "angry2", "angry3", "flinch", "idle1", "idle2", "idle3", "jump1", "jump2", "jump3", "splat1", "splat2", "splat3" };
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( UTIL_VarArgs( "cricket/cricket_%s.wav", sounds[i] ) );
		PrecacheModel( "models/cricket.mdl" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/cricket.mdl", HULL_TINY );				// 24 x 24 x 24
		m_iHealth = 1;
		m_nextHop = gpGlobals->curtime;
		m_firstHop = true;
		CapabilitiesAdd( bits_CAP_MOVE_GROUND | bits_CAP_INNATE_MELEE_ATTACK1 );
		NPCInit();
		SetViewOffset( Vector( 0, 0, 20 ) );
	}
	virtual Vector EyeOffset( Activity ) { return Vector( 0, 0, 20 ); }
	virtual Vector Core() { return GetAbsOrigin() + Vector( 0, 0, 10 ); }
	virtual Vector BodyTarget( const Vector &, bool ) { return Core(); }
	virtual GnKind Kind() { return GN_ALIEN_PREY; }
	virtual int Species() { return 5; }
	virtual float MaxYawSpeed() { return 180; }
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		CTakeDamageInfo bursts = info;
		bursts.SetDamageType( DMG_ALWAYSGIB );
		return BaseClass::OnTakeDamage( bursts );
	}
	virtual void Touch( CBaseEntity *other )					// SquashTouch
	{
		BaseClass::Touch( other );
		if ( other->IsPlayer() && GetFlags() & FL_ONGROUND )
			TakeDamage( CTakeDamageInfo( other, other, 100, DMG_CRUSH ) );
	}
	virtual int MeleeAttack1Conditions( float dot, float distance )
	{
		return GetFlags() & FL_ONGROUND && distance <= 256 && dot >= 0.65f ? COND_CAN_MELEE_ATTACK1 : COND_NONE;
	}
	virtual void Think()
	{
		BaseClass::Think();
		CBasePlayer *player = UTIL_GetLocalPlayer();			// RunAI
		if ( !player || !IsAlive() || gpGlobals->curtime < m_nextHop || ( player->GetAbsOrigin() + Vector( 0, 0, player->GetFlags() & FL_DUCKING ? 18 : 36 ) - GetAbsOrigin() ).Length() > 128 )
			return;
		const bool toHim = m_firstHop && random->RandomInt( 0, 99 ) < 30;
		if ( toHim )
			m_firstHop = false;
		m_nextHop = gpGlobals->curtime + random->RandomInt( 4, 6 );
		SetSchedule( toHim ? SCHED_FAIL : SCHED_GNC_HOP );
	}
	virtual void PrescheduleThink()
	{
		BaseClass::PrescheduleThink();
		if ( m_NPCState == NPC_STATE_COMBAT && random->RandomFloat( 0, 5 ) < 0.1f )
			IdleSound();
	}
	virtual int TranslateSchedule( int schedule )				// GetScheduleOfType
	{
		CBasePlayer *player = schedule == SCHED_FAIL ? UTIL_GetLocalPlayer() : NULL;
		if ( player )											// hop toward the player, turning 30 degrees too far
		{
			const float yaw = GetAbsAngles().y, turn = AngleNormalize( UTIL_VecToYaw( player->GetAbsOrigin() - GetAbsOrigin() ) - yaw );
			GetMotor()->SetIdealYaw( UTIL_AngleMod( yaw + turn + ( turn < 0 ? -30 : 30 ) ) );
			return SCHED_GNC_HOP;
		}
		if ( schedule == SCHED_GNC_HOP )
			GetMotor()->SetIdealYaw( random->RandomInt( 0, 360 ) );
		return schedule == SCHED_MELEE_ATTACK1 ? SCHED_GNC_JUMP : BaseClass::TranslateSchedule( schedule );
	}
	virtual void StartTask( const Task_t *task )
	{
		if ( task->iTask != TASK_MELEE_ATTACK1 )
			return BaseClass::StartTask( task );
		// The headcrab's jump, without an enemy to aim at
		Say( CHAN_WEAPON, "jump%d" );							// sic: two times in three the original makes a second one, which replaces this one
		SetIdealActivity( ACT_LEAP );
		SetGroundEntity( NULL );
		UTIL_SetOrigin( this, GetLocalOrigin() + Vector( 0, 0, 1 ) );
		Vector forward, up;
		GetVectors( &forward, NULL, &up );
		SetAbsVelocity( Vector( forward.x, forward.y, up.z ) * 350 );
	}
	virtual void RunTask( const Task_t *task )
	{
		if ( task->iTask != TASK_MELEE_ATTACK1 )
			return BaseClass::RunTask( task );
		if ( !IsActivityFinished() )
			return;
		TaskComplete();
		SetIdealActivity( ACT_IDLE );
	}
	virtual void IdleSound() { Say( CHAN_VOICE, "idle%d" ); }
	virtual void AlertSound()
	{
		static const char *const sounds[] = { "angry", "angry2", "angry3" };
		Say( CHAN_VOICE, sounds[random->RandomInt( 0, 2 )] );
	}
	virtual void PainSound( const CTakeDamageInfo & ) { Say( CHAN_VOICE, "flinch" ); }

protected:
	virtual void GibSound() { Say( CHAN_BODY, "splat%d" ); }

private:
	void Say( int channel, const char *what )
	{
		char name[32];
		V_snprintf( name, sizeof( name ), what, random->RandomInt( 1, 3 ) );
		GN_Sound( this, channel, UTIL_VarArgs( "cricket/cricket_%s.wav", name ), 1, 2 );
	}
	float m_nextHop;											// when the player's nearness may set off another hop
	bool m_firstHop;											// the first one may go for him
};
LINK_ENTITY_TO_CLASS( monster_cricket, CGnCricket );
BEGIN_DATADESC( CGnCricket )
	DEFINE_FIELD( m_nextHop, FIELD_TIME ),
	DEFINE_FIELD( m_firstHop, FIELD_BOOLEAN ),
END_DATADESC()

AI_BEGIN_CUSTOM_NPC( monster_cricket, CGnCricket )
	DEFINE_SCHEDULE( SCHED_GNC_JUMP,							// CricketRAFast
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_FACE_IDEAL					0"
		"		TASK_MELEE_ATTACK1				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"	Interrupts"
		"		COND_ENEMY_OCCLUDED"
		"		COND_NO_PRIMARY_AMMO" )
	DEFINE_SCHEDULE( SCHED_GNC_HOP,								// CricketRandomJump
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_FACE_IDEAL					0"
		"		TASK_MELEE_ATTACK1				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"	Interrupts" )
AI_END_CUSTOM_NPC()
