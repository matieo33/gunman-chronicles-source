// The engine side of the original game: runs Gunman's own server DLL and does for it what hw.dll did.
//
// The DLL (gunman_logic.dll, built from the original source by tools/logic) contains every entity of the game. It
// expects a GoldSrc engine: entity slots, physics, traces, precaching, messages, saved levels. These files are that
// engine, written after the machine code of the retail hw.dll. See SOURCE_COMPATIBILITY.md.
//
// No Source headers here, so that tools/logic can run the same code without the game. Everything that has to be seen
// or heard goes out through GmEngineHost.
#ifndef GM_ENGINE_H
#define GM_ENGINE_H

#include <vector>

struct edict_s;

struct GmMessage
{
	int dest;					// MSG_ONE, MSG_ALL, ... of the original const.h
	int type;					// below 64: a message of the engine (SVC_...)
	const char *name;			// name of a message the DLL registered, otherwise ""
	const float *origin;		// or null
	int entity;					// receiver, 0 for all
	const unsigned char *data;
	int size;
	bool reliable;
};

// The data of a message of type GM_EVENT: this and the event_args_t of the original. The name is that of the event's file.
const int GM_EVENT = 3, GM_PARTICLE = 18;		// SVC_EVENT, SVC_PARTICLE
struct GmEventHeader
{
	int flags;					// FEV_...
	float delay;
	int entity;
};

struct GmSound
{
	int entity, channel;
	const char *sample;
	float origin[3], volume, attenuation;
	int flags, pitch;
	bool ambient;
};

struct GmEngineHost
{
	const char *gamedir;												// the DLL writes maps/graphs there
	char *( *LoadFile )( const char *path, int *length );				// a file of the original game, ends with a 0 byte
	void ( *FreeFile )( char *data );
	void ( *Print )( const char *text );
	double ( *Seconds )( void );										// a clock that never goes back
	void ( *PrecacheSound )( const char *sample );
	void ( *PlaySound )( const GmSound &sound );
	void ( *Message )( const GmMessage &message );
	void ( *LightStyle )( int style, const char *pattern );
	void ( *Decal )( const char *name, const float *origin, int entity, int model );
	void ( *EntityFreed )( int entity );
	void ( *ServerCommand )( const char *line );						// lines this engine does not handle itself
	void ( *ClientCommand )( const char *line );
	void ( *CvarChanged )( const char *name, const char *value );
};

enum GmModelType { GM_MODEL_NONE, GM_MODEL_BRUSH, GM_MODEL_SPRITE, GM_MODEL_STUDIO };
enum GmStart
{
	GM_START_NEW,				// a new game on this map
	GM_START_CHANGE,			// arriving through a level change
	GM_START_LOAD				// from the saved game given to GM_LoadGame
};

struct GmCommand				// one player command
{
	int msec, buttons, impulse;
	float viewangles[3], forwardmove, sidemove, upmove;
};

struct GmPlayerView				// what the player's client is told each frame
{
	int fixangle;				// 1: look along angles, 2: turn by angles[1]
	float angles[3];
	int viewentity;
};

// The DLL. "module" is a loaded module (HMODULE). The host structure must stay valid.
bool GM_EngineInit( const GmEngineHost *host, void *module );
bool GM_EngineReady();

// A level. bsp is an original map file, or what the converter keeps of it.
bool GM_LevelStart( const char *map, const void *bsp, int size, GmStart how );
void GM_LevelEnd();
bool GM_LevelRunning();
void GM_Frame( float frametime );
void GM_FrameShown();						// after the entities of the frame were read
double GM_LevelTime();

// The player: entity 1
void GM_PlayerJoin( const char *name, float viewangles[3] );			// once per level, after GM_LevelStart
bool GM_PlayerJoined();
void GM_PlayerCommand( const GmCommand &cmd );
void GM_PlayerConsole( const char *line );								// a console command for the DLL ("use weapon_x")
void GM_PlayerKill();														// the "kill" command
GmPlayerView GM_TakePlayerView();
bool GM_TakeDarkStart();													// the map has "startdark": the screen starts black

// Level changes. The DLL asks for one, the caller then ends this level and starts the next with GM_START_CHANGE.
bool GM_ChangePending( const char **map, const char **landmark );
void GM_CancelChange();												// there is no such map
void GM_StoreLevel();													// remember this level, call before GM_LevelEnd

// Saved games: everything the original writes into its .sav file
void GM_SaveGame( std::vector<char> &out );
bool GM_LoadGame( const char *data, int size );							// then GM_LevelStart with GM_START_LOAD

