// Player movement: Gunman's own pm_shared.c, run from Source's movement interface.
#include "cbase.h"
#include "hl_gamemovement.h"
#include "in_buttons.h"
#include "movevars_shared.h"
#include "filesystem.h"
#include "igamesystem.h"
#include "engine/IEngineSound.h"
#include "gm_hull.h"
#include "gm_pmhost.h"
#ifdef CLIENT_DLL
#include "c_world.h"
#else
#include "gunman/gm_func_ladder.h"
#include "gunman/gm_movetest.h"
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static ConVar edgefriction( "edgefriction", "2", FCVAR_NOTIFY | FCVAR_REPLICATED, "Extra friction near ledges." );

//-----------------------------------------------------------------------------
// The original collision trees, from the game lump the map converter writes
//-----------------------------------------------------------------------------
static CGmCollision s_collision;

static bool LoadCollision( const char *map )
{
	const int lumpId = ( 'G' << 24 ) | ( 'M' << 16 ) | ( 'H' << 8 ) | 'L';
	s_collision.Clear();

	FileHandle_t file = filesystem->Open( map, "rb", "GAME" );
	if ( !file )
		return false;

	struct { int offset, length, version, code; } lump;
	struct { int id; unsigned short flags, version; int offset, length; } entry;
	int count = 0, fileSize = filesystem->Size( file );
	bool found = false;
	filesystem->Seek( file, 8 + 35 * sizeof( lump ), FILESYSTEM_SEEK_HEAD );	// LUMP_GAME_LUMP
	if ( filesystem->Read( &lump, sizeof( lump ), file ) == sizeof( lump ) && lump.length >= 4 )
	{
		filesystem->Seek( file, lump.offset, FILESYSTEM_SEEK_HEAD );
		filesystem->Read( &count, sizeof( count ), file );
		while ( !found && count-- > 0 && filesystem->Read( &entry, sizeof( entry ), file ) == sizeof( entry ) )
			found = entry.id == lumpId;
	}
	if ( found && entry.length > 0 && entry.offset > 0 && entry.length <= fileSize - entry.offset )
	{
		CUtlMemory<char> data( 0, entry.length );
		filesystem->Seek( file, entry.offset, FILESYSTEM_SEEK_HEAD );
		if ( filesystem->Read( data.Base(), entry.length, file ) == entry.length )
			s_collision.Load( data.Base(), entry.length );
	}
	filesystem->Close( file );
	return s_collision.IsLoaded();
}

class CGmCollisionSystem : public CAutoGameSystem
{
public:
	CGmCollisionSystem() : CAutoGameSystem( "GunmanCollision" ) {}

	virtual void LevelInitPreEntity()
	{
		char path[MAX_PATH];
#ifdef CLIENT_DLL
		Q_strncpy( path, engine->GetLevelName(), sizeof( path ) );
#else
		Q_snprintf( path, sizeof( path ), "maps/%s.bsp", STRING( gpGlobals->mapname ) );

		// Everything pm_shared.c can play
		static const char *const sets[] = { "step", "metal", "dirt", "duct", "grate", "tile", "slosh", "wade", "ladder", "swim" };
		for ( int i = 0; i < ARRAYSIZE( sets ); i++ )
		{
			for ( int k = 1; k <= ( Q_strcmp( sets[i], "tile" ) ? 4 : 5 ); k++ )
				CBaseEntity::PrecacheSound( UTIL_VarArgs( "player/pl_%s%d.wav", sets[i], k ) );
		}
		CBaseEntity::PrecacheSound( "player/pl_fallpain3.wav" );
		CBaseEntity::PrecacheSound( "common/bodysplat.wav" );
#endif
		if ( !LoadCollision( path ) )
			Warning( "%s has no Gunman collision data: using HL2's movement\n", path );
	}

	virtual void LevelShutdownPostEntity() { s_collision.Clear(); }
};
static CGmCollisionSystem s_collisionSystem;

//-----------------------------------------------------------------------------
// Services for the movement code
//-----------------------------------------------------------------------------
static CBasePlayer *s_player;
static Vector s_soundOrigin;

