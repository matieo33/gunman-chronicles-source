// Shared by the files of the engine side. See gm_engine.h.
#ifndef GM_INTERNAL_H
#define GM_INTERNAL_H

#undef sprintf					// the SDK's project settings forbid these
#undef strncpy
#undef strcpy
#undef strcat
#undef _snprintf
#undef _vsnprintf
#undef fopen
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <float.h>

// What the original headers expect to be there (extdll.h does this for the DLL, with a class for vec3_t)
typedef float vec_t;
typedef float vec3_t[3];
typedef int string_t;
#undef ARRAYSIZE
#include "original/engine/const.h"
#include "original/engine/progdefs.h"
#include "original/engine/edict.h"
#include "original/engine/eiface.h"
#include "original/engine/usercmd.h"
#include "gunman/gm_hull.h"
#include "gm_engine.h"

// Left out of the original headers unless they are compiled for the engine or the DLL
#ifndef CONTENTS_CURRENT_0
#define CONTENTS_CURRENT_0 -9
#define CONTENTS_CURRENT_DOWN -14
#define CONTENTS_TRANSLUCENT -15
#endif
enum { GROUP_OP_AND, GROUP_OP_NAND, MOVE_NORMAL = 0, SF_NOTINDEATHMATCH = 0x800 };

const int GM_MAX_EDICTS = 2048;			// 900 in the original, which stops with an error when they run out

struct GmMoveTrace						// trace_t of the original engine
{
	int allsolid, startsolid, inopen, inwater;
	float fraction, endpos[3], normal[3], dist;
	edict_t *ent;
	int hitgroup;
};

struct GmServer
{
	const GmEngineHost *host;
	DLL_FUNCTIONS dll;
	NEW_DLL_FUNCTIONS newdll;
	bool ready, running, joined;
	double time, frametime;
	char map[64], startspot[64];
	int count;							// edicts in use so far
	int viewentity;
	char changemap[64], changespot[64];
	bool change;
	char lightstyles[64][64];
};
extern GmServer sv;
extern globalvars_t g_globals;
extern edict_t *g_edicts;

// The original code is x87 math at double precision. Direct3D can have set another precision.
class GmMath
{
public:
	GmMath() { m_old = _controlfp( 0, 0 ); _controlfp( _PC_53, _MCW_PC ); }
	~GmMath() { _controlfp( m_old, _MCW_PC ); }
private:
	unsigned int m_old;
};

inline float Dot( const float *a, const float *b ) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline void Copy( const float *a, float *b ) { b[0] = a[0]; b[1] = a[1]; b[2] = a[2]; }
inline void Clear( float *a ) { a[0] = a[1] = a[2] = 0; }
inline void Add( const float *a, const float *b, float *c ) { for ( int i = 0; i < 3; i++ ) c[i] = a[i] + b[i]; }
inline void Sub( const float *a, const float *b, float *c ) { for ( int i = 0; i < 3; i++ ) c[i] = a[i] - b[i]; }
inline void Scaled( const float *a, float s, float *b ) { for ( int i = 0; i < 3; i++ ) b[i] = a[i] * s; }
inline void AddScaled( const float *a, float s, const float *b, float *c ) { for ( int i = 0; i < 3; i++ ) c[i] = a[i] + s * b[i]; }
inline bool IsZero( const float *a ) { return a[0] == 0 && a[1] == 0 && a[2] == 0; }
inline float Length( const float *a ) { return (float)sqrt( Dot( a, a ) ); }
float Normalize( float *v );
void AngleVectorsGM( const float *angles, float *forward, float *right, float *up );
float AngleMod( float a );
float VecToYaw( const float *v );

inline int IndexOf( const edict_t *e ) { return e ? (int)( e - g_edicts ) : 0; }
inline const char *Str( int offset ) { return g_globals.pStringBase + offset; }
void Print( const char *fmt, ... );

