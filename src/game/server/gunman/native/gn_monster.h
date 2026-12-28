// What all monsters of the original have in common: CBaseMonster, on Source's CAI_BaseNPC
#ifndef GN_MONSTER_H
#define GN_MONSTER_H

#include "ai_basenpc.h"
#include "gn_level.h"
#include "gn_tables.h"

CBaseEntity *GN_ThrowGib( CBaseCombatCharacter *from, const char *model, float speed, int body, bool smokes = false );	// CBaseMonster::SpawnGib
void GN_ThrowHumanGibs( CBaseCombatCharacter *from );
void GN_LeaveRemains( CBaseEntity *of, const char *model, const char *sequence, const char *then, float turn, bool fades );	// beakbirther_gib and the like
void GN_ShowBloodDecal( const trace_t &tr, const char *name );	// UTIL_DecalTrace
int GN_ScriptMove( CAI_BaseNPC *npc );						// m_fMoveTo of the script it is in: 6 to 8 are the original's own (gn_script.cpp)
void GN_Shell( CBaseEntity *entity, int amount, int r = 150, int g = 0, int b = 255 );	// kRenderFxGlowShell; 0: none
class CGib *GN_MakeGib( const char *model, int body, int blood, float life );
bool GN_InPlayersPVS( CBaseEntity *entity );				// FIND_CLIENT_IN_PVS

inline Vector GN_PevOrigin( CBaseEntity *entity )			// the original's players have their origin in the middle
{
	return entity->GetAbsOrigin() + Vector( 0, 0, !entity->IsPlayer() ? 0 : entity->GetFlags() & FL_DUCKING ? 18 : 36 );
}

CBaseEntity *GN_BestInSight( CBaseEntity *who, float reach );	// Look and BestVisibleEnemy, for those without Source's AI

