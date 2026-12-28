// The tank, its driver and the HUD
#ifndef GN_TANK_H
#define GN_TANK_H

#include "gn_monster.h"

int GN_TankHit( CBaseEntity *part );								// 0: not a part of the tank, 1: nobody drives it, 2: somebody does
CBaseEntity *GN_TankRocketEnemy( CBaseEntity *rocket );			// whom a vehicle_tank_rocket is after
void GN_AimTankRocket( CBaseEntity *rocket, CBaseEntity *enemy );

// gn_player.cpp
void GN_BoardTank( CBasePlayer *player, CBaseEntity *tank );		// he becomes its driver, or is that again after loading a game
void GN_LeaveTank( CBasePlayer *player, const Vector &feet );
bool GN_TakeGas( CBasePlayer *player );							// false if he has a gas can already
bool GN_UseGas( CBasePlayer *player );

// gn_hud.cpp
void GN_ShowTank( CBasePlayer *player, int state );				// 0 out, 1 in, 2 the empty gas can, 3 the full one
void GN_ShowTankBody( CBasePlayer *player, int quarter );		// 1 the front was hit, 2 the back
void GN_ShowTurret( CBasePlayer *player, int position );

#endif
