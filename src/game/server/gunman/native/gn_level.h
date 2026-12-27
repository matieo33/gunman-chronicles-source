// The native trial on the server: values of the original's skill.cfg
#ifndef GN_LEVEL_H
#define GN_LEVEL_H

// "sk_bandit_melee_d" gives the value of sk_bandit_melee_d1, 2 or 3, by the skill level (GetSkillCvar, gamerules.cpp)
float GN_Skill( const char *name );

// EMIT_SOUND_DYN: a sound file by its name, without a sound script
void GN_Sound( CBaseEntity *entity, int channel, const char *file, float volume = 1, float attenuation = 0.8f, int pitch = 100 );
extern void (*g_gnHeard)( CBaseEntity *entity, const char *file );	// for tests
void GN_StopSound( CBaseEntity *entity, int channel );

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
void GN_ShowShells( const Vector &from, const Vector &dir );	// EV_ChopperFire

int GN_Contents( const Vector &at );							// CONTENTS_... of the original at a point of the world

struct GnLadder { Vector mins, maxs; int model; };
bool GN_OnLadder( const GnLadder &ladder, const Vector &feet, bool ducked );
extern CUtlVector<GnLadder> g_gnLadders;

#endif
