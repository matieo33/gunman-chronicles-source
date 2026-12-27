// Console commands for the regression test of the native maps (tools/ingame/native_test.py). Nothing in play uses them.
// Each runs within one console command, so that no monster moves meanwhile. They leave the map unfit for play: load another one afterwards.
#include "cbase.h"
#include "ai_basenpc.h"
#include "bone_setup.h"
#include "filesystem.h"
#include "igamemovement.h"
#include "movehelper_server.h"
#include "player.h"
#include "utlbuffer.h"
#include "gunman/native/gn_native.h"
#include "gn_weapon.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

extern IGameMovement *g_pGameMovement;

static float Middle( CBasePlayer *player ) { return player->GetFlags() & FL_DUCKING ? 18 : 36; }

// The program that writes the reference, tools/movement/reference.cpp, knows the world, func_wall and ladders and nothing else
static void OnlyWalls()
{
	for ( CBaseEntity *it = gEntList.FirstEnt(); it; it = gEntList.NextEnt( it ) )
		if ( !it->IsWorld() && !it->IsPlayer() && it->GetSolid() != SOLID_NONE && !FClassnameIs( it, "func_wall" ) )
			it->AddSolidFlags( FSOLID_NOT_SOLID );
}

static void Start( CBasePlayer *player, CMoveData &move, const Vector &at )
{
	V_memset( &move, 0, sizeof( move ) );
	player->RemoveFlag( FL_DUCKING );
	player->SetGroundEntity( NULL );
	player->SetViewOffset( Vector( 0, 0, 64 ) );
	player->SetBaseVelocity( vec3_origin );
	player->SetMoveType( MOVETYPE_WALK );
	player->SetHealth( 100000 );									// falls must not end the test
	player->SetWaterLevel( 0 );
	player->m_Local.m_bDucking = player->m_Local.m_bDucked = false;
	player->m_Local.m_flDucktime = 0;
	player->m_Local.m_flFallVelocity = 0;
	player->m_Local.m_vecPunchAngle = vec3_angle;
	move.m_nPlayerHandle = player;
	move.m_bFirstRunOfFunctions = true;
	move.SetAbsOrigin( at - Vector( 0, 0, 36 ) );
}

// Input: "start x y z" (middle of the player), then "ticks buttons forward side up pitch yaw". Output: as tools/movement/reference.cpp writes it.
CON_COMMAND_F( gunman_native_move, "Plays a movement test: <input file> <output file>, both in the mod folder", FCVAR_CHEAT )
{
	CBasePlayer *player = UTIL_GetCommandClient();
	CUtlBuffer text( 0, 0, CUtlBuffer::TEXT_BUFFER ), log( 0, 0, CUtlBuffer::TEXT_BUFFER );
	if ( !player || !GN_Native() || args.ArgC() != 3 || !filesystem->ReadFile( args[1], "MOD", text ) )
	{
		Msg( "GNTEST move failed: needs a native map, an input file and an output file\n" );
		return;
	}
	OnlyWalls();
	const float curtime = gpGlobals->curtime, frametime = gpGlobals->frametime;
	gpGlobals->frametime = 0.015f;
	MoveHelperServer()->SetHost( player );
	CMoveData move;
	Start( player, move, player->GetAbsOrigin() );
	char line[256];
	int total = 0;
	while ( text.IsValid() )
	{
		text.GetLine( line, sizeof( line ) );
		float v[5];
		int ticks, buttons;
		if ( sscanf( line, "start %f %f %f", &v[0], &v[1], &v[2] ) == 3 )
		{
			Start( player, move, Vector( v[0], v[1], v[2] ) );
			continue;
		}
		if ( sscanf( line, "%d %d %f %f %f %f %f", &ticks, &buttons, &v[0], &v[1], &v[2], &v[3], &v[4] ) != 7 )
			continue;
		for ( ; ticks > 0; ticks--, total++ )
		{
			gpGlobals->curtime += 0.015f;
			move.m_nButtons = buttons;
			move.m_flForwardMove = v[0];
			move.m_flSideMove = v[1];
			move.m_flUpMove = v[2];
			move.m_vecOldAngles = move.m_vecAngles;
			move.m_vecAngles = move.m_vecViewAngles = move.m_vecAbsViewAngles = QAngle( v[3], v[4], 0 );
			move.m_flClientMaxSpeed = player->MaxSpeed();
			g_pGameMovement->ProcessMovement( player, &move );
			const Vector at = move.GetAbsOrigin();
			const float middle = Middle( player );
			const int type = player->GetMoveType();
			log.Printf( "%.9g %.9g %.9g %.9g %.9g %.9g %d %d %d %.9g %.9g\n", at.x, at.y, at.z + middle, VectorExpand( move.m_vecVelocity ),
				player->GetGroundEntity() != NULL, player->GetFlags() & FL_DUCKING ? 1 : 0, type == MOVETYPE_WALK ? 3 : type == MOVETYPE_LADDER ? 5 : 100 + type,
				player->GetViewOffset().z - middle, player->m_Local.m_vecPunchAngle->z );
		}
	}
	MoveHelperServer()->ResetTouchList();
	MoveHelperServer()->SetHost( NULL );
	gpGlobals->curtime = curtime;
	gpGlobals->frametime = frametime;
	Msg( "GNTEST move %d ticks %s\n", total, filesystem->WriteFile( args[2], "MOD", log ) ? "written" : "not written" );
}

