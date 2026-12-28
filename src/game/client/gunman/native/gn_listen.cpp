// What the player hears in a native map: walls don't muffle, and the tools for finding out where the sound is wrong (docs/NATIVE_TRIAL.md, "Sound").
//   gunman_sounds 1	the console lists every sound: "HEAR server ..." when the game asks for it, "HEARD ..." when it is heard, and every change of the echo
//   gunman_sounds 2	the same, and the picture shows what is playing
//   gunman_sounds_now	lists what is playing
//   gunman_mark words	the same with the place, also into gunman_marks.txt in the game's folder
#include "cbase.h"
#include "engine/IEngineSound.h"
#include "engine/SndInfo.h"
#include "igamesystem.h"
#include "filesystem.h"
#include "view.h"
#include "gunman/native/gn_native.h"

#define WIN32_LEAN_AND_MEAN
#undef PlaySound
#include <windows.h>
#undef PlaySound

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar gunman_sounds( "gunman_sounds", "0", FCVAR_DONTRECORD, "Lists the sounds of the game. 1: in the console, 2: also in the picture" );

static float Attenuation( const char *file, int entity )		// what the game asked for; SndInfo_t does not say it. Below 0: not known
{
	typedef float ( *Function )( const char *file, int entity );
	static Function function;
	if ( !function )
	{
		HMODULE server = GetModuleHandleA( "server.dll" );
		function = server ? (Function)GetProcAddress( server, "GN_SoundAttenuation" ) : NULL;
	}
	return function ? function( file, entity ) : -1;
}

static void Describe( const SndInfo_t &sound, char *text, int size )
{
	char file[MAX_PATH] = "?";
	filesystem->String( sound.m_filenameHandle, file, sizeof( file ) );
	V_FixSlashes( file, '/' );
	C_BaseEntity *owner = sound.m_nSoundSource >= 0 ? ClientEntityList().GetBaseEntity( sound.m_nSoundSource ) : NULL;
	const Vector at = sound.m_pOrigin ? *sound.m_pOrigin : vec3_origin, ear = MainViewOrigin();
	const float distance = ( at - ear ).Length(), attenuation = Attenuation( file, sound.m_nSoundSource );
	char gains[96] = "how far it carries is not known";
	if ( attenuation >= 0 )
	{
		// The original's (hw.dll 10075FB0) falls in a straight line and ends at 1000 / attenuation. Source's never quite ends.
		const float original = clamp( 1 - distance * attenuation / 1000, 0.0f, 1.0f );
		const float here = attenuation ? enginesound->GetDistGainFromSoundLevel( ATTN_TO_SNDLVL( attenuation ), distance ) : 1;
		V_snprintf( gains, sizeof( gains ), "a%.2f, distance leaves %.0f%%, original %.0f%%", attenuation, here * 100, original * 100 );
	}
	trace_t tr;
	UTIL_TraceLine( ear, at, MASK_SOLID_BRUSHONLY, NULL, COLLISION_GROUP_NONE, &tr );
	V_snprintf( text, size, "%s ch%d v%.2f p%d %s #%d at %.0f %.0f %.0f, %.0f away%s, %s", file, sound.m_nChannel, sound.m_flVolume, sound.m_nPitch,
		owner ? owner->GetClassname() : "-", sound.m_nSoundSource, at.x, at.y, at.z, distance, tr.fraction < 1 ? ", behind a wall" : "", gains );
}

static int Room()
{
	static ConVarRef room( "room_type", true );
	return room.IsValid() ? room.GetInt() : -1;
}

static void List( const char *title, bool file )
{
	CUtlVector<SndInfo_t> sounds;
	enginesound->GetActiveSounds( sounds );
	FileHandle_t out = file ? filesystem->Open( "gunman_marks.txt", "a", "MOD" ) : FILESYSTEM_INVALID_HANDLE;
	const Vector at = MainViewOrigin();
	const QAngle angles = MainViewAngles();
	char line[1024];
	for ( int i = -1; i < sounds.Count(); i++ )
	{
		if ( i < 0 )
			V_snprintf( line, sizeof( line ), "%s: %s, time %.1f, eyes %.0f %.0f %.0f, look %.0f %.0f, echo %d, %d sounds", title, engine->GetLevelName(), gpGlobals->curtime,
				at.x, at.y, at.z, angles.x, angles.y, Room(), sounds.Count() );
		else
		{
			V_strcpy_safe( line, "  " );
			Describe( sounds[i], line + 2, sizeof( line ) - 2 );
		}
		Msg( "%s\n", line );
		if ( out )
			filesystem->FPrintf( out, "%s\n", line );
	}
	if ( out )
		filesystem->Close( out );
}

CON_COMMAND( gunman_sounds_now, "Lists the sounds that are playing" )
{
	if ( engine->IsInGame() )
		List( "NOW", false );
}

CON_COMMAND( gunman_mark, "Notes this place and what is playing, for a report about a wrong sound. Words after it are noted as well" )
{
	if ( !engine->IsInGame() )
		return;
	char title[256];
	V_snprintf( title, sizeof( title ), "MARK %s", args.ArgS() );
	List( title, true );
	engine->Con_NPrintf( 0, "Noted in gunman_marks.txt" );
}

class CGnListen : public CAutoGameSystemPerFrame
{
public:
	virtual void LevelInitPostEntity()
	{
		m_known.RemoveAll();
		m_room = -1;
	}
	virtual void Update( float )
	{
		if ( !engine->IsInGame() )
			return;
		// The original's engine doesn't look for walls between the ears and a sound (SND_Spatialize, hw.dll 10075FB0: the distance and the side
		// only). Source takes 2.7 dB off for each line of sight that is blocked. Other maps get its own value back.
		static ConVarRef muffled( "snd_obscured_gain_dB", true );
		if ( muffled.IsValid() )
		{
			if ( GN_Native() && muffled.GetFloat() != 0 )
				muffled.SetValue( 0.0f );
			else if ( !GN_Native() && m_native )
				muffled.SetValue( muffled.GetDefault() );
			m_native = GN_Native();
		}
		if ( !gunman_sounds.GetInt() )
			return;
		if ( m_room != Room() )
			Msg( "HEARD %.3f echo %d\n", gpGlobals->curtime, m_room = Room() );
		CUtlVector<SndInfo_t> sounds;
		enginesound->GetActiveSounds( sounds );
		CUtlVector<int> now;
		char text[768];
		int row = 0;
		for ( int i = 0; i < sounds.Count(); i++ )
		{
			const bool fresh = m_known.Find( sounds[i].m_nGuid ) < 0, shows = gunman_sounds.GetInt() > 1 && row < 30;
			now.AddToTail( sounds[i].m_nGuid );
			if ( !fresh && !shows )
				continue;
			Describe( sounds[i], text, sizeof( text ) );
			if ( fresh )
				Msg( "HEARD %.3f %s\n", gpGlobals->curtime, text );
			if ( shows )
				engine->Con_NPrintf( row++, "%s", text );
		}
		m_known.Swap( now );
	}

private:
	CUtlVector<int> m_known;
	int m_room;
	bool m_native;
};
static CGnListen s_listen;
