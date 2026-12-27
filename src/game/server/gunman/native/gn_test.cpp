// Console commands for the regression test of the native maps (tools/ingame/native_test.py). Nothing in play uses them.
// Each runs within one console command, so that no monster moves meanwhile. They leave the map unfit for play: load another one afterwards.
#include "cbase.h"
#include "ai_basenpc.h"
#include "bone_setup.h"
#include "filesystem.h"
#include "igamemovement.h"
#include "in_buttons.h"
#include "movehelper_server.h"
#include "player.h"
#include "utlbuffer.h"
#include "gunman/native/gn_native.h"
#include "gn_weapon.h"
#include "gn_monster.h"
#include "networkstringtable_gamedll.h"
#include "usercmd.h"
#include "gn_level.h"
#include "ammodef.h"
#include "hl2_player.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

extern IGameMovement *g_pGameMovement;

static float Middle( CBasePlayer *player ) { return player->GetFlags() & FL_DUCKING ? 18 : 36; }

// The program that writes the reference, tools/movement/reference.cpp, knows the world, func_wall, func_water and ladders and nothing else
static void OnlyWalls()
{
	for ( CBaseEntity *it = gEntList.FirstEnt(); it; it = gEntList.NextEnt( it ) )
		if ( !it->IsWorld() && !it->IsPlayer() && it->GetSolid() != SOLID_NONE && !FClassnameIs( it, "func_wall" ) )
			it->AddSolidFlags( FSOLID_NOT_SOLID );
}

class CGnStart													// a friend of CBasePlayer
{
public:
	static void Water( CBasePlayer *player )
	{
		player->m_flWaterJumpTime = player->m_flSwimSoundTime = 0;
		player->RemoveFlag( FL_WATERJUMP );
	}
};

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
	CGnStart::Water( player );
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

extern const int g_gnRelations[GN_KINDS][GN_KINDS];

CON_COMMAND( gunman_native_tables, "Prints the original's tables as the native code uses them" )
{
	for ( int i = 0; i < GN_KINDS; i++ )
	{
		Msg( "GNTEST relation" );
		for ( int j = 0; j < GN_KINDS; j++ )
			Msg( " %d", g_gnRelations[i][j] );
		Msg( "\n" );
	}
	for ( int i = 0; i < ARRAYSIZE( g_gnSpecies ); i++ )
	{
		const GnSpecies &s = g_gnSpecies[i];
		Msg( "GNTEST species %d %d %d %d %d %d %d %d %g\n", s.gibs, s.blood, s.decal, s.moreGibs, s.gore, s.burst, s.abilities, s.movetype, s.view );
	}
	for ( int i = 0; i < ARRAYSIZE( g_gnGibs ); i++ )
		Msg( "GNTEST gibs %s %d %d %d %d\n", g_gnGibs[i].model ? g_gnGibs[i].model : "-", g_gnGibs[i].parts[0], g_gnGibs[i].parts[1], g_gnGibs[i].parts[2], g_gnGibs[i].parts[3] );
	for ( int i = 0; i < ARRAYSIZE( g_gnItems ); i++ )
	{
		const GnItem &item = g_gnItems[i];
		Msg( "GNTEST item %s %d %d %d %d %d %s %d %d\n", item.name, item.ammo ? item.ammo : -1, item.max, item.slot, item.position, item.id, item.customizes ? item.customizes : "Empty", item.settings, item.standard );
	}
	for ( int i = 1; i < GN_AMMO; i++ )								// as Source has taken them over
		Msg( "GNTEST ammo %s %d\n", g_gnAmmo[i].name, GetAmmoDef()->Index( g_gnAmmo[i].name ) > 0 ? GetAmmoDef()->MaxCarry( GetAmmoDef()->Index( g_gnAmmo[i].name ) ) : -1 );
}

// Everybody and everything on the map that has a kind: what each thinks of the others through Source's own functions
CON_COMMAND_F( gunman_native_relations, "Prints who is at odds with whom on this map", FCVAR_CHEAT )
{
	CUtlVector<CBaseEntity *> all;
	for ( CBaseEntity *it = gEntList.FirstEnt(); it; it = gEntList.NextEnt( it ) )
	{
		bool known = GN_KindOf( it ) == GN_NONE;
		for ( int i = 0; i < all.Count() && !known; i++ )
			known = all[i]->m_iClassname == it->m_iClassname;
		if ( !known )
			all.AddToTail( it );
	}
	for ( int i = 0; i < all.Count(); i++ )
	{
		CAI_BaseNPC *npc = all[i]->MyNPCPointer();
		for ( int j = 0; npc && j < all.Count(); j++ )
			if ( j != i )
				Msg( "GNTEST thinks %s %d %s %d relation %d priority %d enemy %d\n", npc->GetClassname(), GN_KindOf( npc ), all[j]->GetClassname(), GN_KindOf( all[j] ),
					npc->IRelationType( all[j] ), npc->IRelationPriority( all[j] ), npc->IsValidEnemy( all[j] ) );
	}
	Msg( "GNTEST relations done\n" );
}

