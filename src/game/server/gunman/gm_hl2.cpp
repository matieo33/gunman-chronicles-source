// EXPERIMENT (branch experiment/hl2-sandbox): the original's guns in Half-Life 2.
//
// HL2 runs its map, its creatures and its player as always. The original code runs beside it on an empty map (goldsrc/gm_sandbox.cpp)
// and only has the player's guns and what flies out of them. Its traces are answered here, with HL2's hit boxes. Whatever they hit
// that can be hurt or pushed gets a stand-in in the original's world; the stand-in reports the damage and HL2 deals it.
// HL2's own guns become the original's when the player takes them. The gravity gun and the bugbait stay: the game needs them.
#include "cbase.h"
#include "player.h"
#include "usercmd.h"
#include "in_buttons.h"
#include "ammodef.h"
#include "soundent.h"
#include "takedamageinfo.h"
#include "basecombatweapon.h"
#include "ai_basenpc.h"
#include "decals.h"
#include "vphysics_interface.h"
#include "vehicle_base.h"
#include "gm_hl2.h"
#include "gm_proxy.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static ConVar gunman_sandbox( "gunman_sandbox", "1", FCVAR_ARCHIVE, "Gunman: its guns on maps that are not its own. Read when a map starts" );
static ConVar gunman_arsenal( "gunman_arsenal", "1", FCVAR_ARCHIVE, "Gunman, on HL2's maps: 1 all guns from the start, 0 they are found where HL2 has its own" );
static ConVar gunman_damage( "gunman_damage", "1", FCVAR_ARCHIVE, "Gunman, on HL2's maps: damage of its guns is multiplied by this" );

struct StandIn
{
	int index;							// in the original's world
	EHANDLE owner;						// whom it stands for
	trace_t hit;						// the last trace that met him
	int hitTick;
};
struct Injury { int stand; float damage; int bits; Vector from; };

static bool s_sandbox, s_tool, s_newGame;
static CBaseCombatWeapon *s_lesson;		// a tool that HL2 now shows how to use
static StandIn s_stands[GM_STANDINS];
static int s_standCount;
static CUtlVector<Injury> s_injuries;
static CUtlVector<char> s_carried;		// the player's state on his way to the next map

bool GM_Sandbox() { return s_sandbox; }
static Vector ToVector( const float v[3] ) { return Vector( v[0], v[1], v[2] ); }
static CBasePlayer *Player() { return UTIL_PlayerByIndex( 1 ); }

//-----------------------------------------------------------------------------
// Stand-ins
//-----------------------------------------------------------------------------
static bool IsTarget( CBaseEntity *e )
{
	if ( !e || e->IsWorld() || e->IsPlayer() || e->IsMarkedForDeletion() || dynamic_cast<IGmShown *>( e ) )
		return false;
	if ( e->IsNPC() )
		return e->m_takedamage != DAMAGE_NO || e->IsAlive();
	return e->m_takedamage != DAMAGE_NO || ( e->GetMoveType() == MOVETYPE_VPHYSICS && e->VPhysicsGetObject() );
}

static void Place( StandIn &s )
{
	CBaseEntity *e = s.owner;
	if ( !e )
	{
		GM_PlaceStandIn( s.index, NULL, NULL, NULL, GM_STAND_THING );
		return;
	}
	GmStandKind kind = GM_STAND_THING;
	if ( CAI_BaseNPC *npc = e->MyNPCPointer() )
	{
		CBasePlayer *player = Player();
		const Disposition_t feels = player ? npc->IRelationType( player ) : D_NU;
		kind = !npc->IsAlive() ? GM_STAND_THING : feels == D_HT || feels == D_FR ? GM_STAND_ENEMY : GM_STAND_FRIEND;
	}
	Vector mins, maxs;
	e->CollisionProp()->WorldSpaceAABB( &mins, &maxs );
	const Vector middle = ( mins + maxs ) * 0.5f, half = ( maxs - mins ) * 0.5f, low = -half;
	GM_PlaceStandIn( s.index, middle.Base(), low.Base(), half.Base(), kind );
}

static int StandInOf( CBaseEntity *e, bool make )		// number in s_stands, or -1
{
	int empty = -1, far_ = -1;
	float distance = -1;
	CBasePlayer *player = Player();
	for ( int i = 0; i < s_standCount; i++ )
	{
		CBaseEntity *owner = s_stands[i].owner;
		if ( owner == e )
			return i;
		if ( !owner )
			empty = i;
		else if ( player && s_stands[i].hitTick != gpGlobals->tickcount )
		{
			const float d = owner->GetAbsOrigin().DistToSqr( player->GetAbsOrigin() );
			if ( d > distance )
				distance = d, far_ = i;
		}
	}
	const int i = empty >= 0 ? empty : make ? far_ : -1;
	if ( i >= 0 )
	{
		s_stands[i].owner = e;
		s_stands[i].hitTick = -1;
		Place( s_stands[i] );
	}
	return i;
}

