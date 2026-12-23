// Runs the original server code without the game: loads a server DLL (our build or the retail one) and an original map
// into the engine side in src/game/server/gunman/goldsrc, moves a player around in it and writes down what happens.
//   runner <server dll> <game folder> <map> <log> [ticks | touch | change | save | play <file> | fire <targets> <actor>]
// Two DLLs that behave the same write the same log. Randomness and clocks are fixed.
//   ticks (default 300)  let the map run, touch every trigger, use every entity, let it run on
//   touch                the same, but use only what a player could press
//   change               take every level change of the map and come back
//   save                 save, load, and go on: once with, once without
//   fire                 use what has these names (a,b,c), 21 seconds apart, and write down where the actor goes; then break things with the knife
//   play                 play a movement test (tools/movement/make_test.py) and write the result to <log>.txt, in the
//                        format of tools/movement/reference
// With the environment variable GM_MAPS the maps come from that folder, for example that of the converted ones.
#include <windows.h>
#include <string>
#include <map>
#include <set>
#include "gm_internal.h"
#include "gunman/gm_hull.h"

static std::string s_root, s_temp;
static FILE *s_log;
static double s_clock;
static int s_tick;
static std::string s_where;

static void Log( const char *fmt, ... )
{
	va_list args;
	va_start( args, fmt );
	fprintf( s_log, "%d ", s_tick );
	vfprintf( s_log, fmt, args );
	fputc( '\n', s_log );
	va_end( args );
}

static std::string Printable( const char *text )
{
	std::string out;
	for ( ; *text; text++ )
		out += (unsigned char)*text >= ' ' && (unsigned char)*text < 127 ? *text : '~';
	return out;
}

static char *ReadAll( const std::string &path, int *length )
{
	FILE *f = fopen( path.c_str(), "rb" );
	if ( !f )
		return NULL;
	fseek( f, 0, SEEK_END );
	*length = ftell( f );
	fseek( f, 0, SEEK_SET );
	char *data = new char[*length + 1];
	data[fread( data, 1, *length, f )] = 0;
	fclose( f );
	return data;
}

static std::set<std::string> s_missing;
static char *HostLoad( const char *path, int *length )
{
	*length = 0;
	char *data = ReadAll( s_temp + "\\" + path, length );
	if ( !data )
		data = ReadAll( s_root + "\\rewolf\\" + path, length );
	if ( !data && s_missing.insert( path ).second )
		Log( "MISSING %s", path );
	return data;
}
static void HostFree( char *data ) { delete[] data; }
static void HostPrint( const char *text ) { Log( "print %s", Printable( text ).c_str() ); }
static double HostSeconds() { return s_clock; }
static void HostPrecache( const char * ) {}
static void HostSound( const GmSound &s )
{
	Log( "sound %d %s ch%d v%.2f a%.2f f%d p%d at %.1f %.1f %.1f%s", s.entity, s.sample, s.channel, s.volume, s.attenuation, s.flags, s.pitch,
		s.origin[0], s.origin[1], s.origin[2], s.ambient ? " ambient" : "" );
}
static void HostMessage( const GmMessage &m )
{
	std::string hex;
	char byte[4];
	for ( int i = 0; i < m.size; i++ )
	{
		_snprintf( byte, 4, "%02x", m.data[i] );
		hex += byte;
	}
	Log( "message %d %d %s to %d: %s", m.dest, m.type, m.name, m.entity, hex.c_str() );
}
static void HostLight( int style, const char *pattern ) { Log( "light %d %s", style, pattern ); }
static void HostDecal( const char *name, const float *o, int entity, int model ) { Log( "decal %s %.1f %.1f %.1f %d %d", name, o[0], o[1], o[2], entity, model ); }
static void HostFreed( int ) {}
static void HostServerCommand( const char *line ) { Log( "server command %s", Printable( line ).c_str() ); }
static void HostClientCommand( const char *line ) { Log( "client command %s", Printable( line ).c_str() ); }
static void HostCvar( const char *name, const char *value ) { Log( "cvar %s %s", name, value ); }

