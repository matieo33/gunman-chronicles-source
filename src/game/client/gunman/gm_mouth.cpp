// The mouth of someone who speaks. Source has the method of Half-Life too, but it steps through the samples in its own way: on one
// speech of 7 seconds its mouth changed 16 times a second, the one below 11 times. Here the opening is
// counted from the wave, as the original does it (hw.dll, 1007B4A0).
#include "cbase.h"
#include "engine/IEngineSound.h"
#include "engine/SndInfo.h"
#include "filesystem.h"
#include "utldict.h"
#include "gm_mouth.h"
// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

struct GmMouthWave
{
	int rate;
	CUtlVector<int> until;					// the sample at which each opening is known
	CUtlVector<byte> open;
};
static CUtlDict<GmMouthWave *, int> s_waves;

struct GmSpeaker
{
	int entity, guid;
	float start;
	const GmMouthWave *wave;
	int pitch;
	bool heard;
};
static CUtlVector<GmSpeaker> s_speakers;
static int s_frame = -1;

static unsigned int Number( const byte *p, int bytes )
{
	unsigned int n = 0;
	for ( int i = 0; i < bytes; i++ )
		n |= p[i] << i * 8;
	return n;
}

// Every 80 to 111 samples, depending on the sample, one is taken; the mean strength of ten of them is the opening. The original
// begins anew with each piece it mixes, so its steps depend a little on the frame rate; here they run through.
static GmMouthWave *ReadWave( const char *name )
{
	GmMouthWave *wave = new GmMouthWave;
	wave->rate = 11025;
	CUtlBuffer file;
	char path[MAX_PATH];
	Q_snprintf( path, sizeof( path ), "sound/%s", name );
	if ( !filesystem->ReadFile( path, "GAME", file ) || file.TellPut() < 12 )
		return wave;
	const byte *b = (const byte *)file.Base();
	const unsigned int size = file.TellPut();
	unsigned int width = 1, data = 0, count = 0;
	for ( unsigned int at = 12; at + 8 <= size; )
	{
		const unsigned int length = Number( b + at + 4, 4 );
		if ( !Q_strncmp( (const char *)b + at, "fmt ", 4 ) && at + 24 <= size )
		{
			wave->rate = MAX( 1, (int)Number( b + at + 12, 4 ) );
			width = MAX( 1u, Number( b + at + 20, 2 ) );			// bytes of one sample
		}
		else if ( !Q_strncmp( (const char *)b + at, "data", 4 ) )
		{
			data = at + 8;
			count = MIN( length, size - data ) / width;
			break;
		}
		if ( length > size )
			break;
		at += 8 + length + ( length & 1 );
	}
	int sum = 0, taken = 0;
	for ( unsigned int i = 0; i < count; )
	{
		// 8 bits lie in the file from 0 to 255 around 128; of 16 bits the upper byte counts, as after the original's loading
		const int sample = width == 1 ? b[data + i] - 128 : (signed char)b[data + i * width + width - 1];
		sum += abs( sample );
		i += 80 + ( sample & 31 );
		if ( ++taken < 10 )
			continue;
		wave->until.AddToTail( i );
		wave->open.AddToTail( sum / 10 );
		sum = taken = 0;
	}
	return wave;
}

static const GmMouthWave *FindWave( const char *name )
{
	int i = s_waves.Find( name );
	if ( i == s_waves.InvalidIndex() )
		i = s_waves.Insert( name, ReadWave( name ) );
	return s_waves[i];
}

static void Listen()
{
	CUtlVector<SndInfo_t> sounds;
	enginesound->GetActiveSounds( sounds );
	for ( int i = 0; i < s_speakers.Count(); i++ )
		s_speakers[i].heard = false;
	for ( int i = 0; i < sounds.Count(); i++ )
	{
		const SndInfo_t &sound = sounds[i];
		if ( sound.m_nChannel != CHAN_VOICE && sound.m_nChannel != CHAN_STREAM )			// 1007B46E
			continue;
		char name[MAX_PATH] = "";
		if ( !filesystem->String( sound.m_filenameHandle, name, sizeof( name ) ) || !name[0] )
			continue;
		const char *file = name;
		while ( *file && strchr( "*#@<>^)(}$!?", *file ) )		// Source's marks before a name
			file++;
		const GmMouthWave *wave = FindWave( file );
		int n = 0;
		while ( n < s_speakers.Count() && s_speakers[n].guid != sound.m_nGuid )	// one can have two sounds at once
			n++;
		if ( n == s_speakers.Count() )
		{
			n = s_speakers.AddToTail();
			s_speakers[n].wave = NULL;
		}
		GmSpeaker &speaker = s_speakers[n];
		if ( speaker.wave != wave )	// also the next word of a sentence
		{
			speaker.entity = sound.m_nSoundSource;
			speaker.guid = sound.m_nGuid;
			speaker.wave = wave;
			speaker.start = gpGlobals->curtime;
		}
		speaker.pitch = sound.m_nPitch;
		speaker.heard = true;
	}
	for ( int i = s_speakers.Count() - 1; i >= 0; i-- )
	{
		if ( !s_speakers[i].heard )								// closed when the sound ends (1007B42C)
			s_speakers.FastRemove( i );
	}
}

float GM_MouthOpen( int entity )
{
	if ( s_frame != gpGlobals->framecount )
	{
		s_frame = gpGlobals->framecount;
		Listen();
	}
	int last = -1;												// the sound that began last has the mouth
	for ( int i = 0; i < s_speakers.Count(); i++ )
		if ( s_speakers[i].entity == entity && ( last < 0 || s_speakers[i].start >= s_speakers[last].start ) )
			last = i;
	if ( last >= 0 )
	{
		const GmSpeaker &speaker = s_speakers[last];
		const float at = ( gpGlobals->curtime - speaker.start ) * speaker.wave->rate * speaker.pitch / 100;
		int low = 0, high = speaker.wave->until.Count();			// how many openings are known by now
		while ( low < high )
		{
			const int middle = ( low + high ) / 2;
			if ( speaker.wave->until[middle] <= at )
				low = middle + 1;
			else
				high = middle;
		}
		return low ? MIN( speaker.wave->open[low - 1] / 64.0f, 1.0f ) : 0;
	}
	return 0;
}
