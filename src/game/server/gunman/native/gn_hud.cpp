// The original's HUD, weapon selection and customization menu on native maps. The original client DLL shows them
// (client/gunman/gm_hud.cpp); this sends it what CBasePlayer::UpdateClientData and the weapons of the original send.
#include "cbase.h"
#include "ammodef.h"
#include "player.h"
#include "gunman/gm_message.h"
#include "gn_tank.h"
#include "gn_weapon.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

extern bool g_gnOnTarget;

class GnMessage														// MESSAGE_BEGIN( MSG_ONE, ... )
{
public:
	GnMessage( CBasePlayer *player, const char *name ) : m_player( player ), m_name( name ), m_size( 0 ) {}
	~GnMessage()
	{
		const GmMessage message = { 1, 64, m_name, NULL, 0, m_data, m_size, true };
		GM_SendMessage( m_player, message );
	}
	GnMessage &Byte( int value ) { m_data[m_size++] = (unsigned char)value; return *this; }
	GnMessage &Short( int value ) { return Byte( value ).Byte( value >> 8 ); }
	GnMessage &Long( int value ) { return Short( value ).Short( value >> 16 ); }
	GnMessage &Coord( float value ) { return Short( (int)( value * 8 ) ); }
	GnMessage &String( const char *text )
	{
		do
			Byte( *text );
		while ( *text++ && m_size < (int)sizeof( m_data ) - 1 );
		m_data[m_size - 1] = 0;
		return *this;
	}
private:
	CBasePlayer *m_player;
	const char *m_name;
	unsigned char m_data[200];
	int m_size;
};

static struct
{
	bool known;
	int health, armor, ammo[GN_AMMO], state, id, clip;
	int weapons, waterlevel, shown, hide;
	char model[64];
} s_sent;

void GN_ForgetHud() { V_memset( &s_sent, 0, sizeof( s_sent ) ); }
bool GN_HudKnown() { return s_sent.known; }

static void SendState( CBasePlayer *player, int health )
{
	int weapons = player->IsSuitEquipped() ? 1 : 0;					// WEAPON_SUIT
	for ( int i = 0; i < player->WeaponCount(); i++ )
	{
		CBaseCombatWeapon *weapon = player->GetWeapon( i );
		for ( int j = 0; weapon && j < ARRAYSIZE( g_gnItems ); j++ )
			if ( !Q_stricmp( weapon->GetClassname(), g_gnItems[j].customizes && !g_gnItems[j].IsFound() ? g_gnItems[j].customizes : g_gnItems[j].name ) )
				weapons |= 1 << ( g_gnItems[j].id & 31 );				// sic: cust_2ShotgunShells is number 32
	}
	CBaseCombatWeapon *active = player->GetActiveWeapon();
	const char *model = active ? active->GetViewModel() : "";
	const int waterlevel = player->GetWaterLevel();
	if ( weapons == s_sent.weapons && waterlevel == s_sent.waterlevel && health == s_sent.shown && !Q_strcmp( model, s_sent.model ) )
		return;
	s_sent.weapons = weapons;
	s_sent.waterlevel = waterlevel;
	s_sent.shown = health;
	Q_strncpy( s_sent.model, model, sizeof( s_sent.model ) );
	const unsigned char data[] = { (unsigned char)weapons, (unsigned char)( weapons >> 8 ), (unsigned char)( weapons >> 16 ), (unsigned char)( weapons >> 24 ),
		(unsigned char)health, (unsigned char)( health >> 8 ), (unsigned char)waterlevel };
	const GmMessage message = { 1, GM_MESSAGE_STATE, s_sent.model, NULL, 0, data, sizeof( data ), true };
	GM_SendMessage( player, message );
}

bool GN_UpdateHud( CBasePlayer *player, int hide )							// before Valve's own, which forgets that the HUD is new
{
	const bool fresh = player->HUDNeedsRestart() || !s_sent.known;	// it has forgotten everything
	if ( fresh )
	{
		GN_ForgetHud();
		s_sent.known = true;
		s_sent.health = s_sent.armor = s_sent.shown = s_sent.state = -1;
		for ( int i = 1; i < GN_AMMO; i++ )
			s_sent.ammo[i] = -1;
		GnMessage( player, "ResetHUD" ).Byte( 0 );
		GnMessage( player, "InitHUD" );
		GnMessage( player, "HideWeapon" ).Byte( s_sent.hide = hide );
		GnMessage( player, "SetFOV" ).Byte( 0 );
		for ( int i = 0; i < ARRAYSIZE( g_gnItems ); i++ )
		{
			const GnItem &item = g_gnItems[i];
			GnMessage( player, "WeaponList" ).String( item.name ).Byte( item.ammo ? item.ammo : -1 ).Byte( item.max ).Byte( -1 ).Byte( -1 ).Byte( item.slot )
				.Byte( item.position ).Byte( item.id ).Byte( 0 ).String( item.customizes ? item.customizes : "Empty" ).Byte( item.customizes != NULL )
				.Byte( item.settings ).Byte( item.standard );
		}
	}
	if ( hide != s_sent.hide )
		GnMessage( player, "HideWeapon" ).Byte( s_sent.hide = hide );
	const int health = MAX( player->GetHealth(), 0 );
	SendState( player, health );
	if ( health != s_sent.health )
		GnMessage( player, "Health" ).Byte( s_sent.health = health );
	if ( player->ArmorValue() != s_sent.armor )
		GnMessage( player, "Battery" ).Short( s_sent.armor = player->ArmorValue() );
	for ( int i = 1; i < GN_AMMO; i++ )								// SendAmmoUpdate
	{
		const int count = clamp( player->GetAmmoCount( GetAmmoDef()->Index( g_gnAmmo[i].name ) ), 0, 254 );
		if ( count != s_sent.ammo[i] )
			GnMessage( player, "AmmoX" ).Byte( i ).Byte( s_sent.ammo[i] = count );
	}
	if ( !player->IsAlive() )										// GN_ShowDeath has said it
		return fresh;
	CGnWeapon *weapon = dynamic_cast<CGnWeapon *>( player->GetActiveWeapon() );	// CBasePlayerWeapon::UpdateClientData
	const int state = !weapon ? 0 : g_gnOnTarget ? 0x40 : 1, id = weapon ? weapon->Id() : 0;
	const int clip = weapon ? weapon->m_iClip1.Get() : 0;
	if ( state != s_sent.state || id != s_sent.id || clip != s_sent.clip )
	{
		s_sent.state = state;
		s_sent.id = id;
		s_sent.clip = clip;
		GnMessage( player, "CurWeapon" ).Byte( state ).Byte( id ).Byte( clip );
	}
	return fresh;
}

