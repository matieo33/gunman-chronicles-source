// What all monsters of the original have in common: CBaseMonster, on Source's CAI_BaseNPC
#ifndef GN_MONSTER_H
#define GN_MONSTER_H

#include "ai_basenpc.h"
#include "gn_level.h"
#include "gn_tables.h"

CBaseEntity *GN_ThrowGib( CBaseCombatCharacter *from, const char *model, float speed, int body, bool smokes = false );	// CBaseMonster::SpawnGib
void GN_ThrowHumanGibs( CBaseCombatCharacter *from );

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
	virtual int Species() { return 0; }						// MonsterType: 0 has no row, its Spawn sets blood and view itself
	virtual Class_T Classify() { return CLASS_NONE; }		// HL2's rules for its own classes are not for us
	virtual Disposition_t IRelationType( CBaseEntity *target ) { return GN_Disposition( GN_Relation( this, target ) ); }
	virtual int IRelationPriority( CBaseEntity *target ) { return GN_Priority( GN_Relation( this, target ) ); }
	virtual bool IsValidEnemy( CBaseEntity *enemy );
	virtual void Precache();
	virtual void Activate();
	virtual float GetHitgroupDamageMultiplier( int group, const CTakeDamageInfo &info );
	virtual void GatherConditions();
	virtual CBaseEntity *BestEnemy() { return IsCalm() ? NULL : BaseClass::BestEnemy(); }
	bool IsCalm() const { return m_calm > gpGlobals->curtime; }
	virtual void StartTask( const Task_t *task );
	virtual void RunTask( const Task_t *task );
	virtual void SetTurnActivity();
	virtual void RunAI()
	{
		BaseClass::RunAI();
		if ( !m_flLastEventCheck )								// a new animation begins now: ResetSequenceInfo. Source would play the last 0.1 s of it at once
			m_flAnimTime = gpGlobals->curtime;
		if ( m_lifeState != LIFE_DEAD )							// before the animation goes on
			SetPlaybackRate( Rate() );
	}
	virtual float Rate() { return GetPlaybackRate(); }		// what its RunAI sets pev->framerate to
	virtual float GetIdealSpeed() const { return BaseClass::GetIdealSpeed() * m_flPlaybackRate; }		// MoveExecute: Source leaves the rate out
	virtual bool EndsThoughtWithTask() { return true; }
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
	virtual void Think();
	virtual void Event_Killed( const CTakeDamageInfo &info );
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
	enum { SOUND_ = 1004 };									// MONSTER_EVENT_SOUND, animation.h
	void Prepare( const char *model, Hull_t hull );			// what every Spawn begins with
	void TakeSpecies();										// MonsterInit: blood and view of the table
	void Bleed( CBaseEntity *victim, float damage );		// TraceBleed after a blow
	CBaseEntity *BestInSight( float reach ) { return GN_BestInSight( this, reach ); }
	CBaseEntity *StrikeEnemy( float reach, float damage, int punch, int knock );	// CheckEnemyMeleeHit: whom it met
	CBaseEntity *ThrowGib( const char *model, float speed, int body, bool smokes = false ) { return GN_ThrowGib( this, model, speed, body, smokes ); }
	bool ThrowsHead( const CTakeDamageInfo &info, int group, int headless );	// a head shot takes the head off

private:
	void ThrowParts( const GnGibs &gibs );
	void Spray( const char *sprite, const Vector &at, const Vector &way, int count );
	void CheckTrigger();
	int m_trigger;
	COutputEvent m_onTrigger;
	bool m_prisoner, m_hitclip;
	float Ahead( CStudioHdr *model, int sequence );
	float m_due;											// when it is to think, before Source rounds that to a tick
	float m_fades;											// since when the body fades away
	float m_calm;											// until when it wants no enemy
	bool m_started;
public:
	bool IsPrisoner() const { return m_prisoner; }
	void SetHitClip() { m_hitclip = true; }
};

void GN_SetController( CBaseAnimating *model, int number, float value );	// SetController, animation.cpp: a pose parameter in 256 steps
CBaseEntity *GN_TankOf( CBaseEntity *entity );				// what the player drives (gn_player.cpp)
Vector GN_ShootAt( CBaseEntity *enemy, const Vector &seen, const Vector &from );	// ShootAtEnemy; seen: m_vecEnemyLKP

float GN_RandomHealth( const char *skill );				// UTIL_RandomizeHealth
bool GN_Fade( CBaseEntity *entity, float since );			// SUB_FadeOut: false when it is gone

#endif