// A new monster says its kind and its species; relations, blood, gibs and view follow from the tables (gn_tables.cpp).
class CGnMonster : public CAI_BaseNPC
{
	DECLARE_CLASS( CGnMonster, CAI_BaseNPC );
	DECLARE_DATADESC();
public:
	virtual GnKind Kind() { return GN_NONE; }				// Classify of the original
	virtual int Relation( CBaseEntity *target ) { return GN_TableRelation( this, target ); }	// IRelationship, for those with a mind of their own
	virtual Vector Core() { return WorldSpaceCenter(); }	// Center of the original, by the box that SetObjectCollisionBox gives it
	bool Moans();												// TakeDamage: a cry of pain only when the last hurt is more than three seconds past
	virtual int Species() { return 0; }						// MonsterType: 0 has no row, its Spawn sets blood and view itself
	virtual Class_T Classify() { return CLASS_NONE; }		// HL2's rules for its own classes are not for us
	virtual Disposition_t IRelationType( CBaseEntity *target ) { return GN_Disposition( GN_Relation( this, target ) ); }
	virtual int IRelationPriority( CBaseEntity *target ) { return GN_Priority( GN_Relation( this, target ) ); }
	virtual bool IsValidEnemy( CBaseEntity *enemy );
	virtual void Precache();
	virtual void Activate();
	virtual void NPCInit();									// MonsterInit
	virtual bool InitSquad();
	bool IsLeader();
	void CallForHelp( const char *name, float reach );		// its kin near by hear of its enemy
	Vector LKP() { return GetEnemyLKP() + GN_PevOrigin( GetEnemy() ) - GetEnemy()->GetAbsOrigin(); }	// m_vecEnemyLKP
	virtual float GetHitgroupDamageMultiplier( int group, const CTakeDamageInfo &info );
	virtual void GatherConditions();
	virtual CBaseEntity *BestEnemy() { return IsCalm() ? NULL : BaseClass::BestEnemy(); }
	bool IsCalm() const { return m_calm > gpGlobals->curtime; }
	virtual void StartTask( const Task_t *task );
	virtual void RunTask( const Task_t *task );
	virtual void SetTurnActivity();
	virtual bool ShouldPlayIdleSound() { return false; }		// RunAI does it, also where no player can see it
	virtual int TranslateSchedule( int schedule );
	virtual void RunAI()
	{
		if ( ( m_NPCState == NPC_STATE_IDLE || m_NPCState == NPC_STATE_ALERT ) && random->RandomInt( 0, 99 ) == 0 && !( GetFlags() & FL_SWIM ) )
			IdleSound();										// sic: the original means the spawnflag "gag" and looks at pev->flags
		BaseClass::RunAI();
		if ( !m_flLastEventCheck )								// a new animation begins now: ResetSequenceInfo. Source would play the last 0.1 s of it at once
		{
			m_flAnimTime = gpGlobals->curtime;
			m_over = false;
		}
		if ( m_lifeState != LIFE_DEAD )							// before the animation goes on
			SetPlaybackRate( Rate() );
	}
	virtual float Rate() { return GetPlaybackRate(); }		// what its RunAI sets pev->framerate to
	virtual float GetIdealSpeed() const { return BaseClass::GetIdealSpeed() * m_flPlaybackRate; }		// MoveExecute: Source leaves the rate out
	virtual bool EndsThoughtWithTask()							// StartTask of the original already finishes these two
	{
		const Task_t *task = GetTask();
		return !task || ( task->iTask != TASK_SET_ACTIVITY && task->iTask != TASK_STOP_MOVING );
	}
	virtual bool FCanCheckAttacks() { return GetEnemy() == m_watched && BaseClass::FCanCheckAttacks(); }	// Look only sees the enemy it had: attacks come one thought after a new one
	virtual int SelectSchedule()								// GetSchedule, schedule.cpp:1502: every new enemy wakes it. Source leaves that out for one it knows
	{
		if ( m_NPCState == NPC_STATE_COMBAT && GetEnemy() && HasCondition( COND_NEW_ENEMY ) && !HasCondition( COND_ENEMY_DEAD ) )
			return SCHED_WAKE_ANGRY;
		return BaseClass::SelectSchedule();
	}
	virtual float GetLastVisibleCycle( CStudioHdr *model, int sequence ) { return 1 - Ahead( model, sequence ); }
	virtual bool IsActivityFinished()							// one that loops is so only before each new round
	{
		return BaseClass::IsActivityFinished() && ( !SequenceLoops() || GetCycle() + Ahead( GetModelPtr(), GetSequence() ) >= 1 );
	}
	virtual void DispatchAnimEvents( CBaseAnimating *handler );
	void PickIdle( Activity activity, int &ideal );										// MonsterThink: the next animation of one that stands around
	virtual void Think();
	virtual void Event_Killed( const CTakeDamageInfo &info );
	virtual void Event_Dying( const CTakeDamageInfo &info );	// BecomeDead
	virtual int OnTakeDamage_Dying( const CTakeDamageInfo &info );
	virtual int OnTakeDamage_Dead( const CTakeDamageInfo &info );	// DeadTakeDamage
	virtual bool QuerySeeEntity( CBaseEntity *entity, bool onlyHateOrFear );
	virtual void HandleAnimEvent( animevent_t *event );
	virtual bool CanBecomeRagdoll() { return false; }
	virtual bool IsLightDamage( const CTakeDamageInfo &info ) { return info.GetDamage() > 0; }
	virtual bool IsHeavyDamage( const CTakeDamageInfo &info ) { return info.GetDamage() >= 20; }
	virtual void TraceAttack( const CTakeDamageInfo &info, const Vector &dir, trace_t *tr, CDmgAccumulator *sum );
	virtual bool ShouldGib( const CTakeDamageInfo &info );
	virtual bool CorpseGib( const CTakeDamageInfo &info );
protected:
	virtual void GibSound() { GN_Sound( this, CHAN_WEAPON, "common/bodysplat.wav" ); }
	void Prepare( const char *model, Hull_t hull );			// what every Spawn begins with
	void TakeSpecies();										// MonsterInit: blood and view of the table
	void Bleed( CBaseEntity *victim, float damage );		// TraceBleed after a blow
	CBaseEntity *BestInSight( float reach ) { return GN_BestInSight( this, reach ); }
	CBaseEntity *StrikeEnemy( float reach, float damage, int punch, int knock );	// CheckEnemyMeleeHit: whom it met
	CBaseEntity *StrikeAhead( float reach, float damage, int type );	// CheckTraceHullAttack: whom it met
	CBaseEntity *Blow( float reach, float damage, float punch );	// the same with a kick and blood; gives only those who live
	bool NoFriendlyFire();									// CSquadMonster::NoFriendlyFire
	bool SmellsFood();										// bits_COND_SMELL_FOOD
	bool LooksAtMe( float how );							// the enemy; how: the dot product of its way of looking
	bool Swerve( float unless );							// a detour, unless the enemy is as near as that
	void HitSound( CBaseEntity *victim ) { GN_Sound( victim, CHAN_VOICE, "lg_scorp/lg_scorp_attackb.wav", 0.25f, 2, 60 ); }	// AttackHitSound
	CBaseEntity *ThrowGib( const char *model, float speed, int body, bool smokes = false ) { return GN_ThrowGib( this, model, speed, body, smokes ); }
	bool ThrowsHead( const CTakeDamageInfo &info, int group, int headless );	// a head shot takes the head off

private:
	EHANDLE m_watched;											// its enemy when the thought began
	float m_hurt;												// m_tLastTimeHurt
	void JoinSquad( string_t name );
	void ThrowParts( const GnGibs &gibs );
	void Spray( const char *sprite, const Vector &at, const Vector &way, int count );
	void CheckTrigger();
	int m_trigger;
	int m_pose;												// "spawndeadpose": lies here dead from the start
	bool m_corpse;
	float m_whole;											// the health of a body; m_iHealth has no tenths
	void WatchSteps();
	Vector m_stood;
	float m_stoodAt, m_told;
	int m_frozen;
	COutputEvent m_onTrigger;
	bool m_prisoner, m_hitclip;
	float Ahead( CStudioHdr *model, int sequence );
	bool m_over;											// m_fSequenceFinished as DispatchAnimEvents sets it
	float m_due;											// when it is to think, before Source rounds that to a tick
	float m_fades;											// since when the body fades away
	float m_calm;											// until when it wants no enemy
	bool m_started;
public:
	bool IsPrisoner() const { return m_prisoner; }
	void SetHitClip() { m_hitclip = true; }
};

void GN_SetController( CBaseAnimating *model, int number, float value );	// SetController, animation.cpp: a pose parameter in 256 steps
void GN_SetBlending( CBaseAnimating *model, float up );	// SetBlending, for the sequences from 45 degrees down to 45 up
CBaseEntity *GN_TankOf( CBaseEntity *entity );				// what the player drives (gn_player.cpp)
Vector GN_ShootAt( CBaseEntity *enemy, const Vector &seen, const Vector &from );	// ShootAtEnemy; seen: m_vecEnemyLKP

float GN_RandomHealth( const char *skill );				// UTIL_RandomizeHealth
bool GN_Fade( CBaseEntity *entity, float since );			// SUB_FadeOut: false when it is gone

#endif
