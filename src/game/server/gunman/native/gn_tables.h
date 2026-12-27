// The original's tables: who is at odds with whom, what each kind of monster is like, and the weapons, their settings and ammunition.
// Everything native reads them from here. gunman_native_tables prints them, native_test.py compares them with the retail gunman.dll.
#ifndef GN_TABLES_H
#define GN_TABLES_H

// CLASS_..., cbase.h. Not Classify(): Source's own list of classes is another one, and native entities are CLASS_NONE there.
enum GnKind
{
	GN_NONE, GN_MACHINE, GN_PLAYER, GN_PLAYER_ALLY, GN_HUMAN_PASSIVE, GN_HUMAN_MILITARY, GN_HUMAN_6, GN_ROBOT, GN_ROBOT_GUNNER, GN_ROBOT_9,
	GN_10, GN_ALIEN_BEAK, GN_ALIEN_TUBE, GN_ALIEN_CRITTER, GN_ALIEN_14, GN_ALIEN_PREDATOR, GN_ALIEN_16, GN_ALIEN_PREY, GN_PLAYER_BIOWEAPON,
	GN_ALIEN_BIOWEAPON, GN_ENDBOSS, GN_KINDS
};
GnKind GN_KindOf( CBaseEntity *entity );							// Kind() of monsters, mines and rockets; anything else but the player is GN_NONE

enum { GN_ALLY = -2, GN_FEAR, GN_INDIFFERENT, GN_DISLIKE, GN_HATE, GN_NEMESIS };	// R_AL to R_NM: above 0 an enemy
int GN_Relation( CBaseEntity *who, CBaseEntity *target );			// IRelationship, with what a monster decides for itself
int GN_TableRelation( CBaseEntity *who, CBaseEntity *target );		// CBaseMonster::IRelationship: the table alone
Disposition_t GN_Disposition( int relation );						// the same in Source's words
int GN_Priority( int relation );

struct GnSpecies													// monstertype_t: gMonsterTypes, gunman_pending.cpp
{
	int gibs, blood, decal, moreGibs, gore, burst, abilities, movetype;
	float view;
	int Blood() const { return blood == 247 ? BLOOD_COLOR_RED : BLOOD_COLOR_YELLOW; }	// other marks than red are all yellow (UTIL_BloodDecalTrace)
};
struct GnGibs { const char *model; int parts[4]; };					// gGibModels; the last part is never thrown
extern const GnSpecies g_gnSpecies[27];								// by CBaseMonster::MonsterType()
extern const GnGibs g_gnGibs[16];
const char *GN_GoreSprite( int species );							// NULL for none
const char *GN_BurstSprite( int species );
const char *GN_BloodDecal( int species );

struct GnItem														// GetItemInfo of the weapons and of what customizes them
{
	const char *name;
	int ammo, max, slot, position, id;								// ammo: row of g_gnAmmo, 0 for none
	const char *customizes;
	int settings, standard;
	int Option() const { return name[5] - '0'; }					// of a customization: cust_2ShotgunShells is the weapon's second
	bool IsFound() const { return id == 18 || id == 23; }			// the sniper case and the coolers lie in the maps; the others come with their weapon
};
extern const GnItem g_gnItems[29];									// by id, as the HUD hears of them
#include "gunman/native/gn_ammo.h"

struct GnPickup { const char *name, *model; int ammo, count; };	// what lies around and holds ammunition: CBasePlayerAmmo
const GnPickup *GN_FindPickup( const char *name );

#endif