CON_COMMAND_F( gunman_native_pickups, "Gives the player each kind of ammunition, empty, almost full and full, then what player_giveitems gives", FCVAR_CHEAT )
{
	CBasePlayer *player = UTIL_GetCommandClient();
	if ( !player || !GN_Native() )
		return;
	static const char *const names[] = { "ammo_buckshot", "ammo_chemical", "ammo_beamgunclip", "ammo_minigunClip", "ammo_dmlsingle", "ammo_dmlclip", "ammo_gaussclip" };
	for ( int i = 0; i < ARRAYSIZE( names ); i++ )
	{
		const int type = GetAmmoDef()->Index( g_gnAmmo[GN_FindPickup( names[i] )->ammo].name ), most = GetAmmoDef()->MaxCarry( type ), before = player->GetAmmoCount( type );
		int after[3];
		bool left = false;
		for ( int k = 0; k < 3; k++ )
		{
			player->SetAmmoCount( k == 0 ? 0 : most - ( k == 1 ), type );
			CBaseEntity *item = player->GiveNamedItem( names[i] );
			left = item && !item->IsMarkedForDeletion();
			after[k] = player->GetAmmoCount( type );
			if ( left )
				UTIL_Remove( item );
		}
		player->SetAmmoCount( before, type );
		Msg( "GNTEST pickup %s %d %d %d left %d\n", names[i], after[0], after[1], after[2], left );
	}
	const int health = player->GetHealth(), armor = player->ArmorValue();
	player->SetHealth( 50 );
	player->SetArmorValue( 0 );
	CBaseEntity *giver = CBaseEntity::CreateNoSpawn( "player_giveitems", player->GetAbsOrigin(), vec3_angle );
	giver->AddSpawnFlags( 0x7FFF );
	DispatchSpawn( giver );
	giver->Use( player, player, USE_TOGGLE, 0 );
	Msg( "GNTEST given health %d armor %d pistol %d dml %d\n", player->GetHealth(), player->ArmorValue(), player->Weapon_OwnsThisType( "weapon_gausspistol" ) != NULL,
		player->Weapon_OwnsThisType( "weapon_dml" ) != NULL );
	UTIL_Remove( giver );
	player->SetHealth( health );
	player->SetArmorValue( armor );
}

static int CountGibs()
{
	int count = 0;
	for ( CBaseEntity *it = NULL; ( it = gEntList.FindEntityByClassname( it, "gib" ) ) != NULL; )
		count++;
	return count;
}

CON_COMMAND_F( gunman_native_bursts, "Bursts one monster of each class and counts the pieces", FCVAR_CHEAT )
{
	CUtlVector<string_t> done;
	CUtlVector<CGnMonster *> all;
	for ( int i = 0; i < g_AI_Manager.NumAIs(); i++ )
	{
		CGnMonster *monster = dynamic_cast<CGnMonster *>( g_AI_Manager.AccessAIs()[i] );
		if ( monster && monster->IsAlive() && monster->m_takedamage != DAMAGE_NO && !done.HasElement( monster->m_iClassname ) )
		{
			done.AddToTail( monster->m_iClassname );
			all.AddToTail( monster );
		}
	}
	for ( int i = 0; i < all.Count(); i++ )
	{
		const int before = CountGibs(), species = all[i]->Species(), blood = all[i]->BloodColor(), kind = all[i]->Kind();
		CBaseEntity *world = GetContainingEntity( INDEXENT( 0 ) );
		all[i]->TakeDamage( CTakeDamageInfo( world, world, 1000, DMG_BLAST | DMG_ALWAYSGIB ) );
		Msg( "GNTEST burst %s kind %d species %d pieces %d blood %d\n", STRING( done[i] ), kind, species, CountGibs() - before, blood );
	}
	Msg( "GNTEST bursts done\n" );
}

