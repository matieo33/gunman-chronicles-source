// See gm_menu.h. Addresses are of gunman.exe. Places and colours that have none were measured in photographs of it.
#undef fopen								// Source's build has another name for it
#define WIN32_LEAN_AND_MEAN
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <windowsx.h>
#include <mmsystem.h>
#include <vfw.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <algorithm>
#include <map>
#include <string>
#include <vector>
#include "gm_menu.h"
#pragma comment( lib, "vfw32.lib" )
#pragma comment( lib, "gdi32.lib" )
#pragma comment( lib, "user32.lib" )
#pragma comment( lib, "winmm.lib" )

enum { H = GM_MENU_TALL, BUTTON_W = 156, BUTTON_H = 26 };

struct Art
{
	int w, h;
	std::vector<unsigned char> bgr;
	Art() : w( 0 ), h( 0 ) {}
	const unsigned char *at( int x, int y ) const { return &bgr[3 * ( y * w + x )]; }
};

enum Action
{
	A_NONE, A_CONSOLE, A_RESUME, A_NEWGAME, A_INTRO, A_CONFIG, A_LOADPAGE, A_SAVELOADPAGE, A_SAVEPAGE, A_README, A_QUIT, A_MINIMIZE,
	A_EASY, A_MEDIUM, A_DIFFICULT, A_BACK, A_LOAD, A_SAVE, A_DELETE, A_OK, A_CANCEL,
	A_CONTROLS, A_ADVANCED, A_AUDIO, A_VIDEO, A_VIDEOOPTIONS, A_VIDEOMODES, A_CONTENT, A_DEFAULTS, A_KEYS_OK, A_KEYS_CANCEL, A_KEYS_LEAVE,
	A_MODE_OK, A_PASSWORD, A_WRONG, A_LAUNCH
};

struct Button
{
	int action, x, y, w, picture;		// number in btns_main.bmp; -1: minimize, -2: close
	bool enabled, in;					// the mouse is in it
	double left;						// when the mouse left it
};
struct Text { std::string text; int x, y, w; COLORREF color; HFONT font; };
struct Save { std::string file, date, name, elapsed; FILETIME time; bool fresh; };

// The original has 640 only. On a wide screen the background and the galaxy are drawn wider; the rest keeps its shape and stands
// in the middle, "s_left" further right.
static int W = GM_MENU_WIDE, s_left;
static std::vector<unsigned char> s_behind;		// the background in this width

static GmMenuHost s_host;
static Art s_splash, s_buttons, s_title, s_small[2][3], s_box[2], s_knob, s_sample;
static std::map<int, std::string> s_strings;
static unsigned char *s_pixels;
static HDC s_dc;
static HBITMAP s_bitmap;
static HGDIOBJ s_oldbitmap, s_oldfont;
static HFONT s_font, s_bold, s_label, s_labelbold, s_heading, s_prompt;
static PAVIFILE s_file;
static PAVISTREAM s_film;
static PGETFRAME s_frames;
static int s_filmframe, s_filmcount;
static double s_filmrate, s_time;

static GmMenuPage s_page;
static std::vector<Button> s_list, s_ask;		// of the page; of the question in front of it
static std::vector<Text> s_texts;
static std::vector<Save> s_saves;
static int s_selected, s_scroll, s_mousex, s_mousey, s_pressed, s_dragging;
static std::string s_question;
static int s_asked;								// what "Ok" does
static std::vector<std::string> s_lines;		// readme.txt
static std::vector<std::pair<GmMenuPage, Button> > s_back;	// the pages behind this one, and the button that was used there
static struct { bool on, opening; double start; Button from; int step; } s_move;
static bool s_changed;

//-----------------------------------------------------------------------------
// Files
//-----------------------------------------------------------------------------
static bool ReadAll( const std::string &path, std::string &out )
{
	FILE *f = fopen( path.c_str(), "rb" );
	if ( !f )
		return false;
	char part[4096];
	out.clear();
	for ( size_t n; ( n = fread( part, 1, sizeof( part ), f ) ) > 0; )
		out.append( part, n );
	fclose( f );
	return true;
}

static bool ReadArt( const char *name, Art &art )
{
	std::string s;
	if ( !ReadAll( std::string( s_host.original ) + "/gfx/shell/" + name + ".bmp", s ) || s.size() < 54 || s[0] != 'B' || s[1] != 'M' )
		return false;
	const unsigned char *d = (const unsigned char *)s.data();
	const BITMAPINFOHEADER *h = (const BITMAPINFOHEADER *)( d + 14 );
	const int w = h->biWidth, t = abs( h->biHeight ), bits = h->biBitCount;
	if ( w < 1 || w > 4096 || t < 1 || t > 16384 || ( bits != 8 && bits != 24 ) || h->biCompression )
		return false;
	const size_t offset = *(const unsigned *)( d + 10 ), row = ( w * bits / 8 + 3 ) & ~3, colors = 14 + h->biSize;
	if ( offset + row * t > s.size() || ( bits == 8 && colors + 1024 > s.size() ) )
		return false;
	art.w = w;
	art.h = t;
	art.bgr.resize( 3 * w * t );
	for ( int y = 0; y < t; y++ )
	{
		const unsigned char *p = d + offset + row * ( h->biHeight > 0 ? t - 1 - y : y );
		for ( int x = 0; x < w; x++ )
			memcpy( &art.bgr[3 * ( y * w + x )], bits == 8 ? d + colors + 4 * p[x] : p + 3 * x, 3 );
	}
	return true;
}

// The texts are in hl_res.dll; strings.lst has another one for some of them: 00463CD0.
static std::string String( int id, const char *text )
{
	std::map<int, std::string>::const_iterator i = s_strings.find( id );
	return i == s_strings.end() ? text : i->second;
}

static void ReadStrings()
{
	std::string s;
	s_strings.clear();
	ReadAll( std::string( s_host.original ) + "/gfx/shell/strings.lst", s );
	for ( size_t at = 0; at < s.size(); )
	{
		size_t end = s.find( '\n', at );
		if ( end == std::string::npos )
			end = s.size();
		const std::string line = s.substr( at, end - at );
		const size_t a = line.find( '"' ), b = line.rfind( '"' );
		if ( atoi( line.c_str() ) > 0 && a != std::string::npos && b > a )
			s_strings[atoi( line.c_str() )] = line.substr( a + 1, b - a - 1 );
		at = end + 1;
	}
}

// 0045B4F0 reads this much of a saved game. Source's have the same beginning, with another number for the version.
static bool ReadSave( const std::string &path, std::string &comment )
{
	std::string s;
	{
		FILE *f = fopen( path.c_str(), "rb" );
		if ( !f )
			return false;
		s.resize( 256 * 1024 );
		s.resize( fread( &s[0], 1, s.size(), f ) );
		fclose( f );
	}
	if ( s.size() < 20 || memcmp( s.data(), "JSAV", 4 ) )
		return false;
	int head[4];									// version, size of the fields, number of names, their size
	memcpy( head, s.data() + 4, sizeof( head ) );
	const size_t names = 20, fields = names + head[3];
	if ( head[1] < 0 || head[2] < 0 || head[3] < 0 || head[1] > 0x2000000 || head[3] > 0x2000000 || fields + 7 > s.size() )
		return false;
	std::vector<std::string> name;
	for ( size_t at = names; at < fields && (int)name.size() < head[2]; at += name.back().size() + 1 )
		name.push_back( std::string( s.data() + at, strnlen( s.data() + at, fields - at ) ) );
	size_t at = fields;
	short size, index;
	memcpy( &size, s.data() + at, 2 );
	memcpy( &index, s.data() + at + 2, 2 );
	if ( index < 0 || index >= (int)name.size() || name[index] != "GameHeader" || size < 2 )
		return false;
	short count;
	memcpy( &count, s.data() + at + 4, 2 );
	at += 4 + size;
	comment.clear();
	while ( count-- > 0 && at + 4 <= s.size() )
	{
		memcpy( &size, s.data() + at, 2 );
		memcpy( &index, s.data() + at + 2, 2 );
		at += 4;
		if ( size < 0 || at + size > s.size() || index < 0 || index >= (int)name.size() )
			break;
		if ( name[index] == "comment" )
			comment = std::string( s.data() + at, strnlen( s.data() + at, size ) );
		at += size;
	}
	return !comment.empty();
}

static bool Newer( const Save &a, const Save &b ) { return CompareFileTime( &a.time, &b.time ) > 0; }

static void ReadSaves( bool fresh )					// 00425420; with a place for a new one 0045C1A0
{
	s_saves.clear();
	s_selected = s_scroll = 0;
	WIN32_FIND_DATAA found;
	HANDLE find = FindFirstFileA( ( std::string( s_host.saves ) + "/*.sav" ).c_str(), &found );
	if ( find != INVALID_HANDLE_VALUE )
	{
		do
		{
			std::string comment;
			if ( !ReadSave( std::string( s_host.saves ) + "/" + found.cFileName, comment ) )
				continue;
			Save s;
			s.file = found.cFileName;
			s.fresh = false;
			s.time = found.ftLastWriteTime;
			char lower[MAX_PATH];
			strcpy( lower, found.cFileName );
			_strlwr( lower );
			// Name in 64 letters, space, time. The original writes 05:09 (hw.dll 1004190D), Source 005:09
			if ( comment.size() == 71 && comment[65] == '0' )
				comment.erase( 65, 1 );
			comment = comment.substr( 0, 79 );
			s.elapsed = "??";
			if ( comment.size() >= 6 )				// 00425264: the last five letters are the time
			{
				s.elapsed = comment.substr( comment.size() - 5 );
				comment.resize( comment.size() - 5 );
				while ( comment.size() > 2 && comment[comment.size() - 1] == ' ' )
					comment.resize( comment.size() - 1 );
			}
			s.name = ( strstr( lower, "quick" ) ? "[quick] " : strstr( lower, "autosave" ) ? "[autosave] " : "" ) + comment;
			FILETIME local;
			SYSTEMTIME st;
			FileTimeToLocalFileTime( &s.time, &local );
			FileTimeToSystemTime( &local, &st );
			static const char *const months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
			char date[64];							// "%b %d, %I:%M %p"
			sprintf( date, "%s %02d, %02d:%02d %s", months[( st.wMonth + 11 ) % 12], st.wDay, st.wHour % 12 ? st.wHour % 12 : 12, st.wMinute,
				st.wHour < 12 ? "AM" : "PM" );
			s.date = date;
			s_saves.push_back( s );
		} while ( FindNextFileA( find, &found ) );
		FindClose( find );
	}
	std::stable_sort( s_saves.begin(), s_saves.end(), Newer );
	if ( !fresh )
		return;
	Save s;											// 0045C2D8
	s.fresh = true;
	s.name = String( 385, "New Saved Game" );
	s.date = String( 387, "Current" );
	s.elapsed = String( 386, "New" );
	for ( int i = 0; i < 1000; i++ )				// 0045C6C0
	{
		char name[MAX_PATH];
		sprintf( name, "Half-Life-%03i.sav", i );
		s.file = name;
		if ( GetFileAttributesA( ( std::string( s_host.saves ) + "/" + name ).c_str() ) == INVALID_FILE_ATTRIBUTES )
			break;
	}
	s_saves.insert( s_saves.begin(), s );
}