static LONG WINAPI Crash( EXCEPTION_POINTERS *e )
{
	HMODULE module = NULL;
	char name[MAX_PATH] = "?";
	void *at = e->ExceptionRecord->ExceptionAddress;
	GetModuleHandleExA( GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (char *)at, &module );
	GetModuleFileNameA( module, name, sizeof( name ) );
	Log( "CRASH %08lx in %s+%x (%s)", e->ExceptionRecord->ExceptionCode, strrchr( name, '\\' ) ? strrchr( name, '\\' ) + 1 : name,
		(unsigned)( (char *)at - (char *)module ), s_where.c_str() );
	const DWORD *stack = (const DWORD *)e->ContextRecord->Esp;
	std::string trace;
	for ( int i = 0, n = 0; i < 400 && n < 16; i++ )
	{
		HMODULE m = NULL;
		if ( stack[i] > 0x10000 && GetModuleHandleExA( GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (char *)stack[i], &m ) && m )
		{
			char text[32];
			_snprintf( text, 31, " %c%x", m == GetModuleHandleA( NULL ) ? 'e' : m == module ? 'd' : 'o', (unsigned)( stack[i] - (DWORD)m ) );
			trace += text;
			n++;
		}
	}
	Log( "stack%s", trace.c_str() );
	fflush( s_log );
	TerminateProcess( GetCurrentProcess(), 3 );
	return 0;
}

static void DumpEntities( const char *title )
{
	Log( "STATE %s time %.3f", title, GM_LevelTime() );
	for ( int i = 0; i < GM_EntityCount(); i++ )
	{
		const edict_t *e = GM_Entity( i );
		if ( e->free )
			continue;
		const entvars_t &v = e->v;
		fprintf( s_log, " %d %s|%s|%s o %.2f %.2f %.2f a %.2f %.2f %.2f v %.2f %.2f %.2f s%d m%d f%x h%.1f t%.3f fr%.2f sq%d md%d r%d/%.0f sk%d ef%d sf%d d%d w%d\n", i,
			GM_String( v.classname ), GM_String( v.targetname ), GM_String( v.target ), v.origin[0], v.origin[1], v.origin[2],
			v.angles[0], v.angles[1], v.angles[2], v.velocity[0], v.velocity[1], v.velocity[2], v.solid, v.movetype, v.flags, v.health,
			v.nextthink ? v.nextthink - ( v.movetype == MOVETYPE_PUSH ? v.ltime : (float)GM_LevelTime() ) : -1.0f, v.frame, v.sequence, v.modelindex, v.rendermode, v.renderamt, v.skin,
			v.effects, v.spawnflags, v.deadflag, v.waterlevel );
	}
}

static float s_view[3];
static void Tick( int buttons = 0, float forward = 0, float side = 0, float up = 0 )
{
	GmCommand cmd;
	memset( &cmd, 0, sizeof( cmd ) );
	cmd.msec = 15;
	cmd.buttons = buttons;
	cmd.forwardmove = forward;
	cmd.sidemove = side;
	cmd.upmove = up;
	Copy( s_view, cmd.viewangles );
	s_where = "player";
	GM_PlayerCommand( cmd );
	s_where = "frame";
	GM_Frame( 0.015f );
	GM_FrameShown();
	GmPlayerView view = GM_TakePlayerView();
	if ( view.fixangle == 1 )
		Copy( view.angles, s_view );
	else if ( view.fixangle == 2 )
		s_view[1] += view.angles[1];
	s_clock += 0.015;
	s_tick++;
}

