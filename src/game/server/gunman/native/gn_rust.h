// What the rust robots have in common (rust.cpp of the original)
#ifndef GN_RUST_H
#define GN_RUST_H

#include "gn_explosive.h"
#include "gn_monster.h"

void GN_ShootRustBolt( CBaseEntity *owner, const Vector &from, const Vector &dir, float cone, float speed );	// CRustbitShot::Shoot

// CBaseRust. Sic: its sentences are never heard, as it notes that it spoke before it asks whether it may
class CGnRust : public CGnMonster
{
	DECLARE_CLASS( CGnRust, CGnMonster );
	DECLARE_DATADESC();
public:
	virtual int GetSoundInterests() { return SOUND_WORLD | SOUND_COMBAT | SOUND_PLAYER | SOUND_DANGER; }
	virtual bool CanFlinch() { return false; }					// SelectSchedule says when
	virtual bool InnateWeaponLOSCondition( const Vector &, const Vector &, bool ) { return true; }	// RangeAttack1Conditions looks for itself
	virtual void PrescheduleThink();
protected:
	float Unseen() const { return gpGlobals->curtime - m_seen; }
	void Ambient( const char *file, float attenuation, int pitch = 100 );	// UTIL_EmitAmbientSound
	int m_pitch;
private:
	float m_seen;												// m_flLastEnemySightTime
};

// Rockets that turn towards somebody and gain speed: those of the gunner and of the end boss
class CGnHoming : public CGnExplosive
{
	DECLARE_CLASS( CGnHoming, CGnExplosive );
	DECLARE_DATADESC();
public:
	void Aim( CBaseEntity *enemy ) { m_enemy = enemy; }
	virtual void Stop();
	virtual void UpdateOnRemove()
	{
		Stop();
		BaseClass::UpdateOnRemove();
	}
protected:
	void Launch( const char *model, float size, float damage, float side, float height );	// off it goes, at a place 64 units ahead of its owner
	Vector Target();
	void Steer( const Vector &target, float most, bool always, float top );
	bool Burst( CBaseEntity *other, float scale, float radius, float smokes );	// CGrenade::Explode with their own numbers. False: it flies on
	EHANDLE m_enemy, m_flame;
};

#endif
