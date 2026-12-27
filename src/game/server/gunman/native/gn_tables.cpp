#include "cbase.h"
#include "gn_tables.h"
#include "gn_monster.h"
#include "gn_explosive.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

//-----------------------------------------------------------------------------
// CBaseMonster::IRelationship, monsters.cpp (retail gunman.dll: file offset 0x11B590). A row is what one kind thinks of the others.
//-----------------------------------------------------------------------------
extern const int g_gnRelations[GN_KINDS][GN_KINDS] =
{
	{  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0 },	// none
	{  0,  0,  1,  1,  0,  0,  0,  1,  1,  1,  0,  1,  1,  0,  1,  1,  0,  0,  0,  0,  0 },	// machine
	{  0,  0, -2, -2, -1,  3,  0,  1,  3,  2,  0,  2,  1,  0,  1,  3,  0,  0,  0,  0,  1 },	// player
	{  0,  0, -2, -2, -1,  3,  0,  1,  3,  2,  1,  2,  1,  1,  1,  3,  1,  0,  0,  0,  2 },	// player_ally
	{  0,  0, -1, -1, -1, -1,  0,  1,  1, -1,  0,  2,  2,  0,  1,  2,  0,  0,  0,  0, -1 },	// human_passive
	{  0,  0,  2,  2, -2, -2, -2, -1,  1,  0,  0,  3,  2,  0,  1,  2,  0,  1,  0,  0, -1 },	// human_military
	{  0,  0,  2,  2,  0, -2, -2, -1,  1,  0,  0,  1,  3,  0,  1,  2,  0,  1,  0,  0, -1 },	// human_6
	{  0,  0,  1,  1,  1,  3,  0, -2, -2, -2,  0,  3,  1,  0,  1,  1,  0,  0,  0,  0,  2 },	// robot
	{  0,  0,  1,  1,  1,  3,  0, -2, -2, -2,  0,  3,  1,  0,  1,  1,  0,  0,  0,  0,  2 },	// robot_gunner
	{  0,  0,  1,  3,  1,  3,  0, -2, -2, -2,  0,  1,  3,  0,  1,  1,  0,  0,  0,  0,  2 },	// robot_9
	{  0,  0,  3,  1,  1,  1,  1,  1,  1,  1,  0,  1,  1,  1,  1,  1,  1,  1,  1,  1,  2 },	// 10
	{  0,  0,  2,  3,  3,  2,  0,  2,  3,  1,  0, -2, -2, -2, -2, -2,  0,  0,  0,  0, -2 },	// alien_beak
	{  0,  0,  2,  3,  3,  2,  1,  1,  2,  3,  0, -2, -2, -2, -2, -2,  0,  0,  0,  0, -2 },	// alien_tube
	{  0,  0,  2,  3,  3,  2,  1,  1,  2,  3,  0, -2, -2, -2, -2, -2,  0,  0,  0,  0, -2 },	// alien_critter
	{  0,  0,  1,  1,  1,  3,  0,  1,  1,  1,  0, -2, -2, -2, -2,  1,  0,  0,  0,  0,  1 },	// alien_14
	{  0,  0,  1,  3,  3,  1,  0,  1,  1,  1,  0, -2, -2, -2,  1, -2,  1,  0,  0,  0,  1 },	// alien_predator
	{  0,  0,  1,  1,  1,  1,  0,  1,  1,  1,  0, -2, -2, -2, -2,  1, -2,  1,  0,  0,  1 },	// alien_16
	{  0,  0, -1, -1,  1,  1, -1, -1, -1, -1,  0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 },	// alien_prey
	{  0,  1,  1,  1,  1,  1,  1,  1,  1,  3,  0,  1,  1,  1,  1,  3,  0,  1,  1,  0,  1 },	// player_bioweapon
	{  0,  0,  1,  3,  1,  1,  0,  1,  1,  3,  0, -2, -2, -2,  1,  3,  0,  0,  1,  0,  0 },	// alien_bioweapon
	{  0,  0,  1,  3, -1, -1, -1,  1,  1,  3,  0, -1, -1, -1,  1,  3,  0,  0,  1,  0, -2 },	// endboss
};

