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

static std::string s_mod, s_data, s_original, s_saves, s_readme, s_ini, s_value;
static HWND s_window;

static bool Exists( const std::string &file ) { return GetFileAttributesA( file.c_str() ) != INVALID_FILE_ATTRIBUTES; }

static bool InGame() { return false; }
static void Sound( const char *name ) { PlaySoundA( ( s_data + "/sound/media/" + name + ".wav" ).c_str(), NULL, SND_FILENAME | SND_ASYNC | SND_NODEFAULT ); }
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
		MessageBoxA( s_window, ( "Cannot write " + s_ini ).c_str(), "Gunman Chronicles: Source", MB_ICONWARNING );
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

// The settings of the screen, which the game wrote into its folder (gm_menu_panel.cpp), go to where Source looks for them
static void GiveScreenSettings()
{
	FILE *f = fopen( ( s_mod + "/cfg/screen.txt" ).c_str(), "r" );
	if ( !f )
		return;
	HKEY key;
	if ( !RegCreateKeyExA( HKEY_CURRENT_USER, ( "Software\\Valve\\Source\\" + s_mod + "\\Settings" ).c_str(), 0, NULL, 0, KEY_WRITE, NULL, &key, NULL ) )
	{
		char line[512], name[256], text[256];
		while ( fgets( line, sizeof( line ), f ) )
		{
			DWORD number;
			if ( line[0] == '/' )
				continue;
			if ( sscanf( line, "%255s \"%255[^\"]\"", name, text ) == 2 )
				RegSetValueExA( key, name, 0, REG_SZ, (const BYTE *)text, (DWORD)strlen( text ) + 1 );
			else if ( sscanf( line, "%255s %d", name, (int *)&number ) == 2 )
				RegSetValueExA( key, name, 0, REG_DWORD, (const BYTE *)&number, sizeof( number ) );
		}
		RegCloseKey( key );
	}
	fclose( f );
}

