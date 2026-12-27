// The native trial: maps that run on Source's own systems instead of the original game code. See docs/NATIVE_TRIAL.md.
// Such a map says "gunman_native" "1" in its worldspawn (tools/convert/native_map.py) and has no GMHL lump.
#ifndef GN_NATIVE_H
#define GN_NATIVE_H

bool GN_Native();

// What the server tells the client to show, as the effect "GnGauss". Sent by gn_gauss.cpp, gn_explosive.cpp, gn_bullet.cpp and gn_dml.cpp, shown by gn_effects.cpp.
enum GnTrail { GN_TRAIL_FIRE, GN_TRAIL_FIRE_SHORT, GN_TRAIL_WHITE, GN_TRAIL_SMOKE, GN_TRAIL_SHELL, GN_TRAIL_TARGET };

enum GnEffect
{
	GN_SINGLESHOT = 1,		// EV_FireGauss; entity: who fired; attachment: which gun, 0 for the player's
	GN_RAPIDIMPACT,			// EV_RapidImpact
	GN_BOLTIMPACT,			// EV_ChargedImpact
	GN_BOLTSPARKS,			// CBoltShot::ThrowSparks
	GN_SCORCH,				// the mark of an explosion
	GN_EXPLOSION,			// TE_EXPLOSION, with a scale and a framerate (m_flMagnitude)
	GN_SPARKS,				// TE_SPARKS
	GN_SMOKE,				// TE_SMOKE, the same
	GN_CRATER,				// the mark of a rocket on metal
	GN_ROCKETEXPLOSION,		// TE_EXPLOSION of the DML's rocket: another picture and no sound
	GN_TRAIL,				// TE_BEAMFOLLOW behind an entity: m_nHitBox is a GnTrail
	GN_CLUSTEREXPLOSION,	// EV_ClusterExplosion and TE_BEAMCYLINDER of its clusters
	GN_BULLET,				// what a bullet hits: m_nHitBox is made of the parts below
	GN_TRACER,				// TE_TRACER; m_vStart: the way
	GN_SHELLS,				// EV_ChopperFire: two shells; m_vNormal: the way of the shot
	GN_GUNFIRE,				// the player's shotgun or minigun; attachment: which; m_nHitBox: the shells; m_flScale: the kick; m_vStart: how he moves
	GN_BRASS,				// EjectBrass for the DML grenade: m_nHitBox: the tip or the engine of the rocket; m_vStart: the speed
	GN_SNIPERSHOT,			// EV_SniperShot; m_vStart: the muzzle; m_nHitBox: charged
	GN_BALLPOP,				// EV_BallLightning; attachment: the ball, or one of its bugs
	GN_CHEMRED,				// the marks of the chemical gun
	GN_CHEMGREEN,
	GN_CHEMYELLOW,
	GN_SPRAY,				// TE_SPRITE_SPRAY: m_nHitBox: the picture; m_vStart: the way times 100; m_nDamageType: how many; m_flMagnitude: speed; m_flScale: noise
	GN_BLOODSPRITE,			// TE_BLOODSPRITE: m_nHitBox: a GnBlood; m_flScale: the size
	GN_TANKSHELL,			// TE_EXPLOSION of the tank's shell and rocket; the rocket's has TE_USERTRACER as well
	GN_TANKROCKET,
	GN_SPHERE,				// EFFECT_SPHERE of a sphere_explosion; m_flMagnitude: how fast it grows; m_flScale: its light; m_nHitBox: how fast that fades
	GN_HEAT,				// EV_MinigunHeat; m_nHitBox: 0 cold, 1 orange, 2 blue
};
enum { GN_HIT_BRUSH = 1, GN_HIT_DECAL = 2 };
enum { GN_BULLET_DOTS = 1, GN_BULLET_FLAME = 2, GN_BULLET_SPARKS = 4, GN_BULLET_SOUND = 8, GN_BULLET_MARK = 16, GN_BULLET_CHIPS = 32, GN_BULLET_PUFF = 64 };

#endif