//-----------------------------------------------------------------------------
// Pages
//-----------------------------------------------------------------------------
// A setting that is on or off, and one with a slider. "factor" lies between the setting and the slider's own numbers.
struct Check { std::string setting; int x, y; std::string label; bool on, enabled, bold; };
struct Slider { std::string setting; int x, y; float low, high, factor, value; bool enabled; };
struct KeyRow { std::string command, text, key[2]; };	// without a command: only a line of text
static std::vector<Check> s_checks;
static std::vector<Slider> s_sliders;
static int s_sliding = -1;
static std::vector<KeyRow> s_rows;
static std::map<std::string, int> s_keynumbers;			// kb_keys.lst: the key with the higher number stands in the first column
static int s_column;									// 0: the name of the command, 1 and 2: its keys
static bool s_taking, s_keyschanged;
static std::vector<std::pair<int, int> > s_modes;
static struct { bool on, again; std::string text, first; } s_password;

static const char *Setting( const char *name ) { return s_host.Setting ? s_host.Setting( name ) : NULL; }
static void Set( const std::string &name, const std::string &value ) { if ( s_host.Set ) s_host.Set( name.c_str(), value.c_str() ); }

static void AddCheck( const char *setting, int x, int y, const std::string &label, bool bold = false, bool otherwise = false )
{
	const char *value = Setting( setting );
	const bool fixed = value && *value == '!';				// is so, and cannot be changed now
	if ( fixed )
		value++;
	Check k = { setting, x, y, label, value ? !strcmp( setting, "m_pitch" ) ? atof( value ) < 0 : atof( value ) != 0 : otherwise, value && !fixed, bold };
	s_checks.push_back( k );
}

static void AddSlider( const char *setting, int x, int y, float low, float high, float factor, float otherwise )
{
	const char *value = Setting( setting );
	const float v = value ? (float)atof( value ) * factor : otherwise;
	Slider l = { setting, x, y, low, high, factor, max( low, min( v, high ) ), value != NULL };
	s_sliders.push_back( l );
}

// The next text in quotation marks of a line of the .lst files
static bool Quoted( const std::string &line, size_t &at, std::string &out )
{
	const size_t a = line.find( '"', at );
	if ( a == std::string::npos )
		return false;
	size_t b = line.find( '"', a + 1 );
	if ( b == a + 1 && b + 1 < line.size() && line[b + 1] == '"' )	// the quotation mark itself
		b++;
	if ( b == std::string::npos )
		return false;
	out = line.substr( a + 1, b - a - 1 );
	at = b + 1;
	return true;
}

static std::vector<std::string> ReadLines( const char *name )
{
	std::vector<std::string> lines;
	std::string s;
	ReadAll( std::string( s_host.original ) + "/gfx/shell/" + name, s );
	for ( size_t at = 0; at < s.size(); )
	{
		size_t end = s.find( '\n', at );
		if ( end == std::string::npos )
			end = s.size();
		lines.push_back( s.substr( at, end - at ) );
		at = end + 1;
	}
	return lines;
}

static std::string Upper( std::string s )
{
	for ( size_t i = 0; i < s.size(); i++ )
		s[i] = (char)toupper( (unsigned char)s[i] );
	return s;
}

static int KeyNumber( const std::string &key )
{
	const std::map<std::string, int>::const_iterator i = s_keynumbers.find( Upper( key ) );
	return i == s_keynumbers.end() ? 0 : i->second;
}

static void AddKey( const std::string &key, const std::string &command )
{
	for ( size_t i = 0; i < s_rows.size(); i++ )
	{
		KeyRow &row = s_rows[i];
		if ( row.command.empty() || _stricmp( row.command.c_str(), command.c_str() ) )
			continue;
		const std::string k = Upper( key );
		if ( row.key[0].empty() || KeyNumber( k ) > KeyNumber( row.key[0] ) )
		{
			row.key[1] = row.key[0];
			row.key[0] = k;
		}
		else if ( row.key[1].empty() || KeyNumber( k ) > KeyNumber( row.key[1] ) )
			row.key[1] = k;
		return;
	}
}

static void ReadKeys( bool defaults )
{
	std::vector<std::string> lines;
	std::string a, b;
	if ( s_keynumbers.empty() )
	{
		lines = ReadLines( "kb_keys.lst" );
		for ( size_t i = 0; i < lines.size(); i++ )
		{
			size_t at = 0;
			if ( Quoted( lines[i], at, a ) )
				s_keynumbers[Upper( a )] = atoi( lines[i].c_str() );
		}
	}
	s_rows.clear();
	lines = ReadLines( "kb_act.lst" );
	for ( size_t i = 0; i < lines.size(); i++ )
	{
		size_t at = 0;
		KeyRow row;
		if ( !Quoted( lines[i], at, row.command ) || !Quoted( lines[i], at, row.text ) )
			continue;
		if ( row.command == "blank" )
			row.command.clear();
		s_rows.push_back( row );
	}
	if ( defaults )
	{
		lines = ReadLines( "kb_modern.lst" );					// tools/convert/copy_data.py; the original's own keys are in kb_def.lst
		if ( lines.empty() )
			lines = ReadLines( "kb_def.lst" );
		for ( size_t i = 0; i < lines.size(); i++ )
		{
			size_t at = 0;
			if ( Quoted( lines[i], at, a ) && Quoted( lines[i], at, b ) )
				AddKey( a, b );
		}
		return;
	}
	char key[64], command[256];
	for ( int i = 0, is; s_host.Bindings && ( is = s_host.Bindings( i, key, command, sizeof( command ) ) ) != 0; i++ )
		if ( is > 0 )
			AddKey( key, command );
}

// Everything that is not in the list stays as it is
static void WriteKeys()
{
	if ( !s_host.Bind )
		return;
	std::vector<KeyRow> now = s_rows, before;
	ReadKeys( false );
	before.swap( s_rows );
	s_rows = now;
	for ( size_t i = 0; i < before.size(); i++ )
		for ( int k = 0; k < 2; k++ )
			if ( !before[i].key[k].empty() )
				s_host.Bind( before[i].key[k].c_str(), "" );
	for ( size_t i = 0; i < now.size(); i++ )
		for ( int k = 0; k < 2; k++ )
			if ( !now[i].key[k].empty() )
				s_host.Bind( now[i].key[k].c_str(), now[i].command.c_str() );
}

static bool InGame() { return s_host.InGame && s_host.InGame(); }
static void Sound( const char *name ) { if ( s_host.Sound ) s_host.Sound( name ); }

static void AddButton( int action, int picture, int x, int y, bool enabled = true, int w = BUTTON_W )
{
	Button b = { action, x, y, w, picture, enabled, false, -100 };
	s_list.push_back( b );
}

static void AddText( const std::string &text, int x, int y, int w, COLORREF color = RGB( 255, 255, 255 ), HFONT font = NULL )
{
	Text t = { text, x, y, w, color, font ? font : s_font };
	s_texts.push_back( t );
}

static void AddLine( int action, int picture, int x, int &y, int step, bool enabled, const std::string &help )
{
	AddButton( action, picture, x, y, enabled );
	if ( !help.empty() )
		AddText( help, x + BUTTON_W + 10, y + 6, x == 70 ? 394 : 414 );
	y += step;
}

static void ReadReadme()
{
	s_lines.clear();
	std::string s;
	if ( !ReadAll( s_host.readme ? s_host.readme : "", s ) )
		s = String( 229, "Could not find readme.txt" );
	SelectObject( s_dc, s_font );
	std::string line;
	for ( size_t i = 0; i <= s.size(); i++ )
	{
		if ( i < s.size() && s[i] == '\r' )
			continue;
		if ( i < s.size() && s[i] != '\n' )
		{
			line += s[i] == '\t' ? std::string( 8, ' ' ) : std::string( 1, s[i] );
			continue;
		}
		while ( true )								// as long as it fits, broken between words
		{
			int fits = 0;
			SIZE size;
			GetTextExtentExPointA( s_dc, line.c_str(), (int)line.size(), 336, &fits, NULL, &size );
			if ( fits >= (int)line.size() )
				break;
			size_t cut = line.rfind( ' ', fits );
			cut = cut == std::string::npos || !cut ? max( fits, 1 ) : cut + 1;
			s_lines.push_back( line.substr( 0, cut ) );
			line = line.substr( cut );
		}
		s_lines.push_back( line );
		line.clear();
	}
}

static bool CanLoad() { return s_selected >= 0 && s_selected < (int)s_saves.size(); }

static void SaveButtons()							// 004257D0, 0045C5F0
{
	for ( size_t i = 0; i < s_list.size(); i++ )
	{
		if ( s_list[i].action == A_LOAD )
			s_list[i].enabled = CanLoad();
		if ( s_list[i].action == A_SAVE )
			s_list[i].enabled = CanLoad() && InGame();
		if ( s_list[i].action == A_DELETE )
			s_list[i].enabled = CanLoad() && !s_saves[s_selected].fresh;
	}
}

