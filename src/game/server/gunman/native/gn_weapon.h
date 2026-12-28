// The player's weapons on native maps and what the original's HUD hears of them
#ifndef GN_WEAPON_H
#define GN_WEAPON_H

#include "basehlcombatweapon.h"
#include "gn_tables.h"

#include "gn_level.h"
class CGnWeapon : public CBaseHLCombatWeapon						// CBasePlayerWeapon, weapons.cpp
{
	DECLARE_CLASS( CGnWeapon, CBaseHLCombatWeapon );
	DECLARE_DATADESC();
public:
	CGnWeapon();
	virtual int Id() const = 0;										// WEAPON_..., weapons.h
	virtual void Customize( int option, int value ) = 0;			// from the menu: which setting, from 1, and its new value
	virtual void InventoryFrame() {}								// each frame, in the hand or not
	virtual int Heat() const { return 0; }
	int Setting( int option ) const { return m_setting[option - 1]; }

	virtual bool WeaponShouldBeLowered() { return false; }
	virtual bool HasAnyAmmo() { return true; }						// an empty one can be chosen as well
	virtual void Spawn();
	virtual void FallInit();										// how it comes to lie in the map
	virtual void FallThink();
	virtual void Activate();
	virtual void PerformCustomPhysics( Vector *at, Vector *velocity, QAngle *angles, QAngle *spin );
	virtual void Equip( CBaseCombatCharacter *owner );
	virtual void ItemPostFrame();

	enum { SETTINGS = 4 };
protected:
	CBasePlayer *Player() { return ToBasePlayer( GetOwner() ); }
	bool Raise( int sequence );										// DefaultDeploy
	void Anim( int sequence );										// SendWeaponAnim: the body goes with it
	void PutAway( float time );										// what most of the original's weapons do in Holster
	void Empty();													// PlayEmptySound
	bool StartReload( int sequence, float time );					// DefaultReload
	int m_setting[SETTINGS];
	int m_body;
	bool m_emptySound;
private:
	bool m_begun;
	GnGround m_ground;
};

// Tests: instead of what comes from the keyboard
extern void (*g_gnPlay)( CBasePlayer *player, CUserCmd *command );
extern bool g_gnPlaying;											// a command of the test

// The HUD: gn_hud.cpp
bool GN_UpdateHud( CBasePlayer *player, int hide );				// what has changed since the last time; hide: HIDEHUD_... of the original
void GN_ShowText( const char *name );							// HudText: a message of titles.txt, or the text itself
void GN_ShowTitle( CBasePlayer *player );						// ShowGameTitle
void GN_ShowDeath( CBasePlayer *player );
void GN_ShowNoWeapon( CBasePlayer *player );
void GN_ShowLampSwitch( CBasePlayer *player, bool on, int battery );
void GN_ShowLampBattery( CBasePlayer *player, int battery );
void GN_ToggleHud( CBasePlayer *player );
extern bool g_gnGiving;											// gEvilImpulse101: things are being given, not found
void GN_ForgetHud();												// a new client: send it all again
bool GN_HudKnown();
void GN_ShowDamage( CBasePlayer *player, int save, int take, int bits, const Vector &from );
void GN_ShowWeaponPickup( CBasePlayer *player, int id );
void GN_ShowAmmoPickup( CBasePlayer *player, int type, int count );
void GN_ShowItemPickup( CBasePlayer *player, const char *name );
void GN_TellSettings( CBasePlayer *player, CGnWeapon *weapon );	// UpdateOwner
void GN_ShowLock( CBasePlayer *player, int state );				// DmlCross: 0 no sight, 1 the sight, 2 locked, 3 something is in it

void GN_ShowZoom( CBasePlayer *player, int state );				// Zoom: the sniper's sight. 0 off, 1 on, 3 off after a moment
void GN_ShowTemperature( CBasePlayer *player, int id, int temperature );	// TempX

void GN_ShowHeat( CBasePlayer *player, int color );				// EV_MinigunHeat: the weapon in the hand glows. 0 not, 1 orange, 2 blue

// The original's help in aiming. It moves the sight, and the shots of the shotgun, the minigun and the beam gun.
enum GnFound { GN_FOUND_NOTHING, GN_FOUND_AHEAD, GN_FOUND_NEAR };
QAngle GN_Autoaim( CBasePlayer *player, float delta );			// CBasePlayer::GetAutoaimVector: where the shot goes
Vector GN_StickyAutoaim( CBasePlayer *player, float delta, GnFound &found );	// CDml::GetAutoaimVector
void GN_ForgetAutoaim();											// what CBasePlayer's does when it is not asked for any
void GN_ResetAutoaim( CBasePlayer *player );

// What a customization is found as: the sniper case and the coolers
class CGnFound : public CGnWeapon
{
	DECLARE_CLASS( CGnFound, CGnWeapon );
public:
	virtual void Customize( int, int ) {}
	virtual bool Deploy() { return false; }
	virtual void Equip( CBaseCombatCharacter *owner );
};

#define GN_WEAPON( name, type, table ) \
	LINK_ENTITY_TO_CLASS( name, type ); \
	IMPLEMENT_SERVERCLASS_ST( type, table ) \
	END_SEND_TABLE()

#endif
