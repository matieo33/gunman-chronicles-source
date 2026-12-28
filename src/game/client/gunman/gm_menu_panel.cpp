// Shows the original's main menu (goldsrc/gm_menu.h) in the place of Source's. GameUI.dll has a function for that:
// SetMainMenuOverride. The pages with the settings are the original's too; Setting and Set tell what they mean in Source.
#include "cbase.h"
#include "gm_hud.h"
#include "gm_launch.h"
#include "goldsrc/gm_menu.h"
#include "igamesystem.h"
#include "filesystem.h"
#include "ienginevgui.h"
#include "IGameUIFuncs.h"
#include "inputsystem/iinputsystem.h"
#include "modes.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/materialsystem_config.h"
#include "GameUI/IGameUI.h"
#include "tier0/icommandline.h"
#include "vgui_video.h"
#include "vgui/IInput.h"
#include "vgui/ISurface.h"
#include "vgui_controls/Panel.h"

#define WIN32_LEAN_AND_MEAN
#undef PlaySound
#undef RegCloseKey
#include <windows.h>
#undef PlaySound
#undef GetClassName

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static IGameUI *s_gameui;
static char s_original[MAX_PATH], s_saves[MAX_PATH], s_readme[MAX_PATH];

static bool InGame() { return engine->IsInGame() && !engine->IsLevelMainMenuBackground(); }
static void Sound( const char *name ) { vgui::surface()->PlaySound( VarArgs( "media/%s.wav", name ) ); }
static void Command( const char *line )
{
	const char *map = Q_strstr( line, "map city1a" );			// "New game": the native map, if this is the folder of the native port
	const bool native = map && !map[10] && filesystem->FileExists( "maps/city1a_native.bsp", "MOD" );
	engine->ClientCmd_Unrestricted( VarArgs( "%s%s\n", line, native ? "_native" : "" ) );
}
static void Resume() { engine->ClientCmd_Unrestricted( "gameui_hide\n" ); }
static void Minimize()
{
	DWORD process;
	const HWND window = GetForegroundWindow();			// the click came from there
	if ( window && GetWindowThreadProcessId( window, &process ) && process == GetCurrentProcessId() )
		ShowWindow( window, SW_MINIMIZE );
}
static float Volume()
{
	static ConVarRef volume( "volume" );
	return clamp( volume.GetFloat(), 0.0f, 1.0f );
}
static bool Film( const char *name, int number )
{
	const char *file = VarArgs( "media/%s.bik", name );
	int wide, tall;
	engine->GetScreenSize( wide, tall );
	char path[MAX_PATH], after[64];
	Q_strncpy( path, file, sizeof( path ) );
	Q_snprintf( after, sizeof( after ), "gunman_filmover %d\n", number );
	return filesystem->FileExists( path, "GAME" ) && VideoPanel_Create( 0, 0, wide, tall, path, after );
}
CON_COMMAND_F( gunman_filmover, "", FCVAR_CLIENTDLL | FCVAR_DONTRECORD | FCVAR_HIDDEN ) { GM_MenuFilmOver( atoi( args[1] ) ); }
static const char *KeyFor( const char *command ) { return engine->Key_LookupBinding( command ); }