void GN_ShowDeath( CBasePlayer *player )							// CBasePlayer::Killed
{
	GnMessage( player, "Health" ).Byte( s_sent.health = 0 );
	GnMessage( player, "CurWeapon" ).Byte( 0 ).Byte( 0xFF ).Byte( 0xFF );
	GnMessage( player, "SetFOV" ).Byte( 0 );
	s_sent.state = -1;
}

void GN_ShowNoWeapon( CBasePlayer *player ) { GnMessage( player, "CurWeapon" ).Byte( 0 ).Byte( 0 ).Byte( 0 ); }	// RemoveAllItems
void GN_ShowTank( CBasePlayer *player, int state ) { GnMessage( player, "Tank" ).Short( state ); }
void GN_ShowTankBody( CBasePlayer *player, int quarter ) { GnMessage( player, "TankBody" ).Short( quarter ); }
void GN_ShowTurret( CBasePlayer *player, int position ) { GnMessage( player, "TurretPos" ).Short( position ); }
void GN_ShowTitle( CBasePlayer *player ) { GnMessage( player, "ShowGameTitle" ).Byte( 0 ); }
void GN_ShowLampSwitch( CBasePlayer *player, bool on, int battery ) { GnMessage( player, "Flashlight" ).Byte( on ).Byte( battery ); }
void GN_ShowLampBattery( CBasePlayer *player, int battery ) { GnMessage( player, "FlashBat" ).Byte( battery ); }

void GN_ShowText( const char *name )
{
	CBasePlayer *player = UTIL_GetLocalPlayer();
	if ( player )
		GnMessage( player, "HudText" ).String( name );
}

void GN_ShowDamage( CBasePlayer *player, int save, int take, int bits, const Vector &from )
{
	GnMessage( player, "Damage" ).Byte( save ).Byte( take ).Long( bits ).Coord( from.x ).Coord( from.y ).Coord( from.z );
}

void GN_ShowWeaponPickup( CBasePlayer *player, int id )			// the client then chooses it by itself, if hud_autoswitch says so
{
	if ( !s_sent.known )
		return;
	SendState( player, MAX( player->GetHealth(), 0 ) );				// it has to know that he has the weapon
	GnMessage( player, "WeapPickup" ).Byte( id );
}

void GN_ShowAmmoPickup( CBasePlayer *player, int type, int count )
{
	if ( s_sent.known && !g_gnGiving )
		for ( int i = 1; i < GN_AMMO; i++ )
			if ( GetAmmoDef()->Index( g_gnAmmo[i].name ) == type )
				GnMessage( player, "AmmoPickup" ).Byte( i ).Byte( count );
}

void GN_ShowItemPickup( CBasePlayer *player, const char *name )
{
	if ( s_sent.known )
		GnMessage( player, "ItemPickup" ).String( name );
}

void GN_TellSettings( CBasePlayer *player, CGnWeapon *weapon )
{
	for ( int i = 0; i < ARRAYSIZE( g_gnItems ); i++ )
	{
		const GnItem &item = g_gnItems[i];
		if ( !item.customizes || Q_stricmp( item.customizes, weapon->GetClassname() ) )
			continue;
		if ( item.id == 23 )										// sic: the coolers get the position of the minigun's other slider
			GnMessage( player, "SliderX" ).Byte( item.id ).Byte( weapon->Setting( 1 ) );
		else if ( !item.IsFound() )
			GnMessage( player, "SliderX" ).Byte( item.id ).Byte( weapon->Setting( item.Option() ) );
	}
}

void GN_ShowZoom( CBasePlayer *player, int state ) { GnMessage( player, "Zoom" ).Short( state ); }
void GN_ShowTemperature( CBasePlayer *player, int id, int temperature ) { GnMessage( player, "TempX" ).Byte( id ).Byte( temperature ); }
void GN_ShowLock( CBasePlayer *player, int state ) { GnMessage( player, "DmlCross" ).Short( state ); }
