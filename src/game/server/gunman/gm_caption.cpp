// Subtitles, an addition the launcher can switch on. Source shows them as those of HL2 (hud_closecaption.cpp): here they are only
// sent in time. resource/gunman_captions.txt, made by tools/convert/captions.py, has the phrases of each sound or sentence:
//   <sound, or ! and the name of a sentence> <start> <end> [<start> <end> ...]
// and Source's caption file has the text of phrase n under the name "gunman.<sound>#<n>".
#include "cbase.h"
#include "gm_host.h"
#include "gm_caption.h"
#include "filesystem.h"
#include "tier1/utlbuffer.h"
#include "tier1/UtlStringMap.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

struct GmPhrase { float start, end; };
struct GmVoice { CUtlVector<GmPhrase> phrases; };
struct GmComing { int voice, phrase, entity, channel; float time; };
static CUtlStringMap<GmVoice *> s_voices;
static CUtlVector<GmComing> s_coming;

void GM_CaptionLoad()
{
	for ( int i = 0; i < s_voices.GetNumStrings(); i++ )
		delete s_voices[i];
	s_voices.Clear();
	s_coming.Purge();
	CUtlBuffer file( 0, 0, CUtlBuffer::TEXT_BUFFER );
	if ( !filesystem->ReadFile( "resource/gunman_captions.txt", "MOD", file ) )
		return;
	char line[4096];
	while ( file.IsValid() )
	{
		line[0] = 0;
		file.GetLine( line, sizeof( line ) );
		char *p = strpbrk( line, " \t\r\n" );
		if ( !p || p == line || !Q_strncmp( line, "//", 2 ) )
			continue;
		*p++ = 0;
		GmVoice *voice = new GmVoice;
		for ( ;; )
		{
			GmPhrase phrase;
			char *next;
			phrase.start = (float)strtod( p, &next );
			if ( next == p )
				break;
			phrase.end = (float)strtod( next, &p );
			voice->phrases.AddToTail( phrase );
		}
		Q_strlower( line );
		if ( s_voices.Defined( line ) )
			delete voice;
		else
			s_voices[line] = voice;
	}
}

// One voice is over when the same mouth says something else
void GM_CaptionSound( const char *sample, int entity, int channel, bool stop, float loudness, float pitch )
{
	if ( channel != CHAN_AUTO )
		for ( int i = s_coming.Count() - 1; i >= 0; i-- )
			if ( s_coming[i].entity == entity && s_coming[i].channel == channel )
				s_coming.Remove( i );
	if ( stop )
		return;
	char name[MAX_PATH];
	Q_strncpy( name, sample, sizeof( name ) );
	Q_strlower( name );
	Q_FixSlashes( name, '/' );
	const int voice = s_voices.Find( name );
	if ( voice == s_voices.InvalidIndex() )
		return;
	DevMsg( "Gunman: %.2f voice %s, entity %d, loudness %.2f\n", gpGlobals->curtime, name, entity, loudness );
	if ( loudness <= 0.05f )								// too far away to understand
		return;
	for ( int i = 0; i < s_voices[voice]->phrases.Count(); i++ )
	{
		GmComing coming = { voice, i, entity, channel, gpGlobals->curtime + s_voices[voice]->phrases[i].start / pitch };
		s_coming.AddToTail( coming );
	}
}

void GM_CaptionFrame()										// stands still with the game when it is paused
{
	for ( int i = 0; i < s_coming.Count(); )
	{
		const GmComing coming = s_coming[i];
		if ( coming.time > gpGlobals->curtime )
		{
			i++;
			continue;
		}
		s_coming.Remove( i );
		const GmPhrase &phrase = s_voices[coming.voice]->phrases[coming.phrase];
		DevMsg( "Gunman: %.2f subtitle %s %d\n", gpGlobals->curtime, s_voices.String( coming.voice ), coming.phrase + 1 );
		CReliableBroadcastRecipientFilter all;
		UserMessageBegin( all, "CloseCaption" );
			WRITE_STRING( UTIL_VarArgs( "gunman.%s#%d", s_voices.String( coming.voice ), coming.phrase + 1 ) );
			WRITE_SHORT( (int)( ( phrase.end - phrase.start ) * 10 + 0.5f ) );
			WRITE_BYTE( 0 );
		MessageEnd();
	}
}

CON_COMMAND_F( gunman_caption, "Gunman: shows the subtitles of a sound: <folder/file.wav>", FCVAR_CHEAT )
{
	if ( args.ArgC() > 1 )
		GM_CaptionSound( args.ArgS(), -1, CHAN_VOICE, false, 1, 1 );
}
