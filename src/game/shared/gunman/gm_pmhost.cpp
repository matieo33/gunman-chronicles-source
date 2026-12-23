// The engine side of the original player movement. See gm_pmhost.h.
#undef sprintf					// the SDK's project settings forbid these
#undef strncpy
#undef _snprintf
#undef fopen
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <float.h>

extern "C"
{
#include "original/mathlib.h"
#include "original/const.h"
#include "original/usercmd.h"
#include "original/pm_defs.h"
#include "original/pm_shared.h"
#include "original/pm_movevars.h"
}
#include "gm_hull.h"
#include "gm_pmhost.h"

static playermove_t s_pm;			// about 380 KB
static movevars_t s_vars;
static const GmHost *s_host;
static const CGmCollision *s_map;
static GmMoveInit s_init;
static GmMoveRun s_run;
static bool s_ready;

// Player hulls by "usehull": standing, crouched, point, large. The map file has them in another order.
static const float s_size[4][3] = { { 16, 16, 36 }, { 16, 16, 18 }, { 0, 0, 0 }, { 32, 32, 32 } };
static const int s_mapHull[4] = { 1, 3, 0, 2 };

// Brush models are passed around as "model number + 1" in the model pointer.
static int ModelNumber( const physent_t *pe ) { return (int)(size_t)pe->model - 1; }

static bool HullFor( const physent_t *pe, int usehull, GmBoxHull &box, GmHull &hull )
{
	if ( pe->model )
		return s_map->GetHull( ModelNumber( pe ), s_mapHull[usehull], hull );
	float mins[3], maxs[3];
	for ( int i = 0; i < 3; i++ )
	{
		mins[i] = pe->mins[i] - s_size[usehull][i];
		maxs[i] = pe->maxs[i] + s_size[usehull][i];
	}
	box.Set( mins, maxs );
	hull = box.hull;
	return true;
}

static void TraceEntity( const physent_t *pe, int usehull, const float *start, const float *end, GmTrace &trace )
{
	GmBoxHull box;
	GmHull hull;
	float a[3], b[3], f[3], r[3], u[3];
	int i;

	if ( !HullFor( pe, usehull, box, hull ) )
	{
		memset( &trace, 0, sizeof( trace ) );
		trace.fraction = 1;
		trace.inopen = 1;
		memcpy( trace.endpos, end, sizeof( trace.endpos ) );
		return;
	}
	for ( i = 0; i < 3; i++ )
	{
		a[i] = start[i] - pe->origin[i];
		b[i] = end[i] - pe->origin[i];
	}
	bool turned = pe->model && ( pe->angles[0] || pe->angles[1] || pe->angles[2] );
	if ( turned )
	{
		AngleVectors( pe->angles, f, r, u );
		float a2[3] = { DotProduct( a, f ), -DotProduct( a, r ), DotProduct( a, u ) };
		float b2[3] = { DotProduct( b, f ), -DotProduct( b, r ), DotProduct( b, u ) };
		memcpy( a, a2, sizeof( a ) );
		memcpy( b, b2, sizeof( b ) );
	}
	GM_TraceHull( hull, a, b, trace );
	if ( trace.fraction != 1 )
	{
		if ( turned )
		{
			float n[3] = { trace.normal[0], trace.normal[1], trace.normal[2] };
			for ( i = 0; i < 3; i++ )
				trace.normal[i] = f[i] * n[0] - r[i] * n[1] + u[i] * n[2];
		}
		for ( i = 0; i < 3; i++ )
			trace.endpos[i] = ( end[i] - start[i] ) * trace.fraction + start[i];
	}
	else
		memcpy( trace.endpos, end, sizeof( trace.endpos ) );
}

static void ToOriginal( const GmTrace &in, int ent, pmtrace_t &out )
{
	memset( &out, 0, sizeof( out ) );
	out.allsolid = in.allsolid;
	out.startsolid = in.startsolid;
	out.inopen = in.inopen;
	out.inwater = in.inwater;
	out.fraction = in.fraction;
	VectorCopy( in.endpos, out.endpos );
	VectorCopy( in.normal, out.plane.normal );
	out.plane.dist = in.dist;
	out.ent = ent;
}

