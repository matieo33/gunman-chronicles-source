// The shotgun: shotgun.cpp of the original, and EV_FireGWShotgun of its client.
#include "cbase.h"
#include "player.h"
#include "soundent.h"
#include "gn_level.h"
#include "gn_weapon.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

class CWeaponShotgun_ : public CGnWeapon						// HL2 has a CWeaponShotgun
{
	DECLARE_CLASS( CWeaponShotgun_, CGnWeapon );
	DECLARE_SERVERCLASS();
	DECLARE_DATADESC();
public:
	enum { DRAW, IDLE, IDLEINSPECT, SHOOT, CUSTOMIZE = 7 };
	enum { SPREAD = 1, SHELLS };

	virtual int Id() const { return 17; }						// WEAPON_SHOTGUN
	virtual void Precache()
	{
		BaseClass::Precache();
		GN_PrecacheBullets();
		PrecacheModel( "models/shotgunshell.mdl" );
		PrecacheSound( "weapons/sbarrel1.wav" );
		PrecacheSound( "weapons/357_cock1.wav" );
		for ( int i = 1; i <= 3; i++ )
			PrecacheSound( UTIL_VarArgs( "weapons/sshell%d.wav", i ) );
	}
	virtual bool Deploy() { return Raise( DRAW ); }
	virtual void SecondaryAttack() {}
	virtual void Customize( int option, int value )
	{
		if ( option == SPREAD || option == SHELLS )
			m_setting[option - 1] = clamp( value, 1, 4 );
		if ( m_nextCustomize < gpGlobals->curtime )
		{
			Anim( CUSTOMIZE );
			m_nextCustomize = gpGlobals->curtime + 5;
			m_flTimeWeaponIdle = gpGlobals->curtime + 5 + random->RandomFloat( 1, 10 );
		}
	}
	virtual void PrimaryAttack()
	{
		static const struct { float cone, delay; } spreads[] = { { 0.05234f, 1.2f }, { 0.10906f, 0.93f }, { 0.17365f, 0.77f }, { 0.17365f, 0.6f } };
		static const int pellets[] = { 4, 7, 9, 11 };
		CBasePlayer *player = Player();
		const int shells = Setting( SHELLS ), ammo = player->GetAmmoCount( m_iPrimaryAmmoType );
		if ( ammo <= 0 )
		{
			Empty();
			m_flNextPrimaryAttack = gpGlobals->curtime + 0.3f;
			return;
		}
		const int used = MIN( ammo, shells );						// what is left
		player->RemoveAmmo( used, m_iPrimaryAmmoType );

		const float cone = spreads[Setting( SPREAD ) - 1].cone;
		GN_ShowGunfire( player, GN_GUN_SHOTGUN, shells, -( shells + 1 ) * shells );		// sic: it shows all the shells, and four pellets for each
		Anim( SHOOT + shells - 1 );
		GN_Sound( player, CHAN_WEAPON, "weapons/sbarrel1.wav", random->RandomFloat( 0.95f, 1 ), 0.8f, 93 + random->RandomInt( 0, 31 ) );
		GN_ShowBullets( player, shells * 4, cone, 2048, false );
		CSoundEnt::InsertSound( SOUND_COMBAT, player->GetAbsOrigin(), 600, 0.4f, player );
		player->SetAnimation( PLAYER_ATTACK1 );

		Vector forward;
		AngleVectors( GN_FireBullets( player, pellets[used - 1], cone, 2048, 8 ), &forward );
		Vector velocity = player->GetAbsVelocity();
		const float z = velocity.z;
		velocity -= forward * ( shells == 4 ? 300 : shells * 50 );
		if ( shells == 4 )
			velocity.z = z;
		player->SetAbsVelocity( velocity );

		m_flNextPrimaryAttack = gpGlobals->curtime + 0.75f;
		m_flTimeWeaponIdle = gpGlobals->curtime + 5;
		player->SetNextAttack( gpGlobals->curtime + spreads[Setting( SPREAD ) - 1].delay );
	}
	virtual void WeaponIdle()
	{
		m_emptySound = true;
		GN_Autoaim( Player(), 0.0871557427f );
		if ( m_flTimeWeaponIdle >= gpGlobals->curtime )
			return;
		const bool idle = random->RandomFloat( 0, 1 ) <= 0.5f;
		m_flTimeWeaponIdle = gpGlobals->curtime + ( idle ? random->RandomInt( 2, 5 ) : random->RandomInt( 7, 13 ) );
		Anim( idle ? IDLE : IDLEINSPECT );
	}

private:
	float m_nextCustomize;
};
GN_WEAPON( weapon_shotgun, CWeaponShotgun_, DT_WeaponShotgun_ )
BEGIN_DATADESC( CWeaponShotgun_ )
	DEFINE_FIELD( m_nextCustomize, FIELD_TIME ),
END_DATADESC()
