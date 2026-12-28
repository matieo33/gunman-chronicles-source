// The chemical gun and what it mixes: spchemicalgun.cpp and grenade_chem.cpp of the original, and EV_ChemicalSpray of its client.
// "sic" marks what looks like a mistake and is what the original does.
#include "cbase.h"
#include "player.h"
#include "soundent.h"
#include "gn_level.h"
#include "gn_gauss.h"
#include "gn_explosive.h"
#include "gn_weapon.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

enum { ACID = 1, BASE, ACID_AND_BASE, FAR_APART, NEUTRAL };		// ChemicalMixture.explosion: what it does
enum { STICKY = 6, BOUNCY, SPLATTER };							// ChemicalMixture.chemical_type: how it lands

struct GnMixture												// chemicalmixture_t
{
	DECLARE_SIMPLE_DATADESC();
	int acid, base, neutral, viscosity, volatility, explosion, type;
	float stability;

	bool IsEmpty() const { return !acid && !base && !neutral; }
	bool IsSingle() const { return ( !acid && !base ) || ( !acid && !neutral ) || ( !base && !neutral ); }
	void CalcViscosity();
	void CalcVolatility( int speed );
	void CalcStability();
	void CalcExplosion();
};
BEGIN_SIMPLE_DATADESC( GnMixture )
	DEFINE_FIELD( acid, FIELD_INTEGER ),
	DEFINE_FIELD( base, FIELD_INTEGER ),
	DEFINE_FIELD( neutral, FIELD_INTEGER ),
	DEFINE_FIELD( viscosity, FIELD_INTEGER ),
	DEFINE_FIELD( volatility, FIELD_INTEGER ),
	DEFINE_FIELD( explosion, FIELD_INTEGER ),
	DEFINE_FIELD( type, FIELD_INTEGER ),
	DEFINE_FIELD( stability, FIELD_FLOAT ),
END_DATADESC()

void GnMixture::CalcViscosity()
{
	if ( IsEmpty() )
	{
		viscosity = 0;
		type = BOUNCY;
		return;
	}
	viscosity = IsSingle() || !acid || !base ? 100 : 69 - abs( acid - base ) * 13;
	if ( !IsSingle() )
		viscosity -= neutral * 13;
	type = IsSingle() || viscosity > 70 ? SPLATTER : viscosity < 45 ? BOUNCY : STICKY;
}

void GnMixture::CalcVolatility( int speed )
{
	volatility = 0;
	if ( IsEmpty() )
		return;
	if ( IsSingle() )
		volatility = ( neutral + acid + base ) * 23;
	if ( acid && base )
	{
		volatility = ( acid + base ) * 10;
		if ( acid == base )
			volatility = volatility * 1.5;
		volatility = ( volatility - neutral * 2 ) * 1.15;
		return;
	}
	if ( acid && neutral )
		volatility = acid * 25 - neutral * 2;
	if ( base && neutral )
		volatility = base * 25 - neutral * 2;
	if ( viscosity < 69 )
		volatility += speed / 25;
	if ( volatility < 10 )
		volatility = 25;
	volatility = volatility * 1.1;
}

void GnMixture::CalcStability()
{
	stability = ( acid && base ? abs( acid - base ) * 10 : 55 ) + neutral * 20;
	if ( stability < 3 )
		stability = 3;
}

void GnMixture::CalcExplosion()
{
	if ( IsEmpty() )
		return;
	if ( acid && base )
		explosion = abs( acid - base ) == 3 ? FAR_APART : ACID_AND_BASE;
	else if ( !acid && !base )
		explosion = NEUTRAL;
	else if ( acid )
		explosion = neutral > acid ? NEUTRAL : ACID;
	else
		explosion = !neutral || neutral > base ? BASE : ACID;	// sic
}