static bool Start( const std::string &map, GmStart how )
{
	int size;
	const char *folder = getenv( "GM_MAPS" );
	char *bsp = ReadAll( ( folder ? folder : s_root + "\\rewolf\\maps" ) + "\\" + map + ".bsp", &size );
	if ( !bsp )
		return Log( "NO MAP %s", map.c_str() ), false;
	Log( "=== %s %d", map.c_str(), how );
	s_where = "start";
	const void *original = GM_FindMap( bsp, size, size );
	bool ok = original && GM_LevelStart( map.c_str(), original, size, how );
	delete[] bsp;
	if ( !ok )
		return Log( "START FAILED %s", map.c_str() ), false;
	s_where = "join";
	GM_PlayerJoin( "Player", s_view );
	return true;
}

static bool TakeChange( std::string &map )			// true when the map asked for a level change
{
	const char *next, *landmark;
	if ( !GM_ChangePending( &next, &landmark ) )
		return false;
	map = next;
	Log( "CHANGE %s %s", next, landmark );
	return true;
}

static void Protect()
{
	entvars_t &v = GM_Entity( 1 )->v;
	v.flags |= FL_GODMODE | FL_NOTARGET;
	if ( v.health < 100 && v.deadflag == DEAD_NO )
		v.health = 100;
}

static void Center( const edict_t *e, float *p )
{
	for ( int k = 0; k < 3; k++ )
		p[k] = ( e->v.absmin[k] + e->v.absmax[k] ) * 0.5f;
}

static void Place( const float *p )
{
	edict_t *player = GM_Entity( 1 );
	Copy( p, player->v.origin );
	Clear( player->v.velocity );
	player->v.flags &= ~FL_ONGROUND;
	LinkEdict( player, false );
}

static bool Contains( const char *name, const char *const *list )
{
	for ( ; *list; list++ )
	{
		if ( !strncmp( name, *list, strlen( *list ) ) )
			return true;
	}
	return false;
}

static void Exercise( int ticks, bool all )
{
	int i;
	for ( i = 0; i < ticks; i++ )
	{
		Protect();
		Tick( 0, i % 100 < 50 ? 320.0f : 0, 0 );
	}
	DumpEntities( "ran" );
	const int count = GM_EntityCount();
	std::string next;
	for ( i = 2; i < count; i++ )
	{
		edict_t *e = GM_Entity( i );
		if ( e->free || !e->pvPrivateData )
			continue;
		std::string name = GM_String( e->v.classname );
		static const char *const never[] = { "trigger_changelevel", "trigger_endsection", "trigger_end", NULL };
		if ( Contains( name.c_str(), never ) )
			continue;
		char what[128];
		_snprintf( what, 127, "%s %d", name.c_str(), i );
		if ( e->v.solid == SOLID_TRIGGER )
		{
			float p[3];
			Center( e, p );
			Log( "TOUCH %s %s", what, GM_String( e->v.target ) );
			Protect();
			Place( p );
			s_where = std::string( "touch " ) + what;
			LinkEdict( GM_Entity( 1 ), true );
			for ( int k = 0; k < 3; k++ )
				Tick();
		}
		// what a player can press; the rest is only used by other entities, but works alone too
		static const char *const pressed[] = { "func_button", "func_rot_button", "momentary_rot", "button_target", "func_door", NULL };
		static const char *const uses[] = { "func_", "trigger_", "multi", "env_", "button", "momentary", "game_", "scripted", "speaker",
			"ambient", "monstermaker", "light", "entity_", "cine", "path_", "random_", "gunman", "decore", "player_", NULL };
		e = GM_Entity( i );
		if ( !e->free && e->pvPrivateData && Contains( name.c_str(), all ? uses : pressed ) && name != "func_tank" )
		{
			Log( "USE %s %s", what, GM_String( e->v.targetname ) );
			s_where = std::string( "use " ) + what;
			GmMath math;
			g_globals.time = (float)GM_LevelTime();
			sv.dll.pfnUse( e, GM_Entity( 1 ) );
			for ( int k = 0; k < 3; k++ )
				Tick();
		}
		if ( TakeChange( next ) )
			sv.change = false;
	}
	DumpEntities( "exercised" );
	for ( i = 0; i < ticks * 2; i++ )
	{
		Protect();
		Tick( i % 200 < 3 ? IN_USE : 0, 320, i % 300 < 100 ? 100.0f : 0 );
		if ( TakeChange( next ) )
			sv.change = false;
		if ( i % 100 == 99 )
			DumpEntities( "later" );
	}
}

