// The player's weapons on native maps and what the original's HUD hears of them
#ifndef GN_WEAPON_H
#define GN_WEAPON_H

#include "basehlcombatweapon.h"
#include "gn_tables.h"

class CGnWeapon : public CBaseHLCombatWeapon						// CBasePlayerWeapon, weapons.cpp
{
	DECLARE_CLASS( CGnWeapon, CBaseHLCombatWeapon );
	DECLARE_DATADESC();
public:
	CGnWeapon();
	virtual int Id() const = 0;										// WEAPON_..., weapons.h
	virtual void Customize( int option, int value ) = 0;			// from the menu: which setting, from 1, and its new value
	virtual void InventoryFrame() {}								// each frame, in the hand or not
	int Setting( int option ) const { return m_setting[option - 1]; }

	virtual bool WeaponShouldBeLowered() { return false; }
	virtual bool HasAnyAmmo() { return true; }						// an empty one can be chosen as well
	virtual void Spawn();
	virtual void Equip( CBaseCombatCharacter *owner );
	virtual void ItemPostFrame();

	enum { SETTINGS = 4 };
protected:
	CBasePlayer *Player() { return ToBasePlayer( GetOwner() ); }
	bool Raise( int sequence );										// DefaultDeploy
	void Anim( int sequence );										// SendWeaponAnim: the body goes with it
	void Empty();													// PlayEmptySound
	bool StartReload( int sequence, float time );					// DefaultReload
	int m_setting[SETTINGS];
	int m_body;
	bool m_emptySound;
};

// The HUD: gn_hud.cpp
void GN_UpdateHud( CBasePlayer *player );							// what has changed since the last time
extern bool g_gnGiving;											// gEvilImpulse101: things are being given, not found
void GN_ForgetHud();												// a new client: send it all again
bool GN_HudKnown();
void GN_ShowDamage( CBasePlayer *player, int save, int take, int bits, const Vector &from );
void GN_ShowWeaponPickup( CBasePlayer *player, int id );
void GN_ShowAmmoPickup( CBasePlayer *player, int type, int count );
void GN_ShowItemPickup( CBasePlayer *player, const char *name );
void GN_TellSettings( CBasePlayer *player, CGnWeapon *weapon );	// UpdateOwner
void GN_ShowLock( CBasePlayer *player, int state );				// DmlCross: 0 no sight, 1 the sight, 2 locked, 3 something is in it

// The original's help in aiming. Here it only moves the sight, except for the launcher's homing rockets.
enum GnFound { GN_FOUND_NOTHING, GN_FOUND_AHEAD, GN_FOUND_NEAR };
void GN_Autoaim( CBasePlayer *player, float delta );				// CBasePlayer::GetAutoaimVector
Vector GN_StickyAutoaim( CBasePlayer *player, float delta, GnFound &found );	// CDml::GetAutoaimVector
void GN_ForgetAutoaim();											// what CBasePlayer's does when it is not asked for any
void GN_ResetAutoaim( CBasePlayer *player );

#endif