//-----------------------------------------------------------------------------
// chem_grenade: CChemGrenade, a blob
//-----------------------------------------------------------------------------
class CGnBlob : public CGnExplosive
{
	DECLARE_CLASS( CGnBlob, CGnExplosive );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		static const char *const models[] = { "models/tubeball.mdl", "sprites/greensplash.vmt", "sprites/redsplash.vmt", "sprites/orangesplash.vmt",
			"sprites/yellowsplash.vmt", "sprites/smokepuff.vmt", "sprites/blood.vmt", "sprites/bloodspray.vmt" };
		static const char *const sounds[] = { "weapons/fizzy1.wav", "weapons/sprog1.wav", "weapons/sprog2.wav", "weapons/cgbounce.wav" };
		for ( int i = 0; i < ARRAYSIZE( models ); i++ )
			PrecacheModel( models[i] );
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( sounds[i] );
		engine->PrecacheDecal( "decals/gunman/cg_red" );
		engine->PrecacheDecal( "decals/gunman/cg_grn" );
		engine->PrecacheDecal( "decals/gunman/cg_yel" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/tubeball.mdl" );
		SetSolid( SOLID_BBOX );
		SetMoveType( MOVETYPE_FLYGRAVITY, MOVECOLLIDE_FLY_CUSTOM );	// MOVETYPE_BOUNCE
		SetCollisionGroup( COLLISION_GROUP_PROJECTILE );
		UTIL_SetSize( this, vec3_origin, vec3_origin );
		SetGravity( 0.5f );
		m_slip = 0;
		m_takedamage = DAMAGE_NO;
	}
	void Launch( const Vector &velocity, const GnMixture &mixture )
	{
		QAngle angles;
		VectorAngles( velocity, angles );
		SetAbsAngles( angles );
		SetAbsVelocity( velocity );
		SetLocalAngularVelocity( QAngle( random->RandomFloat( 100, 500 ), 0, 0 ) );
		m_mixture = mixture;
		SetDamage( mixture.volatility );
		m_nSkin = mixture.explosion == ACID ? 0 : mixture.explosion == BASE ? 3 : mixture.explosion == NEUTRAL ? 1 : 2;
		if ( mixture.type == SPLATTER )
		{
			SetTouch( &CGnBlob::HitSplatter );
			SetThink( &CGnBlob::Trail );
			SetNextThink( gpGlobals->curtime + 0.2f );
			return;
		}
		const float time = mixture.type == BOUNCY ? (int)( mixture.stability / 10 ) : mixture.stability / 10;
		m_time = gpGlobals->curtime + time;
		if ( mixture.type == BOUNCY )
			SetTouch( &CGnBlob::HitBouncy );
		else
			SetTouch( &CGnBlob::HitSticky );
		SetThink( &CGnBlob::Tick );
		SetNextThink( gpGlobals->curtime + ( time < 0.1f ? 0 : 0.1f ) );
		if ( time < 0.1f )
			SetAbsVelocity( vec3_origin );
	}
	void HitSplatter( CBaseEntity *other );
	void HitSticky( CBaseEntity *other );
	void HitBouncy( CBaseEntity *other );
	void Trail();
	void Tick();
	void Fume();

protected:
	virtual float BlastScale() { return MAX( (int)( GetDamage() / 2 ), 20 ) / 3 * 0.1f; }

private:
	bool Explodes() const { return m_mixture.explosion == ACID_AND_BASE || m_mixture.explosion == FAR_APART; }
	bool Passes( CBaseEntity *other )							// a trigger, or the sky
	{
		if ( other->IsSolidFlagSet( FSOLID_TRIGGER | FSOLID_VOLUME_CONTENTS ) && other->IsSolidFlagSet( FSOLID_NOT_SOLID ) )
			return true;
		if ( GN_Contents( GetAbsOrigin() ) != -6 )
			return false;
		UTIL_Remove( this );
		return true;
	}
	void Spray();
	void Splash( const char *sprite );
	void Splatter();
	void GoOff();
	void Mark( const trace_t &tr ) { GN_ShowHit( m_mixture.explosion == BASE ? GN_CHEMRED : m_mixture.explosion == ACID ? GN_CHEMGREEN : GN_CHEMYELLOW, tr ); }

	GnMixture m_mixture;
	bool m_noSpray, m_rests;
	float m_until;
};
LINK_ENTITY_TO_CLASS( chem_grenade, CGnBlob );
BEGIN_DATADESC( CGnBlob )
	DEFINE_EMBEDDED( m_mixture ),
	DEFINE_FIELD( m_noSpray, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_rests, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_until, FIELD_TIME ),
	DEFINE_ENTITYFUNC( HitSplatter ),
	DEFINE_ENTITYFUNC( HitSticky ),
	DEFINE_ENTITYFUNC( HitBouncy ),
	DEFINE_FUNCTION( Trail ),
	DEFINE_FUNCTION( Tick ),
	DEFINE_FUNCTION( Fume ),
