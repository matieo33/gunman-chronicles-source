// Runs the original pm_shared.c. It only knows its engine through one structure (playermove_t);
// gm_pmhost.cpp fills that in, as hw.dll did. No Source or GoldSrc headers here, so either side can include it.
#ifndef GM_PMHOST_H
#define GM_PMHOST_H

class CGmCollision;

// Values of the original SDK
enum { GM_FL_ONGROUND = 1 << 9, GM_FL_WATERJUMP = 1 << 11, GM_FL_FROZEN = 1 << 12, GM_FL_DUCKING = 1 << 14, GM_FL_ONTRAIN = 1 << 24 };
enum { GM_MOVE_NONE = 0, GM_MOVE_WALK = 3, GM_MOVE_FLY = 5, GM_MOVE_TOSS = 6, GM_MOVE_NOCLIP = 8 };

struct GmMoveVars
{
	float gravity, stopspeed, maxspeed, accelerate, airaccelerate, wateraccelerate, friction, edgefriction, waterfriction,
		bounce, stepsize, maxvelocity, rollangle, rollspeed;
};

// Something the player can bump into, stand on or climb
struct GmEntity
{
	void *tag;					// the caller's own pointer
	int model;					// brush model number, or -1 for a box
	int player;
	float origin[3], angles[3], mins[3], maxs[3];
	int contents;				// not 0: nothing solid but a volume of water, a ladder, ... (GM_WATER, ...)
	int rendermode;
};

struct GmTouch
{
	int ent;
	float normal[3], endpos[3], velocity[3], fraction, dist;
};

struct GmPlayer
{
	// input
	int index;
	float time, viewangles[3], forwardmove, sidemove, upmove;
	int msec, buttons, dead, deadflag;
	float maxspeed;				// his own limit, 0 for none
	const char *physinfo;		// "\\key\\value..." or null for what CBasePlayer::Spawn sets
	// input and output. The origin is the centre of the hull, as in GoldSrc.
	float origin[3], velocity[3], basevelocity[3], movedir[3], punchangle[3];
	float viewheight, ducktime, fallvelocity, swimtime, gravity, friction, waterjumptime;
	int induck, steptime, stepleft, flags, oldbuttons, movetype, waterlevel;
	// output
	float angles[3];
	int ground, watertype;		// ground: entity number, 0 the world, -1 in the air
	int touches;
	GmTouch touch[32];
};

struct GmHost
{
	void ( *PlaySound )( int channel, const char *sample, float volume, float attenuation, int pitch );
	// Name of the original texture between two points on an entity (its number in the list), or null
	const char *( *TraceTexture )( int entity, const float start[3], const float end[3] );
	int ( *RandomInt )( int low, int high );
	char *( *LoadFile )( const char *path, int *length );	// freed with FreeFile
	void ( *FreeFile )( char *data );
	void ( *Print )( const char *text );
	double (*Seconds)( void );			// a clock that never goes back, not even on a new map or a loaded game
};

// Entity 0 must be the world. "ladders" are the volumes the player can climb.
void GM_RunMovement( const GmHost &host, const CGmCollision &map, const GmMoveVars &vars, const GmEntity *ents, int count,
	const GmEntity *ladders, int ladderCount, GmPlayer &player, bool server );

// The original half height of a player: 36 standing, 18 crouched
inline float GM_HalfHeight( int flags ) { return flags & GM_FL_DUCKING ? 18.0f : 36.0f; }

// The movement code to run: the one in the server DLL, or for tests another copy, such as that in the retail client.dll.
// Needed before GM_RunMovement.
typedef void ( *GmMoveInit )( struct playermove_s * );
typedef void ( *GmMoveRun )( struct playermove_s *, int server );
void GM_SetMovementCode( GmMoveInit init, GmMoveRun run );

#endif