static void HostPlaySound( int channel, const char *sample, float volume, float attenuation, int pitch )
{
	// Same channel numbers in both engines
	MoveHelper()->StartSound( s_soundOrigin, channel, sample, volume, ATTN_TO_SNDLVL( attenuation ), 0, pitch );
}

static const char *HostTraceTexture( const float start[3], const float end[3] )
{
	static char name[32];
	static const struct { const char *converted, *original; } marks[] =
		{ { "mask_", "{" }, { "liquid_", "!" }, { "anim_", "+" }, { "glow_", "~" } };	// as named by the converter
	trace_t tr;
	UTIL_TraceLine( Vector( start[0], start[1], start[2] ), Vector( end[0], end[1], end[2] ), CONTENTS_SOLID, s_player,
		COLLISION_GROUP_PLAYER_MOVEMENT, &tr );
	if ( tr.fraction == 1.0f || !tr.surface.name )
		return NULL;
	const char *file = V_UnqualifiedFileName( tr.surface.name ), *mark = "";
	for ( int i = 0; i < ARRAYSIZE( marks ); i++ )
	{
		int length = Q_strlen( marks[i].converted );
		if ( !Q_strnicmp( file, marks[i].converted, length ) )
		{
			file += length;
			mark = marks[i].original;
			break;
		}
	}
	Q_snprintf( name, sizeof( name ), "%s%s", mark, file );
	return name;
}

static int HostRandomInt( int low, int high ) { return random->RandomInt( low, high ); }

static char *HostLoadFile( const char *path, int *length )
{
	FileHandle_t file = filesystem->Open( path, "rb", "GAME" );
	if ( !file )
		return NULL;
	*length = filesystem->Size( file );
	char *data = new char[*length + 1];
	data[filesystem->Read( data, *length, file )] = 0;
	filesystem->Close( file );
	return data;
}
static void HostFreeFile( char *data ) { delete[] data; }
static void HostPrint( const char *text ) { DevMsg( "%s", text ); }
static double HostSeconds( void )
{
#ifndef CLIENT_DLL
	if ( GM_MoveTestSeconds() > 0 )
		return GM_MoveTestSeconds();
#endif
	return Plat_FloatTime();
}

static const GmHost s_gmHost = { HostPlaySound, HostTraceTexture, HostRandomInt, HostLoadFile, HostFreeFile, HostPrint, HostSeconds };

static void ToArray( const Vector &v, float out[3] ) { out[0] = v.x; out[1] = v.y; out[2] = v.z; }
static void ToArray( const QAngle &v, float out[3] ) { out[0] = v.x; out[1] = v.y; out[2] = v.z; }
static Vector ToVector( const float v[3] ) { return Vector( v[0], v[1], v[2] ); }
static QAngle ToAngle( const float v[3] ) { return QAngle( v[0], v[1], v[2] ); }

static void Describe( CBaseEntity *entity, GmEntity &out )
{
	const char *model = STRING( entity->GetModelName() );
	V_memset( &out, 0, sizeof( out ) );
	out.tag = entity;
	out.model = model && model[0] == '*' ? Q_atoi( model + 1 ) : -1;
	out.player = entity->IsPlayer() ? entity->entindex() : 0;
	ToArray( entity->GetAbsOrigin(), out.origin );
	ToArray( entity->GetAbsAngles(), out.angles );
	ToArray( entity->CollisionProp()->OBBMins(), out.mins );
	ToArray( entity->CollisionProp()->OBBMaxs(), out.maxs );
}

//-----------------------------------------------------------------------------
class CGunmanGameMovement : public CHL2GameMovement
{
	typedef CHL2GameMovement BaseClass;

public:
	virtual void ProcessMovement( CBasePlayer *pPlayer, CMoveData *pMove );

private:
	int GatherEntities( CBasePlayer *pPlayer, const Vector &center, GmEntity *ents, int max );
	void Land( CBasePlayer *pPlayer, float speed, int watertype );
};

