// EXPERIMENT (branch experiment/hl2-sandbox): the original's guns in Half-Life 2. See gm_hl2.cpp and SANDBOX.md.
#ifndef GM_HL2_H
#define GM_HL2_H

#include "goldsrc/gm_engine.h"

bool GM_Sandbox();												// this map is not the original's, and its guns are in it
bool GM_SandboxLevel( const char *map, bool original );			// decides that for a new map
GmStart GM_SandboxStartKind( bool loading, CUtlVector<char> &saved );	// what the player had goes into saved, if he comes from another map
void GM_SandboxBegin();											// before GM_LevelStart
void GM_SandboxReady();											// and after it
void GM_SandboxLeave();											// before GM_LevelEnd
void GM_SandboxCommand( CBasePlayer *player, CUserCmd *cmd );
void GM_SandboxConsole( const char *command );
void GM_SandboxFrame( CBasePlayer *player );
bool GM_SandboxMessage( CBasePlayer *player, const GmMessage &m );	// false: not for the client
void GM_SandboxNoise();											// a gun was fired: HL2's creatures hear it

#endif
