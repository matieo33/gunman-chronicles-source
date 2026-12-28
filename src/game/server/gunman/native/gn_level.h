// The native trial on the server: values of the original's skill.cfg
#ifndef GN_LEVEL_H
#define GN_LEVEL_H

// "sk_bandit_melee_d" gives the value of sk_bandit_melee_d1, 2 or 3, by the skill level (GetSkillCvar, gamerules.cpp)
float GN_Skill( const char *name );

// EMIT_SOUND_DYN: a sound file by its name, without a sound script
void GN_SightLine( const Vector &from, const Vector &to, int mask, CBaseEntity *looker, trace_t *tr );	// UTIL_TraceLine with ignore_glass
void GN_Sound( CBaseEntity *entity, int channel, const char *file, float volume = 1, float attenuation = 0.8f, int pitch = 100 );
extern void (*g_gnHeard)( CBaseEntity *entity, const char *file );	// for tests
void GN_Loop( CBaseEntity *entity, const char *file, float volume, float attenuation, int pitch );	// changes the one on CHAN_STATIC, or starts it
void GN_StopSound( CBaseEntity *entity, int channel, const char *file = NULL );

char GN_TextureType( const char *material );					// by sound/materials.txt: 'M' for metal and so on
bool GN_IsMetal( const char *material );

void GN_TraceWorld( const Vector &start, const Vector &end, bool ducked, trace_t &tr );	// the player's box against the world

// Bullets, gn_bullet.cpp
void GN_PrecacheBullets();
Vector GN_ShowBullet( CBaseEntity *shooter, const Vector &from, const Vector &to, bool tracer, bool sound = true );	// what the original's client shows by itself; gives where it ends
void GN_ShowBullets( CBasePlayer *player, int count, float cone, float range, bool minigun );	// the same for the player's weapons: with a tracer and a sound, or neither
QAngle GN_FireBullets( CBasePlayer *player, int count, float cone, float range, float damage );	// CBaseEntity::FireBullets with the help in aiming; gives where he aims
void GN_TextureSound( const trace_t &tr );	// TEXTURETYPE_PlaySound for blows
enum GnGun { GN_GUN_SHOTGUN, GN_GUN_MINIGUN };
void GN_ShowGunfire( CBasePlayer *player, GnGun gun, int shells, float kick );	// shells, the flash on the weapon and the kick
void GN_ShowSpray( const Vector &at, const Vector &dir, const char *sprite, int count, int speed, float noise );	// TE_SPRITE_SPRAY, whose speed is twice what the message says
enum GnBlood { GN_BLOOD_GREEN, GN_BLOOD_RED, GN_BLOOD_YELLOW };
void GN_ShowBlood( const Vector &at, int color, int size );		// TE_BLOODSPRITE
void GN_ShowGunshot( const trace_t &tr );						// TE_GUNSHOTDECAL
void GN_ShowShells( const Vector &from, const Vector &dir, bool shotgun = false );	// EV_ChopperFire
void GN_MonsterShotgun( CBaseEntity *shooter, int count, const Vector &from, const Vector &dir, float damage, int type, const Vector &muzzle );	// FireBullets and EV_MonsterShotgun
void GN_MonsterMinigun( CBaseEntity *shooter, const Vector &from, const Vector &dir, float damage, const Vector &muzzle );	// the same with EV_MonsterMechagun

// What does not move by itself: the world and all solid brush models but those of an owner. For a point, or for what is wider than a player and
// what the original's engine then moves as a cube of 64 (hull 2) at the low corner of its box
void GN_TraceBrushes( const Vector &start, const Vector &end, CBaseEntity *ignore, trace_t &tr );
void GN_TraceBig( const Vector &start, const Vector &end, const Vector &mins, CBaseEntity *ignore, trace_t &tr );
int GN_DropToFloor( CBaseEntity *thing, bool box );				// DROP_TO_FLOOR; box: 32 x 32 (hull 3), else a point
struct GnGround { EHANDLE entity; Vector at, origin; QAngle angles; };	// what a thing lies on, and where on it
void GN_FirstSteps( CBaseEntity *thing, bool box );				// for Activate, before the map begins
void GN_Toss( CBaseEntity *thing, bool box, GnGround &ground, Vector *at, Vector *velocity, QAngle *angles, QAngle *spin );	// MOVETYPE_TOSS, for PerformCustomPhysics
bool GN_InBrush( CBaseEntity *brush, const Vector &at, const Vector &mins );	// is that cube in it?
void GN_TracePlayer( const Vector &start, const Vector &end, int hull, CBaseEntity *player, trace_t &tr );	// against everything; hull: 1 standing, 3 ducked, 0 a point

enum { GN_EMPTY = -1, GN_SOLID = -2, GN_WATER = -3, GN_SLIME = -4, GN_LAVA = -5 };	// CONTENTS_... of the original
inline bool GN_IsLiquid( int contents ) { return contents <= GN_WATER && contents > -15; }
int GN_Contents( const Vector &at );							// of the world and of what was a func_water
int GN_ModelContents( int model, const Vector &at );			// of a brush model of the original map, 0 the world, about its own origin
int GN_PoolAt( const Vector &at );								// gn_water.cpp

struct GnLadder { Vector mins, maxs; int model; };
bool GN_OnLadder( const GnLadder &ladder, const Vector &feet, bool ducked );
extern CUtlVector<GnLadder> g_gnLadders;

#endif