// What the player could touch this frame: the world, and solid things within 256 units (as in the original engine).
int CGunmanGameMovement::GatherEntities( CBasePlayer *pPlayer, const Vector &center, GmEntity *ents, int max )
{
	V_memset( &ents[0], 0, sizeof( ents[0] ) );
#ifdef CLIENT_DLL
	ents[0].tag = GetClientWorldEntity();
	return 1;				// single player doesn't predict on the client
#else
	ents[0].tag = GetContainingEntity( INDEXENT( 0 ) );
	int count = 1;
	CBaseEntity *list[256];
	const Vector reach( 256, 256, 256 );
	int found = UTIL_EntitiesInBox( list, ARRAYSIZE( list ), center - reach, center + reach, 0 );
	for ( int i = 0; i < found && count < max; i++ )
	{
		CBaseEntity *entity = list[i];
		if ( entity == pPlayer || !entity->IsSolid() || entity->GetOwnerEntity() == pPlayer
			|| !g_pGameRules->ShouldCollide( COLLISION_GROUP_PLAYER_MOVEMENT, entity->GetCollisionGroup() ) )
			continue;
		Describe( entity, ents[count++] );
	}
	return count;
#endif
}

// The fall damage from CBasePlayer::PostThink
void CGunmanGameMovement::Land( CBasePlayer *pPlayer, float speed, int watertype )
{
#ifndef CLIENT_DLL
	if ( pPlayer->GetHealth() <= 0 || speed <= PLAYER_MAX_SAFE_FALL_SPEED || watertype == GM_WATER )
		return;
	pPlayer->m_Local.m_flFallVelocity = speed;		// the game rules read it from here
	float damage = g_pGameRules->FlPlayerFallDamage( pPlayer );
	pPlayer->m_Local.m_flFallVelocity = 0;
	if ( damage > pPlayer->GetHealth() )
		MoveHelper()->StartSound( s_soundOrigin, CHAN_ITEM, "common/bodysplat.wav", 1, ATTN_TO_SNDLVL( ATTN_NORM ), 0, PITCH_NORM );
	if ( damage > 0 )
	{
		CBaseEntity *world = GetContainingEntity( INDEXENT( 0 ) );
		pPlayer->TakeDamage( CTakeDamageInfo( world, world, damage, DMG_FALL ) );
		pPlayer->m_Local.m_vecPunchAngle.SetX( 0 );
	}
#endif
}