// Explosions ask for what is near without a trace, so everything near the player or one of his projectiles has a stand-in
static void Surround( CBasePlayer *player )
{
	for ( int i = 0; i < s_standCount; i++ )
	{
		CBaseEntity *owner = s_stands[i].owner;
		if ( owner && !IsTarget( owner ) )
			s_stands[i].owner = NULL;
		Place( s_stands[i] );
	}
	static CUtlVector<Vector> places;
	places.RemoveAll();
	places.AddToTail( player->GetAbsOrigin() );
	for ( int i = 2; i < GM_EntityCount() && places.Count() < 24; i++ )
	{
		GmEntityInfo info;
		if ( GM_GetEntityInfo( i, info ) && !info.nodraw && !info.beam && info.model && !info.follow )
			places.AddToTail( ToVector( info.origin ) );
	}
	for ( int creatures = 1; creatures >= 0; creatures-- )
		for ( CBaseEntity *e = gEntList.FirstEnt(); e; e = gEntList.NextEnt( e ) )
		{
			if ( ( e->IsNPC() ? 1 : 0 ) != creatures || !e->IsSolid() || !IsTarget( e ) )
				continue;
			for ( int k = 0; k < places.Count(); k++ )
				if ( e->GetAbsOrigin().DistToSqr( places[k] ) < Square( k ? 600.0f : creatures ? 2048.0f : 800.0f ) )
				{
					if ( StandInOf( e, false ) < 0 )
						return;							// all taken
					break;
				}
		}
}

//-----------------------------------------------------------------------------
// The world, as the original's code asks for it
//-----------------------------------------------------------------------------
class CSandboxFilter : public CTraceFilterSimple
{
public:
	CSandboxFilter( bool monsters, CBaseEntity *ignore ) : CTraceFilterSimple( ignore, COLLISION_GROUP_NONE ), m_monsters( monsters )
	{
		CBasePlayer *player = Player();
		m_vehicle = player && player->IsInAVehicle() ? player->GetVehicleEntity() : NULL;
	}
	virtual bool ShouldHitEntity( IHandleEntity *handle, int mask )
	{
		CBaseEntity *e = EntityFromEntityHandle( handle );
		if ( e && ( e->IsPlayer() || e == m_vehicle || ( !m_monsters && e->IsNPC() ) || dynamic_cast<IGmShown *>( e ) ) )
			return false;
		return CTraceFilterSimple::ShouldHitEntity( handle, mask );
	}
private:
	bool m_monsters;
	CBaseEntity *m_vehicle;
};

static void Trace( const float *start, const float *mins, const float *maxs, const float *end, bool monsters, int ignore, GmForeignHit &out )
{
	CBaseEntity *without = NULL;
	for ( int i = 0; i < s_standCount && ignore > 1; i++ )
		if ( s_stands[i].index == ignore )
			without = s_stands[i].owner;
	CSandboxFilter filter( monsters, without );
	trace_t tr;
	const Vector low = ToVector( mins ), high = ToVector( maxs );
	if ( low == high )
		UTIL_TraceLine( ToVector( start ), ToVector( end ), monsters ? MASK_SHOT : MASK_SHOT & ~( CONTENTS_MONSTER | CONTENTS_HITBOX ), &filter, &tr );
	else
		UTIL_TraceHull( ToVector( start ), ToVector( end ), low, high, monsters ? MASK_SHOT_HULL : MASK_SHOT_HULL & ~CONTENTS_MONSTER, &filter, &tr );
	out.fraction = tr.fraction;
	out.startsolid = tr.startsolid;
	out.allsolid = tr.allsolid;
	for ( int i = 0; i < 3; i++ )
	{
		out.endpos[i] = tr.endpos[i];
		out.normal[i] = tr.plane.normal[i];
	}
	out.dist = tr.plane.dist;
	out.entity = 0;
	if ( tr.DidHit() && IsTarget( tr.m_pEnt ) )
	{
		const int i = StandInOf( tr.m_pEnt, true );
		if ( i >= 0 )
		{
			s_stands[i].hit = tr;
			s_stands[i].hitTick = gpGlobals->tickcount;
			out.entity = s_stands[i].index;
		}
	}
}

static int Contents( const float *point )
{
	const int contents = UTIL_PointContents( ToVector( point ) );
	return contents & CONTENTS_SOLID ? -2 : contents & MASK_WATER ? -3 : -1;
}

static void Hurt( int entity, float damage, int bits, const float *from )
{
	for ( int i = 0; i < s_standCount; i++ )
		if ( s_stands[i].index == entity )
		{
			const Injury injury = { i, damage, bits, from ? ToVector( from ) : vec3_invalid };
			s_injuries.AddToTail( injury );
			return;
		}
}