// The original's settings in Source. What is not here has no counterpart: brightness ("Glare reduction"), viewsize (hw.dll sets
// it back to 120 all the time with a 3D card, 100349DD), hisound, s_a3d, s_eax, +jlook. A "!" before the value: not now.
extern IGameUIFuncs *gameuifuncs;
extern IInputSystem *inputsystem;
static const char *SourceSetting( const char *name )
{
	static const char *const same[] = { "crosshair", "lookspring", "lookstrafe", "m_filter", "joystick", "sv_aim", "sensitivity", "volume", "suitvolume",
		"bgmvolume", "m_pitch" };
	for ( int i = 0; i < ARRAYSIZE( same ); i++ )
		if ( !Q_stricmp( name, same[i] ) )
			return name;
	return !Q_stricmp( name, "+mlook" ) ? "cl_mouselook" : !Q_stricmp( name, "contentlock" ) ? "gunman_contentlock"
		: !Q_stricmp( name, "gamma" ) ? "mat_monitorgamma" : NULL;
}
static const float kGamma = 2.5f * 2.2f;					// the defaults of the two; more of one is less of the other
static const char *Setting( const char *name )
{
	const char *source = SourceSetting( name );
	const ConVar *var = source ? cvar->FindVar( source ) : NULL;
	if ( !var )
		return NULL;
	if ( !Q_stricmp( name, "gamma" ) )
		return VarArgs( "%g", kGamma / MAX( var->GetFloat(), 0.1f ) );
	if ( !Q_stricmp( name, "+mlook" ) && engine->IsInGame() )	// Source refuses to change it during a game
		return VarArgs( "!%s", var->GetString() );
	return var->GetString();
}
// Source keeps the settings of the screen in the registry, under the folder of the game. A copy goes into that folder itself, and
// the launcher puts it back (tools/launcher): so the folder can be moved or copied with everything in it.
static void CopyScreenSettings()
{
	const char *game = CommandLine()->ParmValue( "-game", "" );
	HKEY key;
	if ( !*game || RegOpenKeyExA( HKEY_CURRENT_USER, VarArgs( "Software\\Valve\\Source\\%s\\Settings", game ), 0, KEY_READ, &key ) )
		return;
	CUtlBuffer text( 0, 0, CUtlBuffer::TEXT_BUFFER );
	text.Printf( "// The settings of the screen. The launcher gives them to Source.\n" );
	for ( DWORD i = 0; ; i++ )
	{
		char name[256];
		BYTE data[256];
		DWORD size = sizeof( name ), bytes = sizeof( data ) - 1, type;
		const LONG error = RegEnumValueA( key, i, name, &size, NULL, &type, data, &bytes );
		if ( error == ERROR_NO_MORE_ITEMS )
			break;
		if ( error || strchr( name, ' ' ) || !Q_stricmp( name, "key" ) )		// neither of the two is a setting
			continue;
		data[bytes] = 0;
		if ( type == REG_DWORD )
			text.Printf( "%s %d\n", name, *(int *)data );
		else if ( type == REG_SZ )
			text.Printf( "%s \"%s\"\n", name, (const char *)data );
	}
	RegCloseKey( key );
	filesystem->WriteFile( "cfg/screen.txt", "MOD", text );
}
// Written a moment after the last change, not only when the game is closed
static double s_changed, s_written;
static void SaveSettings()
{
	const double now = Plat_FloatTime();
	if ( s_changed && now > s_changed + 0.5 )
	{
		s_changed = 0;
		s_written = now;
		engine->ClientCmd_Unrestricted( "mat_savechanges\nhost_writeconfig\n" );
	}
	else if ( s_written && now > s_written + 0.5 )
	{
		s_written = 0;
		CopyScreenSettings();
	}
}

static void Set( const char *name, const char *value )
{
	const char *source = SourceSetting( name );
	ConVar *var = source ? cvar->FindVar( source ) : NULL;
	if ( !var )
		return;
	if ( !Q_stricmp( name, "gamma" ) )						// Source's own slider goes from 1.6 to 2.6
		var->SetValue( clamp( kGamma / MAX( (float)Q_atof( value ), 0.1f ), 1.6f, 2.6f ) );
	else
		var->SetValue( value );
	s_changed = Plat_FloatTime();
}

// Three names are different (tools/convert/copy_data.py)
static const char *const s_names[][2] = { { ";", "SEMICOLON" }, { "snapshot", "jpeg" }, { "escape", "cancelselect" } };
static const char *Name( const char *name, bool source )
{
	for ( int i = 0; i < ARRAYSIZE( s_names ); i++ )
		if ( !Q_stricmp( name, s_names[i][source ? 0 : 1] ) )
			return s_names[i][source ? 1 : 0];
	return name;
}
static int Bindings( int number, char *key, char *command, int size )
{
	if ( number >= BUTTON_CODE_LAST )
		return 0;
	const char *name = inputsystem->ButtonCodeToString( (ButtonCode_t)number );
	const char *binding = number ? gameuifuncs->GetBindingForButtonCode( (ButtonCode_t)number ) : NULL;
	if ( !name || !*name || !binding || !*binding )
		return -1;
	Q_strncpy( key, Name( name, false ), 64 );
	Q_strncpy( command, Name( binding, false ), size );
	return 1;
}
static void Bind( const char *key, const char *command )
{
	if ( *command )
		engine->ClientCmd_Unrestricted( VarArgs( "bind \"%s\" \"%s\"\n", Name( key, true ), Name( command, true ) ) );
	else
		engine->ClientCmd_Unrestricted( VarArgs( "unbind \"%s\"\n", Name( key, true ) ) );
	s_changed = Plat_FloatTime();
}
static bool Mode( int number, int &wide, int &tall )		// each size once
{
	vmode_s *modes = NULL;
	int count = 0, found = 0;
	gameuifuncs->GetVideoModes( &modes, &count );
	for ( int i = 0; i < count; i++ )
	{
		bool before = false;
		for ( int k = 0; k < i; k++ )
			before |= modes[k].width == modes[i].width && modes[k].height == modes[i].height;
		if ( before || found++ != number )
			continue;
		wide = modes[i].width;
		tall = modes[i].height;
		return true;
	}
	return false;
}
static void GetMode( int &wide, int &tall, bool &window )
{
	engine->GetScreenSize( wide, tall );
	window = materials->GetCurrentConfigForVideoCard().Windowed();
}
static void SetMode( int wide, int tall, bool window )
{
	engine->ClientCmd_Unrestricted( VarArgs( "mat_setvideomode %d %d %d\n", wide, tall, window ) );
	s_changed = Plat_FloatTime();
}

