// The original's loading screen. While a level changes, the last picture of the game stays and "LOADING" stands in its middle
// (SCR_BeginLoadingPlaque, hw.dll 10034F70, 10034BC0: LAMBDA of gfx.wad, not scaled). When there is no such picture yet, the
// picture LOADING640 of cached.wad fills the screen (10025CF0). GameUI.dll has a function for a panel behind its own window
// with the bar: SetLoadingBackgroundDialog. That window is moved out of sight.
#include "cbase.h"
#include "gm_hud.h"
#include "gm_launch.h"
#include "igamesystem.h"
#include "filesystem.h"
#include "ienginevgui.h"
#include "GameUI/IGameUI.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/itexture.h"
#include "rendertexture.h"
#include "tier0/icommandline.h"
#include "tier1/KeyValues.h"
#include "vgui/IPanel.h"
#include "vgui/ISurface.h"
#include "vgui_controls/Panel.h"

#define WIN32_LEAN_AND_MEAN
#undef PlaySound
#include <windows.h>
#undef PlaySound
#undef GetClassName

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

int GM_LaunchChoice( const char *name, int otherwise )
{
	char file[MAX_PATH];
	Q_snprintf( file, sizeof( file ), "%s/launch.ini", engine->GetGameDirectory() );
	Q_FixSlashes( file );
	return GetPrivateProfileIntA( "launch", name, otherwise, file );
}

// Steam's library starts the game itself, with -steam, not Gunman.exe. So that the launcher is not skipped, the game then opens
// it and ends. What else stood on the command line (Steam's launch options) goes along, and comes back without -steam.
class CGmFromSteam : public CAutoGameSystem
{
public:
	virtual bool Init()
	{
		bool steam = false, value = false;
		char rest[1024] = "";
		const char *p = GetCommandLineA();
		for ( int i = 0; *p; i++ )
		{
			while ( *p == ' ' )
				p++;
			const char *start = p;
			for ( bool quoted = false; *p && ( quoted || *p != ' ' ); p++ )
				if ( *p == '"' )
					quoted = !quoted;
			char word[512];
			V_strncpy( word, start, MIN( (int)( p - start ) + 1, (int)sizeof( word ) ) );
			if ( !i || !word[0] || value )						// the program's own name, and the folder after -game
				value = false;
			else if ( !Q_stricmp( word, "-game" ) )
				value = true;
			else if ( !Q_stricmp( word, "-steam" ) )
				steam = true;
			else
			{
				V_strncat( rest, " ", sizeof( rest ) );
				V_strncat( rest, word, sizeof( rest ) );
			}
		}
		if ( !steam )
			return true;
		char program[MAX_PATH], line[MAX_PATH + 1100];
		Q_snprintf( program, sizeof( program ), "%s/Gunman.exe", engine->GetGameDirectory() );
		Q_FixSlashes( program );
		Q_snprintf( line, sizeof( line ), "\"%s\" -wait %u%s", program, (unsigned)GetCurrentProcessId(), rest );
		STARTUPINFOA info = { sizeof( info ) };
		PROCESS_INFORMATION process;
		if ( !CreateProcessA( program, line, NULL, NULL, FALSE, 0, NULL, NULL, &info, &process ) )
			return true;										// without the launcher the game just starts
		AllowSetForegroundWindow( process.dwProcessId );
		CloseHandle( process.hThread );
		CloseHandle( process.hProcess );
		// Ended on the spot: a proper end would write config.cfg and cfg/screen.txt from a game that has not read them yet
		TerminateProcess( GetCurrentProcess(), 0 );
		return true;
	}
};
static CGmFromSteam s_fromSteam;

struct GmPicture { int texture, wide, tall; };

// A picture of a WAD3 file: size, a byte for each point, the palette. 255 is see-through if "holes".
static GmPicture ReadPicture( const char *wad, const char *name, bool holes, bool smooth )
{
	GmPicture picture = { -1, 0, 0 };
	CUtlBuffer file;
	if ( !filesystem->ReadFile( wad, "MOD", file ) || file.TellPut() < 12 )
		return picture;
	const unsigned char *d = (const unsigned char *)file.Base();
	const unsigned size = file.TellPut(), count = *(unsigned *)( d + 4 ), list = *(unsigned *)( d + 8 );
	if ( V_memcmp( d, "WAD3", 4 ) || count > 65536 || list > size || ( size - list ) / 32 < count )
		return picture;
	for ( unsigned i = 0; i < count; i++ )
	{
		const unsigned char *entry = d + list + 32 * i;
		if ( Q_strnicmp( (const char *)entry + 16, name, 16 ) )
			continue;
		const unsigned at = *(unsigned *)entry;
		if ( at > size || size - at < 8 )
			return picture;
		const unsigned w = *(unsigned *)( d + at ), h = *(unsigned *)( d + at + 4 );
		if ( !w || !h || w > 2048 || h > 2048 || size - at < 8 + w * h + 2 + 768 )
			return picture;
		const unsigned char *p = d + at + 8, *colors = p + w * h + 2;
		CUtlVector<unsigned char> rgba;
		rgba.SetCount( w * h * 4 );
		for ( unsigned k = 0; k < w * h; k++ )
		{
			const bool hole = holes && p[k] == 255;
			for ( int c = 0; c < 3; c++ )
				rgba[k * 4 + c] = hole ? 0 : colors[p[k] * 3 + c];
			rgba[k * 4 + 3] = hole ? 0 : 255;
		}
		picture.texture = GM_HudMakeTexture( rgba.Base(), w, h, smooth );
		picture.wide = w;
		picture.tall = h;
		return picture;
	}
	return picture;
}

