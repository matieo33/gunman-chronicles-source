// The minigun and its coolers: minigun.cpp of the original, and EV_FireGWMinigun of its client.
#include "cbase.h"
#include "player.h"
#include "soundent.h"
#include "gn_level.h"
#include "gn_weapon.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

class CWeaponMinigun : public CGnWeapon
{
	DECLARE_CLASS( CWeaponMinigun, CGnWeapon );
	DECLARE_SERVERCLASS();
	DECLARE_DATADESC();
public:
	enum { IDLE, IDLEINSPECT, FIRENORMAL, SPINUP, FIRELOOP, SPINDOWN, ARMING, IDLELOOP, HOLSTER };
	enum { OFF, ON, UP, DOWN };

	CWeaponMinigun() { m_shownHeat = -1; }
	virtual int Id() const { return 28; }						// WEAPON_MINIGUN
	virtual void Spawn()
	{
		SetClassname( "weapon_minigun" );						// hack to allow for old names
		BaseClass::Spawn();
	}
	virtual void Precache()
	{
		BaseClass::Precache();
		GN_PrecacheBullets();
		PrecacheSound( "weapons/mechaspinup.wav" );
		PrecacheSound( "weapons/mechaspindown.wav" );
		PrecacheSound( "weapons/357_cock1.wav" );
		for ( int i = 1; i <= 3; i++ )
		{
			PrecacheSound( UTIL_VarArgs( "weapons/hks%d.wav", i ) );
			PrecacheSound( UTIL_VarArgs( "player/pl_shell%d.wav", i ) );
		}
	}
	virtual void Equip( CBaseCombatCharacter *owner )
	{
		BaseClass::Equip( owner );
		m_heat = 40;
	}
	virtual bool Deploy()
	{
		m_nextIdleAnim = gpGlobals->curtime + 1.5f;
		m_shownHeat = -1;
		return Raise( ARMING );
	}
	virtual bool Holster( CBaseCombatWeapon *next )
	{
		if ( Player() )
			GN_ShowHeat( Player(), 0 );
		return BaseClass::Holster( next );
	}
	virtual void SecondaryAttack() {}
	virtual void Customize( int option, int value );
	virtual void InventoryFrame()
	{
		const float now = gpGlobals->curtime;
		if ( Player()->GetActiveWeapon() == this )
		{
			if ( m_heat != m_shownHeat )
				GN_ShowTemperature( Player(), Id(), m_shownHeat = m_heat );
		}
		else if ( m_nextCooling < now && !m_overheated )
		{
			m_heat = MAX( m_heat - 1, 1 );
			m_nextCooling = now + ( m_cooled ? 0.075f : 0.2f );
		}
	}
	virtual void PrimaryAttack();
	virtual void WeaponIdle();
	virtual int Heat() const { return m_heat; }

private:
	void Glow( bool on ) { GN_ShowHeat( Player(), m_glows = on ); }
	int m_heat, m_shownHeat, m_spin;
	bool m_overheated, m_cooled, m_glows, m_idled;
	float m_startSpin, m_startHeat, m_nextHeat, m_nextSpinAnim, m_nextIdleAnim, m_nextCooling, m_nextFireAnim, m_nextConfig, m_drawBody, m_nextCheck;
};
GN_WEAPON( weapon_minigun, CWeaponMinigun, DT_WeaponMinigun )
LINK_ENTITY_TO_CLASS( weapon_mechagun, CWeaponMinigun );
BEGIN_DATADESC( CWeaponMinigun )
	DEFINE_FIELD( m_heat, FIELD_INTEGER ),
	DEFINE_FIELD( m_spin, FIELD_INTEGER ),
	DEFINE_FIELD( m_overheated, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_cooled, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_glows, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_startSpin, FIELD_TIME ),
	DEFINE_FIELD( m_startHeat, FIELD_TIME ),
	DEFINE_FIELD( m_nextHeat, FIELD_TIME ),
	DEFINE_FIELD( m_nextSpinAnim, FIELD_TIME ),
	DEFINE_FIELD( m_nextIdleAnim, FIELD_TIME ),
	DEFINE_FIELD( m_nextCooling, FIELD_TIME ),
	DEFINE_FIELD( m_nextFireAnim, FIELD_TIME ),
	DEFINE_FIELD( m_nextConfig, FIELD_TIME ),
	DEFINE_FIELD( m_drawBody, FIELD_TIME ),
END_DATADESC()