// A hidden window gets no keys, so they are pressed here
CON_COMMAND_F( gunman_native_suit, "Prints what the suit does while the keys for sprinting, zoom and light are held", FCVAR_CHEAT )
{
	CHL2_Player *player = dynamic_cast<CHL2_Player *>( UTIL_GetCommandClient() );
	if ( !player )
		return;
	const int keys = IN_SPEED | IN_ZOOM, before = player->m_nButtons;
	player->ToggleZoom();
	player->FlashlightTurnOn();
	player->m_nButtons |= keys;
	player->m_afButtonPressed |= keys;
	static_cast<CBasePlayer *>( player )->PreThink();
	Msg( "GNTEST suit %d sprint %d zoom %d light %d hud %d maxspeed %g maxvelocity %g voice %d\n", player->IsSuitEquipped(), player->IsSprinting(), player->IsZooming(),
		player->FlashlightIsOn(), player->m_Local.m_iHideHUD & ( HIDEHUD_HEALTH | HIDEHUD_WEAPONSELECTION | HIDEHUD_CROSSHAIR ), player->MaxSpeed(),
		ConVarRef( "sv_maxvelocity" ).GetFloat(), SENTENCEG_Lookup( "!HEV_DMG4" ) >= 0 && SENTENCEG_GetIndex( "HEV_DEAD" ) >= 0 );
	player->m_nButtons = before;
	player->FlashlightTurnOff();
}

//-----------------------------------------------------------------------------
// The other half of tools/ingame/logic_test.py: like the runner's "watch"
//-----------------------------------------------------------------------------
class CGnWatch : public CAutoGameSystemPerFrame
{
public:
	CGnWatch() : CAutoGameSystemPerFrame( "GnWatch" ), m_file( FILESYSTEM_INVALID_HANDLE ) {}
	void Open( const char *name )
	{
		if ( m_file != FILESYSTEM_INVALID_HANDLE )
			filesystem->Close( m_file );
		m_file = name ? filesystem->Open( name, "wt", "MOD" ) : FILESYSTEM_INVALID_HANDLE;
	}
	virtual void FrameUpdatePostEntityThink()
	{
		if ( m_file == FILESYSTEM_INVALID_HANDLE )
			return;
		const CBaseEntity *player = UTIL_GetLocalPlayer();
		for ( CBaseEntity *it = gEntList.FirstEnt(); it; it = gEntList.NextEnt( it ) )
		{
			if ( it != player && V_strncmp( STRING( it->GetEntityName() ), "w_", 2 ) )
				continue;
			const Vector at = it->GetAbsOrigin() + Vector( 0, 0, it != player ? 0 : it->GetFlags() & FL_DUCKING ? 18 : 36 );
			const QAngle angles = it == player ? vec3_angle : it->GetAbsAngles();
			filesystem->FPrintf( m_file, "WATCH %.3f %s %.3f %.3f %.3f %.2f %.2f %.2f %d %d\n", gpGlobals->curtime, it == player ? "player" : STRING( it->GetEntityName() ),
				at.x, at.y, at.z, angles.x, angles.y, angles.z, it->IsAlive() || !it->IsNPC() ? it->GetHealth() : 0, it->GetSolid() == SOLID_BSP && !it->IsSolid() );
		}
		INetworkStringTable *styles = networkstringtable->FindTable( "lightstyles" );
		for ( int i = 32; styles && i < MIN( 64, styles->GetNumStrings() ); i++ )
		{
			const char *pattern = (const char *)styles->GetStringUserData( i, NULL );
			if ( pattern && *pattern )
				filesystem->FPrintf( m_file, "WATCH %.3f style%d %s\n", gpGlobals->curtime, i, pattern );
		}
	}
private:
	FileHandle_t m_file;
};
static CGnWatch s_watch;

CON_COMMAND_F( gunman_native_watch, "Writes down where things are, tick by tick, also on the next maps: <file in the mod folder>, or nothing to stop", FCVAR_CHEAT )
{
	s_watch.Open( args.ArgC() > 1 ? args[1] : NULL );
}

CON_COMMAND_F( gunman_native_time, "Prints the time of the map", FCVAR_CHEAT ) { Msg( "GNTEST time %.3f\n", gpGlobals->curtime ); }

