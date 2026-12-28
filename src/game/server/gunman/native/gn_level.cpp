// Which kind of map this is, the settings it needs, and what the native classes share.
#include "cbase.h"
#include <float.h>
#include "igamesystem.h"
#include "movevars_shared.h"
#include "filesystem.h"
#include "utlbuffer.h"
#include "gamerules.h"
#include "engine/IEngineSound.h"
#include "collisionutils.h"
#include "coordsize.h"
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
void GN_Sound( CBaseEntity *entity, int channel, const char *name, float volume, float attenuation, int pitch )
{
	char file[MAX_PATH], path[MAX_PATH];						// the name often lies in the buffer of UTIL_VarArgs, which is soon used again
	Q_strncpy( file, name, sizeof( file ) );
	if ( g_gnHeard )
		g_gnHeard( entity, file );
	static CUtlDict<bool, int> s_there;							// what the disc lacks is silent, and not looked for each time
	int known = s_there.Find( file );
	if ( known == s_there.InvalidIndex() )
	{
		Q_snprintf( path, sizeof( path ), "sound/%s", file );
		known = s_there.Insert( file, filesystem->FileExists( path, "GAME" ) );
	}
	if ( !s_there[known] && V_isalnum( *file ) )				// not a sentence
		return;
	CPASAttenuationFilter filter( entity, attenuation );
	EmitSound_t sound;
	sound.m_nChannel = channel;
	sound.m_pSoundName = file;
	sound.m_flVolume = volume;
	sound.m_SoundLevel = Level( attenuation );
	sound.m_nPitch = pitch;
	CBaseEntity::EmitSound( filter, entity->entindex(), sound );
}

void GN_Loop( CBaseEntity *entity, const char *file, float volume, float attenuation, int pitch )
{
	CReliableBroadcastRecipientFilter all;
	EmitSound_t sound;
	sound.m_nChannel = CHAN_STATIC;
	sound.m_pSoundName = file;
	sound.m_flVolume = volume;
	sound.m_SoundLevel = ATTN_TO_SNDLVL( attenuation );
	sound.m_nFlags = SND_CHANGE_PITCH | SND_CHANGE_VOL;
	sound.m_nPitch = pitch;
	CBaseEntity::EmitSound( all, entity->entindex(), sound );
}

// The original plays common/null.wav, which takes the channel's place. On CHAN_STATIC Source lets both play, so there the sound itself must be named.
void GN_StopSound( CBaseEntity *entity, int channel, const char *file )
{
	if ( channel != CHAN_STATIC )
		GN_Sound( entity, channel, "common/null.wav" );
	else if ( file && *file )
		CBaseEntity::StopSound( entity->entindex(), channel, file );
}