// Only a window of its own gets keys from VGUI, and one that fills the screen would cover the console. So this one has no size to
// speak of, shows nothing and hands its keys to the menu.
class CGmMenuKeys : public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CGmMenuKeys, vgui::Panel );
public:
	CGmMenuKeys( vgui::Panel *menu ) : BaseClass( menu, "GunmanMenuKeys" ), m_menu( menu )
	{
		MakePopup( false );
		SetBounds( 0, 0, 1, 1 );
		SetPaintBackgroundEnabled( false );
		SetMouseInputEnabled( false );
		SetKeyBoardInputEnabled( true );
		SetVisible( true );
	}
	virtual void OnKeyTyped( wchar_t letter ) { m_menu->OnKeyTyped( letter ); }
	virtual void OnKeyCodeTyped( vgui::KeyCode code ) { m_menu->OnKeyCodeTyped( code ); }
	virtual void OnKeyCodePressed( vgui::KeyCode code ) { m_menu->OnKeyCodePressed( code ); }

private:
	vgui::Panel *m_menu;
};

class CGmMenuPanel : public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CGmMenuPanel, vgui::Panel );
public:
	CGmMenuPanel() : BaseClass( NULL, "GunmanMenu" ), m_texture( -1 ), m_started( false ), m_ingame( false ), m_closed( true ), m_taken( false ), m_console( false ), m_scale( 1 ), m_across( 1 ), m_wide( GM_MENU_WIDE ), m_x( 0 ), m_y( 0 )
	{
		SetPaintBackgroundEnabled( false );
		SetMouseInputEnabled( true );
		SetKeyBoardInputEnabled( true );
		SetVisible( true );
		m_keys = new CGmMenuKeys( this );					// goes with this panel
	}
	void TakeKeyboard( bool clicked = false )
	{
		if ( !clicked && Console( true ) )							// it is in front
			return;
		m_keys->MoveToFront();
		m_keys->RequestFocus();
	}
	void Closed() { m_closed = true; }
	// The console, or the line in it to write in
	static vgui::VPANEL Find( vgui::VPANEL panel, const char *name )
	{
		if ( !Q_strcmp( vgui::ipanel()->GetName( panel ), name ) )
			return panel;
		for ( int i = 0; i < vgui::ipanel()->GetChildCount( panel ); i++ )
			if ( const vgui::VPANEL found = Find( vgui::ipanel()->GetChild( panel, i ), name ) )
				return found;
		return 0;
	}
	static vgui::VPANEL Console( bool visible )
	{
		for ( int i = 0; i < vgui::surface()->GetPopupCount(); i++ )
		{
			const vgui::VPANEL popup = vgui::surface()->GetPopup( i );
			if ( !Q_strcmp( vgui::ipanel()->GetName( popup ), "GameConsole" ) && ( !visible || vgui::ipanel()->IsVisible( popup ) ) )
				return popup;
		}
		return 0;
	}
	void WatchConsole()									// when it opens one can write at once; when it closes the menu has the keys again
	{
		const vgui::VPANEL console = Console( true );
		if ( ( console != 0 ) == m_console )
			return;
		m_console = console != 0;
		if ( !m_console )
		{
			TakeKeyboard();
			return;
		}
		vgui::ipanel()->MoveToFront( console );
		if ( const vgui::VPANEL entry = Find( console, "ConsoleEntry" ) )
			vgui::ipanel()->RequestFocus( entry );
	}
	virtual void OnThink();
	virtual void Paint();
	virtual void OnCursorMoved( int x, int y ) { GM_MenuMouse( (int)floor( ( x - m_x ) / m_across ), (int)floor( ( y - m_y ) / m_scale ) ); }
	virtual void OnMousePressed( vgui::MouseCode code )
	{
		if ( GM_MenuWantsKey() )							// Controls: this is the key
		{
			TakeKey( code );
			return;
		}
		if ( code != MOUSE_LEFT )
			return;
		TakeKeyboard( true );
		vgui::input()->SetMouseCapture( GetVPanel() );
		GM_MenuButton( true );
	}
	virtual void OnMouseReleased( vgui::MouseCode code )
	{
		if ( code != MOUSE_LEFT )
			return;
		vgui::input()->SetMouseCapture( NULL );
		GM_MenuButton( false );
	}
	virtual void OnMouseDoublePressed( vgui::MouseCode code )
	{
		if ( GM_MenuWantsKey() )
		{
			TakeKey( code );
			return;
		}
		if ( code != MOUSE_LEFT )
			return;
		vgui::input()->SetMouseCapture( GetVPanel() );
		GM_MenuDoubleClick();
	}
	virtual void OnMouseWheeled( int delta )
	{
		if ( GM_MenuWantsKey() )
			GM_MenuTakeKey( delta > 0 ? "MWHEELUP" : "MWHEELDOWN" );
		else
			GM_MenuWheel( delta * 3 );
	}
	virtual void OnCursorExited() { GM_MenuMouse( -1, -1 ); }
	static void TakeKey( ButtonCode_t code )
	{
		const char *name = inputsystem->ButtonCodeToString( code );
		GM_MenuTakeKey( code == KEY_ESCAPE || !name ? NULL : Name( name, false ) );
	}
	virtual void OnKeyTyped( wchar_t letter )
	{
		if ( letter >= 32 && letter < 256 && letter != 127 )
			GM_MenuLetter( (char)letter );
	}
	virtual void OnKeyCodeTyped( vgui::KeyCode code )		// also again and again while the key is held
	{
		static const struct { vgui::KeyCode code; GmMenuKey key; } keys[] = { { KEY_UP, GM_KEY_UP }, { KEY_DOWN, GM_KEY_DOWN }, { KEY_LEFT, GM_KEY_LEFT },
			{ KEY_RIGHT, GM_KEY_RIGHT }, { KEY_DELETE, GM_KEY_DELETE }, { KEY_BACKSPACE, GM_KEY_BACKSPACE } };
		if ( m_taken )										// its press was the key for a command
			return;
		for ( int i = 0; i < ARRAYSIZE( keys ); i++ )
			if ( keys[i].code == code )
				GM_MenuKey( keys[i].key );
	}
	virtual void OnKeyCodePressed( vgui::KeyCode code )
	{
		m_taken = GM_MenuWantsKey();
		if ( m_taken )
		{
			TakeKey( code );
			return;
		}
		if ( ( code == KEY_ENTER || code == KEY_PAD_ENTER ) && !GM_MenuInFilm() )
		{
			GM_MenuKey( GM_KEY_ENTER );
			m_taken = true;
			return;
		}
		if ( code == KEY_ESCAPE || ( GM_MenuInFilm() && ( code == KEY_SPACE || code == KEY_ENTER ) ) )
			GM_MenuEscape();
		else
			BaseClass::OnKeyCodePressed( code );
	}