CON_COMMAND_F( gunman_native_outline, "Prints where shots from the front meet the player, like the runner's \"outline\"", FCVAR_CHEAT )
{
	CBasePlayer *player = UTIL_GetLocalPlayer();
	if ( !player )
		return;
	Msg( "GNTEST OUTLINE sequence %s\n", player->GetSequenceName( player->GetSequence() ) );
	Vector forward, right;
	AngleVectors( QAngle( 0, player->EyeAngles().y, 0 ), &forward, &right, NULL );
	const Vector middle = player->GetAbsOrigin() + Vector( 0, 0, player->GetFlags() & FL_DUCKING ? 18 : 36 );
	for ( int z = 40; z >= -40; z -= 2 )
	{
		char line[50] = "";
		for ( int i = 0; i < 49; i++ )
		{
			const Vector from = middle + Vector( 0, 0, z ) + right * ( i - 24 ) + forward * 60;
			trace_t tr;
			Ray_t ray;
			ray.Init( from, from - forward * 120 );
			enginetrace->ClipRayToEntity( ray, MASK_SHOT, player, &tr );
			line[i] = tr.fraction == 1 ? '.' : (char)( '0' + tr.hitgroup );
		}
		Msg( "GNTEST OUTLINE %d %s\n", z, line );
	}
}

//-----------------------------------------------------------------------------
// The other half of tools/ingame/weapon_test.py: like the runner's "arsenal"
//-----------------------------------------------------------------------------
class CGnArsenal : public CAutoGameSystemPerFrame
{
public:
	CGnArsenal() : CAutoGameSystemPerFrame( "GnArsenal" ), m_file( FILESYSTEM_INVALID_HANDLE ) {}
	bool Open( const char *in, const char *out );
	void Close()
	{
		if ( m_file != FILESYSTEM_INVALID_HANDLE )
			filesystem->Close( m_file );
		m_file = FILESYSTEM_INVALID_HANDLE;
		g_gnPlay = NULL;
		g_gnHeard = NULL;
	}
	void Step( CBasePlayer *player, CUserCmd *command );
	void Heard( CBaseEntity *entity, const char *file ) { filesystem->FPrintf( m_file, "ARM %d sound %d %s\n", m_tick, entity == UTIL_GetLocalPlayer(), file ); }
	virtual void FrameUpdatePostEntityThink();
	virtual void LevelShutdownPreEntity() { Close(); }
private:
	static bool IsTarget( CBaseEntity *it ) { return !V_strncmp( STRING( it->GetEntityName() ), "w_", 2 ); }
	FileHandle_t m_file;
	CUtlBuffer m_schedule;
	int m_tick, m_left, m_buttons;
	QAngle m_view;
};
static CGnArsenal s_arsenal;
static void Step( CBasePlayer *player, CUserCmd *command ) { s_arsenal.Step( player, command ); }
static void Heard( CBaseEntity *entity, const char *file ) { s_arsenal.Heard( entity, file ); }

bool CGnArsenal::Open( const char *in, const char *out )
{
	Close();
	m_schedule.Clear();
	m_schedule.SetBufferType( true, false );
	if ( !filesystem->ReadFile( in, "MOD", m_schedule ) )
		return false;
	m_file = filesystem->Open( out, "wt", "MOD" );
	m_tick = m_left = m_buttons = 0;
	g_gnPlay = ::Step;
	g_gnHeard = ::Heard;
	return true;
}