static void Changes( const std::string &map )
{
	std::vector<std::string> maps, landmarks;
	std::set<std::string> done;
	for ( int i = 0; i < 20; i++ )
		Tick();
	SAVERESTOREDATA list;
	memset( &list, 0, sizeof( list ) );
	g_globals.pSaveData = &list;
	sv.dll.pfnParmsChangeLevel();
	g_globals.pSaveData = NULL;
	for ( int i = 0; i < list.connectionCount; i++ )
	{
		std::string to = list.levelList[i].mapName, mark = list.levelList[i].landmarkName, here = map;
		if ( !done.insert( to + mark ).second )
			continue;
		if ( !Start( map, GM_START_NEW ) )
			return;
		for ( int leg = 0; leg < 2; leg++ )			// there and back
		{
			for ( int k = 0; k < 40; k++ )
				Tick();
			// stand at the landmark, so that what is around it comes along
			for ( int e = 2; e < GM_EntityCount(); e++ )
			{
				edict_t *ent = GM_Entity( e );
				if ( !ent->free && !strcmp( GM_String( ent->v.classname ), "info_landmark" ) && mark == GM_String( ent->v.targetname ) )
					Place( ent->v.origin );
			}
			float before[3], after[3];
			Copy( GM_Entity( 1 )->v.origin, before );
			for ( int e = 2; e < GM_EntityCount(); e++ )
			{
				edict_t *ent = GM_Entity( e );
				if ( !ent->free && !strcmp( GM_String( ent->v.classname ), "info_landmark" ) && mark == GM_String( ent->v.targetname ) )
				{
					Sub( before, ent->v.origin, before );
					break;
				}
			}
			DumpEntities( "before change" );
			s_where = "change to " + to;
			strncpy( sv.changemap, to.c_str(), 63 );
			strncpy( sv.changespot, mark.c_str(), 63 );
			sv.change = true;
			GM_StoreLevel();
			if ( !Start( to, GM_START_CHANGE ) )
				return;
			DumpEntities( "after change" );
			Copy( GM_Entity( 1 )->v.origin, after );
			bool found = false;
			for ( int e = 2; e < GM_EntityCount(); e++ )
			{
				edict_t *ent = GM_Entity( e );
				if ( !ent->free && !strcmp( GM_String( ent->v.classname ), "info_landmark" ) && mark == GM_String( ent->v.targetname ) )
				{
					float d[3];
					Sub( after, ent->v.origin, d );
					Sub( d, before, d );
					found = true;
					Log( "LANDMARK %s %s: player moved by %.3f against it", to.c_str(), mark.c_str(), Length( d ) );
					break;
				}
			}
			if ( !found )
				Log( "LANDMARK %s %s: not on that map", to.c_str(), mark.c_str() );
			std::swap( to, here );
		}
	}
}

static void SaveLoad( const std::string &map, int ticks )
{
	for ( int i = 0; i < 150; i++ )
	{
		Protect();
		Tick( 0, 200 );
	}
	std::vector<char> data;
	GM_SaveGame( data );
	Log( "SAVED %d bytes", (int)data.size() );
	if ( FILE *f = fopen( ( s_temp + "\\game.sav" ).c_str(), "wb" ) )
	{
		fwrite( &data[0], 1, data.size(), f );
		fclose( f );
	}
	DumpEntities( "saved" );
	s_where = "load";
	if ( !GM_LoadGame( &data[0], (int)data.size() ) )
		return Log( "LOAD FAILED" );
	if ( !Start( map, GM_START_LOAD ) )
		return;
	DumpEntities( "loaded" );
	for ( int i = 0; i < ticks; i++ )
	{
		Protect();
		Tick( 0, 200 );
	}
	DumpEntities( "went on" );
}

