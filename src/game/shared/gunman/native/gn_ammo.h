// The original's ammunition, numbered as W_Precache does it (weapons.cpp). Also read by hl2_gamerules.cpp, which makes Source's list of it.
#ifndef GN_AMMO_H
#define GN_AMMO_H

enum { GN_BUCKSHOT = 1, GN_CHEMICAL, GN_BATTERY, GN_9MM, GN_MISSILES, GN_URANIUM, GN_AMMO };
// "gunman_buckshot" is the original's "buckshot": HL2 has a "Buckshot" with a limit of its own.
struct GnAmmo { const char *name; int max, damage; };
static const GnAmmo g_gnAmmo[GN_AMMO] =
{
	{ "", 0, 0 },
	{ "gunman_buckshot", 90, DMG_BULLET | DMG_BUCKSHOT },
	{ "ChemicalAcid", 50, DMG_ACID },
	{ "battery", 100, DMG_ENERGYBEAM },
	{ "9mm", 200, DMG_BULLET },
	{ "missiles", 6, DMG_BLAST },
	{ "uranium", 150, DMG_ENERGYBEAM },
};

#endif
