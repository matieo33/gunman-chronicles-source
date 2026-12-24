// The main menu without the game: draws a page into a picture file, and can compare it with a photograph of the original.
//   menutest <folder "original" of the mod> <folder of saved games> <readme.txt> <output folder> <command>...
// Commands: console, ingame (from now on), page:<number of GmMenuPage>, wait:<seconds>, mouse:<x>,<y>, down, up, double, wheel:<lines>, esc,
//   size:<width of the picture>, films (what is shown at the start), shot:<name>, compare:<bmp of the original>,<x0>,<y0>,<x1>,<y1>[,<x0>,<y0>,<x1>,<y1> to leave out]...
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include "../../../src/game/client/gunman/goldsrc/gm_menu.h"

static bool s_ingame;
static int s_wide = 640;
static double s_time = 1;

static bool InGame() { return s_ingame; }
static void Sound( const char *name ) { printf( "sound %s\n", name ); }
static void Command( const char *line ) { printf( "command %s\n", line ); }
static void Resume() { puts( "resume" ); }
static void Options() { puts( "options" ); }
static void Minimize() { puts( "minimize" ); }
static const char *KeyFor( const char *command ) { return strstr( command, "save" ) ? "F6" : "F7"; }

static void Frames( double seconds )
{
	for ( const double end = s_time + seconds; s_time < end; s_time += 0.01 )
		GM_MenuFrame( s_time );
	GM_MenuFrame( s_time );
}

static void Shot( const std::string &path )
{
	BITMAPFILEHEADER f = { 0x4D42, (DWORD)( 54 + s_wide * 480 * 4 ), 0, 0, 54 };
	BITMAPINFOHEADER h = { 40, s_wide, -480, 1, 32 };
	FILE *out = fopen( path.c_str(), "wb" );
	fwrite( &f, sizeof( f ), 1, out );
	fwrite( &h, sizeof( h ), 1, out );
	fwrite( GM_MenuPicture(), 4, s_wide * 480, out );
	fclose( out );
}

static bool Compare( char *what )
{
	int n[32], count = 0;
	char *name = strtok( what, "," );
	for ( char *p; count < 32 && ( p = strtok( NULL, "," ) ) != NULL; )
		n[count++] = atoi( p );
	FILE *in = fopen( name, "rb" );
	if ( !in || count < 4 )
	{
		printf( "cannot read %s\n", name );
		return false;
	}
	fseek( in, 0, SEEK_END );
	const long size = ftell( in );
	std::string s( size, 0 );
	fseek( in, 0, SEEK_SET );
	fread( &s[0], 1, size, in );
	fclose( in );
	const BITMAPINFOHEADER *h = (const BITMAPINFOHEADER *)( s.data() + 14 );
	if ( h->biBitCount != 32 || h->biWidth != 640 || abs( h->biHeight ) != 480 )
		return false;
	const unsigned char *theirs = (const unsigned char *)s.data() + *(const int *)( s.data() + 10 ), *ours = GM_MenuPicture();
	int different = 0, all = 0, box[4] = { 640, 480, 0, 0 };
	for ( int y = n[1]; y < n[3]; y++ )
	{
		for ( int x = n[0]; x < n[2]; x++ )
		{
			bool out = false;
			for ( int i = 4; i + 3 < count; i += 4 )
				out |= x >= n[i] && y >= n[i + 1] && x < n[i + 2] && y < n[i + 3];
			if ( out )
				continue;
			all++;
			if ( memcmp( theirs + 4 * ( ( h->biHeight < 0 ? y : 479 - y ) * 640 + x ), ours + 4 * ( y * 640 + x ), 3 ) )
			{
				different++;
				box[0] = min( box[0], x );
				box[1] = min( box[1], y );
				box[2] = max( box[2], x );
				box[3] = max( box[3], y );
			}
		}
	}
	printf( "%s: %d of %d pixels differ", name, different, all );
	if ( different )
		printf( ", between %d,%d and %d,%d", box[0], box[1], box[2], box[3] );
	puts( "" );
	return !different;
}

int main( int argc, char **argv )
{
	if ( argc < 6 )
		return puts( "see the top of menutest.cpp" ), 2;
	GmMenuHost host = { argv[1], argv[2], argv[3], true, true, InGame, Sound, Command, Resume, Options, Minimize, KeyFor };
	bool ok = true;
	for ( int i = 5; i < argc; i++ )
		if ( !strcmp( argv[i], "noconsole" ) )
			host.console = false;
	if ( !GM_MenuStart( host ) )
		return puts( "the art is not there" ), 1;
	Frames( 0.1 );
	for ( int i = 5; i < argc; i++ )
	{
		char *value = strchr( argv[i], ':' );
		if ( value )
			*value++ = 0;
		const std::string what = argv[i];
		if ( what == "ingame" ) { s_ingame = true; GM_MenuShow( GM_PAGE_MAIN ); Frames( 0.1 ); }
		else if ( what == "page" ) { GM_MenuShow( (GmMenuPage)atoi( value ) ); Frames( 0.1 ); }
		else if ( what == "films" ) { GM_MenuFilms(); Frames( 0.1 ); }
		else if ( what == "size" ) { GM_MenuSize( s_wide = atoi( value ) ); Frames( 0.1 ); }
		else if ( what == "wait" ) Frames( atof( value ) );
		else if ( what == "mouse" ) { int x, y; sscanf( value, "%d,%d", &x, &y ); GM_MenuMouse( x, y ); Frames( 0.02 ); }
		else if ( what == "down" ) { GM_MenuButton( true ); Frames( 0.02 ); }
		else if ( what == "up" ) { GM_MenuButton( false ); Frames( 0.02 ); }
		else if ( what == "double" ) { GM_MenuDoubleClick(); Frames( 0.02 ); }
		else if ( what == "wheel" ) { GM_MenuWheel( atoi( value ) ); Frames( 0.02 ); }
		else if ( what == "esc" ) { GM_MenuEscape(); Frames( 0.02 ); }
		else if ( what == "shot" ) Shot( std::string( argv[4] ) + "/" + value + ".bmp" );
		else if ( what == "compare" ) ok &= Compare( value );
	}
	GM_MenuStop();
	return ok ? 0 : 1;
}