static void Play( const char *file, const char *log )
{
	int i;
	for ( i = 2; i < GM_EntityCount(); i++ )			// keep only what the reference has
	{
		edict_t *e = GM_Entity( i );
		const char *name = GM_String( e->v.classname );
		static const char *const keep[] = { "func_wall", "func_ladder", "bodyque", NULL };
		if ( !e->free && *name && !Contains( name, keep ) )	// the DLL's own list of sounds has no name
			FreeEdict( e );
	}
	FILE *f = fopen( file, "r" ), *out = fopen( log, "w" );
	entvars_t &v = GM_Entity( 1 )->v;
	char line[256];
	while ( f && out && fgets( line, sizeof( line ), f ) )
	{
		float p[3], move[3];
		int n, buttons;
		if ( sscanf( line, "start %f %f %f", &p[0], &p[1], &p[2] ) == 3 )
		{
			Clear( v.basevelocity );
			Clear( v.movedir );
			Clear( v.punchangle );
			v.view_ofs[2] = 28;
			v.friction = 1;
			v.movetype = MOVETYPE_WALK;
			v.gravity = v.teleport_time = v.flFallVelocity = 0;
			v.flDuckTime = v.flSwimTime = v.flTimeStepSound = v.iStepLeft = v.bInDuck = v.oldbuttons = v.waterlevel = 0;
			v.flags &= ~( FL_DUCKING | FL_WATERJUMP );
			Place( p );
		}
		else if ( sscanf( line, "%d %d %f %f %f %f %f", &n, &buttons, &move[0], &move[1], &move[2], &s_view[0], &s_view[1] ) == 7 )
		{
			while ( n-- > 0 )
			{
				Protect();
				Tick( buttons, move[0], move[1], move[2] );
				fprintf( out, "%.9g %.9g %.9g %.9g %.9g %.9g %d %d %d %.9g %.9g\n", v.origin[0], v.origin[1], v.origin[2], v.velocity[0],
					v.velocity[1], v.velocity[2], v.flags & FL_ONGROUND ? 1 : 0, v.flags & FL_DUCKING ? 1 : 0, v.movetype, v.view_ofs[2], v.punchangle[2] );
			}
		}
	}
	if ( f )
		fclose( f );
	if ( out )
		fclose( out );
}

