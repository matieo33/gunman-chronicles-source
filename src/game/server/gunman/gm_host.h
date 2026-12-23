// The original game inside Source. GunmanHost runs the engine layer in goldsrc/ once per tick, feeds it the player's
// input, and shows the result: the Source player and the brush entities on screen are puppets of the original entities.
#ifndef GM_HOST_H
#define GM_HOST_H

class CBasePlayer;
class CUserCmd;
class CCommand;

// Called from Valve's code, see tools/build/build_game.ps1. True means: done, leave the Source way out. That is
// always false on maps without the original data (the GMHL game lump).
bool GM_RunPlayerCommand( CBasePlayer *player, CUserCmd *cmd );
bool GM_ClientCommand( const CCommand &args );
bool GM_KillPlayer();

#endif
