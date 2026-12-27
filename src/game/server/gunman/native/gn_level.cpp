// Which kind of map this is, the settings it needs, and what the native classes share.
#include "cbase.h"
#include <float.h>
#include "igamesystem.h"
#include "filesystem.h"
#include "utlbuffer.h"
#include "gamerules.h"
#include "engine/IEngineSound.h"
#include "utldict.h"
#include "gunman/gm_hull.h"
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
	{ "sv_stopspeed", 100 }, { "sv_stepsize", 18 }, { "sv_rollangle", 2 }, { "sv_rollspeed", 200 }, { "sv_maxvelocity", 2000 },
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

void (*g_gnHeard)( CBaseEntity *entity, const char *file );
void GN_Sound( CBaseEntity *entity, int channel, const char *file, float volume, float attenuation, int pitch )
{
	if ( g_gnHeard )
		g_gnHeard( entity, file );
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

// The original's collision trees of this map, for the player (lump GNCL, native_map.py)
static CGmCollision s_collision;

static void LoadCollision()
{
	const char *path = UTIL_VarArgs( "maps/%s.bsp", STRING( gpGlobals->mapname ) );
	CUtlBuffer file;
	int size;
	s_collision.Clear();
	const void *map = filesystem->ReadFile( path, "GAME", file ) ? GM_FindMap( file.Base(), file.TellPut(), size, "LCNG" ) : NULL;
	if ( !map || !s_collision.Load( map, size ) )
		Warning( "%s has no collision trees of the original: convert it again. The player uses its brushes instead\n", path );
}

// The player's box against the world, as the original traces it: PM_PlayerTrace with hull 1 or 3. The places are those of the feet.
void GN_TraceWorld( const Vector &start, const Vector &end, bool ducked, trace_t &tr )
{
	GmHull hull;
	if ( !s_collision.IsLoaded() || !s_collision.GetHull( 0, ducked ? 3 : 1, hull ) )
	{
		Ray_t ray;
		ray.Init( start, end, VEC_HULL_MIN, ducked ? VEC_DUCK_HULL_MAX : VEC_HULL_MAX );
		CTraceFilterWorldOnly world;
		enginetrace->TraceRay( ray, CONTENTS_PLAYERCLIP, &world, &tr );
		return;
	}
	const Vector half( 0, 0, ducked ? 18 : 36 ), from = start + half, to = end + half;
	GmTrace hit;
	const unsigned int precision = _controlfp( 0, 0 );
	_controlfp( _PC_53, _MCW_PC );									// as in the retail DLLs; see gm_pmhost.cpp
	GM_TraceHull( hull, from.Base(), to.Base(), hit );
	_controlfp( precision, _MCW_PC );
	UTIL_ClearTrace( tr );
	tr.startpos = start;
	tr.endpos = hit.fraction == 1 ? end : Vector( hit.endpos[0], hit.endpos[1], hit.endpos[2] ) - half;
	tr.fraction = hit.fraction;
	tr.startsolid = hit.startsolid != 0;
	tr.allsolid = hit.allsolid != 0;
	tr.plane.normal.Init( hit.normal[0], hit.normal[1], hit.normal[2] );
	tr.plane.dist = hit.dist;
	if ( tr.fraction < 1 || tr.startsolid )
	{
		tr.contents = CONTENTS_SOLID;
		tr.m_pEnt = GetContainingEntity( INDEXENT( 0 ) );
	}
}

int GN_Contents( const Vector &at )
{
	GmHull hull;
	return s_collision.IsLoaded() && s_collision.GetHull( 0, 0, hull ) ? GM_HullContents( hull, hull.first, at.Base() ) : -1;
}

// PM_Ladder: inside the ladder's brush model, as the player's hull sees it
bool GN_OnLadder( const GnLadder &ladder, const Vector &feet, bool ducked )
{
	GmHull hull;
	const Vector middle = feet + Vector( 0, 0, ducked ? 18 : 36 );
	return s_collision.IsLoaded() && s_collision.GetHull( ladder.model, ducked ? 3 : 1, hull ) && GM_HullContents( hull, hull.first, middle.Base() ) != -1;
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
		s_collision.Clear();
		if ( native )
		{
			Set();
			LoadCollision();
			const char *sun = strstr( entities, "\"gunman_sun\" \"" );	// for the light on models
			char light[128] = "0 0 0 0 0 0";
			if ( sun && sun < end )
			{
				Q_strncpy( light, sun + 14, sizeof( light ) );
				if ( char *quote = strchr( light, '"' ) )
					*quote = 0;
			}
			ConVarRef( "gunman_skylight" ).SetValue( light );
		}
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
// gn_ladder: where a func_ladder was.
//-----------------------------------------------------------------------------
class CGnLadder : public CPointEntity
{
	DECLARE_CLASS( CGnLadder, CPointEntity );
	DECLARE_DATADESC();
public:
	virtual void Activate()									// after loading a game too
	{
		BaseClass::Activate();
		GnLadder ladder = { m_mins, m_maxs, m_model };
		g_gnLadders.AddToTail( ladder );
	}
private:
	Vector m_mins, m_maxs;
	int m_model;
};
LINK_ENTITY_TO_CLASS( gn_ladder, CGnLadder );
BEGIN_DATADESC( CGnLadder )
	DEFINE_KEYFIELD( m_mins, FIELD_VECTOR, "boxmins" ),
	DEFINE_KEYFIELD( m_maxs, FIELD_VECTOR, "boxmaxs" ),
	DEFINE_KEYFIELD( m_model, FIELD_INTEGER, "number" ),
END_DATADESC()