static bool IsVolume( const physent_t &pe ) { return pe.model && pe.solid == SOLID_NOT && pe.skin; }

static pmtrace_t PlayerTrace( vec3_t start, vec3_t end, int flags, int ignore )
{
	GmTrace best, trace;
	int ent = -1;
	memset( &best, 0, sizeof( best ) );
	best.fraction = 1;
	VectorCopy( end, best.endpos );
	for ( int i = 0; i < s_pm.numphysent; i++ )
	{
		if ( i > 0 && ( flags & PM_WORLD_ONLY ) )
			break;
		if ( i == ignore || IsVolume( s_pm.physents[i] ) || ( ( flags & PM_GLASS_IGNORE ) && s_pm.physents[i].rendermode ) )
			continue;
		TraceEntity( &s_pm.physents[i], s_pm.usehull, start, end, trace );
		if ( trace.fraction < best.fraction )
		{
			best = trace;
			ent = i;
		}
	}
	pmtrace_t out;
	ToOriginal( best, ent, out );
	return out;
}

static int TestPlayerPosition( vec3_t pos, pmtrace_t *out )
{
	if ( out )
		*out = PlayerTrace( s_pm.origin, pos, PM_NORMAL, -1 );
	for ( int i = 0; i < s_pm.numphysent; i++ )
	{
		if ( IsVolume( s_pm.physents[i] ) )
			continue;
		GmTrace trace;
		TraceEntity( &s_pm.physents[i], s_pm.usehull, pos, pos, trace );
		if ( trace.startsolid )
			return i;
	}
	return -1;
}

static int PointContents( vec3_t p, int *real )
{
	GmHull hull;
	int contents = s_map->GetHull( 0, 0, hull ) ? GM_HullContents( hull, hull.first, p ) : CONTENTS_EMPTY;
	if ( real )
		*real = contents;
	if ( contents <= -9 && contents >= -14 )			// currents
		contents = CONTENTS_WATER;
	if ( contents == CONTENTS_SOLID )
		return contents;
	for ( int i = 1; i < s_pm.numphysent; i++ )			// func_water and the like
	{
		const physent_t &pe = s_pm.physents[i];
		float local[3] = { p[0] - pe.origin[0], p[1] - pe.origin[1], p[2] - pe.origin[2] };
		if ( pe.solid == SOLID_NOT && pe.model && s_map->GetHull( ModelNumber( &pe ), 0, hull )
			&& GM_HullContents( hull, hull.first, local ) != CONTENTS_EMPTY )
			return pe.skin;
	}
	return contents;
}

static int TruePointContents( vec3_t p ) { int c; PointContents( p, &c ); return c; }
static int HullPointContents( struct hull_s *hull, int num, vec3_t p ) { return GM_HullContents( *(GmHull *)hull, num, p ); }
static int ModelType( struct model_s * ) { return 0; }			// always a brush model

static void ModelBounds( struct model_s *model, vec3_t mins, vec3_t maxs )
{
	s_map->GetBounds( (int)(size_t)model - 1, mins, maxs );
}

static void *HullForBsp( physent_t *pe, vec3_t offset )
{
	static GmHull hull;
	if ( !s_map->GetHull( ModelNumber( pe ), s_mapHull[s_pm.usehull], hull ) )
		hull.first = hull.last = 0;		// reads as empty
	VectorCopy( pe->origin, offset );
	return &hull;
}

static float TraceModel( physent_t *pe, vec3_t start, vec3_t end, trace_t *out )
{
	GmTrace trace;
	TraceEntity( pe, 2, start, end, trace );
	memset( out, 0, sizeof( *out ) );
	out->allsolid = trace.allsolid;
	out->startsolid = trace.startsolid;
	out->inopen = trace.inopen;
	out->inwater = trace.inwater;
	out->fraction = trace.fraction;
	VectorCopy( trace.endpos, out->endpos );
	VectorCopy( trace.normal, out->plane.normal );
	out->plane.dist = trace.dist;
	return trace.fraction;
}

static pmtrace_t *TraceLine( float *start, float *end, int, int usehull, int ignore )
{
	static pmtrace_t trace;
	int old = s_pm.usehull;
	s_pm.usehull = usehull;
	trace = PlayerTrace( start, end, PM_NORMAL, ignore );
	s_pm.usehull = old;
	return &trace;
}

