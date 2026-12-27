// The native trial on the server: values of the original's skill.cfg
#ifndef GN_LEVEL_H
#define GN_LEVEL_H

// "sk_bandit_melee_d" gives the value of sk_bandit_melee_d1, 2 or 3, by the skill level (GetSkillCvar, gamerules.cpp)
float GN_Skill( const char *name );

// EMIT_SOUND_DYN: a sound file by its name, without a sound script
void GN_Sound( CBaseEntity *entity, int channel, const char *file, float volume = 1, float attenuation = 0.8f, int pitch = 100 );
void GN_StopSound( CBaseEntity *entity, int channel );

bool GN_IsMetal( const char *material );						// by sound/materials.txt

void GN_TraceWorld( const Vector &start, const Vector &end, bool ducked, trace_t &tr );	// the player's box against the world

struct GnLadder { Vector mins, maxs; };
extern CUtlVector<GnLadder> g_gnLadders;

#endif
