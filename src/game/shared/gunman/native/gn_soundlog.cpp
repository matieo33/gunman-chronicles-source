// With gunman_sounds 1 (or -gunman_sounds on the command line) the console lists every sound that either port plays. What is heard of it: gn_listen.cpp.
#include "cbase.h"
#include "engine/IEngineSound.h"
#include "igamesystem.h"
#include "tier0/icommandline.h"
#include "utldict.h"
#include "gn_native.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#ifdef CLIENT_DLL
#define SIDE "client"
#else
#define SIDE "server"
#endif

#ifndef CLIENT_DLL
static CUtlDict<float, int> s_asked;							// the attenuation each file was last played with

static const char *Plain( const char *file )					// without the letters that tell the engine how to play it
{
	while ( *file && strchr( "*#@><^)}$?", *file ) )
		file++;
	return file;
}

extern "C" __declspec( dllexport ) float GN_SoundAttenuation( const char *file, int )	// for gn_listen.cpp. Below 0: not known
{
	const int known = s_asked.Find( Plain( file ) );
	return known == s_asked.InvalidIndex() ? -1 : s_asked[known];
}
#endif

void GN_LogSound( const char *sample, int entity, int channel, float volume, int level, int flags, int pitch, const Vector *at )
{
	static const bool always = CommandLine()->FindParm( "-gunman_sounds" ) != 0;
	static ConVarRef logs( "gunman_sounds", true );				// of the client
	if ( !sample )
		return;
#ifndef CLIENT_DLL
	if ( !( flags & ( SND_STOP | SND_CHANGE_VOL | SND_CHANGE_PITCH ) ) )
	{
		const float attenuation = level ? SNDLVL_TO_ATTN( level ) : 0;
		const int known = s_asked.Find( Plain( sample ) );
		if ( known != s_asked.InvalidIndex() )
			s_asked[known] = attenuation;
		else
			s_asked.Insert( Plain( sample ), attenuation );
	}
#endif
	if ( !always && ( !logs.IsValid() || !logs.GetBool() ) )
		return;
	Vector from = vec3_origin;
	const char *who = "-";
	if ( CBaseEntity *owner = entity >= 0 ? CBaseEntity::Instance( entity ) : NULL )
	{
		who = owner->GetClassname();
		from = owner->WorldSpaceCenter();
	}
	if ( at )
		from = *at;
	Msg( "HEAR %s %.3f %s ch%d v%.2f a%.2f f%d p%d %s at %.0f %.0f %.0f\n", SIDE, gpGlobals->curtime, sample, channel, volume, level ? SNDLVL_TO_ATTN( level ) : 0, flags, pitch, who,
		from.x, from.y, from.z );
}

class CGnSoundLog : public CAutoGameSystem, public IEngineSound
{
public:
	virtual bool Init()
	{
		m_real = enginesound;
		enginesound = this;
		return true;
	}
	virtual void Shutdown()
	{
		if ( enginesound == this )
			enginesound = m_real;
	}

	virtual void EmitSound( IRecipientFilter &filter, int entity, int channel, const char *sample, float volume, float attenuation, int flags, int pitch, int dsp,
		const Vector *at, const Vector *way, CUtlVector<Vector> *more, bool update, float time, int speaker )
	{
		GN_LogSound( sample, entity, channel, volume, ATTN_TO_SNDLVL( attenuation ), flags, pitch, at );
		m_real->EmitSound( filter, entity, channel, sample, volume, attenuation, flags, pitch, dsp, at, way, more, update, time, speaker );
	}
	virtual void EmitSound( IRecipientFilter &filter, int entity, int channel, const char *sample, float volume, soundlevel_t level, int flags, int pitch, int dsp,
		const Vector *at, const Vector *way, CUtlVector<Vector> *more, bool update, float time, int speaker )
	{
		GN_LogSound( sample, entity, channel, volume, level, flags, pitch, at );
		m_real->EmitSound( filter, entity, channel, sample, volume, level, flags, pitch, dsp, at, way, more, update, time, speaker );
	}
	virtual void EmitSentenceByIndex( IRecipientFilter &filter, int entity, int channel, int index, float volume, soundlevel_t level, int flags, int pitch, int dsp,
		const Vector *at, const Vector *way, CUtlVector<Vector> *more, bool update, float time, int speaker )
	{
		if ( index < 0 )										// a group whose first number is 1 has no 0: silence in the original (SENTENCEG_PlayRndSz)
			return;
#ifndef CLIENT_DLL
		GN_LogSound( UTIL_VarArgs( "!%s", engine->SentenceNameFromIndex( index ) ), entity, channel, volume, level, flags, pitch, at );
#endif
		m_real->EmitSentenceByIndex( filter, entity, channel, index, volume, level, flags, pitch, dsp, at, way, more, update, time, speaker );
	}
	virtual void EmitAmbientSound( const char *sample, float volume, int pitch, int flags, float time )
	{
		GN_LogSound( sample, -1, CHAN_STATIC, volume, 0, flags, pitch, NULL );
		m_real->EmitAmbientSound( sample, volume, pitch, flags, time );
	}
	virtual void StopSound( int entity, int channel, const char *sample )
	{
		GN_LogSound( sample, entity, channel, 0, 0, SND_STOP, 0, NULL );
		m_real->StopSound( entity, channel, sample );
	}

	virtual bool PrecacheSound( const char *sample, bool preload, bool ui ) { return m_real->PrecacheSound( sample, preload, ui ); }
	virtual bool IsSoundPrecached( const char *sample ) { return m_real->IsSoundPrecached( sample ); }
	virtual void PrefetchSound( const char *sample ) { m_real->PrefetchSound( sample ); }
	virtual float GetSoundDuration( const char *sample ) { return m_real->GetSoundDuration( sample ); }
	virtual void StopAllSounds( bool clear ) { m_real->StopAllSounds( clear ); }
	virtual void SetRoomType( IRecipientFilter &filter, int room )
	{
		static ConVarRef logs( "gunman_sounds", true );
		if ( logs.IsValid() && logs.GetBool() )
			Msg( "HEAR %s %.3f echo %d\n", SIDE, gpGlobals->curtime, room );
		m_real->SetRoomType( filter, room );
	}
	virtual void SetPlayerDSP( IRecipientFilter &filter, int dsp, bool fast ) { m_real->SetPlayerDSP( filter, dsp, fast ); }
	virtual float GetDistGainFromSoundLevel( soundlevel_t level, float distance ) { return m_real->GetDistGainFromSoundLevel( level, distance ); }
	virtual int GetGuidForLastSoundEmitted() { return m_real->GetGuidForLastSoundEmitted(); }
	virtual bool IsSoundStillPlaying( int guid ) { return m_real->IsSoundStillPlaying( guid ); }
	virtual void StopSoundByGuid( int guid ) { m_real->StopSoundByGuid( guid ); }
	virtual void SetVolumeByGuid( int guid, float volume ) { m_real->SetVolumeByGuid( guid, volume ); }
	virtual void GetActiveSounds( CUtlVector<SndInfo_t> &list ) { m_real->GetActiveSounds( list ); }
	virtual void PrecacheSentenceGroup( const char *group ) { m_real->PrecacheSentenceGroup( group ); }
	virtual void NotifyBeginMoviePlayback() { m_real->NotifyBeginMoviePlayback(); }
	virtual void NotifyEndMoviePlayback() { m_real->NotifyEndMoviePlayback(); }

private:
	IEngineSound *m_real;
};
static CGnSoundLog s_log;
