// Shows the original's main menu (goldsrc/gm_menu.h) in the place of Source's. GameUI.dll has a function for that:
// SetMainMenuOverride. The settings stay Source's own dialog, because they are the settings of another engine.
#include "cbase.h"
#include "gm_hud.h"
#include "goldsrc/gm_menu.h"
#include "igamesystem.h"
#include "filesystem.h"
#include "ienginevgui.h"
#include "GameUI/IGameUI.h"
#include "tier0/icommandline.h"
#include "vgui_video.h"
#include "vgui/IInput.h"
#include "vgui/ISurface.h"
#include "vgui_controls/Panel.h"

#define WIN32_LEAN_AND_MEAN
#undef PlaySound
#include <windows.h>
#undef PlaySound

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static IGameUI *s_gameui;
static char s_original[MAX_PATH], s_saves[MAX_PATH], s_readme[MAX_PATH];

static bool InGame() { return engine->IsInGame() && !engine->IsLevelMainMenuBackground(); }
static void Sound( const char *name ) { vgui::surface()->PlaySound( VarArgs( "media/%s.wav", name ) ); }
static void Command( const char *line ) { engine->ClientCmd_Unrestricted( VarArgs( "%s\n", line ) ); }
static void Resume() { engine->ClientCmd_Unrestricted( "gameui_hide\n" ); }
static void Options() { s_gameui->SendMainMenuCommand( "OpenOptionsDialog" ); }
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

class CGmMenuPanel : public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CGmMenuPanel, vgui::Panel );
public:
	CGmMenuPanel() : BaseClass( NULL, "GunmanMenu" ), m_texture( -1 ), m_started( false ), m_ingame( false ), m_closed( true ), m_scale( 1 ), m_across( 1 ), m_wide( GM_MENU_WIDE ), m_x( 0 ), m_y( 0 )
	{
		SetPaintBackgroundEnabled( false );
		SetMouseInputEnabled( true );
		SetKeyBoardInputEnabled( true );
		SetVisible( true );
	}
	void Closed() { m_closed = true; }
	virtual void OnThink();
	virtual void Paint();
	virtual void OnCursorMoved( int x, int y ) { GM_MenuMouse( (int)floor( ( x - m_x ) / m_across ), (int)floor( ( y - m_y ) / m_scale ) ); }
	virtual void OnMousePressed( vgui::MouseCode code )
	{
		if ( code != MOUSE_LEFT )
			return;
		RequestFocus();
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
		if ( code != MOUSE_LEFT )
			return;
		vgui::input()->SetMouseCapture( GetVPanel() );
		GM_MenuDoubleClick();
	}
	virtual void OnMouseWheeled( int delta ) { GM_MenuWheel( delta * 3 ); }
	virtual void OnCursorExited() { GM_MenuMouse( -1, -1 ); }
	virtual void OnKeyCodePressed( vgui::KeyCode code )
	{
		if ( code == KEY_ESCAPE || ( GM_MenuInFilm() && ( code == KEY_SPACE || code == KEY_ENTER ) ) )
			GM_MenuEscape();
		else
			BaseClass::OnKeyCodePressed( code );
	}

private:
	int m_texture;
	bool m_started, m_ingame, m_closed;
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
		RequestFocus();
		const ICommandLine *line = CommandLine();		// 0041738E: not when a map was asked for
		if ( !line->FindParm( "-novid" ) && !line->FindParm( "-nosierra" ) && !line->FindParm( "+map" ) && !line->FindParm( "+load" ) )
			GM_MenuFilms();
	}
	m_started = true;
	const bool ingame = InGame();
	if ( ingame != m_ingame || m_closed )				// opened again: the first page
		GM_MenuShow( GM_PAGE_MAIN );
	m_ingame = ingame;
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
	vgui::surface()->DrawSetColor( 0, 0, 0, 255 );
	vgui::surface()->DrawFilledRect( 0, 0, wide, tall );
	if ( m_texture < 0 )
		return;
	const GmQuad quad = { (float)m_x, (float)m_y, m_x + m_wide * m_across, m_y + GM_MENU_TALL * m_scale, 0, 0, 1, 1, { 255, 255, 255, 255 } };
	GM_HudDrawScreen( m_texture, quad, wide, tall );
}

// For tests without a mouse: a click at a place of the 640 x 480 picture
CON_COMMAND_F( gunman_menu, "Gunman: clicks in the main menu: <x> <y>", FCVAR_CLIENTDLL | FCVAR_DONTRECORD )
{
	GM_MenuMouse( atoi( args[1] ) + GM_MenuLeft(), atoi( args[2] ) );
	GM_MenuFrame( Plat_FloatTime() );
	GM_MenuButton( true );
	GM_MenuButton( false );
}

class CGmMenu : public CAutoGameSystemPerFrame
{
public:
	CGmMenu() : CAutoGameSystemPerFrame( "GunmanMenu" ), m_panel( NULL ) {}
	virtual void PostInit()
	{
		const CreateInterfaceFn factory = Sys_GetFactory( "GameUI.dll" );
		s_gameui = factory ? (IGameUI *)factory( GAMEUI_INTERFACE_VERSION, NULL ) : NULL;
		if ( !s_gameui || CommandLine()->FindParm( "-sourcemenu" ) )
			return;
		const char *mod = engine->GetGameDirectory();
		Q_snprintf( s_original, sizeof( s_original ), "%s/original", mod );
		Q_snprintf( s_saves, sizeof( s_saves ), "%s/save", mod );
		Q_snprintf( s_readme, sizeof( s_readme ), "%s/original/readme.txt", mod );
		const GmMenuHost host = { s_original, s_saves, s_readme, CommandLine()->FindParm( "-console" ) != 0,
			filesystem->FileExists( "media/rewolf.bik", "MOD" ), InGame, Sound, Command, Resume, Options, Minimize, KeyFor, Film, Volume };
		if ( !GM_MenuStart( host ) )
		{
			Warning( "Gunman: no main menu, the pictures in %s/gfx/shell are missing\n", s_original );
			return;
		}
		m_panel = new CGmMenuPanel;
		s_gameui->SetMainMenuOverride( m_panel->GetVPanel() );
	}
	virtual void Update( float )						// only in a game
	{
		if ( m_panel && !enginevgui->IsGameUIVisible() )
			m_panel->Closed();
	}
	virtual void Shutdown()
	{
		if ( m_panel )
			s_gameui->SetMainMenuOverride( NULL );
		delete m_panel;
		m_panel = NULL;
		GM_MenuStop();
	}

private:
	CGmMenuPanel *m_panel;
};
static CGmMenu s_menu;
