// The window before the game: Gunman.exe in the folder of the mod. It is not a part of the original, but drawn by the same code
// as the original's menu (src/game/client/gunman/goldsrc/gm_menu.cpp). The choices are kept in launch.ini next to it, where the
// game reads them (src/game/client/gunman/gm_launch.h). Then it starts the Source SDK Base, which Steam knows the place of.
#include <string>
#include <vector>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <mmsystem.h>
#include <stdio.h>
#include <string.h>
#include "../../src/game/client/gunman/goldsrc/gm_menu.h"

static std::string s_mod, s_original, s_saves, s_readme, s_ini, s_value;
static HWND s_window;

static bool Exists( const std::string &file ) { return GetFileAttributesA( file.c_str() ) != INVALID_FILE_ATTRIBUTES; }

static bool InGame() { return false; }
static void Sound( const char *name ) { PlaySoundA( ( s_mod + "/sound/media/" + name + ".wav" ).c_str(), NULL, SND_FILENAME | SND_ASYNC | SND_NODEFAULT ); }
static void Resume() {}
static void Minimize() { ShowWindow( s_window, SW_MINIMIZE ); }
static const char *KeyFor( const char * ) { return NULL; }
static bool Film( const char *, int ) { return false; }
static float Volume() { return 1; }

static const char *Setting( const char *name )
{
	const bool first = !strcmp( name, "menu" ) || !strcmp( name, "loading" );	// the original is what one gets without a choice
	s_value = GetPrivateProfileIntA( "launch", name, first, s_ini.c_str() ) ? "1" : "0";
	return s_value.c_str();
}
static void Set( const char *name, const char *value )
{
	if ( !WritePrivateProfileStringA( "launch", name, value, s_ini.c_str() ) )
		MessageBoxA( s_window, ( "Cannot write " + s_ini ).c_str(), "Gunman Chronicles", MB_ICONWARNING );
}

// The folders of Steam's games: libraryfolders.vdf has a line "path" "D:\\Steam" for each
static std::string FindBase()
{
	static const char game[] = "/steamapps/common/Source SDK Base 2013 Singleplayer";
	char steam[MAX_PATH] = "";
	DWORD size = sizeof( steam );
	if ( RegGetValueA( HKEY_CURRENT_USER, "Software\\Valve\\Steam", "SteamPath", RRF_RT_REG_SZ, NULL, steam, &size ) )
		return "";
	std::vector<std::string> folders( 1, steam );
	if ( FILE *f = fopen( ( std::string( steam ) + "/steamapps/libraryfolders.vdf" ).c_str(), "r" ) )
	{
		char line[1024], path[1024];
		while ( fgets( line, sizeof( line ), f ) )
			if ( sscanf( line, " \"path\" \"%1023[^\"]\"", path ) == 1 )
			{
				std::string folder;
				for ( const char *p = path; *p; p++ )
				{
					folder += *p;
					if ( p[0] == '\\' && p[1] == '\\' )
						p++;
				}
				folders.push_back( folder );
			}
		fclose( f );
	}
	for ( size_t i = 0; i < folders.size(); i++ )
		if ( Exists( folders[i] + game + "/hl2.exe" ) )
			return folders[i] + game;
	return "";
}

static void Launch()
{
	std::string base = FindBase();
	if ( base.empty() )
	{
		MessageBoxA( s_window, "Source SDK Base 2013 Singleplayer was not found. Install it in Steam: Library, Tools.", "Gunman Chronicles", MB_ICONWARNING );
		return;
	}
	if ( FindWindowA( "Valve001", NULL ) )
	{
		MessageBoxA( s_window, "A Source game is already running. Close it first.", "Gunman Chronicles", MB_ICONWARNING );
		return;
	}
	for ( size_t i = 0; i < base.size(); i++ )
		if ( base[i] == '/' )
			base[i] = '\\';
	std::string line = "\"" + base + "\\hl2.exe\" -game \"" + s_mod + "\"";
	if ( !strcmp( Setting( "testing" ), "1" ) )
		line += " -console -condebug +sv_cheats 1";
	std::vector<char> text( line.begin(), line.end() );
	text.push_back( 0 );
	STARTUPINFOA start = { sizeof( start ) };
	PROCESS_INFORMATION process;
	if ( !CreateProcessA( NULL, &text[0], NULL, NULL, FALSE, 0, NULL, base.c_str(), &start, &process ) )
	{
		MessageBoxA( s_window, "The game did not start. Is Steam running?", "Gunman Chronicles", MB_ICONWARNING );
		return;
	}
	CloseHandle( process.hThread );
	CloseHandle( process.hProcess );
	DestroyWindow( s_window );
}

static void Command( const char *line )
{
	if ( !strcmp( line, "launch" ) )
		Launch();
	else if ( !strcmp( line, "quit" ) )
		DestroyWindow( s_window );
}