void CWeaponMinigun::PrimaryAttack()
{
	CBasePlayer *player = Player();
	const float now = gpGlobals->curtime;
	if ( now - m_startSpin < 2 )					// still spinning up
	{
		m_flNextPrimaryAttack = now + 0.05f;
		return;
	}
	float cone = m_spin == ON ? 0.08716f : 0.02618f, delay = m_spin == ON ? 0.1f : 0.2f;	// VECTOR_CONE_10DEGREES, 3DEGREES
	int heat = m_spin == ON ? 2 : 1;
	if ( m_overheated )
	{
		cone = 0.17365f;
		heat = 1;
		delay = 0.1f;
	}
	if ( player->GetAmmoCount( m_iPrimaryAmmoType ) <= 0 )
	{
		m_flNextPrimaryAttack = now + 1;
		Empty();
		if ( m_overheated )
			m_heat = 83;
		m_overheated = false;
		Glow( false );
		if ( m_spin == ON )
		{
			Anim( SPINDOWN );
			m_spin = OFF;
			m_flTimeWeaponIdle = now + 3.5f;
		}
		return;
	}

	GN_ShowGunfire( player, GN_GUN_MINIGUN, 1, random->RandomFloat( -2, 2 ) );
	if ( m_spin == OFF )
		Anim( FIRENORMAL );
	else if ( m_nextFireAnim < now )
		Anim( FIRELOOP );
	GN_Sound( player, CHAN_WEAPON, UTIL_VarArgs( "weapons/hks%d.wav", random->RandomInt( 1, 3 ) ), 0.65f, 0.8f, 94 + random->RandomInt( 0, 15 ) );
	GN_ShowBullets( player, 1, cone, 8192, true );
	CSoundEnt::InsertSound( SOUND_COMBAT, player->GetAbsOrigin(), 1000, 0.1f, player );

	if ( !m_overheated && m_nextHeat < now )
	{
		m_heat += heat;
		m_nextHeat = now + ( m_cooled ? delay * 2 : delay );
		if ( m_heat >= 75 )
			Glow( true );
		if ( m_heat >= 100 )
		{
			m_heat = 100;
			m_startHeat = now;
			m_flTimeWeaponIdle = now + 0.1f;
			m_overheated = true;
			if ( m_spin == ON )
			{
				m_spin = DOWN;
				m_setting[0] = 1;
			}
		}
	}
	player->RemoveAmmo( 1, m_iPrimaryAmmoType );
	if ( m_spin == ON && m_nextFireAnim < now )
		m_nextFireAnim = now + 0.4f;
	player->SetAnimation( PLAYER_ATTACK1 );
	GN_FireBullets( player, 1, cone, 8192, GN_Skill( "sk_9mmAR_bullet" ) );
	m_flNextPrimaryAttack = now + delay;
}

void CWeaponMinigun::WeaponIdle()
{
	const float now = gpGlobals->curtime;
	if ( !m_idled )
	{
		Anim( IDLEINSPECT );
		m_idled = true;
		m_nextIdleAnim = now + random->RandomInt( 3, 8 );
	}
	GN_Autoaim( Player(), 0.0871557427f );
	if ( !m_overheated && m_heat < 100 && m_glows )
		Glow( false );
	m_emptySound = true;
	if ( m_drawBody && m_drawBody < now )
	{
		m_drawBody = 0;
		Anim( ARMING );
		m_flTimeWeaponIdle = now + 2;
		m_flNextPrimaryAttack = now + 1.5f;
	}
	if ( m_nextCooling < now && !m_overheated )
	{
		m_heat = MAX( m_heat - 1, 1 );
		m_nextCooling = now + ( m_cooled ? ( m_spin == ON ? 0.2f : 0.075f ) : ( m_spin == ON ? 0.85f : 0.2f ) );
	}
	if ( m_spin == ON && m_nextSpinAnim <= now )
	{
		Anim( IDLELOOP );
		m_nextSpinAnim = now + 0.68f;
	}
	if ( m_flTimeWeaponIdle > now )
		return;

	if ( m_overheated )											// keeps firing until it cools
	{
		if ( now - m_startHeat >= 5 )
		{
			m_overheated = false;
			m_heat = 83;
			Glow( false );
		}
		else
			PrimaryAttack();
		m_flTimeWeaponIdle = now + 0.1f;
	}
	else if ( m_spin == UP )
	{
		Anim( SPINUP );
		m_spin = ON;
		m_flTimeWeaponIdle = now + 2;
		m_startSpin = now;
		m_nextSpinAnim = now + 2;
	}
	else if ( m_spin == DOWN )
	{
		Anim( SPINDOWN );
		m_spin = OFF;
		m_flTimeWeaponIdle = now + 3.5f;
	}
	else if ( m_spin == ON )
	{
		m_flTimeWeaponIdle = now + 0.4f;
		if ( m_nextCheck < now )
		{
			m_nextCheck = now + 0.37f;
			m_flTimeWeaponIdle = now;
		}
	}
	else if ( m_nextIdleAnim <= now )
	{
		m_nextIdleAnim = now + random->RandomInt( 3, 8 );
		Anim( random->RandomInt( 0, 5 ) ? IDLE : IDLEINSPECT );
	}
}

void CWeaponMinigun::Customize( int option, int )
{
	const float now = gpGlobals->curtime;
	if ( option == 2 )											// the coolers, on or off
	{
		Anim( HOLSTER );
		m_cooled = !m_cooled;
		m_body = m_cooled;
		m_drawBody = now + 1.2f;
		m_flTimeWeaponIdle = now + 5;
		m_flNextPrimaryAttack = now + 1.4f;
		m_nextConfig = now + 1.4f;
		m_nextSpinAnim = now + 2.7f;
		return;
	}
	if ( m_overheated || m_nextConfig > now )
		return;
	m_flTimeWeaponIdle = now;
	const bool down = m_spin == ON;
	GN_Sound( Player(), CHAN_WEAPON, down ? "weapons/mechaspindown.wav" : "weapons/mechaspinup.wav" );
	m_spin = down ? DOWN : UP;
	m_setting[0] = down ? 1 : 2;
	if ( down )
		m_flNextPrimaryAttack = now + 1.5f;
	m_nextConfig = now + 1.5f;
}

class CGnCoolers : public CGnFound								// CCust2MinigunCooled
{
	DECLARE_CLASS( CGnCoolers, CGnFound );
	DECLARE_SERVERCLASS();
public:
	virtual int Id() const { return 23; }						// WEAPON_CUST_COOLERS
	virtual void Spawn()
	{
		SetClassname( "cust_2MinigunCooled" );
		BaseClass::Spawn();
	}
};
GN_WEAPON( cust_2MinigunCooled, CGnCoolers, DT_GnCoolers )
LINK_ENTITY_TO_CLASS( customization_coolers, CGnCoolers );
