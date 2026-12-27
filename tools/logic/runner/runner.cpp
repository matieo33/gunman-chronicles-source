// Runs the original server code without the game: loads a server DLL (our build or the retail one) and an original map
// into the engine side in src/game/server/gunman/goldsrc, moves a player around in it and writes down what happens.
//   runner <server dll> <game folder> <map> <log> [ticks | touch | change | save | play <file> | fire <targets> <actor> | hits <hw.dll> | shoot]
// Two DLLs that behave the same write the same log. Randomness and clocks are fixed.
//   ticks (default 300)  let the map run, touch every trigger, use every entity, let it run on
//   touch                the same, but use only what a player could press
//   change               take every level change of the map and come back
//   save                 save, load, and go on: once with, once without
//   fire                 use what has these names (a,b,c), 21 seconds apart, and write down where the actor goes; then break things with the knife
//   hits                 shoot at every model of the map, in random poses, with the trace of the retail hw.dll and with ours
//   shoot                fire the pistol at every part (hit group) of one monster of each kind, and write down what it loses
//   push                 walk against every func_pushable from four sides, and write down where it goes; then pull it back with "use"
//   ammo                 take one of each ammo item and weapon, and write down what the player has then
//   melee                fists, knife and all kinds of DML grenades against a bandit: what he loses, and where the grenades fly
//   grab <weapon> <n>    let the weapon fall and put the player on it n ticks after it has come down
//   follow <seconds>     let the map run by itself through its own level changes, write down when the player is frozen, then walk
//   play                 play a movement test (tools/movement/make_test.py) and write the result to <log>.txt, in the
//                        format of tools/movement/reference
// With the environment variable GM_MAPS the maps come from that folder, for example that of the converted ones.
#include <windows.h>
#include <fstream>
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
static std::string s_styles[64];
static void HostLight( int style, const char *pattern )
{
	Log( "light %d %s", style, pattern );
	if ( style >= 0 && style < 64 )
		s_styles[style] = pattern;
}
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
static int s_impulse;
static void Tick( int buttons = 0, float forward = 0, float side = 0, float up = 0 )
{
	GmCommand cmd;
	memset( &cmd, 0, sizeof( cmd ) );
	cmd.msec = 15;
	cmd.buttons = buttons;
	cmd.forwardmove = forward;
	cmd.sidemove = side;
	cmd.upmove = up;
	cmd.impulse = s_impulse;
	s_impulse = 0;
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

// A walk over several maps, with something triggered on some of them: "mover,>city1b:tocity1b,>city2a:tocity2a"
static void Walk( const char *steps )
{
	char list[512];
	_snprintf( list, 511, "%s", steps );
	list[511] = 0;
	std::vector<std::string> all;
	for ( char *step = strtok( list, "," ); step; step = strtok( NULL, "," ) )
		all.push_back( step );
	for ( size_t s = 0; s < all.size(); s++ )
	{
		for ( int t = 0; t < 200; t++ )
		{
			Protect();
			Tick();
		}
		Log( "WALK %s", all[s].c_str() );
		if ( all[s][0] != '>' )
		{
			Log( "%d triggered", GM_FireTargets( all[s].c_str() ) );
			continue;
		}
		const std::string to = all[s].substr( 1, all[s].find( ':' ) - 1 ), mark = all[s].substr( all[s].find( ':' ) + 1 );
		for ( int e = 2; e < GM_EntityCount(); e++ )
		{
			edict_t *ent = GM_Entity( e );
			if ( !ent->free && !strcmp( GM_String( ent->v.classname ), "info_landmark" ) && mark == GM_String( ent->v.targetname ) )
				Place( ent->v.origin );
		}
		strncpy( sv.changemap, to.c_str(), 63 );
		strncpy( sv.changespot, mark.c_str(), 63 );
		sv.change = true;
		GM_StoreLevel();
		if ( !Start( to, GM_START_CHANGE ) )
			return;
	}
	for ( int t = 0; t < 200; t++ )
		Tick();
}

// Lets the map run by itself, through its own level changes; then walks on.
static void Follow( std::string map, int seconds )
{
	bool frozen = false;
	int changed = -1;
	for ( int i = 0; i < seconds * 67; i++ )
	{
		Protect();
		const bool walk = changed >= 0 && i - changed > 8 * 67;
		if ( changed >= 0 && i - changed == 8 * 67 )
			Log( "WALK from %.1f %.1f %.1f", GM_Entity( 1 )->v.origin[0], GM_Entity( 1 )->v.origin[1], GM_Entity( 1 )->v.origin[2] );
		Tick( walk ? IN_FORWARD : 0, walk ? 320.0f : 0 );
		const edict_t *player = GM_Entity( 1 );
		if ( ( ( player->v.flags & FL_FROZEN ) != 0 ) != frozen )
		{
			frozen = !frozen;
			Log( "%s at %.2f s, view from entity %d", frozen ? "FROZEN" : "FREE", GM_LevelTime(), sv.viewentity );
		}
		if ( TakeChange( map ) )
		{
			GM_StoreLevel();
			if ( !Start( map, GM_START_CHANGE ) )
				return;
			changed = i;
			Log( "ARRIVED flags %x v_dark %g", GM_Entity( 1 )->v.flags, CvarFloat( "v_dark" ) );
		}
	}
	Log( "END at %.1f %.1f %.1f", GM_Entity( 1 )->v.origin[0], GM_Entity( 1 )->v.origin[1], GM_Entity( 1 )->v.origin[2] );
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

// Writes down every tick where the player and everything whose name begins with w_ is, and the patterns of the switched lights
static void Watch( int seconds, const char *weapon )
{
	if ( weapon )
	{
		for ( int i = 0; i < 20; i++ )
			Tick();
		GM_PlayerConsole( ( "give " + std::string( weapon ) ).c_str() );
		GM_PlayerConsole( weapon );
	}
	while ( GM_LevelTime() < seconds )
	{
		Tick();
		const double time = GM_LevelTime();
		for ( int i = 1; i < GM_EntityCount(); i++ )
		{
			const entvars_t &v = GM_Entity( i )->v;
			if ( GM_Entity( i )->free || ( i > 1 && strncmp( GM_String( v.targetname ), "w_", 2 ) ) )
				continue;
			Log( "WATCH %.3f %s %.3f %.3f %.3f %.2f %.2f %.2f %.1f %d", time, i == 1 ? "player" : GM_String( v.targetname ), v.origin[0], v.origin[1], v.origin[2],
				i == 1 ? 0 : v.angles[0], i == 1 ? 0 : v.angles[1], i == 1 ? 0 : v.angles[2], v.deadflag ? 0 : v.health, v.solid == SOLID_NOT && *GM_ModelName( v.modelindex ) == '*' );
		}
		for ( int i = 32; i < 64; i++ )
			if ( !s_styles[i].empty() )
				Log( "WATCH %.3f style%d %s", time, i, s_styles[i].c_str() );
	}
}

// Where shots from the front meet the player: a line for each height about his middle, with the part of the body or a dot
static void Outline( float pitch, int buttons )
{
	for ( int i = 0; i < 20; i++ )
		Tick();
	GM_PlayerConsole( "give weapon_gausspistol" );
	GM_PlayerConsole( "weapon_gausspistol" );
	for ( int i = 0; i < 200; i++ )
	{
		s_view[0] = pitch;
		Tick( buttons );
	}
	edict_t *player = GM_Entity( 1 );
	Log( "OUTLINE sequence %d weapon %s", player->v.sequence, GM_String( player->v.weaponmodel ) );
	const float yaw = s_view[1] * 0.017453293f, forward[2] = { cosf( yaw ), sinf( yaw ) };
	for ( int z = 40; z >= -40; z -= 2 )
	{
		char line[50] = "";
		for ( int i = 0; i < 49; i++ )
		{
			const float side = (float)( i - 24 );
			float start[3] = { player->v.origin[0] + forward[1] * side + forward[0] * 60, player->v.origin[1] - forward[0] * side + forward[1] * 60, player->v.origin[2] + z };
			float end[3] = { start[0] - forward[0] * 120, start[1] - forward[1] * 120, start[2] };
			GmMoveTrace trace;
			GmMath math;
			g_globals.trace_flags = 0;
			ClipMoveToEntity( player, start, g_origin, g_origin, end, trace );
			line[i] = trace.fraction == 1 ? '.' : (char)( '0' + trace.hitgroup );
		}
		Log( "OUTLINE %d %s", z, line );
	}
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

// The retail engine's SV_SingleClipMoveToEntity (10099750), called in a hw.dll that is loaded but never started. It needs
// the model of the entity, no more.
static char *s_hw;
struct HwTrace { int allsolid, startsolid, inopen, inwater; float fraction, endpos[3], normal[3], dist; edict_t *ent; int hitgroup; };
typedef void ( *HwClip )( edict_t *ent, const float *start, const float *mins, const float *maxs, const float *end, HwTrace *trace );

static bool LoadHw( const char *path )
{
	s_hw = (char *)LoadLibraryExA( path, NULL, DONT_RESOLVE_DLL_REFERENCES );
	if ( s_hw != (char *)0x10000000 )				// must come before the game's DLL, which wants the same address
		return false;
	static const unsigned char extradata[] = { 0x8B, 0x44, 0x24, 0x04, 0x8B, 0x80, 0x84, 0x01, 0, 0, 0xC3 };	// return model->cache.data
	DWORD old;
	if ( !VirtualProtect( s_hw + 0x29b20, sizeof( extradata ), PAGE_EXECUTE_READWRITE, &old ) )
		return false;
	memcpy( s_hw + 0x29b20, extradata, sizeof( extradata ) );
	return true;
}

static float Random( float a, float b ) { return a + ( b - a ) * ( rand() * 32768 + rand() ) / ( 32768.0f * 32768.0f ); }

static void Hits()
{
	static char model[1024];
	*(int *)( model + 0x44 ) = 3;
	*(char **)( s_hw + 0x6ff4f0 + 4 ) = model;
	int shots = 0, hits = 0, groups = 0, stuck = 0, wrong = 0;
	float worst = 0;
	std::set<int> seen;
	srand( 1 );
	for ( int i = 1; i < GM_EntityCount(); i++ )
	{
		const edict_t *e = GM_Entity( i );
		const char *file = e->free ? NULL : StudioFile( e->v.modelindex );
		if ( !file || !seen.insert( e->v.modelindex ).second )
			continue;
		*(const char **)( model + 0x184 ) = file;
		*(int *)( model + 0x50 ) = *(const int *)( file + 136 );
		const int boxes = *(const int *)( file + 156 ), bones = *(const int *)( file + 140 );
		int modelwrong = 0, modelhits = 0;
		for ( int n = 0; n < 3000; n++ )
		{
			static edict_t ours, theirs;
			ours = *e;
			entvars_t &v = ours.v;
			if ( v.solid == SOLID_BSP || v.solid == SOLID_NOT )
				v.solid = SOLID_BBOX;
			v.flags = n % 5 == 0 ? FL_CLIENT : v.flags & ~FL_CLIENT;
			if ( n >= 100 )							// the first ones in the pose the game left it in
			{
				v.sequence = rand() % *(const int *)( file + 164 );
				v.frame = Random( 0, 255 );
				v.angles[0] = n % 3 ? 0 : Random( -80, 80 );
				v.angles[1] = Random( 0, 360 );
				v.angles[2] = n % 7 ? 0 : Random( -30, 30 );
				for ( int k = 0; k < 4; k++ )
					v.controller[k] = rand();
				v.blending[0] = rand();
			}
			const float cvar = n < 2000 ? 1.0f : 3.5f;
			*(float *)( s_hw + 0xe89a4 ) = cvar;
			if ( n == 0 || n == 2000 )
				CvarSet( "sv_clienttrace", n ? "3.5" : "1" );
			g_globals.trace_flags = 0;
			// at the middle of a bone's box, from anywhere, so that most shots hit something
			float start[3], end[3], target[3], bone[3];
			const int box = boxes ? rand() % boxes : 0;
			BonePosition( file, &ours, boxes ? *(const int *)( file + *(const int *)( file + 160 ) + box * 32 ) : rand() % ( bones ? bones : 1 ), bone );
			for ( int k = 0; k < 3; k++ )
			{
				target[k] = bone[k] + Random( -8, 8 );
				start[k] = target[k] + Random( -1, 1 ) * ( n % 9 ? 300 : 5 );
				end[k] = target[k] * 2 - start[k];
			}
			theirs = ours;
			theirs.v.modelindex = 1;
			GmMoveTrace a;
			HwTrace b;
			{
				GmMath math;
				( (HwClip)( s_hw + 0x99750 ) )( &theirs, start, g_origin, g_origin, end, &b );
				ClipMoveToEntity( &ours, start, g_origin, g_origin, end, a );
			}
			shots++;
			hits += b.fraction < 1;
			modelhits += b.fraction < 1;
			groups += b.hitgroup != 0;
			stuck += b.startsolid;
			float off = 0;
			for ( int k = 0; k < 3; k++ )
			{
				off = max( off, (float)fabs( a.endpos[k] - b.endpos[k] ) );
				off = max( off, (float)fabs( a.normal[k] - b.normal[k] ) );
			}
			if ( a.allsolid != b.allsolid || a.startsolid != b.startsolid || a.inopen != b.inopen || a.inwater != b.inwater || a.hitgroup != b.hitgroup ||
				( a.ent != NULL ) != ( b.ent != NULL ) || off > 0.05f )
			{
				if ( !modelwrong++ )
					Log( "DIFFERENT %s shot %d seq %d frame %.2f player %d: ours %d %d %.5f group %d, hw %d %d %.5f group %d, off %.4f", GM_ModelName( e->v.modelindex ), n,
						v.sequence, v.frame, ( v.flags & FL_CLIENT ) != 0, a.allsolid, a.startsolid, a.fraction, a.hitgroup, b.allsolid, b.startsolid, b.fraction, b.hitgroup, off );
			}
			else
				worst = max( worst, off );
		}
		wrong += modelwrong;
		Log( "MODEL %s: %d boxes, %d of 3000 hit, %d different", GM_ModelName( e->v.modelindex ), boxes, modelhits, modelwrong );
	}
	Log( "HITS %d models, %d shots, %d hit, %d with a group, %d from inside, %d different, others at most %.6f off", (int)seen.size(), shots, hits, groups, stuck, wrong, worst );
}

static void BoxMiddle( edict_t *e, const char *file, int box, float *out )
{
	static GmHitBoxes hit;
	GmMath math;
	Clear( out );
	if ( !HitBoxes( file, e, g_origin, g_origin, hit ) || box >= hit.count )
		return;
	for ( int k = 0; k < 6; k++ )
		AddScaled( out, hit.planes[box][k].dist * 0.5f, hit.planes[box][k].normal, out );
}

// The middle of a box of the model that belongs to this group and can be hit from around it: puts the player there
static bool FindPart( edict_t *e, const char *file, int group, int &box )
{
	edict_t *player = GM_Entity( 1 );
	const float mins[3] = { -16, -16, -36 }, maxs[3] = { 16, 16, 36 };
	for ( box = 0; box < *(const int *)( file + 156 ); box++ )
	{
		const int *data = (const int *)( file + *(const int *)( file + 160 ) + box * 32 );
		if ( data[1] != group )
			continue;
		for ( int k = 0; k < 16; k++ )
		{
			float target[3], at[3], eye[3];
			BoxMiddle( e, file, box, target );
			at[0] = e->v.origin[0] + cosf( k * 0.3926991f ) * 110;
			at[1] = e->v.origin[1] + sinf( k * 0.3926991f ) * 110;
			at[2] = e->v.absmin[2] + 40;
			if ( Move( at, mins, maxs, at, 0, player, false ).startsolid )
				continue;
			Add( at, player->v.view_ofs, eye );
			float beyond[3];
			for ( int n = 0; n < 3; n++ )
				beyond[n] = eye[n] + ( target[n] - eye[n] ) * 2;
			const GmMoveTrace t = Move( eye, g_origin, g_origin, beyond, 0, player, false );
			if ( t.ent != e || t.hitgroup != group )
				continue;
			Place( at );
			return true;
		}
	}
	return false;
}

static void Shoot()
{
	GmCommand cmd;
	memset( &cmd, 0, sizeof( cmd ) );
	cmd.msec = 15;
	cmd.impulse = 101;
	GM_PlayerCommand( cmd );
	GM_PlayerConsole( "weapon_gausspistol" );
	for ( int t = 0; t < 150; t++ )
	{
		Protect();
		Tick( t == 40 ? IN_ATTACK : 0 );			// the first click closes the weapon list
	}
	Log( "HOLDS %s", GM_String( GM_Entity( 1 )->v.weaponmodel ) );
	edict_t *player = GM_Entity( 1 );
	std::set<std::string> done;
	for ( int i = 2; i < GM_EntityCount(); i++ )
	{
		edict_t *e = GM_Entity( i );
		const char *file = e->free ? NULL : StudioFile( e->v.modelindex );
		const std::string name = e->free ? "" : GM_String( e->v.classname );
		if ( !file || !( e->v.flags & FL_MONSTER ) || !e->v.takedamage || e->v.health <= 0 || done.count( name ) )
			continue;
		std::set<int> groups;
		for ( int k = 0; k < *(const int *)( file + 156 ); k++ )
			groups.insert( *(const int *)( file + *(const int *)( file + 160 ) + k * 32 + 4 ) );
		for ( std::set<int>::iterator g = groups.begin(); g != groups.end() && !e->free; ++g )
		{
			int box;
			e->v.health = 5000;							// it has to live through all of them
			if ( !FindPart( e, file, *g, box ) )
				continue;
			done.insert( name );
			s_where = name;
			for ( int t = 0; t < 40 && !e->free; t++ )
			{
				float target[3], eye[3], dir[3];
				BoxMiddle( e, file, box, target );
				Add( player->v.origin, player->v.view_ofs, eye );
				Sub( target, eye, dir );
				s_view[0] = -atan2f( dir[2], sqrtf( dir[0] * dir[0] + dir[1] * dir[1] ) ) * 57.29578f;
				s_view[1] = atan2f( dir[1], dir[0] ) * 57.29578f;
				Protect();
				const float before = e->v.health;
				Tick( t == 3 ? IN_ATTACK : 0 );
				if ( !e->free && e->v.health != before )
					Log( "SHOT %s %d at group %d: %.2f by %s", name.c_str(), i, *g, before - e->v.health, e->v.dmg_inflictor ? GM_String( e->v.dmg_inflictor->v.classname ) : "?" );
			}
		}
	}
}

// The player stands at this distance before the monster, on whichever side there is room, and aims at its middle
static void Against( edict_t *e, const char *weapon, const char *setting, float distance, int ticks, int hold, bool select = true, bool wall = false )
{
	const float mins[3] = { -16, -16, -36 }, maxs[3] = { 16, 16, 36 };
	edict_t *player = GM_Entity( 1 );
	Log( "WITH %s %s", weapon, setting );
	if ( select )
		GM_PlayerConsole( weapon );
	if ( *setting )
		GM_PlayerConsole( setting );
	for ( int t = 0; t < 270; t++ )					// a new grenade takes 3.35 s
	{
		Protect();
		Tick( select && t == 40 ? IN_ATTACK : 0 );	// closes the weapon list
	}
	if ( e->free || e->v.health <= 0 )
	{
		Log( "NO TARGET" );
		return;
	}
	e->v.health = 5000;
	float at[3];
	int side = 0;
	for ( ; side < 16; side++ )
	{
		at[0] = e->v.origin[0] + cosf( side * 0.3926991f ) * distance;
		at[1] = e->v.origin[1] + sinf( side * 0.3926991f ) * distance;
		at[2] = e->v.absmin[2] + 38;
		float middle[3];
		Center( e, middle );
		if ( !Move( at, mins, maxs, at, 0, player, false ).startsolid && Move( at, g_origin, g_origin, middle, 0, player, false ).ent == e )
			break;
	}
	float turn = 0;
	for ( bool found = false; wall && !found && turn < 360; turn += found ? 0 : 22.5f )	// a tripmine wants a wall at most 128 units away
	{
		const float angle = turn / 57.29578f, to[3] = { at[0] + cosf( angle ) * 90, at[1] + sinf( angle ) * 90, at[2] + 28 };
		const float eye[3] = { at[0], at[1], at[2] + 28 };
		const GmMoveTrace trace = Move( eye, g_origin, g_origin, to, 0, player, false );
		found = trace.fraction < 1 && trace.ent == GM_Entity( 0 );
	}
	Log( "HOLDS %s side %d", GM_String( player->v.weaponmodel ), side );
	for ( int t = 0; t < ticks; t++ )
	{
		if ( !e->free && t < hold + 60 )
		{
			float eye[3], middle[3], dir[3];
			Place( at );
			Add( player->v.origin, player->v.view_ofs, eye );
			Center( e, middle );
			Sub( middle, eye, dir );
			s_view[0] = -atan2f( dir[2], sqrtf( dir[0] * dir[0] + dir[1] * dir[1] ) ) * 57.29578f;
			s_view[1] = atan2f( dir[1], dir[0] ) * 57.29578f;
			if ( wall )
			{
				s_view[0] = 0;
				s_view[1] = turn;
			}
		}
		Protect();
		const float before = e->free ? 0 : e->v.health;
		Tick( t >= 5 && t < 5 + hold ? IN_ATTACK : 0 );
		if ( !e->free && e->v.health != before )
			Log( "HURT %.2f by %s", before - e->v.health, e->v.dmg_inflictor ? GM_String( e->v.dmg_inflictor->v.classname ) : "?" );
		for ( int i = 2; i < GM_EntityCount(); i++ )
		{
			const edict_t *g = GM_Entity( i );
			if ( !g->free && ( g->v.owner == player || strstr( GM_String( g->v.classname ), "gren" ) ) && !( g->v.effects & EF_NODRAW ) && g->v.modelindex )
				Log( "FLIES %d %s %.2f %.2f %.2f", i, GM_String( g->v.classname ), g->v.origin[0], g->v.origin[1], g->v.origin[2] );
		}
	}
}

static void Melee()
{
	GmCommand cmd;
	memset( &cmd, 0, sizeof( cmd ) );
	cmd.msec = 15;
	for ( int t = 0; t < 60; t++ )
		Tick();
	edict_t *e = NULL;
	for ( int i = 2; i < GM_EntityCount() && !e; i++ )
	{
		if ( !GM_Entity( i )->free && !strcmp( GM_String( GM_Entity( i )->v.classname ), "monster_human_bandit" ) && GM_Entity( i )->v.health > 0 )
			e = GM_Entity( i );
	}
	if ( !e )
	{
		Log( "NO BANDIT" );
		return;
	}
	GM_PlayerConsole( "give weapon_fists" );
	Against( e, "weapon_fists", "", 48, 200, 180 );
	cmd.impulse = 101;
	GM_PlayerCommand( cmd );
	Against( e, "weapon_fists", "cust_12", 48, 200, 180 );
	GM_PlayerConsole( "give weapon_dmlGrenade" );
	Against( e, "weapon_dmlGrenade", "", 160, 420, 20 );
	for ( int detonate = 1; detonate <= 3; detonate++ )			// 3: a tripmine
	{
		for ( int payload = 1; payload <= 3; payload++ )
		{
			char setting[16];
			GM_PlayerCommand( cmd );							// ammunition
			sprintf( setting, "cust_1%d", detonate );
			GM_PlayerConsole( setting );
			sprintf( setting, "cust_2%d", payload );
			Log( "DETONATE %d", detonate );
			Against( e, "weapon_dmlGrenade", setting, 160, detonate == 3 ? 600 : 420, 20, false, detonate == 3 );
		}
	}
}

static void Push()
{
	for ( int t = 0; t < 100; t++ )
		Tick();
	for ( int i = 2; i < GM_EntityCount(); i++ )
	{
		edict_t *e = GM_Entity( i );
		if ( e->free || strcmp( GM_String( e->v.classname ), "func_pushable" ) )
			continue;
		for ( int side = 0; side < 4 && !e->free; side++ )
		{
			const float yaw = side * 90.0f, dir[2] = { side == 0 ? 1.0f : side == 2 ? -1.0f : 0.0f, side == 1 ? 1.0f : side == 3 ? -1.0f : 0.0f };
			const int axis = side & 1;
			float at[3], from[3];
			Center( e, at );
			at[axis] -= dir[axis] * ( ( e->v.absmax[axis] - e->v.absmin[axis] ) * 0.5f + 24 );
			at[2] = e->v.absmin[2] + 38;
			Place( at );
			s_view[0] = s_view[2] = 0;
			s_view[1] = yaw;
			for ( int t = 0; t < 10; t++ )
			{
				Protect();
				Tick();
			}
			Copy( e->v.origin, from );
			for ( int t = 0; t < 60 && !e->free; t++ )
			{
				Protect();
				Tick( IN_FORWARD, 320 );
			}
			Log( "PUSH %d %s yaw %.0f moves %.2f %.2f %.2f player %.2f %.2f %.2f", i, GM_ModelName( e->v.modelindex ), yaw, e->v.origin[0] - from[0], e->v.origin[1] - from[1],
				e->v.origin[2] - from[2], GM_Entity( 1 )->v.origin[0] - at[0], GM_Entity( 1 )->v.origin[1] - at[1], GM_Entity( 1 )->v.origin[2] - at[2] );
			Copy( e->v.origin, from );
			for ( int t = 0; t < 60 && !e->free; t++ )
			{
				Protect();
				Tick( IN_BACK | IN_USE, -320 );
			}
			Log( "PULL %d yaw %.0f moves %.2f %.2f %.2f", i, yaw, e->v.origin[0] - from[0], e->v.origin[1] - from[1], e->v.origin[2] - from[2] );
		}
	}
}

static void Ammo()									// the amounts are in the messages to the HUD (AmmoPickup, AmmoX, CurWeapon)
{
	static const char *const items[] = { "ammo_gaussclip", "ammo_buckshot", "ammo_minigunClip", "ammo_beamgunclip", "ammo_dmlclip", "ammo_dmlsingle",
		"ammo_chemical", "weapon_gausspistol", "weapon_shotgun", "weapon_minigun", "weapon_beamgun", "weapon_dml", "weapon_SPchemicalgun", "weapon_dmlGrenade",
		"weapon_aicore", "item_healthkit", "item_battery", "item_armor", "item_gascan" };
	for ( int t = 0; t < 100; t++ )
		Tick();
	for ( int round = 0; round < 2; round++ )
	{
		for ( size_t k = 0; k < sizeof( items ) / sizeof( items[0] ); k++ )
		{
			Log( "GIVE %s", items[k] );
			GM_PlayerConsole( ( std::string( "give " ) + items[k] ).c_str() );
			for ( int t = 0; t < 20; t++ )
			{
				Protect();
				Tick();
			}
		}
	}
}

// A weapon that is taken right after it has come down: CBasePlayerItem::FallThink only looks every 0.1 s
static void Grab( const char *weapon, int wait )
{
	for ( int t = 0; t < 40; t++ )
		Tick();
	float home[3], away[3];
	Copy( GM_Entity( 1 )->v.origin, home );
	Copy( home, away );
	away[2] += 4000;									// out of the map: he touches nothing there
	Place( away );
	edict_t *e = AllocEdict();
	e->v.classname = AllocString( weapon );
	if ( !InitClass( e, weapon ) )
	{
		Log( "NO %s", weapon );
		return;
	}
	Copy( home, e->v.origin );
	sv.dll.pfnSpawn( e );
	e->v.owner = GM_Entity( 0 );					// it was dropped by someone
	int t = 0;
	for ( ; t < 200 && !( e->v.flags & FL_ONGROUND ); t++ )
	{
		Place( away );
		Protect();
		Tick();
	}
	Log( "GRAB %s %d ticks after it came down (%d), next look in %.3f", weapon, wait, t, e->v.nextthink - GM_LevelTime() );
	for ( t = 1; t < wait; t++ )
	{
		Place( away );
		Tick();
	}
	float at[3];
	Copy( e->v.origin, at );
	at[2] = home[2];
	Place( at );
	const int number = e->serialnumber;
	for ( t = 0; t < 134; t++ )
	{
		Protect();
		Tick( 0, t & 32 ? 100.0f : -100.0f );
		if ( e->free || e->serialnumber != number )
			break;
	}
	Log( "AFTER %d ticks: %s", t, t < 134 ? "GONE" : e->v.aiment == GM_Entity( 1 ) ? "in his hands" : "on the ground" );
}

// Plays the schedule of tools/ingame/weapon_test.py. The other half is gunman_native_play in gn_test.cpp.
static void Arsenal( const char *file )
{
	std::ifstream in( file );
	std::string line;
	for ( int t = 0; t < 100; t++ )
		Tick();
	while ( std::getline( in, line ) )
	{
		float v[5];
		int ticks, buttons, impulse;
		if ( !line.compare( 0, 6, "phase " ) )
		{
			Log( "ARM phase %s", line.c_str() + 6 );
			s_tick = 0;
		}
		else if ( !line.compare( 0, 4, "cmd " ) )
			GM_PlayerConsole( line.c_str() + 4 );
		else if ( sscanf( line.c_str(), "impulse %d", &impulse ) == 1 )
			s_impulse = impulse;
		else if ( sscanf( line.c_str(), "place %f %f %f %f %f", &v[0], &v[1], &v[2], &v[3], &v[4] ) == 5 )
		{
			for ( int i = 1; i < GM_EntityCount(); i++ )
				if ( !GM_Entity( i )->free && ( i == 1 || !strncmp( GM_String( GM_Entity( i )->v.targetname ), "w_", 2 ) ) )
					GM_Entity( i )->v.health = 100000;
			GM_Entity( 1 )->v.armorvalue = 0;
			Place( v );
			s_view[0] = v[3];
			s_view[1] = v[4];
		}
		else if ( !line.compare( 0, 4, "use " ) )				// the first entity of a class
		{
			for ( int i = 2; i < GM_EntityCount(); i++ )
				if ( !GM_Entity( i )->free && line.substr( 4 ) == GM_String( GM_Entity( i )->v.classname ) )
				{
					sv.dll.pfnUse( GM_Entity( i ), GM_Entity( 1 ) );
					break;
				}
		}
		else
			sscanf( line.c_str(), "view %f %f", &s_view[0], &s_view[1] );
		if ( sscanf( line.c_str(), "keys %d %d", &ticks, &buttons ) != 2 )
			continue;
		for ( ; ticks > 0; ticks-- )
		{
			for ( int i = 2; i < GM_EntityCount(); i++ )		// the targets stand still
			{
				edict_t *e = GM_Entity( i );
				if ( e->free || !( e->v.flags & FL_MONSTER ) || strncmp( GM_String( e->v.targetname ), "w_", 2 ) )
					continue;
				e->v.nextthink = 0;
				e->v.sequence = 0;
				e->v.frame = e->v.framerate = 0;
				Clear( e->v.velocity );
			}
			Tick( buttons );
			for ( int i = 1; i < GM_EntityCount(); i++ )
			{
				const edict_t *e = GM_Entity( i );
				const char *name = i == 1 ? "player" : GM_String( e->v.targetname );
				if ( e->free )
					continue;
				if ( i == 1 || !strncmp( name, "w_", 2 ) )
					Log( "ARM %d health %s %.2f", s_tick, name, e->v.health );
				else if ( !strncmp( GM_String( e->v.classname ), "vehicle_tank", 12 ) )
					Log( "ARM %d tank %s %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %d", s_tick, GM_String( e->v.classname ), e->v.origin[0], e->v.origin[1], e->v.origin[2],
						e->v.angles[0], e->v.angles[1], e->v.angles[2], e->v.velocity[0], e->v.velocity[1], e->v.velocity[2], e->v.sequence );
				else if ( ( e->v.owner == GM_Entity( 1 ) || strstr( GM_String( e->v.classname ), "gren" ) ) && !( e->v.effects & EF_NODRAW ) )
					Log( "ARM %d flies %s %d %.2f %.2f %.2f", s_tick, GM_String( e->v.classname ), i, e->v.origin[0], e->v.origin[1], e->v.origin[2] );
			}
			const entvars_t &p = GM_Entity( 1 )->v;
			Log( "ARM %d anim %d", s_tick, p.weaponanim );
			Log( "ARM %d speed %.1f %.1f %.1f", s_tick, p.velocity[0], p.velocity[1], p.velocity[2] );
		}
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
	if ( argc > 6 && !strcmp( argv[5], "hits" ) && !LoadHw( argv[6] ) )
		return puts( "cannot load hw.dll where it belongs" ), 2;
	HMODULE dll = LoadLibraryA( argv[1] );
	if ( !dll )
		return printf( "cannot load the DLL (error %lu)\n", GetLastError() ), 2;
	const GmEngineHost host = { s_temp.c_str(), HostLoad, HostFree, HostPrint, HostSeconds, HostPrecache, HostSound, HostMessage, HostLight,
		HostDecal, HostFreed, HostServerCommand, HostClientCommand, HostCvar };
	s_where = "init";
	if ( !GM_EngineInit( &host, dll ) )
		return puts( "the DLL did not start" ), 2;
	const char *mode = argc > 5 ? argv[5] : "300";
	if ( !strcmp( mode, "shoot" ) || !strcmp( mode, "ammo" ) || !strcmp( mode, "melee" ) || !strcmp( mode, "outline" ) || !strcmp( mode, "arsenal" ) || ( !strcmp( mode, "watch" ) && argc > 7 ) )
		GM_SetEngineCvar( "sv_cheats", "1" );				// for impulse 101; read when the map starts
	if ( !Start( argv[3], GM_START_NEW ) )
		return 1;
	DumpEntities( "start" );
	if ( !strcmp( mode, "change" ) )
		Changes( argv[3] );
	else if ( !strcmp( mode, "save" ) )
		SaveLoad( argv[3], 300 );
	else if ( !strcmp( mode, "follow" ) && argc > 6 )
		Follow( argv[3], atoi( argv[6] ) );
	else if ( !strcmp( mode, "walk" ) && argc > 6 )
		Walk( argv[6] );
	else if ( !strcmp( mode, "watch" ) && argc > 6 )
		Watch( atoi( argv[6] ), argc > 7 ? argv[7] : NULL );
	else if ( !strcmp( mode, "outline" ) && argc > 7 )
		Outline( (float)atof( argv[6] ), atoi( argv[7] ) );
	else if ( !strcmp( mode, "fire" ) && argc > 7 )
		Fire( argv[6], argv[7] );
	else if ( !strcmp( mode, "hits" ) && argc > 6 )
	{
		for ( int i = 0; i < 100; i++ )
			Tick();
		Hits();
	}
	else if ( !strcmp( mode, "shoot" ) )
		Shoot();
	else if ( !strcmp( mode, "melee" ) )
		Melee();
	else if ( !strcmp( mode, "grab" ) && argc > 7 )
		Grab( argv[6], atoi( argv[7] ) );
	else if ( !strcmp( mode, "push" ) )
		Push();
	else if ( !strcmp( mode, "arsenal" ) && argc > 6 )
		Arsenal( argv[6] );
	else if ( !strcmp( mode, "ammo" ) )
		Ammo();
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