// The original looks at the texture to choose between sparks, dust and splinters, and without one it draws no bullet hole.
// These are of its sound/materials.txt; a name that is not in there is concrete.
static const char *Texture( const float *start, const float *end )
{
	CSandboxFilter filter( false, NULL );
	trace_t tr;
	UTIL_TraceLine( ToVector( start ), ToVector( end ), MASK_SHOT & ~( CONTENTS_MONSTER | CONTENTS_HITBOX ), &filter, &tr );
	if ( !tr.DidHit() || ( tr.surface.flags & SURF_SKY ) )
		return NULL;
	const surfacedata_t *surface = physprops->GetSurfaceData( tr.surface.surfaceProps );
	switch ( surface ? surface->game.material : CHAR_TEX_CONCRETE )
	{
	case CHAR_TEX_METAL: case CHAR_TEX_VENT: case CHAR_TEX_GRATE: case CHAR_TEX_COMPUTER:
		return "BOILER1";
	case CHAR_TEX_WOOD:
		return "BARNWOOD";
	case CHAR_TEX_DIRT: case CHAR_TEX_SAND: case CHAR_TEX_FOLIAGE: case CHAR_TEX_SLOSH:
		return "SANDGRAS";
	case CHAR_TEX_TILE: case CHAR_TEX_PLASTIC:
		return "ASPHALT1";
	}
	return "CONCRETE";
}
static const GmForeignWorld s_world = { Trace, Contents, Hurt, Texture };

// The original's bandit has a health of 100 (Skill.cfg, normal), HL2's soldier 50 and its policeman 40. With half of the
// damage they take as many hits as he does. What is large has as much in HL2 as it would have there, and things have to break.
static float Share( CBaseEntity *victim ) { return victim->IsNPC() && victim->GetMaxHealth() <= 200 ? 0.5f : 1.0f; }

// HL2 asks explosions where they were and whether they are missiles: its sniper, helicopter and turrets let nothing else through
class CGmBlast : public CPointEntity
{
public:
	DECLARE_CLASS( CGmBlast, CPointEntity );
	virtual Class_T Classify() { return CLASS_MISSILE; }
	virtual int ObjectCaps() { return FCAP_DONT_SAVE; }
};
LINK_ENTITY_TO_CLASS( gunman_blast, CGmBlast );

static CBaseEntity *BlastAt( const Vector &at )
{
	static EHANDLE s_blast;
	if ( !s_blast )
		s_blast = CBaseEntity::Create( "gunman_blast", at, vec3_angle );
	if ( s_blast )
		s_blast->SetAbsOrigin( at );
	return s_blast;
}

// Outside of the original's code, because HL2 can do anything when something dies
static void DealDamage( CBasePlayer *player )
{
	CUtlVector<Injury> injuries;
	injuries.Swap( s_injuries );
	for ( int i = 0; i < injuries.Count(); i++ )
	{
		StandIn &s = s_stands[injuries[i].stand];
		CBaseEntity *victim = s.owner;
		if ( !victim || injuries[i].damage <= 0 )
			continue;
		const bool blast = ( injuries[i].bits & DMG_BLAST ) != 0, traced = s.hitTick == gpGlobals->tickcount;
		// The damage types that both games have; the gravity gun's and the later ones are HL2's alone
		const int type = injuries[i].bits & ( DMG_CRUSH | DMG_BULLET | DMG_SLASH | DMG_BURN | DMG_BLAST | DMG_CLUB | DMG_SHOCK | DMG_SONIC
			| DMG_ENERGYBEAM | DMG_BUCKSHOT | DMG_NEVERGIB | DMG_ALWAYSGIB | DMG_POISON | DMG_RADIATION | DMG_ACID );
		const Vector at = traced ? s.hit.endpos : victim->WorldSpaceCenter();
		Vector way = traced && s.hit.endpos != s.hit.startpos ? s.hit.endpos - s.hit.startpos : at - player->EyePosition();
		VectorNormalize( way );
		float damage = injuries[i].damage * gunman_damage.GetFloat() * Share( victim );
		if ( blast && FClassnameIs( victim, "npc_helicopter" ) )
			damage *= victim->GetMaxHealth() / ( 12 * 120.0f );			// 5600. A direct rocket, 120, takes a twelfth
		CBaseEntity *source = NULL;
		if ( blast )
		{
			const Vector from = injuries[i].from != vec3_invalid ? injuries[i].from : at;
			source = BlastAt( from );
			if ( from.DistToSqr( victim->WorldSpaceCenter() ) > 1 )
			{
				way = victim->WorldSpaceCenter() - from;
				VectorNormalize( way );
			}
		}
		CTakeDamageInfo info( source ? source : player, player, damage, type );
		if ( blast )
			CalculateExplosiveDamageForce( &info, way, at );
		else
			CalculateMeleeDamageForce( &info, way, at );
		info.SetDamagePosition( at );
		const float before = victim->GetHealth();
		if ( blast || !traced )
			victim->TakeDamage( info );
		else
		{
			ClearMultiDamage();
			victim->DispatchTraceAttack( info, way, &s.hit );
			ApplyMultiDamage();
			UTIL_ImpactTrace( &s.hit, type );
		}
		DevMsg( "Gunman: %s takes %g (type %x), health %g to %d\n", STRING( victim->m_iClassname ), info.GetDamage(), type, before, victim->GetHealth() );
	}
}