static std::string s_arguments;								// play.bat: starts at once, with these for the game
static bool Launch()
{
	std::string base = FindBase();
	if ( base.empty() )
	{
		MessageBoxA( s_window, "Source SDK Base 2013 Singleplayer was not found. Install it in Steam: Library, Tools.", "Gunman Chronicles: Source", MB_ICONWARNING );
		return false;
	}
	if ( FindWindowA( "Valve001", NULL ) )
	{
		MessageBoxA( s_window, "A Source game is already running. Close it first.", "Gunman Chronicles: Source", MB_ICONWARNING );
		return false;
	}
	for ( size_t i = 0; i < base.size(); i++ )
		if ( base[i] == '/' )
			base[i] = '\\';
	std::string line = "\"" + base + "\\hl2.exe\" -game \"" + s_mod + "\"";
	if ( !strcmp( Setting( "testing" ), "1" ) )
		line += " -console -condebug +sv_cheats 1";
	line += s_arguments;
	GiveScreenSettings();
	std::vector<char> text( line.begin(), line.end() );
	text.push_back( 0 );
	STARTUPINFOA start = { sizeof( start ) };
	PROCESS_INFORMATION process;
	if ( !CreateProcessA( NULL, &text[0], NULL, NULL, FALSE, 0, NULL, base.c_str(), &start, &process ) )
	{
		MessageBoxA( s_window, "The game did not start. Is Steam running?", "Gunman Chronicles: Source", MB_ICONWARNING );
		return false;
	}
	CloseHandle( process.hThread );
	CloseHandle( process.hProcess );
	if ( s_window )
		DestroyWindow( s_window );
	return true;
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

// The folder this program lies in is the game. Source only knows the letters of the system's code page; for others Windows may
// have a short name.
static bool FindFolder()
{
	wchar_t wide[1024], brief[1024];
	const DWORD length = GetModuleFileNameW( NULL, wide, 1024 );
	if ( !length || length >= 1024 )
		return false;
	*wcsrchr( wide, '\\' ) = 0;
	for ( int i = 0; i < 2; i++ )
	{
		char path[1024];
		BOOL lost = FALSE;
		const wchar_t *from = i ? brief : wide;
		if ( i && !GetShortPathNameW( wide, brief, 1024 ) )
			break;
		if ( WideCharToMultiByte( CP_ACP, WC_NO_BEST_FIT_CHARS, from, -1, path, sizeof( path ), NULL, &lost ) && !lost && strlen( path ) < 200 )
		{
			s_mod = path;
			return true;
		}
	}
	return false;
}

// The native port's folder holds only what is its own. Its gameinfo.txt names the folder of the normal port, next to it, for the rest.
static void FindData()
{
	s_data = s_mod;
	if ( Exists( s_mod + "/original" ) )
		return;
	if ( FILE *f = fopen( ( s_mod + "/gameinfo.txt" ).c_str(), "r" ) )
	{
		char line[1024], name[256];
		while ( fgets( line, sizeof( line ), f ) )
			if ( sscanf( line, " %*[^|/]|gameinfo_path|../%255[^ \t\r\n/]", name ) == 1 && Exists( s_mod + "/../" + name + "/original" ) )
			{
				s_data = s_mod.substr( 0, s_mod.find_last_of( "\\/" ) + 1 ) + name;
				break;
			}
		fclose( f );
	}
}

static int Complain( const std::string &text )
{
	MessageBoxA( NULL, text.c_str(), "Gunman Chronicles: Source", MB_ICONWARNING );
	return 1;
}

int WINAPI WinMain( HINSTANCE instance, HINSTANCE, LPSTR arguments, int show )
{
	if ( !FindFolder() )
		return Complain( "The name of this folder is too long, or has letters that Source does not know. Please put the game into another one." );
	FindData();
	s_original = s_data + "/original";
	s_saves = s_mod + "/save";
	s_readme = s_original + "/readme.txt";
	s_ini = s_mod + "\\launch.ini";
	const GmMenuHost host = { s_original.c_str(), s_saves.c_str(), s_readme.c_str(), false, false, InGame, Sound, Command, Resume, Minimize, KeyFor,
		Film, Volume, Setting, Set };
	static const char *const needed[] = { "gameinfo.txt", "bin\\client.dll", "bin\\server.dll", "bin\\gunman_logic.dll", "maps", "models", "original\\gfx\\shell\\splash.bmp" };
	for ( int i = 0; i < sizeof( needed ) / sizeof( needed[0] ); i++ )
		if ( !Exists( s_mod + "\\" + needed[i] ) && !Exists( s_data + "\\" + needed[i] ) )
			return Complain( "This is not the folder of the game, or a part of it is missing.\n\nFolder:  " + s_mod + "\nMissing:  " + needed[i]
				+ "\n\nGunman.exe only works in the game's own folder. For the desktop, make a shortcut to it." );
	// "-wait <process>": the game, started by Steam's library, asks for this window and closes (gm_loading.cpp)
	unsigned wait = 0;
	int used = 0;
	if ( arguments && sscanf( arguments, "-wait %u%n", &wait, &used ) == 1 )
	{
		s_arguments = arguments + used;
		if ( HANDLE game = OpenProcess( SYNCHRONIZE, FALSE, wait ) )
		{
			WaitForSingleObject( game, 30000 );
			CloseHandle( game );
		}
	}
	else if ( arguments && *arguments )
	{
		s_arguments = std::string( " " ) + arguments;
		return Launch() ? 0 : 1;
	}
	if ( !GM_MenuStart( host ) )
		return Complain( "The pictures of the menu cannot be read.\n\nFolder:  " + s_original + "\\gfx\\shell" );
	WNDCLASSA c = { CS_DBLCLKS, Window, 0, 0, instance };
	c.hIcon = (HICON)LoadImageA( NULL, ( s_original + "/rewolf.ico" ).c_str(), IMAGE_ICON, 0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE );
	c.hCursor = LoadCursor( NULL, IDC_ARROW );
	c.lpszClassName = "GunmanLauncher";
	RegisterClassA( &c );
	const DWORD style = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
	RECT r = { 0, 0, GM_MENU_WIDE, GM_MENU_TALL };
	AdjustWindowRect( &r, style, FALSE );
	const int wide = r.right - r.left, tall = r.bottom - r.top;
	s_window = CreateWindowA( c.lpszClassName, s_data == s_mod ? "Gunman Chronicles: Source" : "Gunman Chronicles: Source (native port)", style, ( GetSystemMetrics( SM_CXSCREEN ) - wide ) / 2,
		( GetSystemMetrics( SM_CYSCREEN ) - tall ) / 2, wide, tall, NULL, NULL, instance, NULL );
	GM_MenuShow( GM_PAGE_LAUNCH );
	GM_MenuFrame( Now() );
	ShowWindow( s_window, show );
	SetForegroundWindow( s_window );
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
