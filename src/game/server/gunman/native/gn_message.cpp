// What the game says on the screen: env_message, env_fade, player_togglehud and player_weaponstrip of the original, how a map
// opens, and the subtitles (gm_caption.cpp), for which Source tells us of its sounds (build_game.ps1).
#include "cbase.h"
#include "igamesystem.h"
#include "engine/IEngineSound.h"
#include "gunman/native/gn_native.h"
#include "gunman/gm_caption.h"
#include "gn_level.h"
#include "gn_weapon.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static CBasePlayer *Whom( CBaseEntity *activator )					// who did it, or the only one there is
{
	return activator && activator->IsPlayer() ? ToBasePlayer( activator ) : UTIL_GetLocalPlayer();
}

class CGnText : public CPointEntity									// CMessage, effects.cpp
{
	DECLARE_CLASS( CGnText, CPointEntity );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		if ( m_sound != NULL_STRING )
			PrecacheSound( STRING( m_sound ) );
	}
	virtual void Spawn() { Precache(); }
	void InputShow( inputdata_t &data )
	{
		static const float attenuations[] = { 2, 1.25f, 0.8f, 0 };	// ATTN_IDLE, STATIC, NORM, NONE
		const float volume = m_volume * 0.1f;
		GN_ShowText( STRING( m_message ) );
		if ( m_sound != NULL_STRING )
			GN_Sound( this, CHAN_BODY, STRING( m_sound ), volume > 0 ? MIN( volume, 1.0f ) : 1, attenuations[m_attenuation >= 0 && m_attenuation < 4 ? m_attenuation : 0] );
		m_onShow.FireOutput( data.pActivator, this );
		if ( m_spawnflags & 1 )
			UTIL_Remove( this );
	}

private:
	string_t m_message, m_sound;
	float m_volume;
	int m_attenuation;
	COutputEvent m_onShow;
};
LINK_ENTITY_TO_CLASS( gn_message, CGnText );
BEGIN_DATADESC( CGnText )
	DEFINE_KEYFIELD( m_message, FIELD_STRING, "message" ),
	DEFINE_KEYFIELD( m_sound, FIELD_SOUNDNAME, "messagesound" ),
	DEFINE_KEYFIELD( m_volume, FIELD_FLOAT, "messagevolume" ),
	DEFINE_KEYFIELD( m_attenuation, FIELD_INTEGER, "messageattenuation" ),
	DEFINE_INPUTFUNC( FIELD_VOID, "ShowMessage", InputShow ),
	DEFINE_OUTPUT( m_onShow, "OnShowMessage" ),
END_DATADESC()

static bool s_faded;													// since the map began