private:
	CGmMenuKeys *m_keys;
	int m_texture;
	bool m_started, m_ingame, m_closed, m_taken, m_console;
	float m_scale, m_across;							// of the picture, down and across
	int m_wide, m_x, m_y;
};

void CGmMenuPanel::OnThink()							// only while the menu is there
{
	int wide, tall, w, h;
	engine->GetScreenSize( wide, tall );
	if ( wide <= 0 || tall <= 0 )						// full screen and switched away from: there is no screen
		return;
	GetSize( w, h );
	if ( w != wide || h != tall )
		SetBounds( 0, 0, wide, tall );
	// A picture of the shape of the screen, but not narrower than the original's. Source wants a multiple of 4.
	const int shape = clamp( ( GM_MENU_TALL * wide / tall + 2 ) & ~3, (int)GM_MENU_WIDE, (int)GM_MENU_WIDEST );
	if ( GM_MenuSize( shape ) || m_wide != shape )
	{
		m_wide = shape;
		if ( m_texture >= 0 )
			GM_HudFreeTexture( m_texture );
		m_texture = -1;
	}
	m_scale = MIN( wide / (float)m_wide, tall / (float)GM_MENU_TALL );
	m_across = shape > GM_MENU_WIDE && shape < GM_MENU_WIDEST ? wide / (float)m_wide : m_scale;
	m_x = (int)( ( wide - m_wide * m_across ) / 2 );
	m_y = (int)( ( tall - GM_MENU_TALL * m_scale ) / 2 );

	if ( !m_started )									// with -console Source opens it at once; the original only had the button for it
	{
		engine->ClientCmd_Unrestricted( "hideconsole\n" );
		TakeKeyboard();
		const ICommandLine *line = CommandLine();		// 0041738E: not when a map was asked for
		if ( !line->FindParm( "-novid" ) && !line->FindParm( "-nosierra" ) && !line->FindParm( "+map" ) && !line->FindParm( "+load" ) )
			GM_MenuFilms();
	}
	m_started = true;
	// Source's own menu is still there behind this one, and as a window of its own it would get every key
	for ( int i = 0; i < vgui::surface()->GetPopupCount(); i++ )
	{
		const vgui::VPANEL popup = vgui::surface()->GetPopup( i );
		if ( vgui::ipanel()->IsKeyBoardInputEnabled( popup ) && !Q_strcmp( vgui::ipanel()->GetName( popup ), "GameMenu" ) )
		{
			vgui::ipanel()->SetKeyBoardInputEnabled( popup, false );
			TakeKeyboard();
		}
	}
	SaveSettings();
	WatchConsole();
	const bool ingame = InGame();
	if ( ingame != m_ingame || m_closed )				// opened again: the first page
	{
		GM_MenuShow( GM_PAGE_MAIN );
		TakeKeyboard();
	}
	m_ingame = ingame;
	if ( !ingame && !engine->IsDrawingLoadingImage() )
		GM_ForgetPicture();
	m_closed = false;
	if ( !GM_MenuFrame( Plat_FloatTime() ) && m_texture >= 0 )
		return;
	static unsigned char rgba[GM_MENU_WIDEST * GM_MENU_TALL * 4];
	const unsigned char *p = GM_MenuPicture();
	for ( int i = 0; i < m_wide * GM_MENU_TALL * 4; i += 4 )
	{
		rgba[i] = p[i + 2];
		rgba[i + 1] = p[i + 1];
		rgba[i + 2] = p[i];
		rgba[i + 3] = 255;
	}
	if ( m_texture < 0 )
		m_texture = GM_HudMakeTexture( rgba, m_wide, GM_MENU_TALL, true );
	else
		GM_HudChangeTexture( m_texture, rgba );
}

