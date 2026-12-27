// What explodes: CGrenade of the original (ggrenade.cpp), which the hand grenade, the mine and the rockets share
#ifndef GN_EXPLOSIVE_H
#define GN_EXPLOSIVE_H

#include "gn_tables.h"
#include "gunman/native/gn_native.h"

// SV_HullForStudioModel: what has no size flies past a figure through its box and is stopped by the parts of its body only
inline unsigned int GN_FlyingMask( const CBaseEntity *thing ) { return thing->CollisionProp()->OBBSize() == vec3_origin ? CONTENTS_HITBOX : 0; }
// SV_AddLinksToPM (1008CE10): the player walks through what has no size
inline bool GN_WalkedThrough( const CBaseEntity *thing, int group ) { return group == COLLISION_GROUP_PLAYER_MOVEMENT && thing->CollisionProp()->OBBSize() == vec3_origin; }

class CGnExplosive : public CBaseAnimating
{
	DECLARE_CLASS( CGnExplosive, CBaseAnimating );
	DECLARE_DATADESC();
public:
	virtual GnKind Kind() { return GN_NONE; }						// Classify of the original
	virtual void Precache();
	virtual int OnTakeDamage( const CTakeDamageInfo &info );	// a hit that kills it sets it off
	virtual void Event_Killed( const CTakeDamageInfo &info );
	void Detonate();
	void Smoke();
	virtual float GetDamage() { return m_damage; }
	virtual void SetDamage( float damage ) { m_damage = damage; }
	void SetTime( float time ) { m_time = time; }
	void Bounce( CBaseEntity *other );
	virtual void ResolveFlyCollisionCustom( trace_t &trace, Vector &velocity );
	virtual void Stop() {}										// what belongs to it goes away
	virtual unsigned int PhysicsSolidMaskForEntity() const { return BaseClass::PhysicsSolidMaskForEntity() | GN_FlyingMask( this ); }
	virtual bool ShouldCollide( int group, int mask ) const { return !GN_WalkedThrough( this, group ) && BaseClass::ShouldCollide( group, mask ); }

protected:
	void Explode( const trace_t &tr );
	virtual float BlastScale() { return (int)( ( GetDamage() - 50 ) * 0.5f ) * 0.1f; }
	bool m_exploded;
	float m_damage;
	float m_time;												// when it goes off
	bool m_warned, m_grounded;
	float m_nextHit;											// when bumping into something hurts it again
	float m_slip;												// pev->friction, for MOVECOLLIDE_FLY_CUSTOM
};

void GN_PrecacheExplosion();
Vector GN_BodyTarget( CBaseEntity *victim );						// where to shoot at him
void GN_RadiusDamage( const CTakeDamageInfo &info, const Vector &at, float radius, int chemical = 0 );	// chemical: ChemicalRadiusDamage, 1 acid, 2 base, 5 neutral
void GN_ShowBlast( GnEffect what, const Vector &at );				// the explosions of the DML's rockets and clusters
void GN_ShowEffect( GnEffect what, const Vector &at, float scale = 0, float framerate = 0 );
void GN_Sparks( const Vector &at );								// UTIL_Sparks
void GN_Smoke( const Vector &at, float scale, float framerate );	// TE_SMOKE
void GN_ThrowGrenade( CBaseEntity *owner, const Vector &from, const Vector &velocity, float time );	// CGrenade::ShootTimed
void GN_ShootRocket( CBaseEntity *owner, const Vector &from );		// CDemoman::ShootRocket

#endif
