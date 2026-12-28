// The native trial: maps that run on Source's own systems instead of the original game code. See docs/NATIVE_TRIAL.md.
// Such a map says "gunman_native" "1" in its worldspawn (tools/convert/native_map.py) and has no GMHL lump.
#ifndef GN_NATIVE_H
#define GN_NATIVE_H

bool GN_Native();
void GN_LogSound( const char *sample, int entity, int channel, float volume, int level, int flags, int pitch, const Vector *at );	// gn_soundlog.cpp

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
	GN_FIREBALL,			// TE_EXPLOSION with a picture of its own: m_nHitBox; m_fFlags: GN_NOLIGHT and so on
	GN_IMPLOSION,			// TE_IMPLOSION: m_flRadius; m_nHitBox: how many; m_flScale: how long
	GN_FUNNEL,				// TE_LARGEFUNNEL: m_nHitBox: the picture; m_fFlags: the other way round
	GN_MODEL,				// TE_MODEL: m_nHitBox: the model; m_vStart: the speed; m_flScale: how long
	GN_FIZZ,				// TE_FIZZ: m_vOrigin, m_vStart: the box; m_nHitBox: the picture; m_nDamageType: how many; m_flMagnitude: speed
	GN_BOTRING,				// EV_BatbotBeam: a ring under an entity
	GN_OWNTRAIL,			// TE_BEAMFOLLOW with what it needs: m_nHitBox: a GnPicture; m_flMagnitude: life in tenths; m_flRadius: width; m_vStart: colour; m_flScale: light
	GN_PARTICLES,			// UTIL_ParticleEffect: m_vStart: the way; m_nHitBox: the colour; m_nDamageType: how many
	GN_KATAIMPACT,			// EV_KataImpact
	GN_RICOCHET,			// TE_ARMOR_RICOCHET, with a scale
	GN_BUBBLES,				// TE_BUBBLES and TE_BUBBLETRAIL: m_vOrigin, m_vStart: the box or the two ends; m_nHitBox: the picture; m_nDamageType: how many; m_flMagnitude: the water's height
};
enum GnPicture { GN_PIC_SMOKE, GN_PIC_LASERBEAM, GN_PIC_FIREBEAM, GN_PIC_WHITE2, GN_PIC_DMLSMOKE, GN_PIC_XBEAM1, GN_PIC_LGTNING, GN_PICTURES };
enum { GN_NOADDITIVE = 1, GN_NOLIGHT = 2, GN_NOSOUND = 4, GN_NOPARTICLES = 8 };	// TE_EXPLFLAG_...
enum { GN_TRACERS = 1, GN_SHOCKWAVE = 2, GN_IMPLODES = 4 };						// m_fFlags of GN_SPHERE
enum { GN_BUBBLE_TRAIL = 1, GN_BUBBLE_END = 2 };									// m_fFlags of GN_BUBBLES: a trail; the height counts from its other end
enum { GN_HIT_BRUSH = 1, GN_HIT_DECAL = 2 };
enum { GN_BULLET_DOTS = 1, GN_BULLET_FLAME = 2, GN_BULLET_SPARKS = 4, GN_BULLET_SOUND = 8, GN_BULLET_MARK = 16, GN_BULLET_CHIPS = 32, GN_BULLET_PUFF = 64 };

#endif
