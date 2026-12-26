// The original's HUD, weapon selection and customization menu on native maps. The original client DLL shows them
// (client/gunman/gm_hud.cpp); this sends it what CBasePlayer::UpdateClientData and the weapons of the original send.
#include "cbase.h"
#include "ammodef.h"
#include "player.h"
#include "gunman/gm_message.h"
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
		while ( *text++ );
		return *this;
	}
private:
	CBasePlayer *m_player;
	const char *m_name;
	unsigned char m_data[200];
	int m_size;
};

//-----------------------------------------------------------------------------
// GetItemInfo of the weapons and of what customizes them
//-----------------------------------------------------------------------------
struct GnItem { const char *name; int ammo, max, slot, position, id; const char *customizes; int settings; };
static const struct { const char *name; int index; } s_ammo[] = { { "missiles", 5 }, { "uranium", 6 } };	// in the order of W_Precache
static const GnItem s_items[] =
{
	{ "weapon_gausspistol", 6, 150, 1, 0, 30, NULL, 0 },
	{ "cust_1GaussPistolFireType", -1, -1, 9, 13, 31, "weapon_gausspistol", 4 },
	{ "weapon_dml", 5, 6, 5, 0, 16, NULL, 0 },
	{ "cust_1DMLLaunch", -1, -1, 9, 15, 9, "weapon_dml", 2 },
	{ "cust_2DMLFlightpath", -1, -1, 9, 16, 10, "weapon_dml", 3 },
	{ "cust_3DMLDetonate", -1, -1, 9, 17, 11, "weapon_dml", 4 },
	{ "cust_4DMLPayload", -1, -1, 9, 18, 12, "weapon_dml", 2 },
};

static struct
{
	bool known;
	int health, armor, ammo[ARRAYSIZE( s_ammo )], state, id, clip;
	int weapons, waterlevel, shown;
	char model[64];
} s_sent;

void GN_ForgetHud() { V_memset( &s_sent, 0, sizeof( s_sent ) ); }
bool GN_HudKnown() { return s_sent.known; }

static void SendState( CBasePlayer *player, int health )
{
	int weapons = 0;
	for ( int i = 0; i < player->WeaponCount(); i++ )
	{
		CBaseCombatWeapon *weapon = player->GetWeapon( i );
		for ( int j = 0; weapon && j < ARRAYSIZE( s_items ); j++ )
			if ( !Q_stricmp( weapon->GetClassname(), s_items[j].customizes ? s_items[j].customizes : s_items[j].name ) )
				weapons |= 1 << s_items[j].id;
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

void GN_UpdateHud( CBasePlayer *player )							// before Valve's own, which forgets that the HUD is new
{
	if ( player->HUDNeedsRestart() || !s_sent.known )
	{
		GN_ForgetHud();
		s_sent.known = true;
		s_sent.health = s_sent.armor = s_sent.shown = s_sent.state = -1;
		for ( int i = 0; i < ARRAYSIZE( s_ammo ); i++ )
			s_sent.ammo[i] = -1;
		GnMessage( player, "ResetHUD" ).Byte( 0 );
		GnMessage( player, "InitHUD" );
		GnMessage( player, "HideWeapon" ).Byte( 0 );
		GnMessage( player, "SetFOV" ).Byte( 0 );
		for ( int i = 0; i < ARRAYSIZE( s_items ); i++ )
		{
			const GnItem &item = s_items[i];
			GnMessage( player, "WeaponList" ).String( item.name ).Byte( item.ammo ).Byte( item.max ).Byte( -1 ).Byte( -1 ).Byte( item.slot )
				.Byte( item.position ).Byte( item.id ).Byte( 0 ).String( item.customizes ? item.customizes : "Empty" ).Byte( item.customizes != NULL )
				.Byte( item.settings ).Byte( item.customizes ? 1 : 0 );
		}
	}
	const int health = MAX( player->GetHealth(), 0 );
	SendState( player, health );
	if ( health != s_sent.health )
		GnMessage( player, "Health" ).Byte( s_sent.health = health );
	if ( player->ArmorValue() != s_sent.armor )
		GnMessage( player, "Battery" ).Short( s_sent.armor = player->ArmorValue() );
	for ( int i = 0; i < ARRAYSIZE( s_ammo ); i++ )					// SendAmmoUpdate
	{
		const int count = clamp( player->GetAmmoCount( GetAmmoDef()->Index( s_ammo[i].name ) ), 0, 254 );
		if ( count != s_sent.ammo[i] )
			GnMessage( player, "AmmoX" ).Byte( s_ammo[i].index ).Byte( s_sent.ammo[i] = count );
	}
	CGnWeapon *weapon = dynamic_cast<CGnWeapon *>( player->GetActiveWeapon() );	// CBasePlayerWeapon::UpdateClientData
	const int state = !weapon ? 0 : g_gnOnTarget ? 0x40 : 1, id = weapon ? weapon->Id() : player->IsAlive() ? 0 : 0xFF;
	const int clip = weapon ? weapon->m_iClip1.Get() : player->IsAlive() ? 0 : 0xFF;
	if ( state != s_sent.state || id != s_sent.id || clip != s_sent.clip )
	{
		s_sent.state = state;
		s_sent.id = id;
		s_sent.clip = clip;
		GnMessage( player, "CurWeapon" ).Byte( state ).Byte( id ).Byte( clip );
	}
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
	if ( s_sent.known )
		for ( int i = 0; i < ARRAYSIZE( s_ammo ); i++ )
			if ( GetAmmoDef()->Index( s_ammo[i].name ) == type )
				GnMessage( player, "AmmoPickup" ).Byte( s_ammo[i].index ).Byte( count );
}

void GN_ShowItemPickup( CBasePlayer *player, const char *name )
{
	if ( s_sent.known )
		GnMessage( player, "ItemPickup" ).String( name );
}

void GN_TellSettings( CBasePlayer *player, CGnWeapon *weapon )
{
	int option = 0;
	for ( int i = 0; i < ARRAYSIZE( s_items ); i++ )
		if ( s_items[i].customizes && !Q_stricmp( s_items[i].customizes, weapon->GetClassname() ) )
			GnMessage( player, "SliderX" ).Byte( s_items[i].id ).Byte( weapon->Setting( ++option ) );
}

void GN_ShowLock( CBasePlayer *player, int state ) { GnMessage( player, "DmlCross" ).Short( state ); }