static const char *TraceTexture( int ground, vec3_t start, vec3_t end )
{
	return ground >= 0 && ground < s_pm.numphysent && s_pm.physents[ground].model ? s_host->TraceTexture( ground, start, end ) : NULL;
}
static void PlaySoundIt( int channel, const char *sample, float volume, float attenuation, int, int pitch )
{
	s_host->PlaySound( channel, sample, volume, attenuation, pitch );
}

static void StuckTouch( int ent, pmtrace_t *trace )
{
	if ( s_pm.numtouch < MAX_PHYSENTS )
	{
		s_pm.touchindex[s_pm.numtouch] = *trace;
		VectorCopy( s_pm.velocity, s_pm.touchindex[s_pm.numtouch].deltavelocity );
		s_pm.touchindex[s_pm.numtouch++].ent = ent;
	}
}

// Physics info: \key\value\key\value
static const char *InfoValue( const char *info, const char *key )
{
	static char value[64];
	size_t length = strlen( key );
	for ( const char *p = info; p && *p == '\\'; )
	{
		const char *v = strchr( p + 1, '\\' );
		if ( !v )
			break;
		const char *end = strchr( v + 1, '\\' );
		if ( !end )
			end = v + strlen( v );
		if ( (size_t)( v - p - 1 ) == length && !strncmp( p + 1, key, length ) )
		{
			_snprintf( value, sizeof( value ) - 1, "%.*s", (int)( end - v - 1 ), v + 1 );
			return value;
		}
		p = end;
	}
	return "";
}

static long RandomLongIt( long low, long high ) { return s_host->RandomInt( low, high ); }
static float RandomFloatIt( float low, float high ) { return low + ( high - low ) * s_host->RandomInt( 0, 32767 ) / 32767.0f; }
static double FloatTime( void ) { return s_host->Seconds(); }

static void Print( char *fmt, ... )
{
	char text[1024];
	va_list args;
	va_start( args, fmt );
	_vsnprintf( text, sizeof( text ) - 1, fmt, args );
	va_end( args );
	text[sizeof( text ) - 1] = 0;
	s_host->Print( text );
}
static void PrintAt( int, char *, ... ) {}
static void Particle( vec3_t, int, float, int, int ) {}
static void PlaybackEvent( int, int, unsigned short, float, float *, float *, float, float, int, int, int, int ) {}

static int FileSize( char *path )
{
	int length = -1;
	char *data = s_host->LoadFile( path, &length );
	if ( data )
		s_host->FreeFile( data );
	return data ? length : -1;
}
static byte *LoadFileIt( char *path, int, int *length )
{
	int size;
	char *data = s_host->LoadFile( path, &size );
	if ( length )
		*length = data ? size : 0;
	return (byte *)data;
}
static void FreeFileIt( void *data ) { s_host->FreeFile( (char *)data ); }

static char *ReadLine( byte *file, int size, int *pos, char *out, int outSize )
{
	int n = 0;
	if ( !file || !out || *pos >= size )
		return NULL;
	while ( *pos < size && n < outSize - 1 )
	{
		out[n] = file[( *pos )++];
		if ( out[n++] == '\n' )
			break;
	}
	out[n] = 0;
	return out;
}

void GM_SetMovementCode( GmMoveInit init, GmMoveRun run )
{
	s_ready = s_ready && init == s_init;
	s_init = init;
	s_run = run;
}

static void Fill( physent_t &pe, const GmEntity &e, int number )
{
	memset( &pe, 0, sizeof( pe ) );
	_snprintf( pe.name, sizeof( pe.name ) - 1, "%s", number ? "entity" : "world" );
	pe.model = e.model >= 0 ? (struct model_s *)(size_t)( e.model + 1 ) : NULL;
	pe.player = e.player;
	pe.info = number;
	pe.solid = e.contents ? SOLID_NOT : e.model >= 0 ? SOLID_BSP : SOLID_BBOX;
	pe.skin = e.contents;
	pe.rendermode = e.rendermode;
	VectorCopy( e.origin, pe.origin );
	VectorCopy( e.angles, pe.angles );
	VectorCopy( e.mins, pe.mins );
	VectorCopy( e.maxs, pe.maxs );
}

