// monster_human_bandit, and what the demoman takes over from him
#ifndef GN_BANDIT_H
#define GN_BANDIT_H

#include "gn_monster.h"
#include "ai_squad.h"
#include "ai_squadslot.h"

Vector GN_BodyOf( CBaseEntity *enemy );						// CBaseMonster::BodyTarget

class CGnBandit : public CGnMonster
{
	DECLARE_CLASS( CGnBandit, CGnMonster );
	DECLARE_DATADESC();
protected:
	DEFINE_CUSTOM_AI;
public:
	CGnBandit() { m_drawn = 1; m_clip = CLIP; m_mecha = false; }

	virtual void Precache();
	virtual void Spawn();
	virtual GnKind Kind() { return GN_HUMAN_MILITARY; }
	virtual int Species() { return 3; }
	virtual float MaxYawSpeed();
	virtual Vector EyeOffset( Activity ) { return Vector( 0, 0, m_standing ? 60 : 32 ); }
	virtual int GetSoundInterests() { return SOUND_WORLD | SOUND_COMBAT | SOUND_PLAYER | SOUND_DANGER; }
	virtual bool FCanCheckAttacks() { return !HasCondition( COND_ENEMY_TOO_FAR ); }
	virtual bool InnateWeaponLOSCondition( const Vector &, const Vector &, bool ) { return true; }	// RangeAttack1Conditions looks for itself
	virtual int RangeAttack1Conditions( float dot, float distance );
	virtual int MeleeAttack1Conditions( float dot, float distance ) { return distance <= 64 && dot >= 0.7f ? COND_CAN_MELEE_ATTACK1 : COND_NONE; }
	virtual void GatherConditions();
	virtual void PrescheduleThink();
	virtual float Rate() { return GetActivity() == ACT_ROLL_LEFT || GetActivity() == ACT_ROLL_RIGHT ? 1.5f : 1.0f; }
	virtual int SelectSchedule();
	virtual int TranslateSchedule( int schedule );
	virtual void StartTask( const Task_t *task );
	virtual void RunTask( const Task_t *task );
	virtual void HandleAnimEvent( animevent_t *event );
	virtual void ResolveActivityToSequence( Activity activity, int &sequence, Activity &translated, Activity &weapon );
	virtual void PainSound( const CTakeDamageInfo &info );
	virtual void IdleSound();
	virtual void Event_Killed( const CTakeDamageInfo &info );

protected:
	enum { GUNS = 1, HEAD = 2, ARMOR = 3 };					// bodygroups
	enum { DRAWN = 0, HOLSTERED = 1, MINIGUN = 2, NONE = 3, HEADLESS = 4 };
	enum { CLIP = 18, MECHA_CLIP = 24 };
	enum { SHOOT_LEFT = 1, SHOOT_RIGHT, DRAW_, HOLSTER, FAST_LEFT, FAST_RIGHT, MECHAGUN = 8, PUNCH = 11 };
	enum Sentence { SAY_NONE = -1, SAY_GREN, SAY_ALERT, SAY_MONSTER, SAY_COVER, SAY_THROW, SAY_CHARGE, SAY_TAUNT };

	virtual bool HasGrenades() { return false; }			// the demoman
	void SpawnBandit();										// CBaseBandit::Spawn
	Vector GunPosition( int gun );
	Vector Aim( const Vector &from );
	bool Clear( const Vector &from, int gun );
	void Shoot( int gun );
	void ShootFast( int gun );
	bool CanRoll( const Vector &to );
	bool OkToSpeak();
	void JustSpoke();
	void Speak();
	void Play( const char *group );
	CGnBandit *Leader();
	void ShootMinigun();
	void DropGun( const char *name, int gun, float spin );

	bool m_standing, m_close, m_armed, m_firstEncounter;
	bool m_mecha;											// "MechaGunBandit": BANDIT_MACHINEGUN2, a minigun and armour
	int m_drawn, m_firing, m_clip, m_ammo, m_say, m_pitch;
	bool m_eluded;											// of the leader, for the whole squad
	float m_seen;
	float m_nextRoll;
	Vector m_rollStart;
};
enum
{
	SCHED_GNB_FAIL = LAST_SHARED_SCHEDULE,
	SCHED_GNB_COMBAT_FAIL,
	SCHED_GNB_VICTORY_DANCE,
	SCHED_GNB_ELOF_FAIL,
	SCHED_GNB_TAKECOVER_FAILED,
	SCHED_GNB_WAIT_IN_COVER,
	SCHED_GNB_SWEEP,
	SCHED_GNB_ESTABLISH_LINE_OF_FIRE,
	SCHED_GNB_FOUND_ENEMY,
	SCHED_GNB_COMBAT_FACE,
	SCHED_GNB_SIGNAL_SUPPRESS,
	SCHED_GNB_SUPPRESS,
	SCHED_GNB_TAKE_COVER,
	SCHED_GNB_TAKE_COVER_FROM_BEST_SOUND,
	SCHED_GNB_HIDE_RELOAD,
	SCHED_GNB_RELOAD,
	SCHED_GNB_RANGE_STAND,
	SCHED_GNB_RANGE_CROUCH,
	SCHED_GNB_DRAW,
	SCHED_GNB_DODGE_LEFT,
	SCHED_GNB_DODGE_RIGHT,
};
enum
{
	TASK_GNB_CHECK_FIRE = LAST_SHARED_TASK,
	TASK_GNB_SPEAK_SENTENCE,
	TASK_GNB_ROLL_LEFT,
	TASK_GNB_ROLL_RIGHT,
};
enum { COND_GNB_NOFIRE = LAST_SHARED_CONDITION };

#endif