//-----------------------------------------------------------------------------
// HL2's guns and ammunition become the original's
//-----------------------------------------------------------------------------
static const struct { const char *weapon, *gives[2]; } s_swap[] = {
	{ "weapon_crowbar", { "weapon_fists", "cust_1fistsKnife" } },
	{ "weapon_stunstick", { "weapon_fists", "cust_1fistsKnife" } },
	{ "weapon_pistol", { "weapon_gausspistol", NULL } },
	{ "weapon_357", { "weapon_gausspistol", "cust_2GaussPistolSniper" } },
	{ "weapon_smg1", { "weapon_minigun", NULL } },
	{ "weapon_shotgun", { "weapon_shotgun", NULL } },
	{ "weapon_ar2", { "weapon_beamgun", "cust_2MinigunCooled" } },
	{ "weapon_crossbow", { "weapon_SPchemicalgun", NULL } },
	{ "weapon_rpg", { "weapon_dml", NULL } },
	{ "weapon_frag", { "weapon_dmlGrenade", NULL } } };

// most: WEAPONS.md. rate: of the original's for one of HL2's
static const struct { const char *ammo, *becomes; int most, rate; } s_ammo[] = {
	{ "Pistol", "uranium", 150, 1 }, { "357", "uranium", 150, 4 }, { "SMG1", "9mm", 200, 1 }, { "Buckshot", "buckshot", 90, 1 },
	{ "AR2", "battery", 100, 1 }, { "AR2AltFire", "battery", 100, 20 }, { "XBowBolt", "ChemicalAcid", 50, 3 },
	{ "SMG1_Grenade", "ChemicalAcid", 50, 5 }, { "RPG_Round", "missiles", 6, 1 }, { "Grenade", "missiles", 6, 1 } };

static bool IsTool( CBaseCombatWeapon *w ) { return FClassnameIs( w, "weapon_physcannon" ) || FClassnameIs( w, "weapon_bugbait" ); }

static CBaseCombatWeapon *NextTool( CBasePlayer *player, CBaseCombatWeapon *after )
{
	CBaseCombatWeapon *physcannon = player->Weapon_OwnsThisType( "weapon_physcannon" ), *bugbait = player->Weapon_OwnsThisType( "weapon_bugbait" );
	return !after ? physcannon ? physcannon : bugbait : after == physcannon ? bugbait : NULL;
}

static bool Teaches( int tool )							// 0 gravity gun: from Alyx, and charged in the Citadel. 1 bugbait
{
	const char *map = STRING( gpGlobals->mapname );
	return tool ? !Q_strnicmp( map, "d2_coast_1", 10 ) : !Q_stricmp( map, "d1_eli_02" ) || !Q_stricmp( map, "d3_citadel_03" );
}

static void SwapWeapons( CBasePlayer *player )
{
	static bool s_had[2];
	static float s_time;
	bool has[2] = { false, false };
	for ( int i = 0; i < MAX_WEAPONS; i++ )
	{
		CBaseCombatWeapon *w = player->GetWeapon( i );
		if ( !w )
			continue;
		if ( IsTool( w ) )
		{
			// Taken out at once only where HL2 teaches it
			const int which = FClassnameIs( w, "weapon_bugbait" ) ? 1 : 0;
			has[which] = true;
			if ( !s_had[which] && gpGlobals->curtime >= s_time && Teaches( which ) )
				s_lesson = w;
			continue;
		}
		for ( int k = 0; k < ARRAYSIZE( s_swap ); k++ )
			for ( int g = 0; g < 2 && FClassnameIs( w, s_swap[k].weapon ); g++ )
				if ( s_swap[k].gives[g] )
				{
					GM_SandboxGive( s_swap[k].gives[g] );
					if ( !g )
						GM_SandboxDraw( s_swap[k].gives[g] );
				}
		DevMsg( "Gunman: %s becomes the original's\n", w->GetClassname() );
		if ( w->UsesClipsForAmmo1() && w->Clip1() > 0 )
			player->GiveAmmo( w->Clip1(), w->GetPrimaryAmmoType(), true );
		const bool active = player->GetActiveWeapon() == w;
		player->RemovePlayerItem( w );
		if ( active )
		{
			player->ClearActiveWeapon();
			player->HideViewModels();
		}
		UTIL_Remove( w );
	}
	s_had[0] = has[0];
	s_had[1] = has[1];
	s_time = gpGlobals->curtime;
	s_tool = ( s_tool || s_lesson ) && ( has[0] || has[1] );

	// What the original has no room for stays in HL2's pocket as a reserve
	for ( int i = 0; i < ARRAYSIZE( s_ammo ); i++ )
	{
		const int index = GetAmmoDef()->Index( s_ammo[i].ammo ), have = index >= 0 ? player->GetAmmoCount( index ) : 0;
		const int most = have > 0 ? GM_SandboxAmmo( s_ammo[i].becomes, 0, s_ammo[i].most ) / s_ammo[i].rate : 0, use = MIN( have, most );
		if ( use > 0 && GM_SandboxAmmo( s_ammo[i].becomes, use * s_ammo[i].rate, s_ammo[i].most ) > 0 )
			player->RemoveAmmo( use, index );
	}
}

static bool s_nextTool;
CON_COMMAND( gunman_tool, "Gunman, on HL2's maps: gravity gun, bugbait, and back to the guns" ) { s_nextTool = true; }

