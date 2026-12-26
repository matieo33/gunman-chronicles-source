// What all monsters of the original have in common: CBaseMonster, on Source's CAI_BaseNPC
#ifndef GN_MONSTER_H
#define GN_MONSTER_H

#include "ai_basenpc.h"
#include "gn_level.h"

class CGnMonster : public CAI_BaseNPC
{
	DECLARE_CLASS( CGnMonster, CAI_BaseNPC );
	DECLARE_DATADESC();
public:
	virtual void Precache();
	virtual void Activate();
	virtual float GetHitgroupDamageMultiplier( int group, const CTakeDamageInfo &info );
	virtual void GatherConditions();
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
	// Its row in gMonsterTypes, gunman_pending.cpp: the sprites that fly when it is hit and when it bursts
	virtual const char *GoreSprite() { return NULL; }
	virtual const char *GibSprite() { return NULL; }
	virtual bool HasGibs() { return true; }					// a human's: a head and pieces
	virtual void GibSound() { GN_Sound( this, CHAN_WEAPON, "common/bodysplat.wav" ); }
	enum { SOUND_ = 1004 };									// MONSTER_EVENT_SOUND, animation.h
	void Prepare( const char *model, Hull_t hull, int blood );	// what every Spawn begins with
	void Bleed( CBaseEntity *victim, float damage );		// TraceBleed after a blow
	bool ThrowsHead( const CTakeDamageInfo &info, int group, int headless );	// a head shot takes the head off

private:
	void ThrowGib( const char *model, float speed, int body );	// CBaseMonster::SpawnGib
	void Spray( const char *sprite, const Vector &at, const Vector &way, int count );
	void CheckTrigger();
	int m_trigger;
	COutputEvent m_onTrigger;
	bool m_prisoner, m_hitclip;
public:
	bool IsPrisoner() const { return m_prisoner; }
};

#endif