// For tests: Source cannot take a screenshot while it loads
static ConVar gunman_loadingshot( "gunman_loadingshot", "0", FCVAR_CLIENTDLL | FCVAR_DONTRECORD | FCVAR_HIDDEN, "Gunman: the next loading screens are saved as screenshots/loading<n>.tga" );
static void Shoot( int wide, int tall )
{
	const int number = gunman_loadingshot.GetInt();
	if ( !number )
		return;
	gunman_loadingshot.SetValue( number - 1 );
	CUtlBuffer file;
	unsigned char head[18] = { 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, (unsigned char)wide, (unsigned char)( wide >> 8 ), (unsigned char)tall, (unsigned char)( tall >> 8 ), 24, 32 };
	file.Put( head, sizeof( head ) );
	CUtlVector<unsigned char> pixels;
	pixels.SetCount( wide * tall * 3 );
	CMatRenderContextPtr context( materials );
	context->ReadPixels( 0, 0, wide, tall, pixels.Base(), IMAGE_FORMAT_BGR888 );
	file.Put( pixels.Base(), pixels.Count() );
	filesystem->WriteFile( VarArgs( "screenshots/loading%d.tga", number ), "MOD", file );
}

static bool s_on, s_kept;								// there is a last picture of the game

// After the world and the HUD are drawn, before Source's menu (viewrender.cpp)
void GM_KeepPicture()
{
	if ( !s_on || !engine->IsInGame() || engine->IsDrawingLoadingImage() || engine->IsLevelMainMenuBackground() )
		return;
	ITexture *full = GetFullFrameFrameBufferTexture( 0 );
	if ( !full )
		return;
	CMatRenderContextPtr context( materials );
	context->CopyRenderTargetToTextureEx( full, 0, NULL, NULL );
	s_kept = true;
}

class CGmLoadingPanel : public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CGmLoadingPanel, vgui::Panel );
public:
	CGmLoadingPanel() : BaseClass( NULL, "GunmanLoading" )
	{
		SetPaintBackgroundEnabled( false );
		SetMouseInputEnabled( false );
		SetKeyBoardInputEnabled( false );
		SetVisible( false );
		m_word = ReadPicture( "original/gfx.wad", "LAMBDA", true, false );
		m_first = ReadPicture( "original/cached.wad", "LOADING640", false, true );
		KeyValues *values = new KeyValues( "UnlitGeneric" );
		values->SetString( "$basetexture", "_rt_FullFrameFB" );
		values->SetInt( "$ignorez", 1 );
		values->SetInt( "$nofog", 1 );
		values->SetInt( "$gammacolorread", 1 );
		values->SetInt( "$linearwrite", 1 );
		m_last.Init( "__gunman_lastpicture", values );
		m_last->Refresh();
	}
	bool Ready() { return m_word.texture >= 0; }
	virtual void Paint();
	void Draw( int wide, int tall );
	bool Fills() { return s_kept || m_first.texture >= 0; }

private:
	GmPicture m_word, m_first;
	CMaterialReference m_last;
};

static CGmLoadingPanel *s_panel;								// GM_HudDrawShutdown frees its pictures

static void HideSources( vgui::VPANEL panel, int depth )
{
	for ( int i = 0; i < vgui::ipanel()->GetChildCount( panel ); i++ )
	{
		const vgui::VPANEL child = vgui::ipanel()->GetChild( panel, i );
		if ( Q_stristr( vgui::ipanel()->GetClassName( child ), "LoadingDialog" ) )
			vgui::ipanel()->SetPos( child, -8000, -8000 );		// it needs to stay visible, or GameUI thinks that it is over
		else if ( depth )
			HideSources( child, depth - 1 );
	}
}