static void HoldTool( CBasePlayer *player )
{
	CBaseCombatWeapon *active = player->GetActiveWeapon();
	if ( player->IsInAVehicle() )
		return;
	if ( s_lesson )
	{
		if ( s_lesson != active )
			player->Weapon_Switch( s_lesson );
		active = player->GetActiveWeapon();
		s_lesson = NULL;
	}
	if ( s_nextTool )
	{
		CBaseCombatWeapon *next = NextTool( player, s_tool ? active : NULL );
		s_tool = next != NULL;
		if ( next && next != active )
			player->Weapon_Switch( next );
		active = player->GetActiveWeapon();
	}
	s_nextTool = false;
	if ( !s_tool && active )
	{
		active->Holster();
		player->ClearActiveWeapon();
		player->HideViewModels();
	}
	else if ( s_tool && !active )
		player->Weapon_Switch( NextTool( player, NULL ) );
}

void GM_SandboxConsole( const char *command )			// choosing one of the original's guns puts the tool away
{
	if ( s_sandbox && ( !Q_strnicmp( command, "weapon_", 7 ) || !Q_stricmp( command, "lastinv" ) ) )
		s_tool = false;
}

//-----------------------------------------------------------------------------
// What lies around looks like the original's. HL2's thing stays, unseen, and does the rest.
//-----------------------------------------------------------------------------
class CGmPickup : public CBaseAnimating
{
public:
	DECLARE_CLASS( CGmPickup, CBaseAnimating );
	virtual int ObjectCaps() { return FCAP_DONT_SAVE; }
};
LINK_ENTITY_TO_CLASS( gunman_pickup, CGmPickup );

static const struct { const char *item, *model; } s_looks[] = {
	{ "weapon_crowbar", "models/w_knife.mdl" }, { "weapon_stunstick", "models/w_knife.mdl" }, { "weapon_pistol", "models/w_gauss.mdl" },
	{ "weapon_357", "models/w_snipercase.mdl" }, { "weapon_smg1", "models/w_mechagun.mdl" }, { "weapon_shotgun", "models/w_shotgun.mdl" },
	{ "weapon_ar2", "models/w_beam.mdl" }, { "weapon_crossbow", "models/w_chemgun.mdl" }, { "weapon_rpg", "models/w_dml.mdl" },
	{ "weapon_frag", "models/w_grenade.mdl" },
	{ "item_ammo_pistol", "models/guassammo.mdl" }, { "item_ammo_pistol_large", "models/guassammo.mdl" },
	{ "item_box_srounds", "models/guassammo.mdl" }, { "item_large_box_srounds", "models/guassammo.mdl" },
	{ "item_ammo_357", "models/guassammo.mdl" }, { "item_ammo_357_large", "models/guassammo.mdl" },
	{ "item_ammo_smg1", "models/mechammo.mdl" }, { "item_ammo_smg1_large", "models/mechammo.mdl" },
	{ "item_box_mrounds", "models/mechammo.mdl" }, { "item_large_box_mrounds", "models/mechammo.mdl" },
	{ "item_box_buckshot", "models/shotgunammo.mdl" },
	{ "item_ammo_ar2", "models/beamgunammo.mdl" }, { "item_ammo_ar2_large", "models/beamgunammo.mdl" },
	{ "item_box_lrounds", "models/beamgunammo.mdl" }, { "item_large_box_lrounds", "models/beamgunammo.mdl" },
	{ "item_ammo_ar2_altfire", "models/beamgunammo.mdl" },
	{ "item_ammo_crossbow", "models/chem_ammo.mdl" }, { "item_ammo_smg1_grenade", "models/chem_ammo.mdl" },
	{ "item_ar2_grenade", "models/chem_ammo.mdl" },
	{ "item_rpg_round", "models/dmlammo.mdl" }, { "item_ml_grenade", "models/dmlammo.mdl" },
	{ "item_healthkit", "models/w_medkit.mdl" }, { "item_healthvial", "models/w_medkit.mdl" }, { "item_battery", "models/w_armor.mdl" } };

struct Pickup { EHANDLE item, shown; };
static CUtlVector<Pickup> s_pickups;

static bool LiesAround( CBaseEntity *item )
{
	CBaseCombatWeapon *weapon = item->MyCombatWeaponPointer();
	return !item->IsMarkedForDeletion() && !item->IsEffectActive( EF_NODRAW ) && !( weapon && weapon->GetOwner() );
}

// Not with kRenderNone: the client of HL2 does not look again whether to draw a thing when only that changes
static void Hide( CBaseEntity *item, bool hide )
{
	item->SetRenderMode( hide ? kRenderTransAlpha : kRenderNormal );
	item->SetRenderColorA( hide ? 0 : 255 );
	if ( hide )
		item->AddEffects( EF_NOSHADOW );
	else
		item->RemoveEffects( EF_NOSHADOW );
}