void CGmMenuPanel::Paint()
{
	int wide, tall;
	GetSize( wide, tall );
	if ( GM_PaintLoading( wide, tall ) )
		return;
	vgui::surface()->DrawSetColor( 0, 0, 0, 255 );
	vgui::surface()->DrawFilledRect( 0, 0, wide, tall );
	if ( m_texture < 0 )
		return;
	const GmQuad quad = { (float)m_x, (float)m_y, m_x + m_wide * m_across, m_y + GM_MENU_TALL * m_scale, 0, 0, 1, 1, { 255, 255, 255, 255 } };
	GM_HudDrawScreen( m_texture, quad, wide, tall );
}

static CGmMenuPanel *s_menupanel;

// For tests without a mouse: a click at a place of the 640 x 480 picture
CON_COMMAND_F( gunman_menu, "Gunman: clicks in the main menu: <x> <y>", FCVAR_CLIENTDLL | FCVAR_DONTRECORD )
{
	if ( s_menupanel )
		s_menupanel->TakeKeyboard( true );					// as a real click does
	GM_MenuMouse( atoi( args[1] ) + GM_MenuLeft(), atoi( args[2] ) );
	GM_MenuFrame( Plat_FloatTime() );
	GM_MenuButton( true );
	GM_MenuButton( false );
}