//-----------------------------------------------------------------------------
// One single shot of the pistol at every part of the body of one monster of each class
//-----------------------------------------------------------------------------
static bool FindPart( CBasePlayer *player, CAI_BaseNPC *npc, int group )
{
	CStudioHdr *model = npc->GetModelPtr();
	const mstudiohitboxset_t *set = model ? model->pHitboxSet( npc->GetHitboxSet() ) : NULL;
	for ( int i = 0; set && i < set->numhitboxes; i++ )
	{
		const mstudiobbox_t *box = set->pHitbox( i );
		if ( box->group != group )
			continue;
		matrix3x4_t bone;
		npc->GetBoneTransform( box->bone, bone );
		Vector target;
		VectorTransform( ( box->bbmin + box->bbmax ) * 0.5f, bone, target );
		for ( int k = 0; k < 16; k++ )
		{
			const float angle = k * M_PI_F / 8;
			const Vector at = npc->GetAbsOrigin() + Vector( cosf( angle ) * 110, sinf( angle ) * 110, 4 );
			trace_t tr;
			UTIL_TraceHull( at, at, VEC_HULL_MIN, VEC_HULL_MAX, MASK_PLAYERSOLID, player, COLLISION_GROUP_PLAYER_MOVEMENT, &tr );
			if ( tr.startsolid )
				continue;
			const Vector eye = at + Vector( 0, 0, 64 );
			QAngle angles;
			Vector forward;
			VectorAngles( target - eye, angles );
			AngleVectors( angles, &forward );						// as the shot goes
			UTIL_TraceLine( eye, eye + forward * 8192, MASK_SHOT, player, COLLISION_GROUP_NONE, &tr );
			if ( tr.m_pEnt != npc || tr.hitgroup != group )
				continue;
			player->SetAbsOrigin( at );
			player->SetViewOffset( Vector( 0, 0, 64 ) );
			player->m_Local.m_vecPunchAngle = vec3_angle;
			player->pl.v_angle = angles;
			return true;
		}
	}
	return false;
}

CON_COMMAND_F( gunman_native_shots, "Shoots at every part of one monster of each class and prints the damage", FCVAR_CHEAT )
{
	CBasePlayer *player = UTIL_GetCommandClient();
	CGnWeapon *weapon = player ? dynamic_cast<CGnWeapon *>( player->GetActiveWeapon() ) : NULL;
	if ( !weapon || weapon->Id() != 30 )
	{
		Msg( "GNTEST shots failed: needs a native map and the pistol in the hand\n" );
		return;
	}
	weapon->Customize( 1, 1 );
	CUtlVector<string_t> done;
	for ( int i = 0; i < g_AI_Manager.NumAIs(); i++ )
	{
		CAI_BaseNPC *npc = g_AI_Manager.AccessAIs()[i];
		if ( !npc->IsAlive() || npc->m_takedamage == DAMAGE_NO || done.HasElement( npc->m_iClassname ) )
			continue;
		CStudioHdr *model = npc->GetModelPtr();
		const mstudiohitboxset_t *set = model ? model->pHitboxSet( npc->GetHitboxSet() ) : NULL;
		CUtlVector<int> groups;
		for ( int k = 0; set && k < set->numhitboxes; k++ )
			if ( !groups.HasElement( set->pHitbox( k )->group ) )
				groups.AddToTail( set->pHitbox( k )->group );
		for ( int g = 0; g < groups.Count(); g++ )
		{
			npc->SetHealth( 5000 );									// it has to live through all of them
			if ( !FindPart( player, npc, groups[g] ) )
				continue;
			if ( !done.HasElement( npc->m_iClassname ) )
				done.AddToTail( npc->m_iClassname );
			player->SetAmmoCount( 100, weapon->GetPrimaryAmmoType() );
			CTakeDamageInfo info;
			const float multiplier = npc->GetHitgroupDamageMultiplier( groups[g], info );
			weapon->PrimaryAttack();
			Msg( "GNTEST shot %s group %d health %d multiplier %.3f ammo %d\n", npc->GetClassname(), groups[g], 5000 - npc->GetHealth(), multiplier,
				100 - player->GetAmmoCount( weapon->GetPrimaryAmmoType() ) );
		}
	}
	Msg( "GNTEST shots done\n" );
}