END_DATADESC()

void CGnBlob::Spray()											// EV_ChemicalSpray
{
	static const char *const sprites[] = { "sprites/greensplash.vmt", "sprites/yellowsplash.vmt", "sprites/orangesplash.vmt", "sprites/redsplash.vmt" };
	trace_t tr;
	UTIL_TraceLine( GetAbsOrigin(), GetAbsVelocity() * 10, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );	// sic: to there from the middle of the map
	if ( !tr.allsolid )
		GN_ShowSpray( GetAbsOrigin(), tr.plane.normal, sprites[m_nSkin & 3], 10, 50, 1 );
}

void CGnBlob::Trail()											// ChemicalTrail, DangerSoundThink
{
	Spray();
	if ( !IsInWorld() )
	{
		UTIL_Remove( this );
		return;
	}
	CSoundEnt::InsertSound( SOUND_DANGER, GetAbsOrigin() + GetAbsVelocity() * 0.5f, GetAbsVelocity().Length(), 0.2f, this );
	SetNextThink( gpGlobals->curtime + 0.2f );
	if ( GetWaterLevel() )
		SetAbsVelocity( GetAbsVelocity() * 0.5f );
}

void CGnBlob::Tick()											// TimedChemicalThink
{
	if ( !IsInWorld() )
	{
		UTIL_Remove( this );
		return;
	}
	if ( !m_noSpray )
		Spray();
	StudioFrameAdvance();
	SetNextThink( gpGlobals->curtime + 0.1f );
	if ( m_time - 1 < gpGlobals->curtime )
		CSoundEnt::InsertSound( SOUND_DANGER, GetAbsOrigin() + GetAbsVelocity() * ( m_time - gpGlobals->curtime ), 400, 0.1f, this );
	if ( m_time <= gpGlobals->curtime )
		return GoOff();
	if ( GetWaterLevel() )
	{
		SetAbsVelocity( GetAbsVelocity() * 0.5f );
		SetPlaybackRate( 0.2f );
	}
}

void CGnBlob::HitSplatter( CBaseEntity *other )
{
	if ( !Passes( other ) )
		Splatter();
}