void CGmLoadingPanel::Paint()
{
	int wide, tall;
	engine->GetScreenSize( wide, tall );
	int w, h;
	GetSize( w, h );
	if ( w != wide || h != tall )
		SetBounds( 0, 0, wide, tall );
	Draw( wide, tall );
}

// GameUI keeps the panel away when a game is started from the menu: then the menu draws this
bool GM_PaintLoading( int wide, int tall )
{
	if ( !s_panel || !engine->IsDrawingLoadingImage() )
		return false;
	s_panel->Draw( wide, tall );
	return true;
}
void GM_ForgetPicture() { s_kept = false; }

// The same when Source's menu is in use instead of ours: always there above it, but only draws while something loads
class CGmLoadingCover : public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CGmLoadingCover, vgui::Panel );
public:
	CGmLoadingCover() : BaseClass( NULL, "GunmanLoadingCover" )
	{
		SetParent( enginevgui->GetPanel( PANEL_GAMEUIDLL ) );
		SetPaintBackgroundEnabled( false );
		SetMouseInputEnabled( false );
		SetKeyBoardInputEnabled( false );
		SetZPos( 1000 );
		SetVisible( true );
		Fit();
	}
	virtual void Paint()
	{
		const bool fits = Fit();
		int wide, tall;
		GetSize( wide, tall );
		if ( !GM_PaintLoading( wide, tall ) && !engine->IsInGame() && !engine->IsDrawingLoadingImage() )
			GM_ForgetPicture();
		if ( !fits )
			Repaint();
	}

private:
	bool Fit()
	{
		int wide, tall, w, h;
		engine->GetScreenSize( wide, tall );
		GetSize( w, h );
		if ( w == wide && h == tall )
			return true;
		SetBounds( 0, 0, wide, tall );
		return false;
	}
};
static CGmLoadingCover *s_cover;

void CGmLoadingPanel::Draw( int wide, int tall )
{
	if ( engine->IsDrawingLoadingImage() )						// otherwise it says that something went wrong
		HideSources( enginevgui->GetPanel( PANEL_ROOT ), 4 );
	if ( !Fills() )
	{
		vgui::surface()->DrawSetColor( 0, 0, 0, 255 );
		vgui::surface()->DrawFilledRect( 0, 0, wide, tall );
	}
	const unsigned char white[4] = { 255, 255, 255, 255 };
	if ( !s_kept )
	{
		const GmQuad all = { 0, 0, (float)wide, (float)tall, 0, 0, 1, 1, { white[0], white[1], white[2], white[3] } };
		if ( m_first.texture >= 0 )
			GM_HudDrawScreen( m_first.texture, all, wide, tall );
		Shoot( wide, tall );
		return;
	}
	{
		CMatRenderContextPtr context( materials );
		context->DrawScreenSpaceRectangle( m_last, 0, 0, wide, tall, 0, 0, m_last->GetMappingWidth() - 1, m_last->GetMappingHeight() - 1,
			m_last->GetMappingWidth(), m_last->GetMappingHeight() );
	}
	const float x = (float)( wide / 2 - m_word.wide / 2 ), y = (float)( tall / 2 - m_word.tall / 2 );
	const GmQuad word = { x, y, x + m_word.wide, y + m_word.tall, 0, 0, 1, 1, { white[0], white[1], white[2], white[3] } };
	GM_HudDrawScreen( m_word.texture, word, wide, tall, true );
	Shoot( wide, tall );
}

class CGmLoading : public CAutoGameSystemPerFrame
{
public:
	CGmLoading() : CAutoGameSystemPerFrame( "GunmanLoading" ), m_gameui( NULL ) {}
	virtual void PostInit()
	{
		const CreateInterfaceFn factory = Sys_GetFactory( "GameUI.dll" );
		m_gameui = factory ? (IGameUI *)factory( GAMEUI_INTERFACE_VERSION, NULL ) : NULL;
		if ( !m_gameui || !GM_HasHud() || !GM_LaunchChoice( "loading", 1 ) )
			return;
		s_panel = new CGmLoadingPanel;
		if ( !s_panel->Ready() )
		{
			Warning( "Gunman: no loading screen, original/gfx.wad is missing\n" );
			delete s_panel;
			s_panel = NULL;
			return;
		}
		m_gameui->SetLoadingBackgroundDialog( s_panel->GetVPanel() );
		s_on = true;
		if ( CommandLine()->FindParm( "-sourcemenu" ) || !GM_LaunchChoice( "menu", 1 ) )
			s_cover = new CGmLoadingCover;
	}
	virtual void Shutdown()
	{
		if ( s_panel )
			m_gameui->SetLoadingBackgroundDialog( NULL );
		delete s_cover;
		s_cover = NULL;
		delete s_panel;
		s_panel = NULL;
		s_on = false;
	}

private:
	IGameUI *m_gameui;
};
static CGmLoading s_loading;