static void Build( GmMenuPage page )
{
	static const char *const titles[] = { "", "head_newgame", "head_config", "head_load", "head_save", "head_saveload", "head_readme",
		"head_controls", "head_advoptions", "head_audio", "head_video", "head_vidoptions", "head_vidmodes", "head_gore", "head_config" };
	s_page = page;
	s_list.clear();
	s_ask.clear();
	s_texts.clear();
	s_checks.clear();
	s_sliders.clear();
	s_password.on = s_taking = false;
	s_pressed = s_dragging = s_sliding = -1;
	s_changed = true;
	s_title = Art();
	if ( titles[page][0] )
		ReadArt( titles[page], s_title );
	const std::string back = String( 187, "Go back to the Main Menu." );
	int y = 140;
	switch ( page )
	{
	case GM_PAGE_MAIN:								// 00418100
	{
		const bool ingame = InGame();
		const int step = s_host.console || ingame ? 28 : 32;
		y = 180;
		if ( s_host.console )
			AddLine( A_CONSOLE, 55, 70, y, step, true, "" );
		if ( ingame )
			AddLine( A_RESUME, 1, 70, y, step, true, String( 188, "Return to game." ) );
		AddLine( A_NEWGAME, 0, 70, y, step, true, String( 189, "Start a new game." ) );
		AddLine( A_INTRO, 2, 70, y, step, s_host.movie, String( 190, "Replay opening movie." ) );
		AddLine( A_CONFIG, 3, 70, y, step, true, String( 193, "Change game settings, configure controls." ) );
		if ( ingame )
			AddLine( A_SAVELOADPAGE, 5, 70, y, step, true, String( 192, "Load a saved game, save the current game." ) );
		else
			AddLine( A_LOADPAGE, 4, 70, y, step, true, String( 191, "Load a previously saved game." ) );
		// Not possible in this port: the servers of 2000 are gone and the mod is for one player; the previews were web pages
		AddLine( A_NONE, 8, 70, y, step, false, String( 198, "Search for servers, chat with other players, configure character." ) );
		AddLine( A_README, 6, 70, y, step, true, String( 194, "View the Readme.txt file." ) );
		AddLine( A_NONE, 59, 70, y, step, false, "Find out more about Valve's product lineup." );
		AddLine( A_QUIT, 7, 70, y, step, true, String( 196, "Quit playing Gunman Chronicles." ) );
		AddButton( A_MINIMIZE, -1, 592 + s_left, 10, true, 19 );
		AddButton( A_QUIT, -2, 611 + s_left, 10, true, 19 );
		AddText( "v43/1.0.0.0", 564 * W / GM_MENU_WIDE - s_left, 459, 100, RGB( 120, 90, 31 ) );
		break;
	}
	case GM_PAGE_NEWGAME:
		AddLine( A_EASY, 9, 50, y, 32, true, String( 200, "Play on the 'easy' skill setting." ) );
		AddLine( A_MEDIUM, 10, 50, y, 32, true, String( 201, "Play on the 'medium' skill setting." ) );
		AddLine( A_DIFFICULT, 11, 50, y, 32, true, String( 202, "Play on the 'difficult' skill setting." ) );
		AddLine( A_BACK, 14, 50, y, 32, true, back );
		break;
	case GM_PAGE_CONFIG:
		AddLine( A_CONTROLS, 18, 50, y, 32, true, "Change keyboard, mouse, and joystick settings." );
		AddLine( A_AUDIO, 17, 50, y, 32, true, "Change sound volume and quality." );
		AddLine( A_VIDEO, 16, 50, y, 32, true, "Change screen size, video mode, gamma, and glare reduction." );
		AddLine( A_CONTENT, 56, 50, y, 32, true, "Disable visuals inappropriate for younger players and multiplayer." );
		AddLine( A_NONE, 52, 50, y, 32, false, String( 324, "Download the latest version." ) );
		AddLine( A_BACK, 19, 50, y, 32, true, back );
		break;
	case GM_PAGE_LOAD:								// 00424B00
	case GM_PAGE_SAVE:								// 0045B720
		AddButton( page == GM_PAGE_LOAD ? A_LOAD : A_SAVE, page == GM_PAGE_LOAD ? 13 : 12, 50, 140 );
		AddButton( A_DELETE, 27, 50, 172 );
		AddButton( A_BACK, 14, 50, 204 );
		AddText( String( 91, "Time" ), 221, 140, 90 );
		AddText( String( 92, "Game" ), 321, 140, 170 );
		AddText( String( 93, "Elapsed Time" ), 496, 140, 90 );
		ReadSaves( page == GM_PAGE_SAVE );
		SaveButtons();
		break;
	case GM_PAGE_SAVELOAD:							// 00426240
	{
		AddLine( A_LOADPAGE, 13, 50, y, 32, true, String( 185, "Load a previously saved game" ) );
		AddLine( A_SAVEPAGE, 12, 50, y, 32, true, String( 186, "Save current game." ) );
		AddLine( A_BACK, 19, 50, y, 32, true, back );
		const char *save = s_host.KeyFor ? s_host.KeyFor( "save quick" ) : NULL, *load = s_host.KeyFor ? s_host.KeyFor( "load quick" ) : NULL;
		if ( save && load )							// 00425AA0
		{
			char text[512];
			_snprintf( text, sizeof( text ) - 1, "During play, you can quickly save your game by pressing %s. Load this game again by pressing %s.", save, load );
			text[sizeof( text ) - 1] = 0;
			AddText( text, 216, 242, 414 );
		}
		break;
	}
	case GM_PAGE_README:							// 00458560
		AddButton( A_BACK, 19, 50, 140 );
		s_scroll = 0;
		ReadReadme();
		break;
	case GM_PAGE_CONTROLS:
		AddButton( A_DEFAULTS, 21, 50, 140 );
		AddButton( A_ADVANCED, 25, 50, 172 );
		AddButton( A_KEYS_OK, 22, 50, 204 );
		AddButton( A_KEYS_CANCEL, 14, 50, 236 );
		AddText( "Use your mouse or the arrow keys to select an item.  Double-click or press Enter to change an item.  Press Delete to clear an item.",
			56, 268, 156 );
		AddText( "Action", 230, 140, 100 );
		AddText( "Key / button", 401, 140, 100 );
		AddText( "Alternate", 504, 140, 90 );
		break;												// the keys are read when it is opened, not on the way back from the next page
	case GM_PAGE_ADVANCED:							// 0045F9C9
	{
		static const struct { const char *setting, *label, *help; } lines[] = {
			{ "crosshair", "Crosshair", "Enable the weapon aiming crosshair." },
			{ "m_pitch", "Reverse mouse", "Reverse mouse up/down axis." },
			{ "+mlook", "Mouse look", "Use the mouse to look around instead of using the mouse to move." },
			{ "lookspring", "Look spring", "Causes the screen to \"spring\" back to looking straight ahead when you move forward." },
			{ "lookstrafe", "Look strafe", "In combination with your mouse look modifier, causes left-right movements to strafe instead of turn." },
			{ "m_filter", "Mouse filter", "Average mouse inputs over the last two frames to smooth out movements." },
			{ "joystick", "Joystick", "Enable the joystick." },
			{ "+jlook", "Joystick look", "Use the joystick to look around instead of using the joystick to move." },
			{ "sv_aim", "Autoaim", "" } };
		for ( int i = 0; i < 9; i++, y += 30 )
		{
			AddCheck( lines[i].setting, 50, y, lines[i].label );
			AddText( i == 8 ? String( 398, "Allow the game to help you aim at enemies." ) : lines[i].help, 216, y + 6, 414 );
		}
		AddSlider( "sensitivity", 50, 410, 0, 20, 1, 3 );
		AddText( "Mouse sensitivity.", 216, 416, 414 );
		AddButton( A_BACK, 19, 50, 440 );
		break;
	}
	case GM_PAGE_AUDIO:								// 00402177
		AddButton( A_BACK, 19, 50, 140 );
		AddText( "Game sound volume", 206, 140, 190, RGB( 255, 255, 255 ), s_heading );
		AddSlider( "volume", 206, 159, 0, 100, 100, 70 );
		AddText( String( 144, "Player sound volume" ), 206, 191, 200, RGB( 255, 255, 255 ), s_heading );
		AddSlider( "suitvolume", 206, 210, 0, 100, 100, 25 );
		AddCheck( "bgmvolume", 206, 242, "Play CD music.", true );
		AddCheck( "hisound", 206, 274, "High quality sound (for fast computers)", true, true );
		AddCheck( "s_a3d", 206, 306, "Enable A3D hardware support", true );
		AddCheck( "s_eax", 206, 338, "Enable EAX hardware support", true );
		AddText( "Set CD volume with the Windows multimedia accessory for volume control.", 396, 140, 190 );
		break;
	case GM_PAGE_VIDEO:
		AddLine( A_VIDEOOPTIONS, 23, 50, y, 32, true, "Set video options such as screen size, gamma, and glare reduction." );
		AddLine( A_VIDEOMODES, 24, 50, y, 32, true, "Set video modes." );		// "and configure 3D accelerators": there is only one here
		AddLine( A_BACK, 19, 50, y, 32, true, "Go back to the previous menu." );
		break;
	case GM_PAGE_VIDEOOPTIONS:						// 004672F8. "Draw faster software sprites" is left out: there is no software renderer
		if ( !s_sample.w && ReadArt( "gamma", s_sample ) && s_sample.w == 288 && s_sample.h == 280 )	// 280 x 278 in its frame
		{
			Art narrow = s_sample;
			narrow.w = 280;
			narrow.h = 278;
			narrow.bgr.resize( 3 * 280 * 278 );
			for ( int sy = 0; sy < 278; sy++ )
				for ( int sx = 0; sx < 280; sx++ )
					memcpy( &narrow.bgr[3 * ( sy * 280 + sx )], s_sample.at( ( 2 * sx + 1 ) * 288 / 560, ( 2 * sy + 1 ) * 280 / 556 ), 3 );
			s_sample = narrow;
		}
		AddText( "Screen size", 50, 140, 156, RGB( 255, 255, 255 ), s_heading );
		AddSlider( "viewsize", 50, 159, 3, 12, 0.1f, 12 );
		AddText( "Gamma", 50, 191, 156, RGB( 255, 255, 255 ), s_heading );
		AddSlider( "gamma", 50, 210, 18, 30, 10, 25 );
		AddText( "Glare reduction", 50, 242, 156, RGB( 255, 255, 255 ), s_heading );
		AddSlider( "brightness", 50, 261, 0, 10, 10, 0 );
		AddButton( A_BACK, 19, 50, 293 );
		break;
	case GM_PAGE_VIDEOMODES:						// 00468883. Without the choice of Software, OpenGL and Direct3D, by the owner's wish
	{
		AddButton( A_MODE_OK, 22, 50, 140 );
		AddButton( A_BACK, 14, 50, 172 );
		AddText( "Display mode", 251, 172, 200 );
		int wide = 0, tall = 0;
		bool window = false;
		if ( s_host.GetMode )
			s_host.GetMode( wide, tall, window );
		s_modes.clear();
		s_selected = s_scroll = 0;
		for ( int i = 0, w, h; s_host.Mode && s_host.Mode( i, w, h ); i++ )
		{
			if ( w == wide && h == tall )
				s_selected = i;
			s_modes.push_back( std::make_pair( w, h ) );
		}
		s_scroll = max( 0, min( s_selected - 5, (int)s_modes.size() - 12 ) );
		Check k = { "", 246, 384, "Run in a window", window, true, false };
		s_checks.push_back( k );
		break;
	}
	case GM_PAGE_LAUNCH:							// not of the original: tools/launcher
	{
		static const struct { const char *setting, *label, *help; } lines[] = {
			{ "menu", "Original menu", "The original's menu with all its pages.  Unchecked: the menu of the Source SDK." },
			{ "loading", "Original loading screen", "The last picture of the game stays, with LOADING in its middle.  Unchecked: Source's loading window." },
			{ "ragdolls", "Source ragdolls", "Bodies fall freely, moved by the physics of the Source engine.  Unchecked: the original's death animations." },
			{ "subtitles", "Subtitles", "What is said appears at the bottom of the screen, in the manner of Half-Life 2.  Not in the original." },
			{ "captions", "Closed captions", "Subtitles, and also voices without words, such as laughter." },
			{ "testing", "Console and cheats", "For testing: opens the console, writes console.log and allows cheats such as impulse 101." } };
		AddLine( A_LAUNCH, 50, 50, y, 32, true, "Play Gunman Chronicles with the choices below." );
		AddLine( A_QUIT, 33, 50, y, 32, true, "Leave.  The choices are kept." );
		y += 26;
		for ( int i = 0; i < 6; i++, y += 38 )
		{
			AddCheck( lines[i].setting, 50, y, lines[i].label );
			AddText( lines[i].help, 216, y + 6, 400 );
		}
		break;
	}
	case GM_PAGE_CONTENT:							// 004138F0
	{
		AddButton( A_BACK, 19, 50, 140 );
		const char *lock = Setting( "contentlock" );
		Check k = { "contentlock", 216, 140, "Activate content control", lock && *lock, lock != NULL, false };
		s_checks.push_back( k );
		AddText( "Check this box and enter password to disable visuals inappropriate for younger players and multiplayer.  Anyone wishing to change this setting will need to use this password.",
			216, 172, 374 );
		break;
	}
	}
}

