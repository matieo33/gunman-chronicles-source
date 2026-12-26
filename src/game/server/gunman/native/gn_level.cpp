// Which kind of map this is, the settings it needs, and what the native classes share.
#include "cbase.h"
#include "igamesystem.h"
#include "filesystem.h"
#include "utlbuffer.h"
#include "gamerules.h"
#include "engine/IEngineSound.h"
#include "utldict.h"
#include "gunman/native/gn_native.h"
#include "gn_level.h"
#include "gn_weapon.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

CUtlVector<GnLadder> g_gnLadders;
static CUtlDict<float, int> s_skill;

// The original engine's defaults for the player's movement (hw.dll), and what keeps HL2's rules out of the damage
static const struct { const char *name; float value; } s_settings[] =
{
	{ "sv_gravity", 800 }, { "sv_maxspeed", 320 }, { "sv_accelerate", 10 }, { "sv_airaccelerate", 10 }, { "sv_friction", 4 },
	{ "sv_stopspeed", 100 }, { "sv_stepsize", 18 }, { "sv_rollangle", 2 }, { "sv_rollspeed", 200 },
	{ "player_old_armor", 1 },												// 0.2 and 0.5: ARMOR_RATIO and ARMOR_BONUS, player.cpp
	{ "old_radiusdamage", 1 },												// RadiusDamage, combat.cpp: whoever is behind something is not hurt
	{ "sk_dmg_take_scale1", 1 }, { "sk_dmg_take_scale2", 1 }, { "sk_dmg_take_scale3", 1 },
	{ "sk_dmg_inflict_scale1", 1 }, { "sk_dmg_inflict_scale2", 1 }, { "sk_dmg_inflict_scale3", 1 },
};
static const char *const s_hitgroups[] = { "head", "chest", "stomach", "arm", "leg" };

static void LoadSkill()
{
	if ( s_skill.Count() )
		return;
	CUtlBuffer text( 0, 0, CUtlBuffer::TEXT_BUFFER );
	if ( !filesystem->ReadFile( "original/skill.cfg", "GAME", text ) )
	{
		Warning( "Gunman: original/skill.cfg is missing, monsters and weapons have no strength\n" );
		return;
	}
	char line[256];
	while ( text.IsValid() )
	{
		text.GetLine( line, sizeof( line ) );
		char name[128];
		float value;
		if ( sscanf( line, " %127s \"%f\"", name, &value ) == 2 && !Q_strnicmp( name, "sk_", 3 ) )
		{
			const int old = s_skill.Find( name );
			if ( old != s_skill.InvalidIndex() )
				s_skill[old] = value;								// the last one counts
			else
				s_skill.Insert( name, value );
		}
	}
}

float GN_Skill( const char *name )
{
	LoadSkill();
	char full[128];
	Q_snprintf( full, sizeof( full ), "%s%d", name, clamp( g_pGameRules->GetSkillLevel(), 1, 3 ) );
	const int i = s_skill.Find( full );
	if ( i == s_skill.InvalidIndex() )
	{
		Warning( "Gunman: skill.cfg has no %s\n", full );
		return 0;
	}
	return s_skill[i];
}

static soundlevel_t Level( float attenuation ) { return attenuation > 0 ? ATTN_TO_SNDLVL( attenuation ) : SNDLVL_NONE; }

void GN_Sound( CBaseEntity *entity, int channel, const char *file, float volume, float attenuation, int pitch )
{
	CPASAttenuationFilter filter( entity, attenuation );
	EmitSound_t sound;
	sound.m_nChannel = channel;
	sound.m_pSoundName = file;
	sound.m_flVolume = volume;
	sound.m_SoundLevel = Level( attenuation );
	sound.m_nPitch = pitch;
	CBaseEntity::EmitSound( filter, entity->entindex(), sound );
}

void GN_StopSound( CBaseEntity *entity, int channel )				// the original plays common/null.wav
{
	GN_Sound( entity, channel, "common/null.wav" );
}

class CGnLevel : public CAutoGameSystem
{
public:
	CGnLevel() : CAutoGameSystem( "CGnLevel" ) {}

	virtual void LevelInitPreEntity()
	{
		g_gnLadders.Purge();
		GN_ForgetHud();
		GN_ForgetAutoaim();
		const char *entities = engine->GetMapEntitiesString();
		const char *end = entities ? strchr( entities, '}' ) : NULL;
		const char *key = entities ? strstr( entities, "\"gunman_native\"" ) : NULL;
		const bool native = key && key < end;
		ConVarRef( "gn_native" ).SetValue( native );
		if ( native )
			Set();
	}
	virtual void LevelInitPostEntity()
	{
		if ( !GN_Native() )
			return;
		Set();												// again: the game rules have read HL2's skill.cfg in between
		for ( int i = 0; i < ARRAYSIZE( s_hitgroups ); i++ )
			ConVarRef( VarArgs( "sk_player_%s", s_hitgroups[i] ) ).SetValue( GN_Skill( VarArgs( "sk_player_%s", s_hitgroups[i] ) ) );
	}
	virtual void LevelShutdownPostEntity()
	{
		if ( !GN_Native() )
			return;
		for ( int i = 0; i < ARRAYSIZE( s_settings ); i++ )
			Revert( s_settings[i].name );
		for ( int i = 0; i < ARRAYSIZE( s_hitgroups ); i++ )
			Revert( VarArgs( "sk_player_%s", s_hitgroups[i] ) );
		ConVarRef( "gn_native" ).SetValue( 0 );
	}

private:
	static const char *VarArgs( const char *format, const char *text )
	{
		static char s_name[64];
		Q_snprintf( s_name, sizeof( s_name ), format, text );
		return s_name;
	}
	static void Set()
	{
		for ( int i = 0; i < ARRAYSIZE( s_settings ); i++ )
		{
			ConVarRef var( s_settings[i].name );
			if ( var.IsValid() )
				var.SetValue( s_settings[i].value );
		}
	}
	static void Revert( const char *name )
	{
		ConVar *var = cvar->FindVar( name );
		if ( var )
			var->Revert();
	}
};
static CGnLevel s_level;

//-----------------------------------------------------------------------------
// gn_ladder: where a func_ladder was. The original treats everything within the bounds of its brush model as the ladder.
//-----------------------------------------------------------------------------
class CGnLadder : public CPointEntity
{
	DECLARE_CLASS( CGnLadder, CPointEntity );
	DECLARE_DATADESC();
public:
	virtual void Activate()									// after loading a game too
	{
		BaseClass::Activate();
		GnLadder ladder = { m_mins, m_maxs };
		g_gnLadders.AddToTail( ladder );
	}
private:
	Vector m_mins, m_maxs;
};
LINK_ENTITY_TO_CLASS( gn_ladder, CGnLadder );
BEGIN_DATADESC( CGnLadder )
	DEFINE_KEYFIELD( m_mins, FIELD_VECTOR, "boxmins" ),
	DEFINE_KEYFIELD( m_maxs, FIELD_VECTOR, "boxmaxs" ),
END_DATADESC()