// "<input> <class> <class> ...": that input, unless this is one of those classes. The original's one "use" means a different input for each kind of
// entity, and Source would give every one of a name all of them: a wall that goes at "Toggle" also takes the "Use" that is meant for a door (native_map.py)
void CBaseEntity::InputGunman( inputdata_t &data )
{
	char words[256];
	Q_strncpy( words, data.value.String(), sizeof( words ) );
	const char *input = strtok( words, " " );
	for ( const char *other = strtok( NULL, " " ); other; other = strtok( NULL, " " ) )
		if ( FClassnameIs( this, other ) )
			return;
	variant_t nothing;
	if ( input )
		AcceptInput( input, data.pActivator, data.pCaller, nothing, data.nOutputID );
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

// Walls that stand still. The original's trees tell for them as well where the player meets them.
static bool IsWall( CBaseEntity *entity )
{
	return s_collision.IsLoaded() && ( FClassnameIs( entity, "func_wall" ) || FClassnameIs( entity, "func_wall_toggle" ) ) && *STRING( entity->GetModelName() ) == '*';
}

static CUtlVector<EHANDLE> &Walls()
{
	static CUtlVector<EHANDLE> s_walls;
	static int s_tick = -1;
	if ( s_tick != gpGlobals->tickcount )
	{
		s_tick = gpGlobals->tickcount;
		s_walls.RemoveAll();
		for ( CBaseEntity *it = gEntList.FirstEnt(); it; it = gEntList.NextEnt( it ) )
			if ( IsWall( it ) )
				s_walls.AddToTail( it );
	}
	return s_walls;
}

// PM_PlayerTrace against a brush model: hull 1 is for the standing player, 3 for the ducked one, 0 for a point. The places are those of the feet.
// thing: as SV_Move does it, where a start inside something solid is no hindrance.
static bool TraceHull( const Vector &start, const Vector &end, int number, int model, CBaseEntity *entity, trace_t &tr, bool thing = false )
{
	GmHull hull;
	if ( !s_collision.IsLoaded() || !s_collision.GetHull( model, number, hull ) )
		return false;
	const Vector half( 0, 0, number == 1 ? 36 : number == 3 ? 18 : 0 ), away = half - entity->GetAbsOrigin(), from = start + away, to = end + away;
	GmTrace hit;
	const unsigned int precision = _controlfp( 0, 0 );
	_controlfp( _PC_53, _MCW_PC );									// as in the retail DLLs; see gm_pmhost.cpp
	( thing ? GM_TraceHullServer : GM_TraceHull )( hull, from.Base(), to.Base(), hit );
	_controlfp( precision, _MCW_PC );
	UTIL_ClearTrace( tr );
	tr.startpos = start;
	tr.endpos = hit.fraction == 1 ? end : Vector( hit.endpos[0], hit.endpos[1], hit.endpos[2] ) - away;
	tr.fraction = hit.fraction;
	tr.startsolid = hit.startsolid != 0;
	tr.allsolid = hit.allsolid != 0;
	tr.plane.normal.Init( hit.normal[0], hit.normal[1], hit.normal[2] );
	tr.plane.dist = hit.dist;
	if ( tr.fraction < 1 || tr.startsolid )
	{
		tr.contents = CONTENTS_SOLID;
		tr.m_pEnt = entity;
	}
	return true;
}

static bool TraceWorld( const Vector &start, const Vector &end, int number, trace_t &tr, bool thing = false )
{
	return TraceHull( start, end, number, 0, GetContainingEntity( INDEXENT( 0 ) ), tr, thing );
}

void GN_TraceWorld( const Vector &start, const Vector &end, bool ducked, trace_t &tr )
{
	if ( TraceWorld( start, end, ducked ? 3 : 1, tr ) )
		return;
	Ray_t ray;
	ray.Init( start, end, VEC_HULL_MIN, ducked ? VEC_DUCK_HULL_MAX : VEC_HULL_MAX );
	CTraceFilterWorldOnly world;
	enginetrace->TraceRay( ray, CONTENTS_PLAYERCLIP, &world, &tr );
}

class COtherEntities : public CTraceFilterSimple
{
public:
	COtherEntities( const IHandleEntity *player ) : CTraceFilterSimple( player, COLLISION_GROUP_PLAYER_MOVEMENT ) {}
	virtual TraceType_t GetTraceType() const { return TRACE_ENTITIES_ONLY; }
	virtual bool ShouldHitEntity( IHandleEntity *handle, int mask )
	{
		CBaseEntity *entity = EntityFromEntityHandle( handle );
		return !( entity && IsWall( entity ) ) && CTraceFilterSimple::ShouldHitEntity( handle, mask );
	}
};

// The world stops the player only where the clipping hull for this posture is solid, not where the walls one sees are: at slanted
// walls the box reaches into them. func_wall is the same. Everything else is met as usual.
void GN_TracePlayer( const Vector &start, const Vector &end, int number, CBaseEntity *player, trace_t &tr )
{
	Ray_t ray;
	if ( number )
		ray.Init( start, end, VEC_HULL_MIN, number == 3 ? VEC_DUCK_HULL_MAX : VEC_HULL_MAX );
	else
		ray.Init( start, end );
	if ( !TraceWorld( start, end, number, tr ) )
	{
		CTraceFilterWorldOnly world;
		enginetrace->TraceRay( ray, MASK_PLAYERSOLID, &world, &tr );
	}
	COtherEntities others( player );
	trace_t hit;
	enginetrace->TraceRay( ray, MASK_PLAYERSOLID, &others, &hit );
	if ( hit.DidHit() && ( hit.fraction < tr.fraction || ( hit.startsolid && !tr.startsolid ) ) )
		tr = hit;
	Vector low, high;
	VectorMin( start, end, low );
	VectorMax( start, end, high );
	const CUtlVector<EHANDLE> &walls = Walls();
	for ( int i = 0; i < walls.Count(); i++ )
	{
		CBaseEntity *wall = walls[i];
		if ( !wall || !wall->IsSolid() )
			continue;
		Vector mins, maxs;
		wall->CollisionProp()->WorldSpaceAABB( &mins, &maxs );
		if ( IsBoxIntersectingBox( mins, maxs, low - Vector( 18, 18, 2 ), high + Vector( 18, 18, 74 ) )
			&& TraceHull( start, end, number, atoi( STRING( wall->GetModelName() ) + 1 ), wall, hit )
			&& ( hit.fraction < tr.fraction || ( hit.startsolid && !tr.startsolid ) ) )
			tr = hit;
	}
}

static bool IsCrate( CBaseEntity *entity ) { return entity->GetSolid() == SOLID_BBOX && FClassnameIs( entity, "gn_pushable" ); }

static CUtlVector<EHANDLE> &Brushes()
{
	static CUtlVector<EHANDLE> s_brushes;
	static int s_tick = -1, s_count;
	if ( CBaseEntity::IsPrecacheAllowed() || s_tick != gpGlobals->tickcount || s_count != gEntList.NumberOfEntities() )	// while a map begins, all are there before they are solid
	{
		s_tick = gpGlobals->tickcount;
		s_count = gEntList.NumberOfEntities();
		s_brushes.RemoveAll();
		for ( CBaseEntity *it = gEntList.FirstEnt(); it; it = gEntList.NextEnt( it ) )
			if ( ( it->GetSolid() == SOLID_BSP || it->GetSolid() == SOLID_VPHYSICS || IsCrate( it ) ) && !it->IsWorld()	// Source's doors are SOLID_VPHYSICS
				 && !it->IsSolidFlagSet( FSOLID_TRIGGER ) && *STRING( it->GetModelName() ) == '*' )
				s_brushes.AddToTail( it );
	}
	return s_brushes;
}

void GN_SightLine( const Vector &from, const Vector &to, int mask, CBaseEntity *looker, trace_t *tr )
{
	CTraceFilterLOS filter( looker, COLLISION_GROUP_NONE );
	UTIL_TraceLine( from, to, mask, &filter, tr );
}

static void TraceBrushes( const Vector &start, const Vector &wanted, int number, CBaseEntity *ignore, trace_t &tr, bool thing = false )
{
	Vector end = wanted;
	if ( !TraceWorld( start, end, number, tr, thing ) )
		UTIL_TraceLine( start, end, MASK_SOLID_BRUSHONLY, ignore, COLLISION_GROUP_NONE, &tr );
	const float reached = tr.fraction;
	if ( thing )												// SV_Move looks at the others only as far as the world lets it go
	{
		if ( reached == 0 )
			return;
		end = tr.endpos;
		tr.fraction = 1;
	}
	const float half = number == 2 ? 32 : number == 3 ? 36 : 0;
	Vector low, high, mins, maxs;
	VectorMin( start, end, low );
	VectorMax( start, end, high );
	const CUtlVector<EHANDLE> &brushes = Brushes();
	for ( int i = 0; i < brushes.Count(); i++ )
	{
		CBaseEntity *brush = brushes[i];
		if ( !brush || !brush->IsSolid() || brush == ignore || ( ignore && ( brush->GetOwnerEntity() == ignore || ignore->GetOwnerEntity() == brush ) ) )
			continue;
		if ( thing && tr.allsolid )								// SV_ClipToLinks looks no further then
			break;
		if ( !thing && IsCrate( brush ) )
			continue;
		brush->CollisionProp()->WorldSpaceAABB( &mins, &maxs );
		if ( !IsBoxIntersectingBox( mins, maxs, low - Vector( half, half, half ) * 1.1f, high + Vector( half, half, half ) * 1.1f ) )
			continue;
		trace_t hit;
		const int model = atoi( STRING( brush->GetModelName() ) + 1 );
		if ( IsCrate( brush ) )									// a box, a unit larger than here (gn_pushable.cpp): SV_HullForEntity
		{
			const float side = number == 3 ? 17 : 1;			// a clip is 32 units wide and 16 high, a weapon a point
			if ( !IntersectRayWithBox( start, end - start, mins - Vector( side, side, number == 3 ? 17 : 1 ), maxs + Vector( side, side, 1 ), DIST_EPSILON, &hit ) )
				continue;
			if ( hit.startsolid )								// the engine lets such a thing go on
				hit.fraction = 1;
			hit.endpos = start + ( end - start ) * hit.fraction;
			hit.m_pEnt = brush;
		}
		else if ( brush->GetAbsAngles() == vec3_angle )
		{
			if ( !TraceHull( start, end, number, model, brush, hit, thing ) )
				continue;
		}
		else													// SV_ClipMoveToEntity turns the way instead of the model
		{
			const Vector at = brush->GetAbsOrigin();
			const matrix3x4_t &turn = brush->EntityToWorldTransform();
			Vector from, to;
			VectorITransform( start, turn, from );
			VectorITransform( end, turn, to );
			if ( !TraceHull( from + at, to + at, number, model, brush, hit, thing ) )
				continue;
			Vector normal;
			VectorRotate( hit.plane.normal, turn, normal );
			hit.plane.normal = normal;
			hit.startpos = start;
			hit.endpos = start + ( end - start ) * hit.fraction;
		}
		if ( hit.fraction < tr.fraction || ( hit.startsolid && ( thing ? !tr.allsolid : !tr.startsolid ) ) )
			tr = hit;
	}
	if ( thing )
		tr.fraction *= reached;
}

void GN_TraceBrushes( const Vector &start, const Vector &end, CBaseEntity *ignore, trace_t &tr ) { TraceBrushes( start, end, 0, ignore, tr ); }

void GN_TraceBig( const Vector &start, const Vector &end, const Vector &mins, CBaseEntity *ignore, trace_t &tr )
{
	const Vector away = mins + Vector( 32, 32, 32 );
	TraceBrushes( start + away, end + away, 2, ignore, tr );
	tr.startpos = start;
	tr.endpos -= away;
}

int GN_DropToFloor( CBaseEntity *thing, bool box )				// SV_DropToFloor
{
	trace_t tr;
	thing->SetGroundEntity( NULL );
	TraceBrushes( thing->GetAbsOrigin(), thing->GetAbsOrigin() - Vector( 0, 0, 256 ), box ? 3 : 0, thing, tr, true );
	if ( tr.allsolid )
		return -1;
	if ( tr.fraction == 1 )
		return 0;
	thing->SetAbsOrigin( tr.endpos );
	thing->SetGroundEntity( tr.m_pEnt );
	return 1;
}

static float s_step;												// GN_FirstSteps

// SV_PushMove: a door, lift or train takes along what it comes to meet, also what does not lie on it. The tables of city3a wait inside the
// floor of their shaft and pick up the weapons that lie there on their way up. (Those that turn are left out: SV_PushRotate.)
static void Lifted( CBaseEntity *thing, bool box, Vector *at )
{
	if ( s_step )
		return;
	const int number = box ? 3 : 0;
	const CUtlVector<EHANDLE> &brushes = Brushes();
	for ( int i = 0; i < brushes.Count(); i++ )
	{
		CBaseEntity *brush = brushes[i];
		if ( !brush || !brush->IsSolid() || brush->GetMoveType() != MOVETYPE_PUSH || brush == thing->GetGroundEntity() || brush->GetAbsAngles() != vec3_angle )
			continue;
		const Vector move = brush->GetAbsVelocity() * gpGlobals->frametime;
		if ( move == vec3_origin )
			continue;
		Vector mins, maxs;
		brush->CollisionProp()->WorldSpaceAABB( &mins, &maxs );
		if ( !IsBoxIntersectingBox( mins, maxs, *at - Vector( 18, 18, 1 ), *at + Vector( 18, 18, 37 ) ) )
			continue;
		trace_t tr;
		if ( !TraceHull( *at, *at, number, atoi( STRING( brush->GetModelName() ) + 1 ), brush, tr, true ) || !tr.startsolid )
			continue;
		TraceWorld( *at, *at + move, number, tr, true );			// SV_PushEntity: as far as the world lets it
		if ( tr.fraction != 0 )
			*at = tr.endpos;
		thing->SetAbsOrigin( *at );
		thing->SetGroundEntity( NULL );
	}
}

// SV_Physics_Toss. What begins inside something solid sinks through it, a little in every tick. The ground holds the rest, however steep.
void GN_Toss( CBaseEntity *thing, bool box, GnGround &ground, Vector *at, Vector *velocity, QAngle *angles, QAngle *spin )
{
	const float time = s_step ? s_step : gpGlobals->frametime;
	Lifted( thing, box, at );
	CBaseEntity *under = thing->GetGroundEntity();
	if ( under && *velocity == vec3_origin )
	{
		spin->Init();
		if ( !under->IsWorld() && !IsCrate( under ) )			// a lift or a turntable takes along what lies on it, a crate that floats doesn't (sic)
		{
			const QAngle turn = under->GetAbsAngles();
			if ( ground.entity != under )
				under->WorldToEntitySpace( *at, &ground.at );
			else if ( under->GetAbsOrigin() != ground.origin || turn != ground.angles )
			{
				under->EntityToWorldSpace( ground.at, at );
				*angles += turn - ground.angles;
				thing->SetAbsOrigin( *at );
				thing->PhysicsTouchTriggers();
			}
			ground.entity = under;
			ground.origin = under->GetAbsOrigin();
			ground.angles = turn;
		}
		return;
	}
	ground.entity = NULL;
	velocity->z -= sv_gravity.GetFloat() * time;
	*angles += *spin * time;
	trace_t tr;
	TraceBrushes( *at, *at + *velocity * time, box ? 3 : 0, thing, tr, true );
	if ( tr.fraction != 0 )
		*at = tr.endpos;
	if ( tr.allsolid )
	{
		velocity->Init();
		spin->Init();
	}
	else if ( tr.fraction != 1 )
	{
		*velocity -= tr.plane.normal * DotProduct( *velocity, tr.plane.normal );
		for ( int i = 0; i < 3; i++ )
			if ( fabs( ( *velocity )[i] ) < 0.1f )
				( *velocity )[i] = 0;
		if ( tr.plane.normal.z > 0.7f )
		{
			thing->SetGroundEntity( tr.m_pEnt );
			velocity->Init();
			spin->Init();
		}
	}
	thing->SetAbsOrigin( *at );
	thing->PhysicsTouchTriggers();
}

// The original's engine takes two steps of 0.1 seconds before a map begins (SV_SpawnServer)
void GN_FirstSteps( CBaseEntity *thing, bool box )
{
	if ( !CBaseEntity::IsPrecacheAllowed() )						// it came later
		return;
	GnGround ground;
	s_step = 0.1f;
	for ( int i = 0; i < 2; i++ )
	{
		Vector at = thing->GetAbsOrigin(), velocity = thing->GetAbsVelocity();
		QAngle angles = thing->GetAbsAngles(), spin = thing->GetLocalAngularVelocity();
		GN_Toss( thing, box, ground, &at, &velocity, &angles, &spin );
		thing->SetAbsVelocity( velocity );
	}
	s_step = 0;
}

bool GN_InBrush( CBaseEntity *brush, const Vector &at, const Vector &mins )
{
	trace_t tr;
	const Vector middle = at + mins + Vector( 32, 32, 32 );
	return !TraceHull( middle, middle, 2, atoi( STRING( brush->GetModelName() ) + 1 ), brush, tr ) || tr.startsolid;
}

int GN_ModelContents( int model, const Vector &at )
{
	GmHull hull;
	return s_collision.IsLoaded() && s_collision.GetHull( model, 0, hull ) ? GM_HullContents( hull, hull.first, at.Base() ) : GN_EMPTY;
}

int GN_Contents( const Vector &at )								// PM_PointContents
{
	const int world = GN_ModelContents( 0, at ), pool = world == GN_SOLID ? GN_EMPTY : GN_PoolAt( at );
	return pool != GN_EMPTY ? pool : world;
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