//-----------------------------------------------------------------------------
// Actions
//-----------------------------------------------------------------------------
static void Command( const std::string &line ) { if ( s_host.Command ) s_host.Command( line.c_str() ); }

static void Move( bool opening, const Button &from )	// 0040A770
{
	s_move.on = true;
	s_move.opening = opening;
	s_move.start = s_time;
	s_move.from = from;
	s_move.step = -1;
	Sound( opening ? "launch_upmenu1" : "launch_dnmenu1" );
}

static void Open( GmMenuPage page, const Button &from )
{
	s_back.push_back( std::make_pair( s_page, from ) );
	Build( page );
	Move( true, from );
}

static void Back()
{
	if ( s_back.empty() )
		return;
	const std::pair<GmMenuPage, Button> to = s_back.back();
	s_back.pop_back();
	Build( to.first );
	Move( false, to.second );
}

static void Ask( int action, const std::string &question )
{
	s_question = question;
	s_asked = action;
	Button ok = { A_OK, 160 + 73, 160 + 131, 68, 22, true, false, -100 }, cancel = { A_CANCEL, 160 + 171, 160 + 131, 68, 14, true, false, -100 };
	s_ask.push_back( ok );
	s_ask.push_back( cancel );
	s_changed = true;
}

static std::string Selected()
{
	const std::string &file = s_saves[s_selected].file;
	return file.substr( 0, file.rfind( '.' ) );
}

static void Leave( const std::string &line )		// to the game
{
	GM_MenuShow( GM_PAGE_MAIN );
	if ( s_host.Resume )
		s_host.Resume();
	Command( line );
}

// 00413A70: the password is asked for twice when the control is switched on, and once to switch it off
static std::string Hidden( const std::string &password )			// what is stored instead of the password
{
	unsigned hash = 2166136261u;
	for ( size_t i = 0; i < password.size(); i++ )
		hash = ( hash ^ (unsigned char)password[i] ) * 16777619u;
	char text[16];
	sprintf( text, "%08x", hash );
	return text;
}

static void AskPassword( const std::string &question )
{
	s_ask.clear();
	s_question = question;
	s_asked = A_PASSWORD;
	s_password.on = true;
	s_password.text.clear();
	Button ok = { A_OK, 120 + 168, 145 + 158, 106, 22, true, false, -100 }, cancel = { A_CANCEL, 120 + 274, 145 + 158, 106, 14, true, false, -100 };
	s_ask.push_back( ok );
	s_ask.push_back( cancel );
	s_changed = true;
}

static void Password()
{
	const std::string text = s_password.text;
	const char *lock = Setting( "contentlock" );
	s_password.on = false;
	if ( lock && *lock )
	{
		if ( Hidden( text ) != lock )
		{
			Ask( A_WRONG, "Incorrect password" );
			return;
		}
		Set( "contentlock", "" );
		Build( s_page );
	}
	else if ( text.empty() )
		return;
	else if ( !s_password.again )
	{
		s_password.first = text;
		s_password.again = true;
		AskPassword( "Enter again to confirm:" );
	}
	else if ( text != s_password.first )
		Ask( A_WRONG, "The passwords you entered did not match, please try again." );
	else
	{
		Set( "contentlock", Hidden( text ) );
		Build( s_page );
	}
}

static void Do( int action )						// what no question is asked about, or not any more
{
	switch ( action )
	{
	case A_EASY: Leave( "skill 1\nmap city1a" ); break;		// startmap of liblist.gam
	case A_MEDIUM: Leave( "skill 2\nmap city1a" ); break;
	case A_DIFFICULT: Leave( "skill 3\nmap city1a" ); break;
	case A_LOAD:									// 00424E30
		if ( CanLoad() )
			Leave( "load \"" + Selected() + "\"" );
		break;
	case A_SAVE:									// 0045BA40
		if ( CanLoad() )
			Leave( "save \"" + Selected() + "\"" );
		break;
	case A_DELETE:									// 00425830
		if ( CanLoad() && !s_saves[s_selected].fresh )
		{
			const std::string path = std::string( s_host.saves ) + "/" + s_saves[s_selected].file;
			DeleteFileA( path.c_str() );
			DeleteFileA( ( path.substr( 0, path.rfind( '.' ) ) + ".tga" ).c_str() );	// Source keeps a picture with it
			ReadSaves( s_page == GM_PAGE_SAVE );
			SaveButtons();
		}
		break;
	case A_QUIT: Command( "quit" ); break;
	case A_KEYS_LEAVE: Back(); break;
	case A_PASSWORD: Password(); break;
	}
}

static void Press( const Button &b )
{
	const bool ingame = InGame();
	switch ( b.action )
	{
	case A_CONSOLE: Command( "showconsole" ); break;
	case A_RESUME: if ( s_host.Resume ) s_host.Resume(); break;
	case A_NEWGAME: Open( GM_PAGE_NEWGAME, b ); break;
	case A_INTRO: Command( "playvideo rewolf" ); break;
	case A_CONFIG: Open( GM_PAGE_CONFIG, b ); break;
	case A_LOADPAGE: Open( GM_PAGE_LOAD, b ); break;
	case A_SAVEPAGE: Open( GM_PAGE_SAVE, b ); break;
	case A_SAVELOADPAGE: Open( GM_PAGE_SAVELOAD, b ); break;
	case A_README: Open( GM_PAGE_README, b ); break;
	case A_CONTROLS:
		ReadKeys( false );
		s_selected = s_scroll = s_column = 0;
		s_keyschanged = false;
		Open( GM_PAGE_CONTROLS, b );
		break;
	case A_ADVANCED: Open( GM_PAGE_ADVANCED, b ); break;
	case A_AUDIO: Open( GM_PAGE_AUDIO, b ); break;
	case A_VIDEO: Open( GM_PAGE_VIDEO, b ); break;
	case A_VIDEOOPTIONS: Open( GM_PAGE_VIDEOOPTIONS, b ); break;
	case A_VIDEOMODES: Open( GM_PAGE_VIDEOMODES, b ); break;
	case A_CONTENT: Open( GM_PAGE_CONTENT, b ); break;
	case A_DEFAULTS:
		ReadKeys( true );
		s_keyschanged = true;
		break;
	case A_KEYS_OK:
		if ( s_keyschanged )
			WriteKeys();
		Back();
		break;
	case A_KEYS_CANCEL:
		if ( s_keyschanged )
			Ask( A_KEYS_LEAVE, "Exit without saving changes?" );
		else
			Back();
		break;
	case A_LAUNCH: Command( "launch" ); break;
	case A_MODE_OK:
		if ( s_host.SetMode && s_selected < (int)s_modes.size() )
		{
			const std::pair<int, int> mode = s_modes[s_selected];
			const bool window = s_checks[0].on;
			Back();
			s_host.SetMode( mode.first, mode.second, window );
		}
		break;
	case A_MINIMIZE: if ( s_host.Minimize ) s_host.Minimize(); break;
	case A_BACK: Back(); break;
	case A_OK:
	{
		s_ask.clear();
		s_changed = true;
		Do( s_asked );
		break;
	}
	case A_CANCEL:
		s_ask.clear();
		s_password.on = false;
		s_changed = true;
		break;
	case A_EASY: case A_MEDIUM: case A_DIFFICULT:
		if ( ingame )
			Ask( b.action, String( 240, "Starting a new game will exit any current game, OK to exit?" ) );
		else
			Do( b.action );
		break;
	case A_LOAD:
		if ( ingame )
			Ask( A_LOAD, String( 238, "Loading a game will exit any current game, OK to exit?" ) );
		else
			Do( A_LOAD );
		break;
	case A_SAVE:
		if ( CanLoad() && !s_saves[s_selected].fresh )
			Ask( A_SAVE, String( 359, "Are you sure you want to overwrite this saved game?" ) );
		else
			Do( A_SAVE );
		break;
	case A_DELETE: Ask( A_DELETE, String( 239, "Delete selected game?" ) ); break;
	case A_QUIT:
		Ask( A_QUIT, ingame ? String( 235, "Quit without saving current game?" ) : String( 236, "Are you sure you want to quit?" ) );
		break;
	}
}