GnKind GN_KindOf( CBaseEntity *entity )
{
	if ( !entity )
		return GN_NONE;
	if ( entity->IsPlayer() )
		return GN_PLAYER;
	if ( CGnMonster *monster = dynamic_cast<CGnMonster *>( entity ) )
		return monster->Kind();
	CGnExplosive *thing = dynamic_cast<CGnExplosive *>( entity );
	return thing ? thing->Kind() : GN_NONE;
}

int GN_TableRelation( CBaseEntity *who, CBaseEntity *target ) { return g_gnRelations[GN_KindOf( who )][GN_KindOf( target )]; }

int GN_Relation( CBaseEntity *who, CBaseEntity *target )
{
	CGnMonster *monster = dynamic_cast<CGnMonster *>( who );
	return monster ? monster->Relation( target ) : GN_TableRelation( who, target );
}

Disposition_t GN_Disposition( int relation )
{
	return relation > GN_INDIFFERENT ? D_HT : relation == GN_FEAR ? D_FR : relation == GN_ALLY ? D_LI : D_NU;
}

// CAI_BaseNPC::BestEnemy takes the highest, and OnLooked tells dislike (below 0), hate and nemesis (above 10) apart by it
int GN_Priority( int relation )
{
	return relation == GN_NEMESIS ? 11 : relation == GN_HATE ? 1 : relation == GN_DISLIKE ? -1 : 0;
}

//-----------------------------------------------------------------------------
// gunman_pending.cpp (retail gunman.dll: file offset 0x123A48)
//-----------------------------------------------------------------------------
const GnSpecies g_gnSpecies[27] =
{
	// gibs, blood, decal, more gibs, gore, burst, abilities (bits_CAP_... of GoldSrc, not Source's), movetype, view
	{ 15, 0, -1, 15, -1, -1, 431, 0, 0 },	// 0
	{ 1, 247, 76, 15, 5, 5, 431, 4, VIEW_FIELD_WIDE },	// 1: demoman
	{ 0, 156, 59, 15, 1, 1, 431, 4, VIEW_FIELD_WIDE },	// 2: demoman, German version
	{ 1, 247, 76, 15, 5, 5, 431, 4, VIEW_FIELD_WIDE },	// 3: bandit
	{ 0, 156, 59, 15, 1, 1, 431, 4, VIEW_FIELD_WIDE },	// 4: bandit, German version
	{ 15, 195, 67, 15, -1, -1, 386, 4, VIEW_FIELD_WIDE },	// 5: cricket
	{ 15, 247, 76, 15, -1, -1, 386, 4, VIEW_FIELD_WIDE },	// 6: gator
	{ 15, 247, -1, 5, 5, 5, 386, 4, VIEW_FIELD_WIDE },	// 7: ourano
	{ 15, 247, 76, 4, 5, 5, 386, 4, VIEW_FIELD_WIDE },	// 8: raptor
	{ 15, 247, -1, 15, 5, 5, 386, 4, VIEW_FIELD_WIDE },	// 9: microraptor
	{ 15, 200, 51, 15, -1, -1, 386, 4, VIEW_FIELD_WIDE },	// 10: small scorpion
	{ 15, 200, 51, 7, -1, -1, 386, 4, VIEW_FIELD_WIDE },	// 11: large scorpion
	{ 3, 156, 59, 8, 1, 1, 392, 4, VIEW_FIELD_WIDE },	// 12
	{ 3, 156, 59, 9, 1, 1, 392, 4, VIEW_FIELD_WIDE },	// 13
	{ 3, 156, 59, 15, 1, 1, 392, 4, VIEW_FIELD_WIDE },	// 14: gunner
	{ 2, 195, 60, 11, 2, 2, 395, 4, VIEW_FIELD_WIDE },	// 15: beak
	{ 15, 100, -1, 15, 6, 6, 395, 4, VIEW_FIELD_WIDE },	// 16: beak birther
	{ 2, 100, 58, 12, 3, 3, 395, 4, VIEW_FIELD_WIDE },	// 17: critter
	{ 2, 50, 57, 13, 4, 4, 395, 4, VIEW_FIELD_WIDE },	// 18
	{ 2, 100, 58, 14, 3, 3, 395, 4, VIEW_FIELD_WIDE },	// 19: xenome
	{ 1, 247, 76, 1, 5, 5, 431, 4, VIEW_FIELD_WIDE },	// 20: scientist
	{ 15, 195, 74, 15, -1, -1, 386, 4, VIEW_FIELD_WIDE },	// 21
	{ 15, 156, -1, 15, -1, -1, 431, 4, VIEW_FIELD_WIDE },	// 22: end boss
	{ 1, 247, 76, 15, 5, 5, 431, 4, VIEW_FIELD_WIDE },	// 23: friendly gunman
	{ 15, 100, -1, 15, 6, 6, 395, 4, VIEW_FIELD_WIDE },	// 24: tube queen
	{ 1, 247, 76, 15, 5, 5, 431, 4, VIEW_FIELD_WIDE },	// 25
	{ 0, 156, 59, 15, 1, 1, 431, 4, VIEW_FIELD_WIDE },	// 26
};
const GnGibs g_gnGibs[16] =
{
	{ "models/germangibs.mdl", { 0, 0, 0, 0 } },	// 0
	{ "models/hgibs.mdl", { 0, 0, 0, 0 } },	// 1
	{ "models/agibs.mdl", { 1, 1, 1, 1 } },	// 2
	{ "models/rgibs.mdl", { 1, 1, 1, 1 } },	// 3
	{ "models/raptorgibs.mdl", { 1, 1, 1, 1 } },	// 4
	{ "models/ouranogibs.mdl", { 1, 1, 2, 1 } },	// 5
	{ "models/pentagibs.mdl", { 0, 1, 2, 1 } },	// 6
	{ "models/scorpgibs.mdl", { 3, 1, 1, 0 } },	// 7
	{ "models/rustbitgibs.mdl", { 1, 2, 1, 2 } },	// 8
	{ "models/rustbotgibs.mdl", { 1, 1, 2, 2 } },	// 9
	{ "models/gunnergibs.mdl", { 1, 2, 2, 0 } },	// 10
	{ "models/Beakgib.mdl", { 1, 0, 0, 0 } },	// 11
	{ "models/critterparts.mdl", { 1, 2, 1, 4 } },	// 12
	{ "models/tubegibs.mdl", { 2, 2, 0, 0 } },	// 13
	{ "models/xenomegibs.mdl", { 1, 1, 2, 1 } },	// 14
	{ NULL, { 0, 0, 0, 0 } },	// 15
};