// On the floor and upright, as things lie in the original, however HL2's has fallen
static void PlacePickup( Pickup &p )
{
	CBaseEntity *item = p.item;
	Vector mins, maxs;
	IPhysicsObject *body = item->VPhysicsGetObject();
	if ( body && body->GetCollide() )
		physcollision->CollideGetAABB( &mins, &maxs, body->GetCollide(), item->GetAbsOrigin(), item->GetAbsAngles() );
	else
		item->CollisionProp()->WorldSpaceAABB( &mins, &maxs );
	const Vector at( ( mins.x + maxs.x ) * 0.5f, ( mins.y + maxs.y ) * 0.5f, mins.z );
	const QAngle turn( 0, item->GetAbsAngles().y, 0 );
	if ( at.DistToSqr( p.shown->GetAbsOrigin() ) > 0.01f || turn != p.shown->GetAbsAngles() )
	{
		p.shown->SetAbsOrigin( at );
		p.shown->SetAbsAngles( turn );
	}
	if ( item->GetRenderColor().a )
		Hide( item, true );
}

static void ShowPickups()
{
	for ( int i = s_pickups.Count() - 1; i >= 0; i-- )
	{
		Pickup &p = s_pickups[i];
		if ( p.item && p.shown && LiesAround( p.item ) )
		{
			PlacePickup( p );
			continue;
		}
		if ( p.shown )
			UTIL_Remove( p.shown );
		if ( p.item )
			Hide( p.item, false );		// somebody of HL2 took it
		s_pickups.FastRemove( i );
	}
	if ( gpGlobals->tickcount % 8 )
		return;
	for ( CBaseEntity *e = gEntList.FirstEnt(); e; e = gEntList.NextEnt( e ) )
	{
		const char *name = STRING( e->m_iClassname );
		if ( Q_strncmp( name, "item_", 5 ) && Q_strncmp( name, "weapon_", 7 ) )
			continue;
		bool known = false;
		for ( int i = 0; i < s_pickups.Count() && !known; i++ )
			known = s_pickups[i].item == e;
		if ( known )
			continue;
		if ( !LiesAround( e ) )
		{
			if ( !e->GetRenderColor().a )				// was hidden when the game was saved
				Hide( e, false );
			continue;
		}
		for ( int i = 0; i < ARRAYSIZE( s_looks ); i++ )
			if ( !Q_stricmp( name, s_looks[i].item ) )
			{
				CBaseAnimating *shown = (CBaseAnimating *)CBaseEntity::CreateNoSpawn( "gunman_pickup", e->GetAbsOrigin(), vec3_angle );
				if ( !shown )
					return;
				shown->SetModel( s_looks[i].model );
				DispatchSpawn( shown );
				shown->SetSolid( SOLID_NONE );
				shown->SetMoveType( MOVETYPE_NONE );
				Pickup &p = s_pickups[s_pickups.AddToTail()];
				p.item = e;
				p.shown = shown;
				PlacePickup( p );
				break;
			}
	}
}

//-----------------------------------------------------------------------------
// Maps
//-----------------------------------------------------------------------------
bool GM_SandboxLevel( const char *map, bool original )
{
	s_sandbox = !original && gunman_sandbox.GetBool() && !engine->IsInCommentaryMode() && Q_strnicmp( map, "background", 10 ) && Q_stricmp( map, "credits" );
	s_standCount = 0;
	s_injuries.RemoveAll();
	s_pickups.RemoveAll();
	s_nextTool = false;
	s_lesson = NULL;
	GM_SetForeignWorld( s_sandbox ? &s_world : NULL );
	GM_SetSandboxMode( s_sandbox ? GM_SANDBOX_AWAY : GM_SANDBOX_OFF );
	return s_sandbox;
}

GmStart GM_SandboxStartKind( bool loading, CUtlVector<char> &saved )
{
	s_newGame = false;
	if ( loading )
		return GM_START_LOAD;
	saved.Purge();
	if ( gpGlobals->eLoadType == MapLoad_Transition && s_carried.Count() )
	{
		saved.Swap( s_carried );
		return GM_START_LOAD;
	}
	s_newGame = true;
	s_tool = false;
	return GM_START_NEW;
}

void GM_SandboxBegin()
{
	if ( gpGlobals->eLoadType == MapLoad_Transition )
		GM_SandboxForget();
	GM_SetEngineCvar( "sv_cheats", "1" );				// read when a map starts; for impulse 101
}

void GM_SandboxReady()
{
	static int indices[GM_STANDINS];
	for ( int i = 0; i < ARRAYSIZE( s_looks ); i++ )
		engine->PrecacheModel( s_looks[i].model, true );
	s_standCount = GM_SandboxStart() ? GM_StandInEntities( indices ) : 0;
	for ( int i = 0; i < s_standCount; i++ )
	{
		s_stands[i].index = indices[i];
		s_stands[i].owner = NULL;
		s_stands[i].hitTick = 0;
		Place( s_stands[i] );
	}
	Msg( "Gunman: its guns on %s, %d stand-ins, %s\n", STRING( gpGlobals->mapname ), s_standCount, s_newGame ? "new game" : "what the player had is back" );
}

void GM_SandboxLeave()									// whether he goes on to another map is known only there
{
	s_carried.Purge();
	if ( !s_sandbox || !GM_PlayerJoined() )
		return;
	std::vector<char> data;
	GM_SaveGame( data );
	if ( data.size() )
		s_carried.CopyArray( &data[0], (int)data.size() );
}

//-----------------------------------------------------------------------------
// For trying things out
//-----------------------------------------------------------------------------
static CUtlString s_aim;