//-----------------------------------------------------------------------------
// Drawing
//-----------------------------------------------------------------------------
static unsigned char *Pixel( int x, int y ) { return s_pixels + 4 * ( y * W + x ); }

static void Fill( int x0, int y0, int x1, int y1, int r, int g, int b )
{
	x0 += s_left;
	x1 += s_left;
	for ( int y = max( y0, 0 ); y < min( y1, (int)H ); y++ )
	{
		for ( int x = max( x0, 0 ); x < min( x1, W ); x++ )
		{
			unsigned char *p = Pixel( x, y );
			p[0] = b;
			p[1] = g;
			p[2] = r;
		}
	}
}

enum { M_COPY, M_LIGHTER, M_DISABLED };

// 0043D120. A second picture can be mixed in: a button that loses its glow.
static void Blend( const Art &art, int from, int x0, int y0, int w, int h, int mode, int other = 0, float part = 0 )
{
	x0 += s_left;
	for ( int y = 0; y < h && from + y < art.h; y++ )
	{
		for ( int x = 0; x < w && x < art.w; x++ )
		{
			if ( x0 + x < 0 || x0 + x >= W || y0 + y < 0 || y0 + y >= H )
				continue;
			unsigned char *p = Pixel( x0 + x, y0 + y );
			const unsigned char *a = art.at( x, from + y ), *o = part > 0 && other + y < art.h ? art.at( x, other + y ) : a;
			for ( int k = 0; k < 3; k++ )
			{
				const int v = (int)( a[k] + ( o[k] - a[k] ) * part );
				p[k] = mode == M_COPY ? v : mode == M_LIGHTER ? max( v, (int)p[k] ) : v >= p[k] ? v / 4 : p[k];
			}
		}
	}
}

static void Write( const std::string &text, RECT r, COLORREF color, HFONT font, UINT format )
{
	SelectObject( s_dc, font );
	SetBkMode( s_dc, TRANSPARENT );
	SetTextColor( s_dc, color );
	OffsetRect( &r, s_left, 0 );
	DrawTextA( s_dc, text.c_str(), (int)text.size(), &r, format | DT_NOPREFIX );
	GdiFlush();
}

static const double kHold = 0.12, kFade = 0.4;			// measured: the glow stays a moment and fades

static float Glow( const Button &b )
{
	return b.in ? 1.0f : (float)max( 0.0, min( 1.0, 1.0 - ( s_time - b.left - kHold ) / kFade ) );
}

static void DrawButton( const Button &b, bool pressed )
{
	if ( b.picture < 0 )
	{
		Blend( s_small[-1 - b.picture][pressed ? 2 : b.in ? 1 : 0], 0, b.x, b.y, 19, 19, M_COPY );
		return;
	}
	const int row = 3 * BUTTON_H * b.picture;
	if ( !b.enabled )
		Blend( s_buttons, row, b.x, b.y, b.w, BUTTON_H, M_DISABLED );
	else if ( pressed )
		Blend( s_buttons, row + 2 * BUTTON_H, b.x, b.y, b.w, BUTTON_H, M_LIGHTER );
	else
		Blend( s_buttons, row, b.x, b.y, b.w, BUTTON_H, M_LIGHTER, row + BUTTON_H, Glow( b ) );
}

static void Arrow( int x, int y, bool up )
{
	for ( int i = 0; i < 5; i++ )
		Fill( x - 1 - i, up ? y + i : y + 4 - i, x + 1 + i, ( up ? y + i : y + 4 - i ) + 1, 0, 0, 0 );
}

struct Bar { int rows, shown, top, bottom, x, knob; };			// of the list or the text that can be moved

static bool GetBar( Bar &bar )
{
	if ( s_page == GM_PAGE_README )
	{
		Bar b = { (int)s_lines.size(), 20, 143, 427, 571, 16 };
		bar = b;
	}
	else if ( s_page == GM_PAGE_LOAD || s_page == GM_PAGE_SAVE )
	{
		Bar b = { (int)s_saves.size(), 17, 159, 427, 571, 16 };
		bar = b;
	}
	else if ( s_page == GM_PAGE_CONTROLS )
	{
		Bar b = { (int)s_rows.size(), 12, 156, 420, 589, 59 };	// a thirteenth is shown but for its last line
		bar = b;
	}
	else if ( s_page == GM_PAGE_VIDEOMODES )
	{
		Bar b = { (int)s_modes.size(), 12, 191, 371, 571, 16 };
		bar = b;
	}
	else
		return false;
	return bar.rows > bar.shown;
}

static int Knob( const Bar &bar )						// its upper edge
{
	const int room = bar.bottom - bar.top - 32 - bar.knob;
	return bar.top + 16 + room * s_scroll / max( 1, bar.rows - bar.shown );
}

static void DrawBar()
{
	Bar bar;
	if ( !GetBar( bar ) )
		return;
	Fill( bar.x, bar.top, bar.x + 16, bar.bottom, 80, 80, 80 );
	Fill( bar.x, bar.top, bar.x + 16, bar.top + 16, 85, 85, 85 );
	Fill( bar.x, bar.bottom - 16, bar.x + 16, bar.bottom, 85, 85, 85 );
	Arrow( bar.x + 8, bar.top + 5, true );
	Arrow( bar.x + 8, bar.bottom - 10, false );
	const int y = Knob( bar );
	Fill( bar.x + 4, y + 4, bar.x + 12, y + bar.knob - 4, 0, 0, 0 );
}

static void DrawSaves()
{
	Fill( 216, 156, 590, 430, 56, 56, 56 );
	Fill( 219, 159, 587, 427, 0, 0, 0 );
	Bar bar;
	const int right = GetBar( bar ) ? 571 : 587;
	for ( int i = s_scroll; i < (int)s_saves.size() && i < s_scroll + 17; i++ )
	{
		const Save &s = s_saves[i];
		const int y = 159 + 15 * ( i - s_scroll );
		const bool selected = i == s_selected;
		if ( selected )
			Fill( 219, y, right, y + 14, 80, 56, 24 );
		const COLORREF color = selected ? RGB( 255, 200, 24 ) : RGB( 255, 127, 24 );
		const RECT a = { 221, y, 316, y + 15 }, b = { 321, y, 491, y + 15 }, c = { 496, y, right, y + 15 };
		Write( s.date, a, color, s_font, DT_SINGLELINE );
		Write( s.name, b, color, s_font, DT_SINGLELINE | DT_END_ELLIPSIS );
		Write( s.elapsed, c, color, s_font, DT_SINGLELINE );
	}
	DrawBar();
}

static void DrawReadme()
{
	Fill( 226, 140, 590, 430, 56, 56, 56 );
	Fill( 229, 143, 587, 427, 0, 0, 0 );
	Fill( 231, 143, 567, 427, 255, 255, 255 );
	for ( int i = 0; i < 20 && s_scroll + i < (int)s_lines.size(); i++ )
	{
		const RECT r = { 231, 143 + 14 * i, 568, 143 + 14 * i + 15 };
		Write( s_lines[s_scroll + i], r, RGB( 240, 127, 24 ), s_font, DT_SINGLELINE );
	}
	DrawBar();
}

static void DrawKeys()
{
	Fill( 226, 156, 589, 420, 128, 128, 128 );
	Fill( 229, 159, 586, 417, 0, 0, 0 );
	static const int left[4] = { 229, 399, 503, 590 }, right[3] = { 394, 498, 586 }, text[3] = { 236, 406, 510 };
	for ( int i = s_scroll; i < (int)s_rows.size() && i < s_scroll + 13; i++ )
	{
		const KeyRow &row = s_rows[i];
		const int y = 159 + 20 * ( i - s_scroll );
		for ( int k = 0; k < 3; k++ )
		{
			const bool here = i == s_selected && k == s_column;
			if ( i == s_selected )
				Fill( left[k], y, right[k], min( y + 19, 417 ), here ? 156 : 80, here ? 96 : 56, here ? 0 : 24 );
			const RECT r = { text[k], y + 2, right[k], min( y + 19, 417 ) };
			Write( k ? row.key[k - 1] : row.text, r, k ? RGB( 240, 180, 24 ) : i == s_selected ? RGB( 255, 200, 24 ) : RGB( 255, 127, 24 ), s_font, DT_SINGLELINE );
		}
	}
	DrawBar();
	if ( !s_taking )
		return;
	const int y = 159 + 20 * ( s_selected - s_scroll ), k = s_column, box = y + 25 + 27 > 417 ? y - 33 : y + 25;
	Fill( left[k] - 2, y - 2, right[k] + 2, y + 21, 255, 180, 56 );
	Fill( left[k] + 1, y + 1, right[k] - 1, y + 18, 56, 56, 56 );
	const RECT r = { text[k], y + 2, right[k] - 1, y + 19 }, p = { 350, box + 6, 583, box + 26 };
	Write( s_rows[s_selected].key[k - 1], r, RGB( 240, 180, 24 ), s_font, DT_SINGLELINE );
	Fill( 346, box, 584, box + 27, 255, 180, 56 );
	Fill( 347, box + 1, 583, box + 26, 56, 56, 56 );
	Write( "Press a key or button.", p, RGB( 255, 180, 56 ), s_labelbold, DT_SINGLELINE );
}

static void DrawModes()
{
	Fill( 246, 188, 590, 374, 56, 56, 56 );
	Fill( 249, 191, 587, 371, 0, 0, 0 );
	Bar bar;
	const int right = GetBar( bar ) ? 571 : 587;
	for ( int i = s_scroll; i < (int)s_modes.size() && i < s_scroll + 12; i++ )
	{
		const int y = 191 + 15 * ( i - s_scroll );
		if ( i == s_selected )
			Fill( 249, y, right, y + 14, 80, 56, 24 );
		char text[32];
		sprintf( text, "%d x %d", s_modes[i].first, s_modes[i].second );
		const RECT r = { 251, y, right, y + 15 };
		Write( text, r, i == s_selected ? RGB( 255, 200, 24 ) : RGB( 255, 127, 24 ), s_font, DT_SINGLELINE );
	}
	DrawBar();
}

static const int kSlider = 135;							// how far its knob can go