void GM_RunMovement( const GmHost &host, const CGmCollision &map, const GmMoveVars &vars, const GmEntity *ents, int count,
	const GmEntity *ladders, int ladderCount, GmPlayer &pl, bool server )
{
	int i, k;
	s_host = &host;
	s_map = &map;

	s_vars.gravity = vars.gravity;
	s_vars.stopspeed = vars.stopspeed;
	s_vars.maxspeed = vars.maxspeed;
	s_vars.spectatormaxspeed = 500;
	s_vars.accelerate = vars.accelerate;
	s_vars.airaccelerate = vars.airaccelerate;
	s_vars.wateraccelerate = vars.wateraccelerate;
	s_vars.friction = vars.friction;
	s_vars.edgefriction = vars.edgefriction;
	s_vars.waterfriction = vars.waterfriction;
	s_vars.entgravity = 1;
	s_vars.bounce = vars.bounce;
	s_vars.stepsize = vars.stepsize;
	s_vars.maxvelocity = vars.maxvelocity;
	s_vars.footsteps = 1;
	s_vars.rollangle = vars.rollangle;
	s_vars.rollspeed = vars.rollspeed;

	s_pm.movevars = &s_vars;
	for ( i = 0; i < 4; i++ )
	{
		for ( k = 0; k < 3; k++ )
		{
			s_pm.player_maxs[i][k] = s_size[i][k];
			s_pm.player_mins[i][k] = -s_size[i][k];
		}
	}
	s_pm.PM_Info_ValueForKey = InfoValue;
	s_pm.PM_Particle = Particle;
	s_pm.PM_TestPlayerPosition = TestPlayerPosition;
	s_pm.Con_NPrintf = PrintAt;
	s_pm.Con_DPrintf = Print;
	s_pm.Con_Printf = Print;
	s_pm.Sys_FloatTime = FloatTime;
	s_pm.PM_StuckTouch = StuckTouch;
	s_pm.PM_PointContents = PointContents;
	s_pm.PM_TruePointContents = TruePointContents;
	s_pm.PM_HullPointContents = HullPointContents;
	s_pm.PM_PlayerTrace = PlayerTrace;
	s_pm.PM_TraceLine = TraceLine;
	s_pm.RandomLong = RandomLongIt;
	s_pm.RandomFloat = RandomFloatIt;
	s_pm.PM_GetModelType = ModelType;
	s_pm.PM_GetModelBounds = ModelBounds;
	s_pm.PM_HullForBsp = HullForBsp;
	s_pm.PM_TraceModel = TraceModel;
	s_pm.COM_FileSize = FileSize;
	s_pm.COM_LoadFile = LoadFileIt;
	s_pm.COM_FreeFile = FreeFileIt;
	s_pm.memfgets = ReadLine;
	s_pm.PM_PlaySound = PlaySoundIt;
	s_pm.PM_TraceTexture = TraceTexture;
	s_pm.PM_PlaybackEventFull = PlaybackEvent;
	if ( !s_ready )
	{
		s_init( &s_pm );
		s_ready = true;
	}

	s_pm.player_index = pl.index;
	s_pm.server = server;
	s_pm.runfuncs = true;
	s_pm.multiplayer = false;
	s_pm.time = pl.time;
	s_pm.frametime = pl.msec * 0.001f;
	VectorCopy( pl.origin, s_pm.origin );
	VectorCopy( pl.velocity, s_pm.velocity );
	VectorCopy( pl.basevelocity, s_pm.basevelocity );
	VectorCopy( pl.movedir, s_pm.movedir );
	VectorCopy( pl.punchangle, s_pm.punchangle );
	VectorCopy( pl.viewangles, s_pm.angles );
	VectorCopy( pl.viewangles, s_pm.oldangles );
	VectorClear( s_pm.view_ofs );
	s_pm.view_ofs[2] = pl.viewheight;
	s_pm.flDuckTime = pl.ducktime;
	s_pm.bInDuck = pl.induck;
	s_pm.flTimeStepSound = pl.steptime;
	s_pm.iStepLeft = pl.stepleft;
	s_pm.flFallVelocity = pl.fallvelocity;
	s_pm.flSwimTime = pl.swimtime;
	s_pm.flags = pl.flags;
	s_pm.usehull = pl.flags & FL_DUCKING ? 1 : 0;
	s_pm.gravity = pl.gravity;
	s_pm.friction = pl.friction;
	s_pm.oldbuttons = pl.oldbuttons;
	s_pm.waterjumptime = pl.waterjumptime;
	s_pm.dead = pl.dead;
	s_pm.deadflag = pl.deadflag;
	s_pm.movetype = pl.movetype;
	s_pm.waterlevel = pl.waterlevel;
	s_pm.onground = -1;
	s_pm.maxspeed = vars.maxspeed;
	s_pm.clientmaxspeed = pl.maxspeed;
	_snprintf( s_pm.physinfo, sizeof( s_pm.physinfo ) - 1, "%s", pl.physinfo ? pl.physinfo : "\\slj\\0\\hl\\1" );

	memset( &s_pm.cmd, 0, sizeof( s_pm.cmd ) );
	s_pm.cmd.msec = (byte)pl.msec;
	VectorCopy( pl.viewangles, s_pm.cmd.viewangles );
	s_pm.cmd.forwardmove = pl.forwardmove;
	s_pm.cmd.sidemove = pl.sidemove;
	s_pm.cmd.upmove = pl.upmove;
	s_pm.cmd.buttons = (unsigned short)pl.buttons;

	s_pm.numphysent = count < MAX_PHYSENTS ? count : MAX_PHYSENTS;
	for ( i = 0; i < s_pm.numphysent; i++ )
		Fill( s_pm.physents[i], ents[i], i );
	s_pm.nummoveent = ladderCount < MAX_MOVEENTS ? ladderCount : MAX_MOVEENTS;
	for ( i = 0; i < s_pm.nummoveent; i++ )
	{
		Fill( s_pm.moveents[i], ladders[i], i );
		s_pm.moveents[i].solid = SOLID_NOT;
		s_pm.moveents[i].skin = CONTENTS_LADDER;
	}

	// The movement code is x87 math, as in the retail DLLs. Keep the default precision whatever Direct3D has set.
	unsigned int precision = _controlfp( 0, 0 );
	_controlfp( _PC_53, _MCW_PC );
	s_run( &s_pm, server );
	_controlfp( precision, _MCW_PC );

	VectorCopy( s_pm.origin, pl.origin );
	VectorCopy( s_pm.velocity, pl.velocity );
	VectorCopy( s_pm.basevelocity, pl.basevelocity );
	VectorCopy( s_pm.movedir, pl.movedir );
	VectorCopy( s_pm.punchangle, pl.punchangle );
	VectorCopy( s_pm.angles, pl.angles );
	pl.viewheight = s_pm.view_ofs[2];
	pl.ducktime = s_pm.flDuckTime;
	pl.induck = s_pm.bInDuck;
	pl.steptime = s_pm.flTimeStepSound;
	pl.stepleft = s_pm.iStepLeft;
	pl.fallvelocity = s_pm.flFallVelocity;
	pl.swimtime = s_pm.flSwimTime;
	pl.flags = s_pm.flags;
	pl.gravity = s_pm.gravity;
	pl.friction = s_pm.friction;
	pl.oldbuttons = s_pm.oldbuttons;
	pl.waterjumptime = s_pm.waterjumptime;
	pl.movetype = s_pm.movetype;
	pl.waterlevel = s_pm.waterlevel;
	pl.watertype = s_pm.watertype;
	pl.deadflag = s_pm.deadflag;
	pl.ground = s_pm.onground;
	pl.touches = 0;
	for ( i = 0; i < s_pm.numtouch && pl.touches < 32; i++ )
	{
		GmTouch &t = pl.touch[pl.touches++];
		t.ent = s_pm.touchindex[i].ent;
		VectorCopy( s_pm.touchindex[i].plane.normal, t.normal );
		VectorCopy( s_pm.touchindex[i].endpos, t.endpos );
		t.fraction = s_pm.touchindex[i].fraction;
		t.dist = s_pm.touchindex[i].plane.dist;
		VectorCopy( s_pm.touchindex[i].deltavelocity, t.velocity );
	}
}