static CBaseEntity *Nearest( const char *what, CBasePlayer *player, bool insight )
{
	CBaseEntity *best = NULL;
	float distance = FLT_MAX;
	for ( CBaseEntity *e = gEntList.FirstEnt(); e; e = gEntList.NextEnt( e ) )
	{
		if ( ( !FClassnameIs( e, what ) && !e->NameMatches( what ) ) || ( e->IsNPC() && !e->IsAlive() ) )
			continue;
		const float d = e->WorldSpaceCenter().DistToSqr( player->EyePosition() );
		if ( d < distance && ( !insight || player->FVisible( e, MASK_SHOT ) ) )
		{
			best = e;
			distance = d;
		}
	}
	return best;
}

CON_COMMAND_F( gunman_goto, "Gunman, on HL2's maps: go to the nearest <class or name>, [distance]", FCVAR_CHEAT )
{
	CBasePlayer *player = Player();
	CBaseEntity *e = player && args.ArgC() > 1 ? Nearest( args[1], player, false ) : NULL;
	if ( !e )
	{
		Msg( "Gunman: no %s here\n", args.ArgC() > 1 ? args[1] : "such thing" );
		return;
	}
	const Vector middle = e->WorldSpaceCenter();
	const float wanted = args.ArgC() > 2 ? atof( args[2] ) : 150;
	for ( int high = 0; high < 4; high++ )
		for ( int turn = 0; turn < 16; turn++ )
		{
			Vector way;
			AngleVectors( QAngle( -20 * high, e->GetAbsAngles().y + turn * 22.5f, 0 ), &way );
			trace_t tr, at;
			UTIL_TraceLine( middle, middle + way * wanted, MASK_SOLID, e, COLLISION_GROUP_NONE, &tr );
			if ( tr.fraction < 1 )
				continue;
			const Vector feet = tr.endpos - Vector( 0, 0, 36 );
			UTIL_TraceHull( feet + Vector( 0, 0, 24 ), feet + Vector( 0, 0, high ? 0 : -200 ), VEC_HULL_MIN, VEC_HULL_MAX, MASK_PLAYERSOLID, player, COLLISION_GROUP_PLAYER_MOVEMENT, &at );
			if ( at.startsolid || ( !high && at.fraction == 1 ) )
				continue;
			QAngle look;
			VectorAngles( middle - ( at.endpos + VEC_VIEW ), look );
			player->Teleport( &at.endpos, &look, &vec3_origin );
			player->SnapEyeAngles( look );
			Msg( "Gunman: at %s %s, %g away\n", e->GetClassname(), STRING( e->GetEntityName() ), at.endpos.DistTo( middle ) );
			return;
		}
	Msg( "Gunman: no room at %s\n", e->GetClassname() );
}
CON_COMMAND_F( gunman_aim, "Gunman, on HL2's maps: keep aiming at the nearest visible <class or name>; without one: stop", FCVAR_CHEAT ) { s_aim = args.ArgC() > 1 ? args[1] : ""; }
CON_COMMAND_F( gunman_ride, "Gunman, on HL2's maps: get into the nearest <class>", FCVAR_CHEAT )
{
	CBasePlayer *player = Player();
	CPropVehicleDriveable *vehicle = player && args.ArgC() > 1 ? dynamic_cast<CPropVehicleDriveable *>( Nearest( args[1], player, false ) ) : NULL;
	if ( vehicle && !player->IsInAVehicle() )
		player->GetInVehicle( vehicle->GetServerVehicle(), VEHICLE_ROLE_DRIVER );
	Msg( "Gunman: %s\n", player && player->IsInAVehicle() ? "in" : "not in" );
}
CON_COMMAND_F( gunman_state, "Gunman, on HL2's maps: writes down how things are, [class ...]", FCVAR_CHEAT )
{
	CBasePlayer *player = Player();
	if ( !player )
		return;
	const Vector at = player->GetAbsOrigin();
	int stands = 0;
	for ( int i = 0; i < s_standCount; i++ )
		stands += s_stands[i].owner != NULL;
	Msg( "Gunman: %s health %d armor %d at %.0f %.0f %.0f speed %.0f %s%s stand-ins %d, holds %s\n", STRING( gpGlobals->mapname ), player->GetHealth(), player->ArmorValue(),
		at.x, at.y, at.z, player->IsInAVehicle() ? player->GetVehicleEntity()->GetSmoothedVelocity().Length() : player->GetAbsVelocity().Length(),
		player->IsInAVehicle() ? "in " : "", player->IsInAVehicle() ? player->GetVehicleEntity()->GetClassname() : "", stands,
		player->GetActiveWeapon() ? player->GetActiveWeapon()->GetClassname() : "Gunman's" );
	for ( int i = 1; i < args.ArgC(); i++ )
		for ( CBaseEntity *e = NULL; ( e = gEntList.FindEntityByClassname( e, args[i] ) ) != NULL; )
			Msg( "Gunman:   %s %s health %d of %d, %.0f away%s\n", args[i], STRING( e->GetEntityName() ), e->GetHealth(), e->GetMaxHealth(), e->GetAbsOrigin().DistTo( at ), e->m_takedamage == DAMAGE_NO ? ", unhurtable" : "" );
}