void CGnArsenal::Step( CBasePlayer *player, CUserCmd *command )
{
	char line[256];
	while ( !m_left )
	{
		float v[5];
		int impulse;
		m_schedule.GetLine( line, sizeof( line ) );
		line[strcspn( line, "\r\n" )] = 0;
		if ( !m_schedule.IsValid() || !*line )
		{
			Close();
			Msg( "GNTEST arsenal done\n" );
			return;
		}
		if ( !V_strncmp( line, "phase ", 6 ) )
		{
			filesystem->FPrintf( m_file, "ARM phase %s\n", line + 6 );
			m_tick = 0;
		}
		else if ( !V_strncmp( line, "cmd give ", 9 ) )
			player->GiveNamedItem( line + 9 );
		else if ( !V_strncmp( line, "cmd ", 4 ) )
		{
			CCommand args;
			args.Tokenize( line + 4 );
			g_gnPlaying = true;
			player->ClientCommand( args );
			g_gnPlaying = false;
		}
		else if ( sscanf( line, "impulse %d", &impulse ) == 1 )
			command->impulse = impulse;
		else if ( sscanf( line, "place %f %f %f %f %f", &v[0], &v[1], &v[2], &v[3], &v[4] ) == 5 )
		{
			for ( CBaseEntity *it = gEntList.FirstEnt(); it; it = gEntList.NextEnt( it ) )
				if ( it == player || IsTarget( it ) )
					it->SetHealth( 100000 );
			player->SetArmorValue( 0 );
			player->SetAbsOrigin( Vector( v[0], v[1], v[2] - 36 ) );
			player->SetAbsVelocity( vec3_origin );
			player->SetGroundEntity( NULL );
			m_view = QAngle( v[3], v[4], 0 );
		}
		else if ( !V_strncmp( line, "use ", 4 ) )
		{
			CBaseEntity *it = gEntList.FindEntityByClassname( NULL, line + 4 );
			if ( it )
				it->Use( player, player, USE_TOGGLE, 0 );
		}
		else if ( sscanf( line, "view %f %f", &v[0], &v[1] ) == 2 )
			m_view = QAngle( v[0], v[1], 0 );
		else
			sscanf( line, "keys %d %d", &m_left, &m_buttons );
	}
	m_left--;
	m_tick++;
	command->buttons = m_buttons;
	command->viewangles = m_view;
	command->forwardmove = command->sidemove = command->upmove = 0;
	for ( CBaseEntity *it = gEntList.FirstEnt(); it; it = gEntList.NextEnt( it ) )	// the targets stand still
	{
		if ( !it->MyNPCPointer() || !IsTarget( it ) )
			continue;
		it->SetNextThink( TICK_NEVER_THINK );
		it->MyNPCPointer()->SetSequence( 0 );
		it->MyNPCPointer()->SetCycle( 0 );
		it->SetAbsVelocity( vec3_origin );
	}
}

void CGnArsenal::FrameUpdatePostEntityThink()
{
	CBasePlayer *player = UTIL_GetLocalPlayer();
	if ( m_file == FILESYSTEM_INVALID_HANDLE || !player || !m_tick )
		return;
	for ( CBaseEntity *it = gEntList.FirstEnt(); it; it = gEntList.NextEnt( it ) )
	{
		const Vector &at = it->GetAbsOrigin();
		if ( it == player || IsTarget( it ) )
			filesystem->FPrintf( m_file, "ARM %d health %s %d\n", m_tick, it == player ? "player" : STRING( it->GetEntityName() ), it->GetHealth() );
		else if ( !V_strncmp( it->GetClassname(), "vehicle_tank", 12 ) )
		{
			const bool model = it->GetBaseAnimating() != NULL;		// models have their pitch the other way round
			const QAngle angles = it->GetAbsAngles();
			const Vector speed = it->GetAbsVelocity();
			filesystem->FPrintf( m_file, "ARM %d tank %s %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %d\n", m_tick, it->GetClassname(), VectorExpand( at ),
				model ? -angles.x : angles.x, angles.y, angles.z, VectorExpand( speed ), model ? it->GetBaseAnimating()->GetSequence() : 0 );
		}
		else if ( ( it->GetOwnerEntity() == player || V_stristr( it->GetClassname(), "gren" ) ) && !it->IsEffectActive( EF_NODRAW ) && !it->IsBaseCombatWeapon() && it != player->GetViewModel() )
			filesystem->FPrintf( m_file, "ARM %d flies %s %d %.2f %.2f %.2f\n", m_tick, it->GetClassname(), it->entindex(), VectorExpand( at ) );
	}
	for ( int i = 1; i < GN_AMMO; i++ )
		filesystem->FPrintf( m_file, "ARM %d ammo %d %d\n", m_tick, i, player->GetAmmoCount( GetAmmoDef()->Index( g_gnAmmo[i].name ) ) );
	const CBaseViewModel *model = player->GetViewModel();
	filesystem->FPrintf( m_file, "ARM %d anim %d\n", m_tick, model ? const_cast<CBaseViewModel *>( model )->GetSequence() : -1 );
	if ( const CGnWeapon *weapon = dynamic_cast<CGnWeapon *>( player->GetActiveWeapon() ) )
		filesystem->FPrintf( m_file, "ARM %d heat %d\n", m_tick, weapon->Heat() );
	const Vector &speed = player->GetAbsVelocity();
	filesystem->FPrintf( m_file, "ARM %d speed %.1f %.1f %.1f\n", m_tick, VectorExpand( speed ) );
}

CON_COMMAND_F( gunman_native_play, "Plays a schedule of buttons and writes down what the weapons do: <input file> <output file>, both in the mod folder", FCVAR_CHEAT )
{
	if ( args.ArgC() != 3 || !GN_Native() || !s_arsenal.Open( args[1], args[2] ) )
		Msg( "GNTEST arsenal failed\n" );
}
