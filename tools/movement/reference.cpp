// Plays a movement test file through the player movement in the retail client.dll, on the original map.
//   reference <game folder with vgui.dll> <original map> <test file> <output file> [rebuilt]
// "rebuilt" uses pm_shared.c as we compile it instead of the retail machine code. The output has the format of the
// game's gm_movetest command, so the two can be compared line by line (compare.py).
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "gm_hull.h"
#include "gm_pmhost.h"

static std::string s_game;

static char *Read( const char *path, int *length )
{
	FILE *f = fopen( path, "rb" );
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
static void HostSound( int, const char *, float, float, int ) {}
static const char *HostTexture( const float *, const float * ) { return NULL; }
static int HostRandom( int low, int ) { return low; }
static char *HostLoad( const char *path, int *length ) { return Read( ( s_game + "\\rewolf\\" + path ).c_str(), length ); }
static void HostFree( char *data ) { delete[] data; }
static void HostPrint( const char * ) {}		// it reports every clipped velocity

static int s_ticks;
static double HostSeconds( void ) { return s_ticks * 0.015; }

static std::string Value( const std::string &entity, const char *key )
{
	std::string quoted = std::string( "\"" ) + key + "\"";
	size_t at = entity.find( quoted );
	if ( at == std::string::npos )
		return "";
	at = entity.find( '"', at + quoted.size() );
	return entity.substr( at + 1, entity.find( '"', at + 1 ) - at - 1 );
}

int main( int argc, char **argv )
{
	if ( argc < 5 )
		return puts( "reference <game folder> <original map> <test file> <output file> [rebuilt]" ), 2;
	s_game = argv[1];
	if ( argc < 6 )
	{
		SetDllDirectoryA( argv[1] );
		HMODULE dll = LoadLibraryA( ( s_game + "\\rewolf\\cl_dlls\\client.dll" ).c_str() );
		GmMoveInit init = dll ? (GmMoveInit)GetProcAddress( dll, "HUD_PlayerMoveInit" ) : NULL;
		GmMoveRun run = dll ? (GmMoveRun)GetProcAddress( dll, "HUD_PlayerMove" ) : NULL;
		if ( !init || !run )
			return printf( "cannot use client.dll (error %lu)\n", GetLastError() ), 2;
		GM_SetMovementCode( init, run );
	}

	int size, i;
	char *bsp = Read( argv[2], &size );
	if ( !bsp || *(int *)bsp != 30 )
		return puts( "not a GoldSrc map" ), 2;
	const int *lumps = (int *)( bsp + 4 );
	static const int wanted[5] = { 1, 5, 9, 10, 14 };
	std::vector<char> trees( 40 );
	for ( i = 0; i < 5; i++ )
	{
		int entry[2] = { (int)trees.size(), lumps[wanted[i] * 2 + 1] };
		trees.insert( trees.end(), bsp + lumps[wanted[i] * 2], bsp + lumps[wanted[i] * 2] + entry[1] );
		memcpy( &trees[i * 8], entry, 8 );
	}
	CGmCollision map;
	if ( !map.Load( &trees[0], (int)trees.size() ) )
		return puts( "bad collision data" ), 2;

	// The same entities as the converted map has so far
	std::vector<GmEntity> ents( 1 ), ladders;
	memset( &ents[0], 0, sizeof( GmEntity ) );
	std::string text( bsp + lumps[0], lumps[1] );
	for ( size_t at = 0; ( at = text.find( '{', at ) ) != std::string::npos; at++ )
	{
		std::string e = text.substr( at, text.find( '}', at ) - at ), name = Value( e, "classname" ), model = Value( e, "model" );
		if ( model[0] != '*' || ( name != "func_wall" && name != "func_ladder" ) )
			continue;
		GmEntity out;
		memset( &out, 0, sizeof( out ) );
		out.model = atoi( model.c_str() + 1 );
		sscanf( Value( e, "origin" ).c_str(), "%f %f %f", &out.origin[0], &out.origin[1], &out.origin[2] );
		map.GetBounds( out.model, out.mins, out.maxs );
		( name == "func_wall" ? ents : ladders ).push_back( out );
	}

	FILE *in = fopen( argv[3], "r" ), *log = fopen( argv[4], "w" );
	if ( !in || !log )
		return puts( "cannot open the test or output file" ), 2;
	const GmHost host = { HostSound, HostTexture, HostRandom, HostLoad, HostFree, HostPrint, HostSeconds };
	// Defaults of the original game, read from its console
	const GmMoveVars vars = { 800, 100, 320, 10, 10, 10, 4, 2, 1, 1, 18, 2000, 2, 200 };
	GmPlayer p;
	memset( &p, 0, sizeof( p ) );
	char line[256];
	int total = 0;
	while ( fgets( line, sizeof( line ), in ) )
	{
		float v[5];
		int ticks, buttons;
		if ( sscanf( line, "start %f %f %f", &v[0], &v[1], &v[2] ) == 3 )
		{
			memset( &p, 0, sizeof( p ) );
			memcpy( p.origin, v, sizeof( p.origin ) );
			p.viewheight = 28;
			p.friction = 1;
			p.movetype = GM_MOVE_WALK;
			continue;
		}
		if ( sscanf( line, "%d %d %f %f %f %f %f", &ticks, &buttons, &v[0], &v[1], &v[2], &v[3], &v[4] ) != 7 )
			continue;
		for ( ; ticks > 0; ticks-- )
		{
			std::vector<GmEntity> near_( 1, ents[0] );
			for ( size_t k = 1; k < ents.size(); k++ )
			{
				bool close = true;
				for ( i = 0; i < 3; i++ )
					close = close && ents[k].origin[i] + ents[k].mins[i] <= p.origin[i] + 256 && ents[k].origin[i] + ents[k].maxs[i] >= p.origin[i] - 256;
				if ( close )
					near_.push_back( ents[k] );
			}
			s_ticks++;
			p.time += 15;
			p.msec = 15;
			p.buttons = buttons;
			p.forwardmove = v[0];
			p.sidemove = v[1];
			p.upmove = v[2];
			p.viewangles[0] = v[3];
			p.viewangles[1] = v[4];
			GM_RunMovement( host, map, vars, &near_[0], (int)near_.size(), ladders.empty() ? NULL : &ladders[0], (int)ladders.size(), p, true );
			p.oldbuttons = buttons;
			fprintf( log, "%.9g %.9g %.9g %.9g %.9g %.9g %d %d %d %.9g %.9g\n", p.origin[0], p.origin[1], p.origin[2], p.velocity[0],
				p.velocity[1], p.velocity[2], p.ground >= 0, p.flags & GM_FL_DUCKING ? 1 : 0, p.movetype, p.viewheight, p.punchangle[2] );
			total++;
		}
	}
	fclose( log );
	printf( "%d ticks, %d brush entities, %d ladders\n", total, (int)ents.size() - 1, (int)ladders.size() );
	return 0;
}