static void DrawSettings()
{
	for ( size_t i = 0; i < s_checks.size(); i++ )
	{
		const Check &k = s_checks[i];
		Blend( s_box[k.on ? 1 : 0], 0, k.x + 2, k.y + 2, 19, 19, M_COPY );
		const RECT r = { k.x + 23, k.y + 5, k.x + 390, k.y + 26 };
		Write( k.label, r, k.enabled ? RGB( 192, 192, 192 ) : RGB( 128, 128, 128 ), k.bold ? s_labelbold : s_label, DT_SINGLELINE );
	}
	for ( size_t i = 0; i < s_sliders.size(); i++ )
	{
		const Slider &l = s_sliders[i];
		Fill( l.x, l.y + 9, l.x + 156, l.y + 17, 69, 69, 69 );
		Fill( l.x + 3, l.y + 12, l.x + 153, l.y + 14, 0, 0, 0 );
		Blend( s_knob, 0, l.x + (int)( ( l.value - l.low ) / ( l.high - l.low ) * kSlider + 0.5f ), l.y + 9, 21, 8, M_COPY );
	}
	if ( s_page == GM_PAGE_VIDEOOPTIONS && s_sample.w )
	{
		Fill( 246, 140, 534, 420, 63, 63, 63 );
		Blend( s_sample, 0, 250, 141, 280, 278, M_COPY );
		Fill( 246, 140, 534, 141, 255, 0, 0 );
		Fill( 246, 419, 534, 420, 255, 0, 0 );
		Fill( 246, 140, 247, 420, 255, 0, 0 );
		Fill( 533, 140, 534, 420, 255, 0, 0 );
	}
}

static void SetSlider( Slider &l, int x )
{
	const float part = max( 0.0f, min( ( x - l.x - 10 ) / (float)kSlider, 1.0f ) );
	const float value = l.low + part * ( l.high - l.low );
	if ( value == l.value )
		return;
	l.value = value;
	s_changed = true;
	char text[32];
	sprintf( text, "%g", value / l.factor );
	Set( l.setting, text );
}

static bool PressSetting()								// a click on the page
{
	for ( size_t i = 0; i < s_sliders.size(); i++ )
	{
		Slider &l = s_sliders[i];
		if ( !l.enabled || s_mousex < l.x || s_mousex >= l.x + 156 || s_mousey < l.y || s_mousey >= l.y + 26 )
			continue;
		s_sliding = (int)i;
		SetSlider( l, s_mousex );
		return true;
	}
	for ( size_t i = 0; i < s_checks.size(); i++ )
	{
		Check &k = s_checks[i];
		const int wide = s_page == GM_PAGE_AUDIO ? 312 : s_page == GM_PAGE_CONTENT ? 374 : 156;
		if ( !k.enabled || s_mousex < k.x || s_mousex >= k.x + wide || s_mousey < k.y || s_mousey >= k.y + 26 )
			continue;
		Sound( "launch_select2" );
		if ( k.setting == "contentlock" )
		{
			s_password.again = false;
			AskPassword( "Enter password:" );
			return true;
		}
		k.on = !k.on;
		if ( k.setting == "m_pitch" )
		{
			const char *value = Setting( "m_pitch" );
			char text[32];
			sprintf( text, "%g", fabs( value ? atof( value ) : 0.022 ) * ( k.on ? -1 : 1 ) );
			Set( k.setting, text );
		}
		else if ( !k.setting.empty() )
			Set( k.setting, k.on ? "1" : "0" );
		return true;
	}
	return false;
}

static int Across( int x ) { return W == GM_MENU_WIDE ? x << 8 : x * ( ( GM_MENU_WIDE - 1 ) << 8 ) / ( W - 1 ); }	// in 256ths

static void Mix( unsigned char *to, const unsigned char *a, const unsigned char *b, int part )
{
	for ( int k = 0; k < 3; k++ )
		to[k] = a[k] + ( ( b[k] - a[k] ) * part >> 8 );
}

static void DrawFilm()
{
	if ( !s_frames )
		return;
	const BITMAPINFOHEADER *h = (const BITMAPINFOHEADER *)AVIStreamGetFrame( s_frames, s_filmframe );
	if ( !h || h->biWidth != 640 || h->biHeight != 100 || ( h->biBitCount != 8 && h->biBitCount != 24 && h->biBitCount != 32 ) )
		return;
	const unsigned char *colors = (const unsigned char *)h + h->biSize;
	const int bytes = h->biBitCount / 8, row = ( 640 * bytes + 3 ) & ~3;
	const unsigned char *d = colors + ( bytes == 1 ? 4 * ( h->biClrUsed ? h->biClrUsed : 256 ) : 0 );
	for ( int y = 0; y < 100; y++ )
	{
		const unsigned char *p = d + row * ( 99 - y );
		for ( int x = 0; x < W; x++ )
		{
			const int at = Across( x ), a = at >> 8, b = min( a + 1, 639 );
			Mix( Pixel( x, 70 + y ), bytes == 1 ? colors + 4 * p[a] : p + bytes * a, bytes == 1 ? colors + 4 * p[b] : p + bytes * b, at & 255 );
		}
	}
}

static void DrawBack()
{
	for ( int i = 0; i < W * H; i++ )
		memcpy( s_pixels + 4 * i, &s_behind[3 * i], 3 );
}

// The glow of the button grows into the place of the title, on the empty background: 0040A770. OR of the colours (SRCPAINT).
static void DrawMove( int step )
{
	const Button &b = s_move.from;
	const float f = 1.0f - ( 19 - step ) * ( 19 - step ) / 400.0f;
	const int x0 = b.x + (int)( ( 45 - b.x ) * f ), y0 = b.y + (int)( ( 45 - b.y ) * f );
	const int x1 = b.x + BUTTON_W + (int)( ( 45 + 460 - b.x - BUTTON_W ) * f ), y1 = b.y + BUTTON_H + (int)( ( 45 + 80 - b.y - BUTTON_H ) * f );
	const int left = x0 + s_left, right = x1 + s_left;
	const int from = ( 3 * b.picture + 1 ) * BUTTON_H;
	for ( int y = max( y0, 0 ); y < min( y1, (int)H ); y++ )
	{
		for ( int x = max( left, 0 ); x < min( right, W ); x++ )
		{
			const unsigned char *a = s_buttons.at( ( x - left ) * BUTTON_W / ( right - left ), from + ( y - y0 ) * BUTTON_H / ( y1 - y0 ) );
			unsigned char *p = Pixel( x, y );
			for ( int k = 0; k < 3; k++ )
				p[k] |= a[k];
		}
	}
}

static void DrawAsk()
{
	if ( s_password.on )
	{
		Fill( 120, 145, 520, 335, 56, 56, 56 );
		const RECT r = { 120 + 10, 145 + 10, 520 - 20, 145 + 118 }, t = { 120 + 13, 145 + 132, 120 + 377, 145 + 150 };
		Write( s_question, r, RGB( 0, 250, 250 ), s_prompt, DT_WORDBREAK );
		Fill( 130, 145 + 128, 500, 145 + 153, 128, 128, 128 );
		Fill( 133, 145 + 131, 497, 145 + 150, 0, 0, 0 );
		Write( std::string( s_password.text.size(), '*' ) + "|", t, RGB( 0, 250, 250 ), s_label, DT_SINGLELINE );
		for ( size_t i = 0; i < s_ask.size(); i++ )
			DrawButton( s_ask[i], s_pressed == (int)i && s_ask[i].in );
		return;
	}
	Fill( 160, 160, 480, 320, 100, 100, 100 );
	Fill( 161, 161, 479, 319, 56, 56, 56 );
	const RECT r = { 160 + 15, 160 + 16, 480 - 15, 160 + 120 };
	Write( s_question, r, RGB( 0, 250, 250 ), s_bold, DT_CENTER | DT_WORDBREAK );
	for ( size_t i = 0; i < s_ask.size(); i++ )
		DrawButton( s_ask[i], s_pressed == (int)i && s_ask[i].in );
}

// The original's window for the films (004278A0) shows media\sierra.avi first, once, and then rewolf\media\rewolf.bik, before the
// menu. The second one is Bink, which the engine plays. Valve's film from Source goes first, because the owner wants it there.
enum { FILM_VALVE, FILM_SIERRA, FILM_OPENING };
static struct { bool on; int step; double start; int frame, count; double rate; PAVIFILE file; PAVISTREAM film; PGETFRAME frames; std::vector<char> sound; } s_sign;

static void CloseSign()
{
	if ( !s_sign.sound.empty() ) PlaySoundA( NULL, NULL, 0 );
	if ( s_sign.frames ) AVIStreamGetFrameClose( s_sign.frames );
	if ( s_sign.film ) AVIStreamRelease( s_sign.film );
	if ( s_sign.file ) AVIFileRelease( s_sign.file );
	s_sign.sound.clear();
	s_sign.frames = NULL;
	s_sign.film = NULL;
	s_sign.file = NULL;
}

static void ReadSignSound()							// as a wave file in memory
{
	PAVISTREAM stream = NULL;
	PCMWAVEFORMAT format;
	LONG size = sizeof( format ), bytes = 0, samples = 0;
	if ( AVIFileGetStream( s_sign.file, &stream, streamtypeAUDIO, 0 ) )
		return;
	const LONG length = AVIStreamLength( stream );
	if ( !AVIStreamReadFormat( stream, 0, &format, &size ) && format.wf.wFormatTag == WAVE_FORMAT_PCM && length > 0
		&& (double)length * format.wf.nBlockAlign < 64e6 )
	{
		std::vector<char> &w = s_sign.sound;
		w.resize( 44 + length * format.wf.nBlockAlign );
		for ( LONG at = 0; at < length && !AVIStreamRead( stream, at, length - at, &w[44 + bytes], (LONG)w.size() - 44 - bytes, NULL, &samples ) && samples > 0; at += samples )
			bytes += samples * format.wf.nBlockAlign;
		const float volume = s_host.Volume ? s_host.Volume() : 1;
		for ( LONG i = 0; i < bytes; i++ )
		{
			if ( format.wBitsPerSample == 8 )
				w[44 + i] = (char)( 128 + (int)( ( (unsigned char)w[44 + i] - 128 ) * volume ) );
			else if ( !( i & 1 ) )
				*(short *)&w[44 + i] = (short)( *(short *)&w[44 + i] * volume );
		}
		const DWORD all = 36 + bytes, part = 16;
		memcpy( &w[0], "RIFF", 4 );
		memcpy( &w[4], &all, 4 );
		memcpy( &w[8], "WAVEfmt ", 8 );
		memcpy( &w[16], &part, 4 );
		memcpy( &w[20], &format, 16 );
		memcpy( &w[36], "data", 4 );
		memcpy( &w[40], &bytes, 4 );
	}
	AVIStreamRelease( stream );
}

