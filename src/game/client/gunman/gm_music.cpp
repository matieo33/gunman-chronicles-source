// The music of the CD. In the original the launcher plays it, not the engine: gunman.exe 004038C0 to 00404260 gives the "cd"
// commands of the engine to Windows' own player (MCI, "cdaudio"). So the music does not stop between two maps. This does the
// same with a file for each track: media/Track 2.mp3 and so on in the mod (tools/convert/copy_data.py).
#include "cbase.h"
#include "cdll_int.h"
#include "ienginevgui.h"
#include "igamesystem.h"
#include "filesystem.h"
#include "tier0/icommandline.h"

#define WIN32_LEAN_AND_MEAN
#undef PlaySound
#include <windows.h>
#include <mmsystem.h>
#undef PlaySound
#pragma comment( lib, "winmm.lib" )

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static int s_track;							// 4D4568, 0: no file is open
static bool s_playing, s_paused, s_looping;	// 4D45F4, 4D45F8, 4D4604
static bool s_enabled = true;				// 4D4600
static bool s_away;							// 4D4608: paused because the player is in the menu or in another program
static int s_volume = -1;
static UINT_PTR s_timer;
static ConVar bgmvolume( "bgmvolume", "1", FCVAR_CLIENTDLL | FCVAR_ARCHIVE, "Gunman: 0: no music. The page Audio of the menu sets it" );

static bool Mci( const char *command, char *answer = NULL, int size = 0 )
{
	const MCIERROR error = mciSendStringA( command, answer, size, NULL );
	if ( !error )
		return true;
	char text[256] = "";
	mciGetErrorStringA( error, text, sizeof( text ) );
	DevMsg( "Gunman: music: %s: %s\n", command, text );
	return false;
}

static void Volume()						// the original leaves it to Windows' mixer; here Source's setting for music does it
{
	static ConVarRef music( "snd_musicvolume" );
	const int volume = music.IsValid() ? (int)( clamp( music.GetFloat(), 0.0f, 1.0f ) * 1000 ) : 1000;
	if ( s_track && volume != s_volume && Mci( VarArgs( "setaudio gunman_music volume to %d", volume ) ) )
		s_volume = volume;
}

static void Stop()							// 00403AA0
{
	if ( s_track )
		Mci( "close gunman_music" );
	s_track = 0;
	s_playing = s_paused = false;
}

static void Play( int track, bool loop )	// 004038C0
{
	if ( !s_enabled )
		return;
	char name[MAX_PATH], full[MAX_PATH];
	Q_snprintf( name, sizeof( name ), "media/Track %d.mp3", track );
	if ( track < 1 || !filesystem->RelativePathToFullPath( name, "MOD", full, sizeof( full ) ) || !filesystem->FileExists( name, "MOD" ) )
	{
		DevMsg( "Gunman: no music, %s is missing\n", name );
		return;
	}
	if ( s_playing && track == s_track )	// goes on, and does not begin to loop or stop looping
		return;
	Stop();
	if ( !Mci( VarArgs( "open \"%s\" type mpegvideo alias gunman_music", full ) ) )
		return;
	s_track = track;
	s_volume = -1;
	Volume();
	if ( !Mci( "play gunman_music" ) )
	{
		Stop();
		return;
	}
	s_looping = loop;
	s_playing = true;
}

static void Pause()							// 00403B00
{
	if ( !s_enabled || !s_playing )
		return;
	Mci( "pause gunman_music" );
	s_paused = s_playing;
	s_playing = false;
}

static void Resume()						// 00403B80
{
	if ( !s_enabled || !s_paused )
		return;
	if ( Mci( "resume gunman_music" ) )
		s_playing = true;					// sic: s_paused stays
}

// The launcher pauses the music when it shows its menu (00461527) and when another program is in front (00412F8C).
static void CALLBACK Tick( HWND, UINT, UINT_PTR, DWORD )
{
	const bool playing = engine->IsDrawingLoadingImage() || ( engine->IsInGame() && !enginevgui->IsGameUIVisible() );
	const bool away = !playing || !engine->IsActiveApp() || bgmvolume.GetFloat() <= 0;
	if ( away && !s_away && s_playing )
	{
		s_away = true;
		Pause();
	}
	else if ( !away && s_away )
	{
		s_away = false;
		Resume();
	}
	if ( !s_playing )
		return;
	Volume();
	char mode[32] = "";
	if ( Mci( "status gunman_music mode", mode, sizeof( mode ) ) && !Q_stricmp( mode, "stopped" ) )		// 00403FD0
	{
		const int track = s_track;
		Stop();
		if ( s_looping )
			Play( track, true );
	}
}

static void Command( const CCommand &args )	// 00403CE0
{
	const char *what = args[1];
	if ( !Q_stricmp( what, "on" ) )
		s_enabled = true;
	else if ( !Q_stricmp( what, "off" ) )
	{
		Stop();
		s_enabled = false;
	}
	else if ( !Q_stricmp( what, "play" ) || !Q_stricmp( what, "loop" ) )
		Play( atoi( args[2] ), !Q_stricmp( what, "loop" ) );
	else if ( !Q_stricmp( what, "stop" ) )
		Stop();
	else if ( !Q_stricmp( what, "pause" ) )
		Pause();
	else if ( !Q_stricmp( what, "resume" ) )
		Resume();
	else if ( !Q_stricmp( what, "info" ) )
	{
		if ( s_playing )
			Msg( "Currently %s track %u\n", s_looping ? "looping" : "playing", s_track );
		else if ( s_paused )
			Msg( "Paused %s track %u\n", s_looping ? "looping" : "playing", s_track );
	}
}

class CGmMusic : public CAutoGameSystem
{
public:
	CGmMusic() : CAutoGameSystem( "GunmanMusic" ) {}
	virtual bool Init()
	{
		if ( CommandLine()->FindParm( "-nocdaudio" ) )
			s_enabled = false;
		static ConCommand s_command( "cd", Command, "Gunman: the music", FCVAR_SERVER_CAN_EXECUTE );
		s_timer = SetTimer( NULL, 0, 100, Tick );		// also runs in the menu, where Source calls no game system
		return true;
	}
	virtual void Shutdown()
	{
		KillTimer( NULL, s_timer );
		Stop();
	}
};
static CGmMusic s_music;