//-----------------------------------------------------------------------------
// Frames
//-----------------------------------------------------------------------------
static bool HandsAway( CBasePlayer *player )			// HL2 needs them, or shows something
{
	CBaseEntity *camera = player->GetViewEntity();
	return s_tool || !player->IsAlive() || player->IsInAVehicle() || ( camera && camera != player ) || ( player->m_Local.m_iHideHUD & HIDEHUD_ALL );
}

void GM_SandboxCommand( CBasePlayer *player, CUserCmd *cmd )
{
	if ( s_newGame )
	{
		static const char *const all[] = { "weapon_shotgun", "weapon_gausspistol", "cust_2GaussPistolSniper", "weapon_SPchemicalgun", "weapon_beamgun",
			"weapon_minigun", "cust_2MinigunCooled", "weapon_dml", "weapon_dmlGrenade", "cust_1fistsKnife" };
		GM_SandboxGive( "weapon_fists" );
		for ( int i = 0; i < ARRAYSIZE( all ) && gunman_arsenal.GetBool(); i++ )
			GM_SandboxGive( all[i] );
		GM_SandboxDraw( gunman_arsenal.GetBool() ? "weapon_minigun" : "weapon_fists" );
		s_newGame = false;
	}
	if ( !s_aim.IsEmpty() )
		if ( CBaseEntity *e = Nearest( s_aim, player, true ) )
		{
			VectorAngles( e->BodyTarget( player->EyePosition(), false ) - player->EyePosition(), cmd->viewangles );
			player->SnapEyeAngles( cmd->viewangles );
		}
	SwapWeapons( player );
	HoldTool( player );
	if ( player->GetDefaultFOV() != 90 )				// the original's; HL2 has 75
		player->SetDefaultFOV( 90 );

	const bool away = HandsAway( player ), ducked = ( player->GetFlags() & FL_DUCKING ) != 0;
	GM_SetSandboxMode( away ? GM_SANDBOX_AWAY : GM_SANDBOX_GUNS );
	GM_SandboxHands( away );

	GmSandboxPlayer p;
	const Vector middle = player->GetAbsOrigin() + Vector( 0, 0, ducked ? 18 : 36 ), velocity = player->GetAbsVelocity();
	V_memcpy( p.origin, middle.Base(), sizeof( p.origin ) );
	V_memcpy( p.velocity, velocity.Base(), sizeof( p.velocity ) );
	p.eye = player->EyePosition().z - middle.z;
	p.health = player->GetHealth();
	p.armor = player->ArmorValue();
	p.ground = player->GetGroundEntity() != NULL;
	GM_SandboxPlayer( p );

	GmCommand c;
	V_memset( &c, 0, sizeof( c ) );
	c.msec = (int)( TICK_INTERVAL * 1000.0f + 0.5f );
	// Only what the guns need: the original's own +use would look for something of its world and buzz
	c.buttons = ( away ? 0 : cmd->buttons & ( IN_ATTACK | IN_ATTACK2 | IN_RELOAD ) ) | ( ducked ? IN_DUCK : 0 );
	const bool hl2 = cmd->impulse == 100 || cmd->impulse == 50;			// flashlight, squad
	c.impulse = hl2 ? 0 : cmd->impulse;
	for ( int i = 0; i < 3; i++ )
		c.viewangles[i] = cmd->viewangles[i];
	GM_PlayerCommand( c );
	DealDamage( player );

	if ( !away )
		cmd->buttons &= ~( IN_ATTACK | IN_ATTACK2 | IN_RELOAD );
	if ( !hl2 )
		cmd->impulse = 0;
}

void GM_SandboxFrame( CBasePlayer *player )
{
	DealDamage( player );
	const float own = GM_SandboxOwnDamage();			// his own rockets
	if ( own > 0 && player->IsAlive() )
		player->TakeDamage( CTakeDamageInfo( player, player, own, DMG_BLAST ) );
	Surround( player );
	ShowPickups();

	GmPlayerInfo p;
	GM_GetPlayerInfo( p );
	const QAngle punch( p.punchangle[0], p.punchangle[1], p.punchangle[2] );
	if ( punch != vec3_angle )							// otherwise HL2's own, when he is hit
	{
		player->m_Local.m_vecPunchAngle = punch;
		player->m_Local.m_vecPunchAngleVel = vec3_angle;
	}
	GM_TakePlayerView();
}

void GM_SandboxNoise()
{
	static float s_next;
	CBasePlayer *player = Player();
	if ( !player || ( gpGlobals->curtime < s_next && s_next < gpGlobals->curtime + 1 ) )
		return;
	s_next = gpGlobals->curtime + 0.2f;
	CSoundEnt::InsertSound( SOUND_COMBAT, player->GetAbsOrigin(), 1500, 0.2f, player );
}

bool GM_SandboxMessage( CBasePlayer *, const GmMessage &m )
{
	if ( m.type == GM_EVENT )							// most guns are heard through one
		GM_SandboxNoise();
	return Q_strcmp( m.name, "Damage" ) != 0;			// HL2 shows where he was hit from
}