// Bug 23: the engine closes the sound device first and the client DLL later, and Source's film player still uses the device then.
// So a film ends as soon as the game is asked to quit: by the command, or by the button of the window.
void GM_CloseFilms();										// vgui_video.cpp, with the changes in tools/build/build_game.ps1
static ConCommand *s_quits[2];
static ConCommand *s_oldquits[2];
static void Quit( const CCommand &args )
{
	const int which = Q_stricmp( args[0], "exit" ) ? 0 : 1;
	if ( args.ArgC() < 2 )								// "quit prompt" only asks
		GM_CloseFilms();
	if ( s_oldquits[which] )
		s_oldquits[which]->Dispatch( args );
}
// The window belongs to the engine, which also changes it: so nothing of it is replaced, Windows only shows us its messages first
static HHOOK s_hook;
static LRESULT CALLBACK WindowHook( int code, WPARAM w, LPARAM l )
{
	if ( code == HC_ACTION && ( (const CWPSTRUCT *)l )->message == WM_CLOSE )
	{
		char name[32] = "";
		GetClassNameA( ( (const CWPSTRUCT *)l )->hwnd, name, sizeof( name ) );
		if ( !Q_strcmp( name, "Valve001" ) )
			GM_CloseFilms();
	}
	return CallNextHookEx( s_hook, code, w, l );
}
static void WatchQuit()
{
	static const char *const names[] = { "quit", "exit" };
	for ( int i = 0; i < 2; i++ )
	{
		s_oldquits[i] = cvar->FindCommand( names[i] );
		if ( !s_oldquits[i] )
			continue;
		cvar->UnregisterConCommand( s_oldquits[i] );
		s_quits[i] = new ConCommand( names[i], Quit, s_oldquits[i]->GetHelpText() );
	}
	s_hook = SetWindowsHookEx( WH_CALLWNDPROC, WindowHook, NULL, GetCurrentThreadId() );
}
static void UnwatchQuit()
{
	for ( int i = 0; i < 2; i++ )
	{
		if ( !s_quits[i] )
			continue;
		cvar->UnregisterConCommand( s_quits[i] );
		cvar->RegisterConCommand( s_oldquits[i] );
		s_quits[i] = NULL;
	}
	if ( s_hook )
		UnhookWindowsHookEx( s_hook );
	s_hook = NULL;
}

class CGmMenu : public CAutoGameSystemPerFrame
{
public:
	CGmMenu() : CAutoGameSystemPerFrame( "GunmanMenu" ), m_panel( NULL ) {}
	virtual void PostInit()
	{
		WatchQuit();
		const CreateInterfaceFn factory = Sys_GetFactory( "GameUI.dll" );
		s_gameui = factory ? (IGameUI *)factory( GAMEUI_INTERFACE_VERSION, NULL ) : NULL;
		if ( !s_gameui || CommandLine()->FindParm( "-sourcemenu" ) || !GM_LaunchChoice( "menu", 1 ) )
			return;
		const char *mod = engine->GetGameDirectory();
		Q_snprintf( s_original, sizeof( s_original ), "%s/original", mod );
		char found[MAX_PATH];
		if ( !filesystem->IsDirectory( s_original ) && filesystem->RelativePathToFullPath( "original/gfx.wad", "GAME", found, sizeof( found ) ) )
		{
			Q_strncpy( s_original, found, sizeof( s_original ) );	// the native port has it from the folder of the normal one: gm_hud.cpp
			Q_StripFilename( s_original );
			Q_FixSlashes( s_original, '/' );
		}
		Q_snprintf( s_saves, sizeof( s_saves ), "%s/save", mod );
		Q_snprintf( s_readme, sizeof( s_readme ), "%s/original/readme.txt", mod );
		const GmMenuHost host = { s_original, s_saves, s_readme, CommandLine()->FindParm( "-console" ) != 0,
			filesystem->FileExists( "media/rewolf.bik", "MOD" ), InGame, Sound, Command, Resume, Minimize, KeyFor, Film, Volume,
			Setting, Set, Bindings, Bind, Mode, GetMode, SetMode };
		if ( !GM_MenuStart( host ) )
		{
			Warning( "Gunman: no main menu, the pictures in %s/gfx/shell are missing\n", s_original );
			return;
		}
		m_panel = s_menupanel = new CGmMenuPanel;
		s_gameui->SetMainMenuOverride( m_panel->GetVPanel() );
	}
	virtual void Update( float )						// only in a game
	{
		SaveSettings();
		if ( m_panel && !enginevgui->IsGameUIVisible() )
			m_panel->Closed();
	}
	virtual void Shutdown()
	{
		CopyScreenSettings();
		UnwatchQuit();
		if ( m_panel )
			s_gameui->SetMainMenuOverride( NULL );
		delete m_panel;
		m_panel = s_menupanel = NULL;
		GM_MenuStop();
	}

private:
	CGmMenuPanel *m_panel;
};
static CGmMenu s_menu;
