// What the effects of the original client ask about the world. In the original the client had a copy of the map and of
// the entities around the player; here server.dll and client.dll are in the same process (single player), so the client's
// engine layer looks at the entities of the server's. Used by goldsrc/gm_clienteffects.cpp; made by goldsrc/gm_linkserver.cpp.
// No Source headers here.
#ifndef GM_LINK_H
#define GM_LINK_H

#define GM_LINK_VERSION 2

struct GmLinkEntity
{
	int kind;								// GmModelType: 1 brush, 2 sprite, 3 studio
	int model, submodel;
	bool beam;								// a line between two points
	float origin[3], angles[3], velocity[3], mins[3], maxs[3];
	int rendermode, renderamt, renderfx, color[3];
	int solid, movetype, effects, takedamage, playerclass, flags;
	int sequence, skin, body, aiment, owner;
	float frame, scale, framerate, animtime;
};

struct GmLinkTrace
{
	bool allsolid, startsolid, inopen, inwater;
	float fraction, endpos[3], normal[3], dist;
	int entity;								// 0 the world, -1 nothing
	int hitgroup;
};

enum { GM_TRACE_NO_STUDIO = 1, GM_TRACE_STUDIO_BOX = 2, GM_TRACE_NO_GLASS = 4, GM_TRACE_WORLD_ONLY = 8 };	// PM_... of pm_defs.h

struct GmLink
{
	int version;
	bool ( *Running )( void );
	// hull: 0 standing, 1 crouched, 2 a point, 3 large, as the player movement counts them
	void ( *Trace )( const float *start, const float *end, int hull, int flags, int ignore, GmLinkTrace &out );
	int ( *PointContents )( const float *point );
	const char *( *TraceTexture )( int entity, const float *start, const float *end );
	bool ( *BoxInSight )( const float *eye, const float *mins, const float *maxs );
	int ( *EntityCount )( void );
	bool ( *Entity )( int index, GmLinkEntity &out );
	bool ( *TakeFlash )( int index );		// whether it has fired (EF_MUZZLEFLASH) since the last time this was asked
	const char *( *ModelName )( int model );	// "" after the last one
	int ( *ModelKind )( int model );
	float ( *Cvar )( const char *name );
	int ( *Sandbox )( void );				// EXPERIMENT: 0 a map of the original, 1 not, 2 not and HL2 has the hands (GmSandboxMode)
};

// server.dll exports it, and the number of the Source entity that shows an original one (0: none)
typedef const GmLink *( *GmLinkFunction )( void );
typedef int ( *GmShownIndexFunction )( int entity );
#define GM_LINK_FUNCTION "GM_GetLink"
#define GM_SHOWNINDEX_FUNCTION "GM_ShownIndex"

#endif