// gm_world.cpp
bool WorldLoad( const void *bsp, int size );
void WorldClear();
const char *WorldEntities();					// the entity text of the map
int BrushModelCount();
void ModelBounds( int submodel, float *mins, float *maxs );
void UnlinkEdict( edict_t *ent );
void LinkEdict( edict_t *ent, bool touch );
int PointContents( const float *p );
void ClipMoveToEntity( edict_t *ent, const float *start, const float *mins, const float *maxs, const float *end, GmMoveTrace &trace );
// type: 0 normal, 1 no monsters, 2 missile. ignoretrans: skip entities that are not drawn normally.
GmMoveTrace Move( const float *start, const float *mins, const float *maxs, const float *end, int type, edict_t *pass,
	bool monsterclip, bool ignoretrans = false );
GmMoveTrace MoveNoEnts( const float *start, const float *mins, const float *maxs, const float *end, int type, edict_t *pass );
edict_t *TestEntityPosition( edict_t *ent );
void SetGlobalTrace( const GmMoveTrace &trace );
edict_t *CheckClientInPVS( edict_t *viewer );
edict_t *EntitiesInPVS( edict_t *viewer );
bool InSight( const float *from, const float *to );		// both ways: from one place the other may be seen
bool InEarshot( const float *from, const float *to );
bool BoxInSight( const float *eye, const float *mins, const float *maxs );
const char *TraceTexture( edict_t *ent, const float *start, const float *end );
struct GmEntity;
int GatherSolids( edict_t *player, GmEntity *ents, int max, GmEntity *ladders, int maxLadders, int &ladderCount );
extern const float g_origin[3];
extern int g_groupmask, g_groupop;

// gm_physics.cpp
void Physics();									// one frame for every entity but the player
bool RunThink( edict_t *ent, double time, double frametime );
void Impact( edict_t *a, edict_t *b, const GmMoveTrace &trace );
void CheckVelocity( edict_t *ent );
void CheckMovingGround( edict_t *ent, float frametime );
bool CheckBottom( edict_t *ent );
int DropToFloor( edict_t *ent );
int WalkMove( edict_t *ent, float yaw, float dist, int mode );
void MoveToOrigin( edict_t *ent, const float *goal, float dist, int type );
GmMoveTrace TraceToss( edict_t *ent, edict_t *ignore );

// gm_studio.cpp. model: the model file
void BonePosition( const char *model, const edict_t *ent, int bone, float *origin );
void AttachmentPosition( const char *model, const edict_t *ent, int attachment, float *origin );
struct GmHitBoxes
{
	enum { MAX = 128 };
	int count, groups[MAX];
	GmPlane planes[MAX][6];
	GmHull hull;								// with the planes of one box
};
bool HitBoxes( const char *model, const edict_t *ent, const float *mins, const float *maxs, GmHitBoxes &out );

// gm_services.cpp: functions for the DLL
void FillEngineFunctions( enginefuncs_t &f );
const char *StudioFile( int model );			// null for other kinds
edict_t *AllocEdict();
void FreeEdict( edict_t *ent );
void ResetEdict( edict_t *ent );				// empty, in use
void ReleasePrivate( edict_t *ent );
bool InitClass( edict_t *ent, const char *classname );	// makes the DLL's object
int AllocString( const char *text );
void ServicesLevelReset();						// strings and models of the last level
int PrecacheModel( const char *name );
const char *CvarString( const char *name );
float CvarFloat( const char *name );
void CvarSet( const char *name, const char *value );
long RandomLong( long low, long high );
bool LoadExports( void *module );
void *ExportAddress( const char *name );
void RunConsoleLine( const char *line );
void FlushCommands();
void SetSize( edict_t *ent, const float *mins, const float *maxs );
void InfoSet( char *info, const char *key, const char *value );	// info: 256 bytes
extern char g_physinfo[256], g_userinfo[256];

// gm_linkserver.cpp
void SetForeign( const GmForeignWorld *world );	// gm_world.cpp: the sandbox
void RememberFlash( int index );				// for the client: this entity has fired

// gm_save.cpp
void SaveReset();								// forget all levels
bool LoadLevelState( const char *map, bool withPlayer );
void LoadAdjacentEntities( const char *oldmap, const char *landmark );
void RestoreGlobals();								// of the game given to GM_LoadGame

#endif