void CGnBlob::HitSticky( CBaseEntity *other )
{
	if ( Passes( other ) )
		return;
	trace_t tr;
	UTIL_TraceLine( GetAbsOrigin(), GetAbsOrigin() + GetAbsVelocity() * 32, MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
	m_noSpray = true;
	GN_ShowHit( m_mixture.explosion == ACID ? GN_CHEMGREEN : m_mixture.explosion == NEUTRAL ? GN_CHEMYELLOW : GN_CHEMRED, tr );
	GN_Sound( this, CHAN_VOICE, "weapons/cgbounce.wav", 0.55f );
	QAngle angles;
	VectorAngles( -tr.plane.normal, angles );
	SetAbsAngles( angles );
	SetAbsVelocity( vec3_origin );
	SetLocalAngularVelocity( vec3_angle );
	if ( other->IsWorld() )
		SetMoveType( MOVETYPE_NONE );
	else														// off whatever else it falls
	{
		AddSolidFlags( FSOLID_NOT_SOLID );
		SetMoveType( MOVETYPE_FLYGRAVITY );
	}
	SetNextThink( gpGlobals->curtime );
	if ( Explodes() || m_mixture.explosion == NEUTRAL )
		return;
	SetTouch( NULL );
	m_until = gpGlobals->curtime + 10;
	SetThink( &CGnBlob::Fume );
	SetNextThink( gpGlobals->curtime + 0.1f );
}

void CGnBlob::Fume()											// ChemicalSmokeThink
{
	if ( gpGlobals->curtime > m_until )
	{
		UTIL_Remove( this );
		return;
	}
	GN_ShowSpray( GetAbsOrigin(), Vector( 0, 0, 1 ), "sprites/smokepuff.vmt", 3, 100, 0.5f );
	CBaseEntity *owner = GetOwnerEntity();
	GN_RadiusDamage( CTakeDamageInfo( this, owner ? owner : this, 2, DMG_RADIATION ), GetAbsOrigin(), GetDamage() );
	SetNextThink( gpGlobals->curtime + 0.2f );
}

void CGnBlob::HitBouncy( CBaseEntity *other )
{
	if ( Passes( other ) || other == GetOwnerEntity() )
		return;
	const Vector velocity = GetAbsVelocity();
	m_mixture.stability -= velocity.Length() / 15;
	if ( m_nextHit < gpGlobals->curtime && velocity.Length() > 100 )
	{
		if ( GetOwnerEntity() && other->m_takedamage != DAMAGE_NO )
			other->TakeDamage( CTakeDamageInfo( this, GetOwnerEntity(), 1, DMG_CLUB ) );
		m_nextHit = gpGlobals->curtime + 1;
	}
	if ( m_mixture.stability < 0 || ( !m_rests && Vector( velocity.x, velocity.y, velocity.z * 0.45f ).Length() <= 100 ) )
	{
		CSoundEnt::InsertSound( SOUND_DANGER, GetAbsOrigin(), 200, 0.3f, this );
		m_rests = true;
		return GoOff();
	}
	if ( m_grounded )
		SetAbsVelocity( velocity * 0.8f );
	else
	{
		SetAbsVelocity( velocity / MAX( ( 30 - m_mixture.viscosity ) / 15, 1 ) );	// the thicker, the less it bounces
		GN_Sound( this, CHAN_VOICE, "weapons/cgbounce.wav", 0.55f );
	}
	const float rate = MIN( GetAbsVelocity().Length() / 200, 1.0f );
	SetPlaybackRate( rate < 0.5f ? 0 : rate );
}

void CGnBlob::GoOff()
{
	if ( !Explodes() )
		return Splatter();
	const Vector from = GetAbsOrigin() + Vector( 0, 0, 8 );		// ChemicalExplode
	trace_t tr;
	UTIL_TraceLine( from, from - Vector( 0, 0, 40 ), MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
	SetDamage( m_mixture.volatility );
	Explode( tr );
	if ( m_mixture.explosion == FAR_APART )						// and burns by whichever there is more of
	{
		m_mixture.explosion = m_mixture.base > m_mixture.acid ? BASE : ACID;
		for ( int i = 0; i < 2; i++ )
			GN_ShowBlood( GetAbsOrigin(), m_mixture.explosion == ACID ? GN_BLOOD_GREEN : GN_BLOOD_RED, 16 );
		GN_RadiusDamage( CTakeDamageInfo( this, this, GetDamage(), DMG_GENERIC ), GetAbsOrigin(), 75, m_mixture.explosion );	// sic: by then nobody owns it
	}
	SetThink( &CBaseEntity::SUB_Remove );						// without the smoke
	SetNextThink( gpGlobals->curtime + 1 );
}

void CGnBlob::Splatter()
{
	const Vector at = GetAbsOrigin();
	Vector way = GetAbsVelocity();
	trace_t tr, hit;
	UTIL_TraceLine( at, at + way * 10, MASK_SHOT, this, COLLISION_GROUP_NONE, &hit );
	VectorNormalize( way );
	UTIL_TraceLine( at - way * 32, at + way * 32, MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
	AddSolidFlags( FSOLID_NOT_SOLID );
	AddEffects( EF_NODRAW );
	SetTouch( NULL );

	const int kind = m_mixture.explosion;
	GN_ShowSpray( hit.endpos, hit.plane.normal, kind == ACID ? "sprites/greensplash.vmt" : kind == BASE ? "sprites/redsplash.vmt" : "sprites/yellowsplash.vmt", 25, 100, 2 );
	const Vector spot = tr.fraction != 1 ? tr.endpos + tr.plane.normal * ( GetDamage() - 24 ) * 0.6f : at;	// Pull out of the wall a bit
	const int blood = kind == ACID ? GN_BLOOD_GREEN : kind == BASE ? GN_BLOOD_RED : GN_BLOOD_YELLOW;
	GN_ShowBlood( spot, blood, 16 );
	GN_ShowBlood( spot + Vector( 5, 5, 5 ), blood, 12 );
	GN_ShowBlood( spot + Vector( 9, 9, 9 ), blood, 30 );
	for ( int i = 0; i < 12; i++ )								// splash the walls around
	{
		const Vector dir = g_vecAttackDir + Vector( random->RandomFloat( -2, 2 ), random->RandomFloat( -2, 2 ), random->RandomFloat( -2, 2 ) );
		for ( int far = 20; far <= 40; far += 20 )
		{
			trace_t wall;
			UTIL_TraceLine( tr.endpos, tr.endpos + dir * far, MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &wall );
			if ( wall.fraction != 1 )
				Mark( wall );
		}
	}
	CSoundEnt::InsertSound( SOUND_COMBAT, at, 1024, 3 );
	CBaseEntity *owner = GetOwnerEntity();
	SetOwnerEntity( NULL );										// can't traceline attack owner if this is set
	GN_RadiusDamage( CTakeDamageInfo( this, owner ? owner : this, GetDamage(), DMG_GENERIC ), at, GetDamage() * 2.5f, kind );
	Mark( tr );
	static const char *const sounds[] = { "weapons/fizzy1.wav", "weapons/sprog1.wav", "weapons/sprog2.wav" };
	GN_Sound( this, CHAN_WEAPON, sounds[random->RandomInt( 0, 2 )], 0.25f );
	SetMoveType( MOVETYPE_NONE );
	SetAbsVelocity( vec3_origin );
	SetThink( &CBaseEntity::SUB_Remove );						// a little later, for the sound
	SetNextThink( gpGlobals->curtime + 1 );
}

//-----------------------------------------------------------------------------
// weapon_SPchemicalgun: CSPChemicalGun
void GN_ThrowChemical( CBaseEntity *owner, const Vector &from, const Vector &velocity, int kind, float volatility )
{
	static const struct { int explosion, viscosity, type; float stability; } kinds[] =
	{ { ACID_AND_BASE, 4, BOUNCY, 80 }, { ACID_AND_BASE, 43, BOUNCY, 30 }, { ACID, 100, SPLATTER, 0 }, { ACID_AND_BASE, 69, BOUNCY, 20 } };
	GnMixture mixture;
	Q_memset( &mixture, 0, sizeof( mixture ) );
	mixture.explosion = kinds[kind].explosion;
	mixture.viscosity = kinds[kind].viscosity;
	mixture.type = kinds[kind].type;
	mixture.stability = kinds[kind].stability;
	mixture.volatility = volatility;
	CGnBlob *blob = static_cast<CGnBlob *>( CBaseEntity::Create( "chem_grenade", from, vec3_angle, owner ) );
	if ( !blob )
		return;
	blob->Launch( velocity, mixture );
	blob->SetGravity( 1.5f );
}

//-----------------------------------------------------------------------------
class CWeaponChemicalGun : public CGnWeapon
{
	DECLARE_CLASS( CWeaponChemicalGun, CGnWeapon );
	DECLARE_SERVERCLASS();
	DECLARE_DATADESC();
public:
	enum { DRAW, HOLSTER, IDLE, IDLEFIDGET, CHANGEMIXTURE, SHOOT };
	enum { PRESSURE = 1, ACIDS, BASES, NEUTRALS };

	virtual int Id() const { return 19; }						// WEAPON_SPCHEMICALGUN
	virtual void Spawn()
	{
		SetClassname( "weapon_SPchemicalgun" );
		BaseClass::Spawn();
		m_setting[PRESSURE - 1] = 3;
		m_setting[ACIDS - 1] = 5;
		m_setting[BASES - 1] = 4;
		m_setting[NEUTRALS - 1] = 3;
		m_cone = 0.04362f;										// 5 degrees, until the pressure is set the first time
	}
	virtual void Precache()
	{
		BaseClass::Precache();
		PrecacheSound( "weapons/cg-fire.wav" );
		PrecacheSound( "weapons/empty.wav" );
		PrecacheSound( "weapons/357_cock1.wav" );
		UTIL_PrecacheOther( "chem_grenade" );
	}
	virtual bool Deploy()
	{
		m_nextIdle = gpGlobals->curtime + random->RandomFloat( 2, 5 );
		return Raise( DRAW );
	}
	virtual void SecondaryAttack() {}
	virtual void Customize( int option, int value )
	{
		static const float cones[] = { 0, 0.02618f, 0.06105f, 0.08716f, 0.13053f };
		if ( option >= PRESSURE && option <= NEUTRALS )
			m_setting[option - 1] = value;
		if ( option == PRESSURE )
			m_cone = cones[clamp( value, 1, 5 ) - 1];
		if ( gpGlobals->curtime - m_lastMixture <= 3 )
			return;
		m_lastMixture = gpGlobals->curtime;
		Anim( CHANGEMIXTURE );
		m_nextIdle = gpGlobals->curtime + 4;
	}
	virtual void PrimaryAttack();
	virtual void WeaponIdle()
	{
		m_emptySound = true;
		GN_Autoaim( Player(), 0.0871557427f );
		if ( m_nextIdle > gpGlobals->curtime )
			return;
		Anim( random->RandomInt( 0, 4 ) ? IDLE : IDLEFIDGET );
		m_nextIdle = gpGlobals->curtime + random->RandomFloat( 3, 8 );
	}

private:
	GnMixture m_mixture;
	float m_cone, m_lastMixture, m_nextIdle;
};
GN_WEAPON( weapon_SPchemicalgun, CWeaponChemicalGun, DT_WeaponChemicalGun )
LINK_ENTITY_TO_CLASS( weapon_chemgun, CWeaponChemicalGun );
BEGIN_DATADESC( CWeaponChemicalGun )
	DEFINE_EMBEDDED( m_mixture ),
	DEFINE_FIELD( m_cone, FIELD_FLOAT ),
	DEFINE_FIELD( m_lastMixture, FIELD_TIME ),
	DEFINE_FIELD( m_nextIdle, FIELD_TIME ),
END_DATADESC()

void CWeaponChemicalGun::PrimaryAttack()
{
	CBasePlayer *player = Player();
	const int speed = Setting( PRESSURE ) * 150 + 400, ammo = player->GetAmmoCount( m_iPrimaryAmmoType );
	m_mixture.acid = Setting( ACIDS ) - 1;
	m_mixture.base = Setting( BASES ) - 1;
	m_mixture.neutral = Setting( NEUTRALS ) - 1;
	m_mixture.CalcVolatility( speed );							// sic: with the viscosity of the shot before
	m_mixture.CalcExplosion();
	int cost = m_mixture.volatility > 85 ? 3 : m_mixture.volatility >= 50 ? 2 : 1;
	cost += m_mixture.explosion == ACID_AND_BASE ? 1 : 0;
	cost = m_mixture.IsEmpty() ? 0 : MAX( cost - 1, 1 );
	if ( !ammo || cost > ammo )
	{
		Empty();
		m_flNextPrimaryAttack = gpGlobals->curtime + 0.15f;
		return;
	}
	Anim( SHOOT );
	player->SetAnimation( PLAYER_ATTACK1 );
	GN_Sound( player, CHAN_WEAPON, m_mixture.IsEmpty() ? "weapons/empty.wav" : "weapons/cg-fire.wav", 0.8f );

	Vector forward, right, up;
	AngleVectors( player->EyeAngles() + player->m_Local.m_vecPunchAngle, &forward, &right, &up );
	const Vector dir = m_cone ? GN_Spread( forward, right, up, m_cone ) : forward;
	Vector velocity = player->GetAbsVelocity();
	const float z = velocity.z;
	velocity -= forward * ( Setting( PRESSURE ) * 100 - 100 );	// the gun kicks back with the pressure
	velocity.z = z;
	player->SetAbsVelocity( velocity );

	m_mixture.CalcViscosity();									// LaunchChemical
	m_mixture.CalcVolatility( speed );
	m_mixture.CalcStability();
	m_mixture.CalcExplosion();
	CGnBlob *blob = m_mixture.IsEmpty() ? NULL : static_cast<CGnBlob *>( Create( "chem_grenade", player->Weapon_ShootPosition() + forward * 16, vec3_angle, player ) );
	if ( blob )
		blob->Launch( dir * speed + up * 100, m_mixture );

	player->RemoveAmmo( cost, m_iPrimaryAmmoType );
	m_flNextPrimaryAttack = gpGlobals->curtime + 1;
	m_nextIdle = gpGlobals->curtime + 5;
	player->m_Local.m_vecPunchAngle.SetX( player->m_Local.m_vecPunchAngle->x - 10 );
}