static void Fire( const char *targets, const char *actor )
{
	for ( int t = 0; t < 40; t++ )
		Tick();
	char list[256];
	_snprintf( list, 255, "%s", targets );
	list[255] = 0;
	for ( char *target = strtok( list, "," ); target; target = strtok( NULL, "," ) )
	{
		Log( "FIRE %s", target );
		for ( int i = 2; i < GM_EntityCount(); i++ )
		{
			edict_t *e = GM_Entity( i );
			if ( !e->free && e->pvPrivateData && !strcmp( GM_String( e->v.targetname ), target ) )
				sv.dll.pfnUse( e, GM_Entity( 1 ) );
		}
		for ( int t = 0; t < 1400; t++ )
		{
			Protect();
			Tick();
			for ( int i = 2; t % 10 == 0 && i < GM_EntityCount(); i++ )
			{
				const entvars_t &v = GM_Entity( i )->v;
				if ( !GM_Entity( i )->free && !strcmp( GM_String( v.targetname ), actor ) && ( v.flags & FL_MONSTER ) )
					Log( "AT %d %s %.2f %.2f %.2f yaw %.1f sequence %d frame %.1f", i, actor, v.origin[0], v.origin[1], v.origin[2],
						v.angles[1], v.sequence, v.frame );
			}
		}
	}
	float p[3];
	for ( int i = 2; i < GM_EntityCount(); i++ )
	{
		if ( !strcmp( GM_String( GM_Entity( i )->v.classname ), "weapon_fists" ) && !GM_Entity( i )->free && !GM_Entity( i )->v.owner )
		{
			Log( "KNIFE %d", i );
			Center( GM_Entity( i ), p );
			Place( p );
			LinkEdict( GM_Entity( 1 ), true );
			for ( int k = 0; k < 100; k++ )
				Tick( IN_ATTACK );
			Log( "SELECT" );
			GM_PlayerConsole( "weapon_fists" );
			for ( int k = 0; k < 100; k++ )
				Tick();
			break;
		}
	}
	for ( int i = 2; i < GM_EntityCount(); i++ )
	{
		edict_t *e = GM_Entity( i );
		if ( e->free || strcmp( GM_String( e->v.classname ), "func_breakable" ) || ( e->v.spawnflags & 1 ) )
			continue;
		for ( int side = 0; side < 6 && !e->free && e->v.solid; side++ )
		{
			static const float pitch[6] = { 0, 0, 0, 0, 89, -89 }, yaw[6] = { 180, 0, 270, 90, 0, 0 };
			Center( e, p );
			p[side >> 1] += ( side & 1 ? -1 : 1 ) * ( ( e->v.absmax[side >> 1] - e->v.absmin[side >> 1] ) * 0.5f + 4 );
			p[2] -= 28;									// his eyes are there
			s_view[0] = pitch[side];
			s_view[1] = yaw[side];
			for ( int k = 0; k < 60 && !e->free && e->v.solid; k++ )
			{
				Protect();
				Place( p );
				Tick( IN_ATTACK );
			}
		}
		Log( "BREAKABLE %d -> %s: %s", i, GM_String( e->v.target ), e->free || !e->v.solid ? "broken" : "whole" );
	}
}

int main( int argc, char **argv )
{
	if ( argc < 5 )
		return puts( "runner <server dll> <game folder> <map> <log> [ticks | touch | change | save | play <file>]" ), 2;
	s_root = argv[2];
	s_log = fopen( argv[4], "w" );
	if ( !s_log )
		return puts( "cannot write the log" ), 2;
	setvbuf( s_log, NULL, _IOFBF, 1 << 20 );
	s_temp = std::string( argv[4] ) + ".dir";				// the DLL writes node graphs into the game folder: give it its own
	CreateDirectoryA( s_temp.c_str(), NULL );
	SetErrorMode( SEM_NOGPFAULTERRORBOX | SEM_FAILCRITICALERRORS );
	SetUnhandledExceptionFilter( Crash );
	HMODULE dll = LoadLibraryA( argv[1] );
	if ( !dll )
		return printf( "cannot load the DLL (error %lu)\n", GetLastError() ), 2;
	const GmEngineHost host = { s_temp.c_str(), HostLoad, HostFree, HostPrint, HostSeconds, HostPrecache, HostSound, HostMessage, HostLight,
		HostDecal, HostFreed, HostServerCommand, HostClientCommand, HostCvar };
	s_where = "init";
	if ( !GM_EngineInit( &host, dll ) )
		return puts( "the DLL did not start" ), 2;
	const char *mode = argc > 5 ? argv[5] : "300";
	if ( !Start( argv[3], GM_START_NEW ) )
		return 1;
	DumpEntities( "start" );
	if ( !strcmp( mode, "change" ) )
		Changes( argv[3] );
	else if ( !strcmp( mode, "save" ) )
		SaveLoad( argv[3], 300 );
	else if ( !strcmp( mode, "fire" ) && argc > 7 )
		Fire( argv[6], argv[7] );
	else if ( !strcmp( mode, "play" ) && argc > 6 )
		Play( argv[6], ( std::string( argv[4] ) + ".txt" ).c_str() );
	else
		Exercise( strcmp( mode, "touch" ) ? atoi( mode ) : 300, strcmp( mode, "touch" ) != 0 );
	s_where = "end";
	GM_LevelEnd();
	Log( "DONE" );
	fclose( s_log );
	TerminateProcess( GetCurrentProcess(), 0 );				// the DLL is not made to be unloaded
}