static void DrawSign()
{
	Fill( -s_left, 0, W - s_left, H, 0, 0, 0 );
	const BITMAPINFOHEADER *h = s_sign.frames && s_sign.step == FILM_SIERRA ? (const BITMAPINFOHEADER *)AVIStreamGetFrame( s_sign.frames, s_sign.frame ) : NULL;
	if ( !h || h->biWidth != 640 || h->biHeight != 480 || ( h->biBitCount != 24 && h->biBitCount != 32 ) )
		return;
	const int bytes = h->biBitCount / 8, row = ( 640 * bytes + 3 ) & ~3;
	const unsigned char *d = (const unsigned char *)h + h->biSize;
	for ( int y = 0; y < H; y++ )
		for ( int x = 0; x < 640; x++ )
			memcpy( Pixel( s_left + x, y ), d + row * ( H - 1 - y ) + bytes * x, 3 );
}

static void NextFilm( int step )
{
	s_sign.step = step;
	s_sign.on = step <= FILM_OPENING;
	s_sign.start = -1;
	if ( step == FILM_VALVE && !( s_host.Film && s_host.Film( "valve", step ) ) )
		NextFilm( FILM_SIERRA );
	else if ( step == FILM_OPENING && !( s_host.movie && s_host.Film && s_host.Film( "rewolf", step ) ) )
		NextFilm( step + 1 );
	s_changed = true;
}

static bool SignFrame()								// true: another picture
{
	if ( s_sign.step != FILM_SIERRA )					// the engine shows its own over this one
	{
		const bool changed = s_changed;
		s_changed = false;
		return changed;
	}
	if ( s_sign.start < 0 )
	{
		s_sign.start = s_time;
		if ( !s_sign.sound.empty() )
			PlaySoundA( &s_sign.sound[0], NULL, SND_MEMORY | SND_ASYNC | SND_NODEFAULT );
	}
	const int frame = (int)( ( s_time - s_sign.start ) * s_sign.rate );
	if ( s_sign.frames && frame < s_sign.count )
	{
		const bool other = frame != s_sign.frame;
		s_sign.frame = frame;
		return other;
	}
	CloseSign();
	NextFilm( FILM_OPENING );
	return true;
}

static void Draw()
{
	if ( s_sign.on )
	{
		DrawSign();
		return;
	}
	DrawBack();
	if ( s_move.on )
	{
		DrawMove( s_move.opening ? s_move.step : 19 - s_move.step );
		return;
	}
	if ( s_page == GM_PAGE_MAIN )
		DrawFilm();
	if ( s_title.w )
		Blend( s_title, 0, 45, 45, 460, 80, M_LIGHTER );
	for ( size_t i = 0; i < s_list.size(); i++ )
		DrawButton( s_list[i], s_ask.empty() && s_pressed == (int)i && s_list[i].in );
	for ( size_t i = 0; i < s_texts.size(); i++ )
	{
		const Text &t = s_texts[i];
		const RECT r = { t.x, t.y, t.x + t.w, t.y + 100 };
		Write( t.text, r, t.color, t.font, DT_WORDBREAK );
	}
	if ( s_page == GM_PAGE_LOAD || s_page == GM_PAGE_SAVE )
		DrawSaves();
	if ( s_page == GM_PAGE_README )
		DrawReadme();
	DrawSettings();
	if ( s_page == GM_PAGE_CONTROLS )
		DrawKeys();
	if ( s_page == GM_PAGE_VIDEOMODES )
		DrawModes();
	if ( !s_ask.empty() )
		DrawAsk();
}

//-----------------------------------------------------------------------------
// From outside
//-----------------------------------------------------------------------------
static bool MakePicture()								// in the width W
{
	BITMAPINFO info;
	memset( &info, 0, sizeof( info ) );
	info.bmiHeader.biSize = sizeof( info.bmiHeader );
	info.bmiHeader.biWidth = W;
	info.bmiHeader.biHeight = -H;
	info.bmiHeader.biPlanes = 1;
	info.bmiHeader.biBitCount = 32;
	unsigned char *pixels = NULL;
	const HBITMAP bitmap = CreateDIBSection( s_dc, &info, DIB_RGB_COLORS, (void **)&pixels, NULL, 0 );
	if ( !bitmap )
		return false;
	const HGDIOBJ old = SelectObject( s_dc, bitmap );
	if ( s_bitmap )
		DeleteObject( s_bitmap );
	else
		s_oldbitmap = old;
	s_bitmap = bitmap;
	s_pixels = pixels;
	s_left = ( W - GM_MENU_WIDE ) / 2;
	s_behind.resize( 3 * W * H );
	for ( int y = 0; y < H; y++ )
	{
		for ( int x = 0; x < W; x++ )
		{
			const int at = Across( x ), a = at >> 8;
			Mix( &s_behind[3 * ( y * W + x )], s_splash.at( a, y ), s_splash.at( min( a + 1, GM_MENU_WIDE - 1 ), y ), at & 255 );
		}
	}
	return true;
}

bool GM_MenuSize( int wide )
{
	wide = max( (int)GM_MENU_WIDE, min( wide, (int)GM_MENU_WIDEST ) );
	if ( !s_dc || wide == W )
		return false;
	const int old = W;
	W = wide;
	if ( !MakePicture() )
	{
		W = old;
		return false;
	}
	Build( s_page );
	return true;
}

int GM_MenuLeft() { return s_left; }

void GM_MenuFilms()
{
	if ( !s_dc || s_sign.on )
		return;
	s_sign.frame = -1;
	AVISTREAMINFOA stream;
	if ( !AVIFileOpenA( &s_sign.file, ( std::string( s_host.original ) + "/media/sierra.avi" ).c_str(), OF_READ | OF_SHARE_DENY_WRITE, NULL ) &&
		!AVIFileGetStream( s_sign.file, &s_sign.film, streamtypeVIDEO, 0 ) && !AVIStreamInfoA( s_sign.film, &stream, sizeof( stream ) ) && stream.dwScale )
	{
		s_sign.count = stream.dwLength;
		s_sign.rate = (double)stream.dwRate / stream.dwScale;
		s_sign.frames = AVIStreamGetFrameOpen( s_sign.film, NULL );
		ReadSignSound();
	}
	NextFilm( FILM_VALVE );
}

void GM_MenuFilmOver( int film )						// can come twice for one
{
	if ( s_sign.on && s_sign.step == film )
		NextFilm( film + 1 );
}

bool GM_MenuInFilm() { return s_sign.on; }
void GM_MenuSkip() { if ( s_sign.step == FILM_SIERRA ) CloseSign(); }	// the original can not do this with the first film

bool GM_MenuStart( const GmMenuHost &host )
{
	GM_MenuStop();
	s_host = host;
	if ( !ReadArt( "splash", s_splash ) || s_splash.w != W || s_splash.h != H || !ReadArt( "btns_main", s_buttons ) || s_buttons.w != BUTTON_W )
		return false;
	static const char *const corner[2][3] = { { "min_n", "min_f", "min_d" }, { "cls_n", "cls_f", "cls_d" } };
	for ( int i = 0; i < 6; i++ )
		ReadArt( corner[i / 3][i % 3], s_small[i / 3][i % 3] );
	ReadArt( "cb_empty", s_box[0] );
	ReadArt( "cb_checked", s_box[1] );
	ReadArt( "slider", s_knob );
	ReadStrings();
	s_dc = CreateCompatibleDC( NULL );
	if ( !s_dc || !MakePicture() )
	{
		GM_MenuStop();
		return false;
	}
	s_font = CreateFontA( -11, 0, 0, 0, 400, 0, 0, 0, 0, 0, 0, 0, 0, "Arial" );
	s_bold = CreateFontA( -16, 0, 0, 0, 700, 0, 0, 0, 0, 0, 0, 0, 0, "Arial" );
	s_label = CreateFontA( -12, 0, 0, 0, 400, 0, 0, 0, 0, 0, 0, 0, 0, "Arial" );
	s_labelbold = CreateFontA( -12, 0, 0, 0, 700, 0, 0, 0, 0, 0, 0, 0, 0, "Arial" );
	s_heading = CreateFontA( -14, 0, 0, 0, 700, 0, 0, 0, 0, 0, 0, 0, 0, "Arial" );
	s_prompt = CreateFontA( -18, 0, 0, 0, 700, 0, 0, 0, 0, 0, 0, 0, 0, "Arial" );
	s_oldfont = SelectObject( s_dc, s_font );
	// The galaxy turns on the main page
	AVIFileInit();
	AVISTREAMINFOA stream;
	if ( !AVIFileOpenA( &s_file, ( std::string( s_host.original ) + "/media/logo.avi" ).c_str(), OF_READ | OF_SHARE_DENY_WRITE, NULL ) &&
		!AVIFileGetStream( s_file, &s_film, streamtypeVIDEO, 0 ) && !AVIStreamInfoA( s_film, &stream, sizeof( stream ) ) && stream.dwScale )
	{
		s_filmcount = stream.dwLength;
		s_filmrate = (double)stream.dwRate / stream.dwScale;
		s_frames = s_filmcount > 0 ? AVIStreamGetFrameOpen( s_film, NULL ) : NULL;
	}
	GM_MenuShow( GM_PAGE_MAIN );
	return true;
}

void GM_MenuStop()
{
	CloseSign();
	s_sign.on = false;
	if ( s_frames ) AVIStreamGetFrameClose( s_frames );
	if ( s_film ) AVIStreamRelease( s_film );
	if ( s_file ) AVIFileRelease( s_file );
	if ( s_dc )
	{
		AVIFileExit();
		if ( s_oldfont ) SelectObject( s_dc, s_oldfont );
		if ( s_oldbitmap ) SelectObject( s_dc, s_oldbitmap );
		if ( s_bitmap ) DeleteObject( s_bitmap );
		HFONT *const fonts[] = { &s_font, &s_bold, &s_label, &s_labelbold, &s_heading, &s_prompt };
		for ( int i = 0; i < 6; i++ )
		{
			if ( *fonts[i] )
				DeleteObject( *fonts[i] );
			*fonts[i] = NULL;
		}
		DeleteDC( s_dc );
	}
	s_frames = NULL;
	s_film = NULL;
	s_file = NULL;
	s_dc = NULL;
	s_bitmap = NULL;
	s_oldbitmap = s_oldfont = NULL;
	s_pixels = NULL;
}