// iGoreType and iGibType: TraceBleed and GibMonster, combat.cpp
static const char *const s_parts[] = { "bot", "beak", "xeno", "tube", "human", "birth" };
static const char *Sprite( const char *what, int type )
{
	return type >= 1 && type <= ARRAYSIZE( s_parts ) ? UTIL_VarArgs( "sprites/%s%s.vmt", what, s_parts[type - 1] ) : NULL;
}
const char *GN_GoreSprite( int species ) { return Sprite( "gore", g_gnSpecies[species].gore ); }
const char *GN_BurstSprite( int species ) { return Sprite( "gib", g_gnSpecies[species].burst ); }

const char *GN_BloodDecal( int species )							// gDecals, world.cpp
{
	switch ( g_gnSpecies[species].decal )
	{
	case 51: return "beak1";
	case 57: return "tubebig";
	case 58: return "xenobig";
	case 59: return "oilbig";
	case 60: return "beakbig";
	case 67: return "cg_grn";
	case 74: return "maggot";
	case 76: return "humnbig";
	default: return NULL;
	}
}

//-----------------------------------------------------------------------------
// GetItemInfo of each weapon
//-----------------------------------------------------------------------------
const GnItem g_gnItems[29] =
{
	// name, ammunition, most of it, slot, position, id, weapon that it customizes, settings, the usual one
	{ "weapon_fists", 0, -1, 0, 0, 1, NULL, 0, 0 },
	{ "cust_1BeamFrequency", 0, -1, 9, 8, 2, "weapon_beamgun", 4, 3 },
	{ "cust_2BeamCurrent", 0, -1, 9, 9, 3, "weapon_beamgun", 4, 2 },
	{ "cust_3BeamVoltage", 0, -1, 9, 10, 4, "weapon_beamgun", 3, 2 },
	{ "cust_1DMLGrenDetonate", 0, -1, 9, 11, 5, "weapon_dmlGrenade", 3, 1 },
	{ "cust_2DMLGrenPayload", 0, -1, 9, 12, 6, "weapon_dmlGrenade", 2, 1 },
	{ "weapon_aicore", 0, -1, 8, 0, 7, NULL, 0, 0 },
	{ "cust_1fistsKnife", 0, -1, 9, 14, 8, "weapon_fists", 0, 0 },
	{ "cust_1DMLLaunch", 0, -1, 9, 15, 9, "weapon_dml", 2, 1 },
	{ "cust_2DMLFlightpath", 0, -1, 9, 16, 10, "weapon_dml", 3, 1 },
	{ "cust_3DMLDetonate", 0, -1, 9, 17, 11, "weapon_dml", 4, 1 },
	{ "cust_4DMLPayload", 0, -1, 9, 18, 12, "weapon_dml", 2, 1 },
	{ "weapon_dmlGrenade", 5, 6, 6, 0, 13, NULL, 0, 0 },
	{ "weapon_beamgun", 3, 100, 4, 0, 14, NULL, 0, 0 },
	{ "weapon_dml", 5, 6, 5, 0, 16, NULL, 0, 0 },
	{ "weapon_shotgun", 1, 90, 2, 0, 17, NULL, 0, 0 },
	{ "cust_2GaussPistolSniper", 0, -1, 9, 19, 18, "weapon_gausspistol", 2, 1 },
	{ "weapon_SPchemicalgun", 2, 50, 7, 0, 19, NULL, 0, 0 },
	{ "cust_1ShotgunSpread", 0, -1, 9, 1, 20, "weapon_shotgun", 3, 2 },
	{ "cust_2MinigunCooled", 0, -1, 9, 7, 23, "weapon_minigun", 0, 0 },
	{ "cust_2ChemAcid", 0, -1, 9, 3, 24, "weapon_SPchemicalgun", 5, 4 },
	{ "cust_4ChemNuet", 0, -1, 9, 4, 25, "weapon_SPchemicalgun", 5, 2 },
	{ "cust_3ChemBase", 0, -1, 9, 5, 26, "weapon_SPchemicalgun", 5, 3 },
	{ "cust_1SPChemicalGunPressure", 0, -1, 9, 6, 27, "weapon_SPchemicalgun", 5, 3 },
	{ "weapon_minigun", 4, 200, 3, 0, 28, NULL, 0, 0 },
	{ "cust_1MinigunSpin", 0, -1, 9, 2, 29, "weapon_minigun", 0, 0 },
	{ "weapon_gausspistol", 6, 150, 1, 0, 30, NULL, 0, 0 },
	{ "cust_1GaussPistolFireType", 0, -1, 9, 13, 31, "weapon_gausspistol", 4, 1 },
	{ "cust_2ShotgunShells", 0, -1, 9, 0, 32, "weapon_shotgun", 4, 2 },
};

static const GnPickup s_pickups[] =									// AddAmmo of each; the counts are set in gamerules.cpp
{
	{ "ammo_buckshot", "models/shotgunammo.mdl", GN_BUCKSHOT, 16 },
	{ "ammo_chemical", "models/chem_ammo.mdl", GN_CHEMICAL, 15 },
	{ "ammo_beamgunclip", "models/beamgunammo.mdl", GN_BATTERY, 20 },
	{ "ammo_minigunClip", "models/mechammo.mdl", GN_9MM, 20 },
	{ "ammo_dmlsingle", "models/singlerocket.mdl", GN_MISSILES, 1 },
	{ "ammo_dmlclip", "models/dmlammo.mdl", GN_MISSILES, 6 },
	{ "ammo_gaussclip", "models/guassammo.mdl", GN_URANIUM, 25 },
};

const GnPickup *GN_FindPickup( const char *name )
{
	for ( int i = 0; i < ARRAYSIZE( s_pickups ); i++ )
		if ( !Q_stricmp( s_pickups[i].name, name ) )
			return &s_pickups[i];
	return NULL;
}
