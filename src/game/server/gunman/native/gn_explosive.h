// What explodes: CGrenade of the original (ggrenade.cpp), which the hand grenade, the mine and the rocket share
#ifndef GN_EXPLOSIVE_H
#define GN_EXPLOSIVE_H

class CGnExplosive : public CBaseAnimating
{
	DECLARE_CLASS( CGnExplosive, CBaseAnimating );
	DECLARE_DATADESC();
public:
	virtual void Precache();
	virtual int OnTakeDamage( const CTakeDamageInfo &info );	// a hit that kills it sets it off
	virtual void Event_Killed( const CTakeDamageInfo &info );
	void Detonate();
	void Smoke();
	virtual float GetDamage() { return m_damage; }
	virtual void SetDamage( float damage ) { m_damage = damage; }
	virtual void Stop() {}										// what belongs to it goes away

protected:
	void Explode( const trace_t &tr );
	bool m_exploded;
	float m_damage;
	float m_time;												// when it goes off
	bool m_warned;
};

void GN_PrecacheExplosion();
void GN_Smoke( const Vector &at, float scale, float framerate );	// TE_SMOKE
void GN_ThrowGrenade( CBaseEntity *owner, const Vector &from, const Vector &velocity, float time );	// CGrenade::ShootTimed
void GN_ShootRocket( CBaseEntity *owner, const Vector &from );		// CDemoman::ShootRocket

#endif