class CGnFade : public CPointEntity									// CFade, effects.cpp
{
	DECLARE_CLASS( CGnFade, CPointEntity );
	DECLARE_DATADESC();
public:
	void InputFade( inputdata_t &data )
	{
		enum { IN_ = 1, MODULATE = 2, ONLYONE = 4 };
		const float longest = 65535 / 4096.0f;						// what the original's message can hold
		// the original knows one fade at a time
		const int flags = ( m_spawnflags & IN_ ? FFADE_IN : FFADE_OUT ) | ( m_spawnflags & MODULATE ? FFADE_MODULATE : 0 ) | FFADE_PURGE;
		if ( !( m_spawnflags & ONLYONE ) || ( data.pActivator && data.pActivator->IsNetClient() ) )
			UTIL_ScreenFadeAll( GetRenderColor(), clamp( m_duration, 0.0f, longest ), clamp( m_hold, 0.0f, longest ), flags );
		s_faded = true;
		m_onFade.FireOutput( data.pActivator, this );
	}

private:
	float m_duration, m_hold;
	COutputEvent m_onFade;
};
LINK_ENTITY_TO_CLASS( gn_fade, CGnFade );
BEGIN_DATADESC( CGnFade )
	DEFINE_KEYFIELD( m_duration, FIELD_FLOAT, "duration" ),
	DEFINE_KEYFIELD( m_hold, FIELD_FLOAT, "holdtime" ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Fade", InputFade ),
	DEFINE_OUTPUT( m_onFade, "OnBeginFade" ),
END_DATADESC()

class CGnToggleHud : public CPointEntity
{
	DECLARE_CLASS( CGnToggleHud, CPointEntity );
	DECLARE_DATADESC();
	void InputToggle( inputdata_t &data ) { GN_ToggleHud( Whom( data.pActivator ) ); }
};
LINK_ENTITY_TO_CLASS( player_togglehud, CGnToggleHud );
BEGIN_DATADESC( CGnToggleHud )
	DEFINE_INPUTFUNC( FIELD_VOID, "Toggle", InputToggle ),
END_DATADESC()

class CGnStrip : public CPointEntity								// CStripWeapons: the fists are left to him
{
	DECLARE_CLASS( CGnStrip, CPointEntity );
	DECLARE_DATADESC();
	void InputStrip( inputdata_t &data )
	{
		CBasePlayer *player = Whom( data.pActivator );
		if ( !player )
			return;
		if ( player->GetActiveWeapon() )
			player->GetActiveWeapon()->Holster();
		player->RemoveAllItems( false );
		player->GiveNamedItem( "weapon_fists" );
	}
};
LINK_ENTITY_TO_CLASS( gn_strip, CGnStrip );
BEGIN_DATADESC( CGnStrip )
	DEFINE_INPUTFUNC( FIELD_VOID, "Strip", InputStrip ),
END_DATADESC()

// "gametitle", "startdark" and "chaptertitle" of the worldspawn
class CGnOpening : public CPointEntity
{
	DECLARE_CLASS( CGnOpening, CPointEntity );
	DECLARE_DATADESC();
public:
	virtual void Spawn()
	{
		s_faded = false;
		SetThink( &CGnOpening::Show );
		SetNextThink( gpGlobals->curtime + TICK_INTERVAL );
	}
	void Show()
	{
		CBasePlayer *player = UTIL_GetLocalPlayer();
		if ( !player || !GN_HudKnown() )
		{
			SetNextThink( gpGlobals->curtime + TICK_INTERVAL );
			return;
		}
		if ( m_title )
			GN_ShowTitle( player );
		const color32 black = { 0, 0, 0, 255 };
		if ( m_dark && !s_faded )												// hw.dll 10097530: black for 5 seconds, then clear within 5. The client does it at its first picture, so a fade of the map comes after it
			UTIL_ScreenFade( player, black, 5, 5, FFADE_IN | FFADE_PURGE );
		SetThink( &CGnOpening::Chapter );
		SetNextThink( gpGlobals->curtime + 0.3f );
	}
	void Chapter()
	{
		if ( m_chapter != NULL_STRING )
			GN_ShowText( STRING( m_chapter ) );
		UTIL_Remove( this );
	}

private:
	bool m_title, m_dark;
	string_t m_chapter;
};
LINK_ENTITY_TO_CLASS( gn_opening, CGnOpening );
BEGIN_DATADESC( CGnOpening )
	DEFINE_KEYFIELD( m_title, FIELD_BOOLEAN, "gametitle" ),
	DEFINE_KEYFIELD( m_dark, FIELD_BOOLEAN, "startdark" ),
	DEFINE_KEYFIELD( m_chapter, FIELD_STRING, "chaptertitle" ),
	DEFINE_THINKFUNC( Show ),
	DEFINE_THINKFUNC( Chapter ),
END_DATADESC()

//-----------------------------------------------------------------------------
// Subtitles
//-----------------------------------------------------------------------------
class CGnCaptions : public CAutoGameSystemPerFrame
{
public:
	CGnCaptions() : CAutoGameSystemPerFrame( "GunmanNativeCaptions" ), m_ready( false ) {}
	virtual void LevelShutdownPostEntity() { m_ready = false; }
	virtual void FrameUpdatePostEntityThink()
	{
		if ( GN_Native() )
			GM_CaptionFrame();
	}
	void Heard( const char *sample, int entity, int channel, float volume, int level, int flags, int pitch, const Vector *origin )
	{
		if ( !GN_Native() || !sample || flags & ( SND_CHANGE_VOL | SND_CHANGE_PITCH ) )
			return;
		if ( !m_ready )
			GM_CaptionLoad();
		m_ready = true;
		char spoken[128];
		Q_strncpy( spoken, sample, sizeof( spoken ) );
		if ( sample[0] == '!' && sample[1] == '-' )				// no such sentence
			return;
		if ( sample[0] == '!' && V_isdigit( sample[1] ) )
			Q_snprintf( spoken, sizeof( spoken ), "!%s", engine->SentenceNameFromIndex( atoi( sample + 1 ) ) );
		CBasePlayer *player = UTIL_GetLocalPlayer();
		CBaseEntity *mouth = CBaseEntity::Instance( INDEXENT( entity ) );
		float loudness = volume;
		if ( player && entity != player->entindex() && level != SNDLVL_NONE )	// evenly weaker until it is gone, as in gm_host.cpp
		{
			CBaseEntity *camera = player->GetViewEntity();
			const Vector from = origin ? *origin : mouth ? mouth->WorldSpaceCenter() : vec3_origin;
			const Vector ear = camera && camera != player ? camera->GetAbsOrigin() : player->EyePosition();
			loudness *= 1 - ( from - ear ).Length() * SNDLVL_TO_ATTN( level ) / 1000;
		}
		GM_CaptionSound( spoken, entity, channel, ( flags & SND_STOP ) != 0, loudness, clamp( pitch, 1, 255 ) / 100.0f );
	}

private:
	bool m_ready;
};
static CGnCaptions s_captions;

void GN_Heard( const char *sample, int entity, int channel, float volume, int level, int flags, int pitch, const Vector *origin )
{
	s_captions.Heard( sample, entity, channel, volume, level, flags, pitch, origin );
}