static double Now()
{
	LARGE_INTEGER now, second;
	QueryPerformanceCounter( &now );
	QueryPerformanceFrequency( &second );
	return (double)now.QuadPart / second.QuadPart;
}

static LRESULT CALLBACK Window( HWND window, UINT message, WPARAM w, LPARAM l )
{
	switch ( message )
	{
	case WM_TIMER:
		if ( GM_MenuFrame( Now() ) )
			InvalidateRect( window, NULL, FALSE );
		return 0;
	case WM_PAINT:
	case WM_PRINTCLIENT:
	{
		PAINTSTRUCT paint;
		const HDC dc = message == WM_PAINT ? BeginPaint( window, &paint ) : (HDC)w;
		BITMAPINFO info = { { sizeof( BITMAPINFOHEADER ), GM_MENU_WIDE, -GM_MENU_TALL, 1, 32, BI_RGB } };
		SetDIBitsToDevice( dc, 0, 0, GM_MENU_WIDE, GM_MENU_TALL, 0, 0, 0, GM_MENU_TALL, GM_MenuPicture(), &info, DIB_RGB_COLORS );
		if ( message == WM_PAINT )
			EndPaint( window, &paint );
		return 0;
	}
	case WM_MOUSEMOVE:
	{
		TRACKMOUSEEVENT track = { sizeof( track ), TME_LEAVE, window };
		TrackMouseEvent( &track );
		GM_MenuMouse( GET_X_LPARAM( l ), GET_Y_LPARAM( l ) );
		return 0;
	}
	case WM_MOUSELEAVE: GM_MenuMouse( -1, -1 ); return 0;
	case WM_LBUTTONDOWN:
	case WM_LBUTTONDBLCLK:
		SetCapture( window );
		GM_MenuMouse( GET_X_LPARAM( l ), GET_Y_LPARAM( l ) );
		GM_MenuFrame( Now() );									// a finger comes without moving there first
		GM_MenuButton( true );
		return 0;
	case WM_LBUTTONUP:
		ReleaseCapture();
		GM_MenuMouse( GET_X_LPARAM( l ), GET_Y_LPARAM( l ) );
		GM_MenuFrame( Now() );									// a finger comes without moving there first
		GM_MenuButton( false );
		return 0;
	case WM_KEYDOWN:
		if ( w == VK_RETURN )
			Launch();
		else if ( w == VK_ESCAPE )
			DestroyWindow( window );
		return 0;
	case WM_DESTROY: PostQuitMessage( 0 ); return 0;
	}
	return DefWindowProcA( window, message, w, l );
}

int WINAPI WinMain( HINSTANCE instance, HINSTANCE, LPSTR, int show )
{
	char path[MAX_PATH];
	GetModuleFileNameA( NULL, path, sizeof( path ) );
	s_mod = path;
	s_mod.resize( s_mod.find_last_of( '\\' ) );
	s_original = s_mod + "/original";
	s_saves = s_mod + "/save";
	s_readme = s_original + "/readme.txt";
	s_ini = s_mod + "\\launch.ini";
	const GmMenuHost host = { s_original.c_str(), s_saves.c_str(), s_readme.c_str(), false, false, InGame, Sound, Command, Resume, Minimize, KeyFor,
		Film, Volume, Setting, Set };
	if ( !Exists( s_mod + "/gameinfo.txt" ) || !GM_MenuStart( host ) )
	{
		MessageBoxA( NULL, "Gunman.exe has to lie in the folder of the converted game, next to gameinfo.txt.", "Gunman Chronicles", MB_ICONWARNING );
		return 1;
	}
	WNDCLASSA c = { CS_DBLCLKS, Window, 0, 0, instance };
	c.hIcon = (HICON)LoadImageA( NULL, ( s_original + "/rewolf.ico" ).c_str(), IMAGE_ICON, 0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE );
	c.hCursor = LoadCursor( NULL, IDC_ARROW );
	c.lpszClassName = "GunmanLauncher";
	RegisterClassA( &c );
	const DWORD style = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
	RECT r = { 0, 0, GM_MENU_WIDE, GM_MENU_TALL };
	AdjustWindowRect( &r, style, FALSE );
	const int wide = r.right - r.left, tall = r.bottom - r.top;
	s_window = CreateWindowA( c.lpszClassName, "Gunman Chronicles", style, ( GetSystemMetrics( SM_CXSCREEN ) - wide ) / 2,
		( GetSystemMetrics( SM_CYSCREEN ) - tall ) / 2, wide, tall, NULL, NULL, instance, NULL );
	GM_MenuShow( GM_PAGE_LAUNCH );
	GM_MenuFrame( Now() );
	ShowWindow( s_window, show );
	SetTimer( s_window, 1, 15, NULL );
	MSG message;
	while ( GetMessage( &message, NULL, 0, 0 ) > 0 )
	{
		TranslateMessage( &message );
		DispatchMessage( &message );
	}
	GM_MenuStop();
	return 0;
}