// What there is to see
struct GmEntityInfo
{
	int submodel;				// number of the brush model, 0 for anything else
	GmModelType kind;
	int model;					// its number for GM_ModelName
	bool beam;					// a line between two points; the other fields then mean other things
	float origin[3], angles[3];
	int rendermode, renderamt, renderfx, color[3];
	bool pusher;				// moves like a door or a train
	bool prompt;				// drawn where it is now, without a delay
	bool jumped;				// don't show it gliding to its new place
	bool nodraw;
	bool carried;				// a step that is not shown gliding while something else moves it (EFLAG_SLERP)
	bool step;					// moves ten times a second and is shown gliding from place to place, like a monster
	bool blocksGlow;			// hides the glow sprites behind it
	bool lightFromAbove;		// hangs from the ceiling and is lit like it, not like the floor
	bool dead, solid;			// dying or dead; a wall
	int sequence, body, skin, controller[4], blending[2];
	float frame, framerate, scale, mins[3], maxs[3];
	float animtime, age;		// when frame was right, and how long ago that is
	int follow;					// the entity it is attached to, or 0
};
struct GmPlayerInfo
{
	float origin[3], velocity[3], punchangle[3], viewheight, health;
	bool ducked;
	int ground;					// entity, -1 in the air
};
bool GM_GetEntityInfo( int index, GmEntityInfo &out );				// false: no such entity
void GM_DescribeEntity( int index, char *out, int size );			// class, name and target, for lists
void GM_GetPlayerInfo( GmPlayerInfo &out );
enum GmCheat { GM_CHEAT_GOD, GM_CHEAT_NOTARGET, GM_CHEAT_NOCLIP };
void GM_SetCheat( GmCheat cheat, bool on );
bool GM_GetCheat( GmCheat cheat );
void GM_MovePlayer( const float *origin );
int GM_FireTargets( const char *targetname );								// how many it triggered

// The entities themselves. The edict structure is the original one: include gm_internal.h to read it.
int GM_EntityCount();
edict_s *GM_Entity( int index );
const char *GM_String( int offset );
const char *GM_ModelName( int index );
GmModelType GM_ModelKind( int index );
void GM_SetEngineCvar( const char *name, const char *value );
const char *GM_EngineCvar( const char *name );
class CGmCollision;
const CGmCollision &GM_Collision();

// EXPERIMENT: a map that is not the original's, see gm_sandbox.cpp. Coordinates are the original's (the player's middle).
struct GmForeignHit { float fraction, endpos[3], normal[3], dist; bool startsolid, allsolid; int entity; };	// entity: a stand-in, or 0
struct GmForeignWorld
{
	// ignore: an entity of the original that is not to be hit
	void ( *Trace )( const float *start, const float *mins, const float *maxs, const float *end, bool monsters, int ignore, GmForeignHit &out );
	int ( *Contents )( const float *point );				// -1 empty, -2 solid, -3 water
	void ( *Hurt )( int entity, float damage, int bits, const float *from );	// a stand-in was hit. bits: DMG_..., the same as HL2's. from: the explosion, may be null
	const char *( *Texture )( const float *start, const float *end );	// a name of sound/materials.txt for what is hit there, or null
};
void GM_SetForeignWorld( const GmForeignWorld *world );		// null: the original map again
const int GM_STANDINS = 96;
const void *GM_SandboxMap( int &size );
bool GM_SandboxStart();										// after GM_LevelStart. False: the DLL has no stand-ins
void GM_SandboxForget();									// after GM_LoadGame: only the player and what he carries go along
struct GmSandboxPlayer { float origin[3], eye, velocity[3], health, armor; bool ground; };
void GM_SandboxPlayer( const GmSandboxPlayer &p );
float GM_SandboxOwnDamage();								// what the player did to himself since the last time
void GM_SandboxGive( const char *item );
void GM_SandboxDraw( const char *item );					// if he holds nothing or his fists
void GM_SandboxHands( bool away );							// HL2 has the hands: the guns' part of the HUD goes
int GM_SandboxAmmo( const char *name, int count, int most );	// returns how many he took; count 0: could take
int GM_StandInEntities( int *indices );
enum GmStandKind { GM_STAND_THING, GM_STAND_ENEMY, GM_STAND_FRIEND };
void GM_PlaceStandIn( int index, const float *origin, const float *mins, const float *maxs, GmStandKind kind );
enum GmSandboxMode { GM_SANDBOX_OFF, GM_SANDBOX_GUNS, GM_SANDBOX_AWAY };	// AWAY: HL2 has the hands (vehicle, gravity gun, camera)
void GM_SetSandboxMode( GmSandboxMode mode );				// for the client, see gm_link.h

#endif
