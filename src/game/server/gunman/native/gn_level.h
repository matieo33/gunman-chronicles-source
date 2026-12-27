// The native trial on the server: values of the original's skill.cfg
#ifndef GN_LEVEL_H
#define GN_LEVEL_H

// "sk_bandit_melee_d" gives the value of sk_bandit_melee_d1, 2 or 3, by the skill level (GetSkillCvar, gamerules.cpp)
float GN_Skill( const char *name );

// EMIT_SOUND_DYN: a sound file by its name, without a sound script
void GN_Sound( CBaseEntity *entity, int channel, const char *file, float volume = 1, float attenuation = 0.8f, int pitch = 100 );
void GN_StopSound( CBaseEntity *entity, int channel );

char GN_TextureType( const char *material );					// by sound/materials.txt: 'M' for metal and so on
bool GN_IsMetal( const char *material );

void GN_TraceWorld( const Vector &start, const Vector &end, bool ducked, trace_t &tr );	// the player's box against the world

// Bullets, gn_bullet.cpp
void GN_PrecacheBullets();
void GN_ShowBullet( CBaseEntity *shooter, const Vector &from, const Vector &to, bool tracer );	// what the original's client shows by itself
void GN_ShowGunshot( const trace_t &tr );						// TE_GUNSHOTDECAL
void GN_ShowShells( const Vector &from, const Vector &dir );	// EV_ChopperFire

int GN_Contents( const Vector &at );							// CONTENTS_... of the original at a point of the world

struct GnLadder { Vector mins, maxs; int model; };
bool GN_OnLadder( const GnLadder &ladder, const Vector &feet, bool ducked );
extern CUtlVector<GnLadder> g_gnLadders;

#endif