void GM_MenuShow( GmMenuPage page )
{
	s_back.clear();
	s_move.on = false;
	if ( page != GM_PAGE_MAIN )
	{
		Button from = { A_NONE, 70, 208, BUTTON_W, 0, true, false, -100 };
		s_back.push_back( std::make_pair( GM_PAGE_MAIN, from ) );
	}
	if ( s_dc )
		Build( page );
}

bool GM_MenuFrame( double time )
{
	if ( !s_dc )
		return false;
	s_time = time;
	if ( s_sign.on )
	{
		const bool other = SignFrame();
		if ( other )
			Draw();
		return other;
	}
	bool changed = s_changed;
	if ( s_move.on )
	{
		const int step = (int)floor( ( time - s_move.start ) * 5 * 20 );	// 0.2 seconds
		if ( step < 0 || step >= 20 )
			s_move.on = false;
		changed |= !s_move.on || step != s_move.step;
		s_move.step = step;
	}
	if ( s_page == GM_PAGE_MAIN && s_frames )
	{
		const int frame = (int)( fmod( time, s_filmcount / s_filmrate ) * s_filmrate ) % s_filmcount;
		changed |= frame != s_filmframe;
		s_filmframe = frame;
	}
	const bool asking = !s_ask.empty();
	for ( size_t i = 0; i < s_list.size() + s_ask.size(); i++ )
	{
		Button &b = i < s_list.size() ? s_list[i] : s_ask[i - s_list.size()];
		const int tall = b.picture < 0 ? 19 : BUTTON_H;
		const bool in = !s_move.on && asking == ( i >= s_list.size() ) && b.enabled && s_mousex >= b.x && s_mousex < b.x + b.w && s_mousey >= b.y && s_mousey < b.y + tall;
		if ( in != b.in )
		{
			if ( b.in )
				b.left = time;
			b.in = in;
			changed = true;
		}
		changed |= !in && time - b.left < kHold + kFade + 0.1;
	}
	if ( changed )
		Draw();
	s_changed = false;
	return changed;
}

const unsigned char *GM_MenuPicture() { return s_pixels; }

static void Scroll( int to )
{
	Bar bar;
	if ( !GetBar( bar ) )
		return;
	s_scroll = max( 0, min( to, bar.rows - bar.shown ) );
	s_changed = true;
}

void GM_MenuMouse( int x, int y )
{
	x -= s_left;
	s_mousex = x;
	s_mousey = y;
	if ( s_sliding >= 0 && s_sliding < (int)s_sliders.size() )
		SetSlider( s_sliders[s_sliding], x );
	Bar bar;
	if ( s_dragging >= 0 && GetBar( bar ) )
	{
		const int room = bar.bottom - bar.top - 32 - bar.knob;
		Scroll( ( ( y - s_dragging - bar.top - 16 ) * ( bar.rows - bar.shown ) + room / 2 ) / room );
	}
}

void GM_MenuButton( bool down )
{
	if ( s_sign.on )
	{
		if ( down )
			GM_MenuSkip();
		return;
	}
	if ( !s_dc || s_move.on )
		return;
	std::vector<Button> &list = s_ask.empty() ? s_list : s_ask;
	s_changed = true;
	if ( !down )
	{
		const int pressed = s_pressed;
		s_pressed = s_dragging = s_sliding = -1;
		if ( pressed >= 0 && pressed < (int)list.size() && list[pressed].in )
		{
			const Button b = list[pressed];			// the list is a new one after this
			Press( b );
		}
		return;
	}
	for ( size_t i = 0; i < list.size(); i++ )
	{
		if ( list[i].in )
		{
			s_pressed = (int)i;
			Sound( "launch_select2" );				// 0043FC00
			return;
		}
	}
	if ( !s_ask.empty() )
		return;
	if ( PressSetting() )
		return;
	Bar bar;
	if ( GetBar( bar ) && s_mousex >= bar.x && s_mousex < bar.x + 16 && s_mousey >= bar.top && s_mousey < bar.bottom )
	{
		const int knob = Knob( bar );
		if ( s_mousey < bar.top + 16 )
			Scroll( s_scroll - 1 );
		else if ( s_mousey >= bar.bottom - 16 )
			Scroll( s_scroll + 1 );
		else if ( s_mousey < knob )
			Scroll( s_scroll - bar.shown );
		else if ( s_mousey >= knob + bar.knob )
			Scroll( s_scroll + bar.shown );
		else
			s_dragging = s_mousey - knob;
	}
	else if ( ( s_page == GM_PAGE_LOAD || s_page == GM_PAGE_SAVE ) && s_mousex >= 219 && s_mousex < 587 && s_mousey >= 159 && s_mousey < 159 + 17 * 15 )
	{
		const int row = s_scroll + ( s_mousey - 159 ) / 15;
		if ( row < (int)s_saves.size() )
			s_selected = row;
		SaveButtons();
	}
	else if ( s_page == GM_PAGE_CONTROLS && s_mousex >= 229 && s_mousex < 586 && s_mousey >= 159 && s_mousey < 417 )
	{
		const int row = s_scroll + ( s_mousey - 159 ) / 20;
		if ( row >= (int)s_rows.size() )
			return;
		s_selected = row;
		s_column = s_rows[row].command.empty() || s_mousex < 397 ? 0 : s_mousex < 501 ? 1 : 2;
	}
	else if ( s_page == GM_PAGE_VIDEOMODES && s_mousex >= 249 && s_mousex < 587 && s_mousey >= 191 && s_mousey < 371 )
	{
		const int row = s_scroll + ( s_mousey - 191 ) / 15;
		if ( row < (int)s_modes.size() )
			s_selected = row;
	}
}

static bool OnKeys() { return s_dc && !s_sign.on && !s_move.on && s_ask.empty() && s_page == GM_PAGE_CONTROLS && s_selected < (int)s_rows.size(); }

static void TakeKey()									// on the name of the command the original does nothing
{
	if ( OnKeys() && s_column && !s_rows[s_selected].command.empty() )
		s_taking = s_changed = true;
}

bool GM_MenuWantsKey() { return s_taking && OnKeys(); }

void GM_MenuTakeKey( const char *key )
{
	if ( !GM_MenuWantsKey() )
		return;
	s_taking = false;
	s_changed = true;
	if ( !key || !*key )
		return;
	const std::string k = Upper( key );
	for ( size_t i = 0; i < s_rows.size(); i++ )
		for ( int n = 0; n < 2; n++ )
			if ( s_rows[i].key[n] == k )
				s_rows[i].key[n].clear();
	s_rows[s_selected].key[s_column - 1] = k;
	s_keyschanged = true;
}

void GM_MenuKey( GmMenuKey key )
{
	if ( s_dc && s_password.on )
	{
		if ( key == GM_KEY_BACKSPACE && !s_password.text.empty() )
			s_password.text.resize( s_password.text.size() - 1 );
		s_changed = true;
		if ( key == GM_KEY_ENTER )
		{
			s_ask.clear();
			Password();
		}
		return;
	}
	const bool modes = s_dc && !s_move.on && s_ask.empty() && s_page == GM_PAGE_VIDEOMODES;
	if ( !OnKeys() && !modes )
		return;
	const int rows = modes ? (int)s_modes.size() : (int)s_rows.size();
	if ( key == GM_KEY_UP || key == GM_KEY_DOWN )
	{
		s_selected = max( 0, min( s_selected + ( key == GM_KEY_UP ? -1 : 1 ), rows - 1 ) );
		if ( s_selected < s_scroll )
			Scroll( s_selected );
		else if ( s_selected >= s_scroll + 12 )
			Scroll( s_selected - 11 );
	}
	else if ( modes )
		return;
	else if ( key == GM_KEY_LEFT || key == GM_KEY_RIGHT )
		s_column = max( 0, min( s_column + ( key == GM_KEY_LEFT ? -1 : 1 ), 2 ) );
	else if ( key == GM_KEY_ENTER )
		TakeKey();
	else if ( key == GM_KEY_DELETE && s_column && !s_rows[s_selected].key[s_column - 1].empty() )
	{
		s_rows[s_selected].key[s_column - 1].clear();
		s_keyschanged = true;
	}
	if ( !modes && s_rows[s_selected].command.empty() )
		s_column = 0;
	s_changed = true;
}

void GM_MenuLetter( char letter )
{
	if ( !s_dc || !s_password.on || (unsigned char)letter < 32 || s_password.text.size() >= 32 )
		return;
	s_password.text += letter;
	s_changed = true;
}

void GM_MenuDoubleClick()								// on a saved game the same as the first button: 004AB210, 004AF398
{
	const bool list = s_dc && !s_move.on && s_ask.empty() && ( s_page == GM_PAGE_LOAD || s_page == GM_PAGE_SAVE );
	GM_MenuButton( true );
	if ( s_mousex >= 397 && s_mousex < 586 && s_mousey >= 159 && s_mousey < 417 )
		TakeKey();
	if ( list && s_mousex >= 219 && s_mousex < 571 && s_mousey >= 159 && s_scroll + ( s_mousey - 159 ) / 15 == s_selected && CanLoad() && s_list[0].enabled )
	{
		const Button b = s_list[0];
		Press( b );
	}
}

void GM_MenuWheel( int lines ) { if ( s_dc && s_ask.empty() ) Scroll( s_scroll - lines ); }

void GM_MenuEscape()
{
	if ( s_sign.on )
	{
		GM_MenuSkip();
		return;
	}
	if ( !s_dc || s_move.on )
		return;
	if ( s_taking )
	{
		GM_MenuTakeKey( NULL );
		return;
	}
	if ( !s_ask.empty() )
	{
		s_ask.clear();
		s_password.on = false;
		s_changed = true;
	}
	else if ( s_page == GM_PAGE_CONTROLS && s_keyschanged )
		Ask( A_KEYS_LEAVE, "Exit without saving changes?" );
	else if ( !s_back.empty() )
		Back();
	else if ( InGame() && s_host.Resume )
		s_host.Resume();
}