void CGunmanGameMovement::ProcessMovement( CBasePlayer *pPlayer, CMoveData *pMove )
{
	int moveType = pPlayer->GetMoveType();
	if ( !s_collision.IsLoaded() || moveType == MOVETYPE_OBSERVER || moveType == MOVETYPE_ISOMETRIC )
	{
		BaseClass::ProcessMovement( pPlayer, pMove );
		return;
	}

	s_player = player = pPlayer;
	mv = pMove;
	MoveHelper()->ResetTouchList();
	pMove->m_outWishVel.Init();
	pMove->m_outJumpVel.Init();
	pMove->m_outStepHeight = 0;

	static GmPlayer pm;
	V_memset( &pm, 0, sizeof( pm ) );
#ifndef CLIENT_DLL
	if ( GM_MoveTestInput( pPlayer, pMove ) )		// a test starts here: forget the past
	{
		moveType = pPlayer->GetMoveType();
		pPlayer->m_surfaceFriction = 1;
		pPlayer->m_flWaterJumpTime = pPlayer->m_flStepSoundTime = pPlayer->m_flSwimSoundTime = 0;
	}
#endif

	const int flags = pPlayer->GetFlags();
	pm.flags = ( flags & FL_ONGROUND ? GM_FL_ONGROUND : 0 ) | ( flags & FL_DUCKING ? GM_FL_DUCKING : 0 )
		| ( flags & FL_WATERJUMP ? GM_FL_WATERJUMP : 0 ) | ( flags & FL_FROZEN ? GM_FL_FROZEN : 0 )
		| ( flags & FL_ONTRAIN ? GM_FL_ONTRAIN : 0 );
	const float halfBefore = GM_HalfHeight( pm.flags );

	pm.index = pPlayer->entindex() - 1;
	pm.time = gpGlobals->curtime * 1000.0f;
	pm.msec = (int)( gpGlobals->frametime * 1000.0f + 0.5f );
	ToArray( pMove->m_vecViewAngles, pm.viewangles );
	pm.forwardmove = pMove->m_flForwardMove;
	pm.sidemove = pMove->m_flSideMove;
	pm.upmove = pMove->m_flUpMove;
	pm.buttons = pMove->m_nButtons & 0x7fff;		// the same bits in both engines up to IN_ALT1
	pm.oldbuttons = pMove->m_nOldButtons & 0x7fff;
	pm.dead = pPlayer->pl.deadflag || pPlayer->GetHealth() <= 0;

	// GoldSrc's origin is the middle of the player, Source's is between the feet.
	ToArray( pMove->GetAbsOrigin() + Vector( 0, 0, halfBefore ), pm.origin );
	ToArray( pMove->m_vecVelocity, pm.velocity );
	ToArray( pPlayer->GetBaseVelocity(), pm.basevelocity );
	ToArray( pPlayer->m_vecWaterJumpVel, pm.movedir );
	ToArray( (const QAngle &)pPlayer->m_Local.m_vecPunchAngle, pm.punchangle );
	pm.viewheight = pPlayer->GetViewOffset().z - halfBefore;
	pm.ducktime = pPlayer->m_Local.m_flDucktime;
	pm.induck = pPlayer->m_Local.m_bDucking;
	pm.steptime = (int)pPlayer->m_flStepSoundTime;
	pm.stepleft = pPlayer->m_Local.m_nStepside;
	pm.fallvelocity = pPlayer->m_Local.m_flFallVelocity;
	pm.swimtime = pPlayer->m_flSwimSoundTime;
	pm.gravity = pPlayer->GetGravity();
	pm.friction = pPlayer->m_surfaceFriction;
	pm.waterjumptime = pPlayer->m_flWaterJumpTime;
	pm.waterlevel = pPlayer->GetWaterLevel();
	pm.movetype = moveType == MOVETYPE_WALK ? GM_MOVE_WALK : moveType == MOVETYPE_LADDER || moveType == MOVETYPE_FLY ? GM_MOVE_FLY
		: moveType == MOVETYPE_NOCLIP ? GM_MOVE_NOCLIP : moveType == MOVETYPE_NONE ? GM_MOVE_NONE : GM_MOVE_TOSS;

	GmMoveVars vars;
	vars.gravity = GetCurrentGravity();
	vars.stopspeed = sv_stopspeed.GetFloat();
	vars.maxspeed = sv_maxspeed.GetFloat();		// the player's own limit belongs to HL2's sprinting
	vars.accelerate = sv_accelerate.GetFloat();
	vars.airaccelerate = sv_airaccelerate.GetFloat();
	vars.wateraccelerate = sv_wateraccelerate.GetFloat();
	vars.friction = sv_friction.GetFloat();
	vars.edgefriction = edgefriction.GetFloat();
	vars.waterfriction = sv_waterfriction.GetFloat();
	vars.bounce = sv_bounce.GetFloat();
	vars.stepsize = sv_stepsize.GetFloat();
	vars.maxvelocity = sv_maxvelocity.GetFloat();
	vars.rollangle = sv_rollangle.GetFloat();
	vars.rollspeed = sv_rollspeed.GetFloat();

	static GmEntity ents[256], ladders[64];
	int ladderCount = 0;
	s_soundOrigin = ToVector( pm.origin );
	int count = GatherEntities( pPlayer, s_soundOrigin, ents, ARRAYSIZE( ents ) );
#ifndef CLIENT_DLL
	for ( int i = 0; i < CGmFuncLadder::AutoList().Count() && ladderCount < ARRAYSIZE( ladders ); i++ )
		Describe( static_cast<CGmFuncLadder *>( CGmFuncLadder::AutoList()[i] ), ladders[ladderCount++] );
	const bool server = true;
#else
	const bool server = false;
#endif
	const float fallSpeed = flags & FL_ONGROUND ? 0 : -pm.velocity[2];	// as CBasePlayer::PreThink notes it

	GM_RunMovement( s_gmHost, s_collision, vars, ents, count, ladders, ladderCount, pm, server );

	const float halfAfter = GM_HalfHeight( pm.flags );
	pMove->SetAbsOrigin( ToVector( pm.origin ) - Vector( 0, 0, halfAfter ) );
	pMove->m_vecVelocity = ToVector( pm.velocity );
	pMove->m_vecAngles = ToAngle( pm.angles );
	pMove->m_nOldButtons = pMove->m_nButtons;
	s_soundOrigin = ToVector( pm.origin );

	pPlayer->SetBaseVelocity( ToVector( pm.basevelocity ) );
	pPlayer->m_vecWaterJumpVel = ToVector( pm.movedir );
	pPlayer->m_Local.m_vecPunchAngle = ToAngle( pm.punchangle );
	pPlayer->m_Local.m_vecPunchAngleVel = vec3_angle;
	pPlayer->SetViewOffset( Vector( 0, 0, pm.viewheight + halfAfter ) );
	pPlayer->m_Local.m_flDucktime = pm.ducktime;
	pPlayer->m_Local.m_bDucking = pm.induck != 0;
	pPlayer->m_Local.m_bDucked = ( pm.flags & GM_FL_DUCKING ) != 0;
	pPlayer->m_flStepSoundTime = pm.steptime;
	pPlayer->m_Local.m_nStepside = pm.stepleft;
	pPlayer->m_Local.m_flFallVelocity = pm.fallvelocity;
	pPlayer->m_flSwimSoundTime = pm.swimtime;
	pPlayer->SetGravity( pm.gravity );
	pPlayer->m_surfaceFriction = pm.friction;
	pPlayer->m_flWaterJumpTime = pm.waterjumptime;
	pPlayer->SetWaterLevel( pm.waterlevel );
	pPlayer->SetWaterType( pm.watertype == GM_WATER ? CONTENTS_WATER : pm.watertype == GM_SLIME ? CONTENTS_SLIME : CONTENTS_EMPTY );

	if ( pm.flags & GM_FL_DUCKING )
		pPlayer->AddFlag( FL_DUCKING );
	else
		pPlayer->RemoveFlag( FL_DUCKING );
	if ( pm.flags & GM_FL_WATERJUMP )
		pPlayer->AddFlag( FL_WATERJUMP );
	else
		pPlayer->RemoveFlag( FL_WATERJUMP );

	if ( pm.movetype == GM_MOVE_FLY && moveType != MOVETYPE_FLY )
		pPlayer->SetMoveType( MOVETYPE_LADDER );
	else if ( pm.movetype == GM_MOVE_WALK && moveType != MOVETYPE_WALK )
		pPlayer->SetMoveType( MOVETYPE_WALK );

	pPlayer->SetGroundEntity( pm.ground >= 0 && pm.ground < count ? (CBaseEntity *)ents[pm.ground].tag : NULL );

	for ( int i = 0; i < pm.touches; i++ )
	{
		if ( pm.touch[i].ent <= 0 || pm.touch[i].ent >= count )
			continue;
		trace_t tr;
		V_memset( &tr, 0, sizeof( tr ) );
		tr.m_pEnt = (CBaseEntity *)ents[pm.touch[i].ent].tag;
		tr.endpos = tr.startpos = ToVector( pm.touch[i].endpos );
		tr.plane.normal = ToVector( pm.touch[i].normal );
		tr.contents = CONTENTS_SOLID;
		MoveHelper()->AddToTouched( tr, ToVector( pm.touch[i].velocity ) );
	}

	if ( pm.ground >= 0 )
		Land( pPlayer, fallSpeed, pm.watertype );
#ifndef CLIENT_DLL
	GM_MoveTestRecord( pm );
#endif
}

static CGunmanGameMovement g_GameMovement;
IGameMovement *g_pGameMovement = ( IGameMovement * )&g_GameMovement;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CGameMovement, IGameMovement, INTERFACENAME_GAMEMOVEMENT, g_GameMovement );
