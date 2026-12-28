// The Gauss pistol and its sniper case: gausspistol.cpp of the original.
#include "cbase.h"
#include "in_buttons.h"
#include "ipredictionsystem.h"
#include "items.h"
#include "player.h"
#include "soundent.h"
#include "Sprite.h"
#include "te_effect_dispatch.h"
#include "gunman/native/gn_native.h"
#include "gn_level.h"
#include "gn_gauss.h"
#include "gn_explosive.h"
#include "gn_weapon.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static const char SHOT_SPRITE[] = "sprites/gausswomp.vmt";

void GN_PrecacheGauss()
{
	static const char *const models[] = { "sprites/gausswomp.vmt", "sprites/gausspark.vmt", "sprites/gausspuff.vmt",
		"sprites/muzzleflash1.vmt", "sprites/muzzleflash2.vmt", "sprites/muzzleflash3.vmt",	// minigun, shotgun, pistol: MuzzleFlash in gn_effects.cpp
		"native/gaussbeam2.vmt", "native/muzzleflash3.vmt", "native/gaussbeam1.vmt" };
	static const char *const sounds[] = { "weapons/gauss_charge.wav", "weapons/gauss_fire1.wav", "weapons/gauss_fire2.wav", "weapons/gauss_fire3.wav",
		"weapons/gauss_fire4.wav", "weapons/gauss_spritesmall.wav", "weapons/gauss_spritebig.wav", "weapons/357_cock1.wav",
		"weapons/gsnipe_zoom.wav", "weapons/sniperzoom.wav", "weapons/sniperunzoom.wav", "common/null.wav" };
	for ( int i = 0; i < ARRAYSIZE( models ); i++ )
		CBaseEntity::PrecacheModel( models[i] );
	for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
		CBaseEntity::PrecacheSound( sounds[i] );
	for ( int i = 1; i <= 6; i++ )								// for GN_DoSpark
		CBaseEntity::PrecacheSound( UTIL_VarArgs( "buttons/spark%d.wav", i ) );
	engine->PrecacheDecal( "decals/gunman/pulse2" );
	engine->PrecacheDecal( "decals/gunman/shot5" );
	engine->PrecacheDecal( "decals/gunman/charge" );
}

Vector GN_Spread( const Vector &dir, const Vector &right, const Vector &up, float cone )
{
	float x, y;
	do													// get circular gaussian spread
	{
		x = random->RandomFloat( -0.5f, 0.5f ) + random->RandomFloat( -0.5f, 0.5f );
		y = random->RandomFloat( -0.5f, 0.5f ) + random->RandomFloat( -0.5f, 0.5f );
	}
	while ( x * x + y * y > 1 );
	return dir + right * ( x * cone ) + up * ( y * cone );
}

static int HitFlags( const trace_t &tr )
{
	CBaseEntity *hit = tr.m_pEnt;
	if ( !hit || tr.fraction == 1 || !hit->IsBSPModel() )
		return 0;
	return GN_HIT_BRUSH | ( hit->GetRenderMode() == kRenderNormal && !( tr.surface.flags & SURF_SKY ) ? GN_HIT_DECAL : 0 );
}

static void Show( GnEffect effect, const trace_t &tr, CBaseEntity *entity = NULL, int gun = 0 )
{
	CEffectData data;
	data.m_nColor = effect;
	data.m_vOrigin = tr.endpos;
	data.m_vNormal = tr.plane.normal;
	data.m_fFlags = HitFlags( tr );
	data.m_nEntIndex = entity ? entity->entindex() : 0;
	data.m_nAttachmentIndex = gun;
	data.m_nDamageType = tr.m_pEnt ? tr.m_pEnt->entindex() : 0;		// what was hit, for the mark on it
	CDisablePredictionFiltering all;						// nothing is predicted here, so the player needs the effect as well
	DispatchEffect( "GnGauss", data );
}

void GN_ShowHit( GnEffect effect, const trace_t &tr, int what ) { Show( effect, tr, NULL, what ); }
void GN_ShowSingleShot( CBaseEntity *shooter, int gun, const trace_t &tr ) { Show( GN_SINGLESHOT, tr, shooter, gun ); }

void GN_ShowTrail( CBaseEntity *entity, int trail )
{
	CEffectData data;
	data.m_nColor = GN_TRAIL;
	data.m_nHitBox = trail;
	data.m_nEntIndex = entity->entindex();
	data.m_vOrigin = entity->GetAbsOrigin();
	CBroadcastRecipientFilter all;
	CDisablePredictionFiltering send;						// or the player who fires does not get it
	te->DispatchEffect( all, 0, data.m_vOrigin, "GnGauss", data );
}

void GN_ShowScorch( const trace_t &tr, bool crater )
{
	if ( HitFlags( tr ) & GN_HIT_DECAL )
		Show( crater ? GN_CRATER : GN_SCORCH, tr );
}

// EV_RapidImpact and EV_ChargedImpact look for the wall from ten units before the shot
static void ShowImpact( CBaseEntity *shot, GnEffect effect, const Vector &forward )
{
	const Vector from = shot->GetAbsOrigin() - forward * 10;
	trace_t tr;
	UTIL_TraceLine( from, from + forward * 2048, MASK_SHOT, shot, COLLISION_GROUP_NONE, &tr );
	Show( effect, tr );
	GN_Sound( shot, CHAN_WEAPON, effect == GN_RAPIDIMPACT ? "weapons/gauss_spritesmall.wav" : "weapons/gauss_spritebig.wav", 1, 0.8f, 85 + random->RandomInt( 0, 31 ) );
}

//-----------------------------------------------------------------------------
// The shots that fly: CFastShot and CBoltShot
//-----------------------------------------------------------------------------
class CGnShot : public CSprite
{
	DECLARE_CLASS( CGnShot, CSprite );
	DECLARE_DATADESC();
public:
	void Launch( CBaseEntity *owner, const Vector &from, const QAngle &angles, const Vector &velocity, float scale )
	{
		SetModelName( AllocPooledString( SHOT_SPRITE ) );
		BaseClass::Spawn();
		SetAbsAngles( angles );								// flies as it was aimed; the sprite faces the viewer all the same
		SetTransparency( kRenderTransAdd, 255, 255, 255, 255, kRenderFxNone );
		SetScale( scale );
		SetMoveType( MOVETYPE_FLY );
		SetSolid( SOLID_BBOX );
		SetCollisionGroup( COLLISION_GROUP_PROJECTILE );
		const float size = scale == 1 ? 4 : 0;
		UTIL_SetSize( this, Vector( -size, -size, -size ), Vector( size, size, size ) );
		CollisionProp()->SetSurroundingBoundsType( USE_OBB_COLLISION_BOUNDS );
		SetOwnerEntity( owner );
		SetAbsOrigin( from );
		SetAbsVelocity( velocity );
		AngleVectors( angles, &m_forward );
		m_bolt = scale == 1;
		if ( m_bolt )
			SetClassname( "gauss_bolt" );
		CReliableBroadcastRecipientFilter filter;
		const int trail = modelinfo->GetModelIndex( m_bolt ? "native/gaussbeam2.vmt" : "native/muzzleflash3.vmt" );
		const float life = m_bolt ? 0.4f : 0.2f, width = m_bolt ? 10 : 4;	// the original draws its beams that wide to either side
		te->BeamFollow( filter, 0, entindex(), trail, 0, life, width, width, life, 255, 255, 255, 255 );
		SetThink( &CGnShot::Fly );
		SetNextThink( gpGlobals->curtime + 0.1f );
		// The original's engine moves everything after it has run the player's keys (SV_Physics), so what he fires has left his eyes before it
		// is first seen. Source has already chosen what moves in this tick.
		if ( owner && owner->IsPlayer() )
			PhysicsSimulate();
	}
	void Fly()
	{
		SetNextThink( gpGlobals->curtime + 0.1f );
		if ( m_flFrame++ >= ( m_bolt ? 7 : Frames() ) )
			m_flFrame = 0;
		if ( m_bolt )										// ThrowSparks
		{
			trace_t tr;
			UTIL_ClearTrace( tr );
			tr.endpos = GetAbsOrigin();
			tr.plane.normal = m_forward;
			Show( GN_BOLTSPARKS, tr );
		}
	}
	virtual unsigned int PhysicsSolidMaskForEntity() const { return BaseClass::PhysicsSolidMaskForEntity() | GN_FlyingMask( this ); }
	virtual bool ShouldCollide( int group, int mask ) const { return !GN_WalkedThrough( this, group ) && BaseClass::ShouldCollide( group, mask ); }
	virtual void Touch( CBaseEntity *other )
	{
		CBaseEntity *owner = GetOwnerEntity();
		if ( other->IsSolidFlagSet( FSOLID_TRIGGER | FSOLID_VOLUME_CONTENTS ) || m_done )
			return;
		if ( m_bolt && ( other == owner || ( owner && owner == other->GetOwnerEntity() ) ) )
			return;
		m_done = true;
		Vector dir = GetAbsVelocity();
		VectorNormalize( dir );
		CBaseEntity *attacker = owner ? owner : this;
		if ( other->m_takedamage != DAMAGE_NO )
		{
			trace_t tr;
			tr = GetTouchTrace();
			if ( !m_bolt || tr.m_pEnt != other || tr.hitgroup == HITGROUP_GENERIC )		// a box says nothing about the part of the body
			{
				trace_t part;
				UTIL_TraceLine( GetAbsOrigin() - dir * 16, GetAbsOrigin() + dir * 64, MASK_SHOT, this, COLLISION_GROUP_NONE, &part );
				if ( part.m_pEnt == other )
					tr = part;
			}
			CTakeDamageInfo info( this, attacker, m_bolt ? GN_Skill( "sk_gaussslow_d" ) : m_damage, DMG_BULLET | DMG_NEVERGIB );
			CalculateBulletDamageForce( &info, 0, dir, tr.endpos );
			ClearMultiDamage();
			other->DispatchTraceAttack( info, dir, &tr );
			ApplyMultiDamage();
			if ( !m_bolt && other->IsPlayer() )
				GN_Sound( other, CHAN_VOICE, "weapons/gauss_fire3.wav", 0.35f, 0.8f, 70 );
		}
		else if ( m_bolt )
		{
			const float damage = GN_Skill( "sk_gaussslow_d" ) * 0.87f;
			GN_RadiusDamage( CTakeDamageInfo( this, attacker, damage, DMG_BLAST | DMG_NEVERGIB ), GetAbsOrigin(), damage * 2.5f );
		}
		SetAbsVelocity( vec3_origin );
		ShowImpact( this, m_bolt ? GN_BOLTIMPACT : GN_RAPIDIMPACT, m_forward );
		CSoundEnt::InsertSound( SOUND_COMBAT, GetAbsOrigin(), m_bolt ? 1000 : 600, m_bolt ? 2.0f : 0.1f, attacker );
		SetTouch( NULL );
		AddSolidFlags( FSOLID_NOT_SOLID );
		AddEffects( EF_NODRAW );
		SetThink( &CBaseEntity::SUB_Remove );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	float m_damage;

private:
	Vector m_forward;
	bool m_bolt, m_done;
};
LINK_ENTITY_TO_CLASS( gauss_charged, CGnShot );
LINK_ENTITY_TO_CLASS( gauss_bolt, CGnShot );
BEGIN_DATADESC( CGnShot )
	DEFINE_FIELD( m_damage, FIELD_FLOAT ),
	DEFINE_FIELD( m_forward, FIELD_VECTOR ),
	DEFINE_FIELD( m_bolt, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_done, FIELD_BOOLEAN ),
	DEFINE_FUNCTION( Fly ),
END_DATADESC()

void GN_FastShot( CBaseEntity *owner, const Vector &from, const QAngle &angles, float damage, const QAngle *turned )	// turned: how the shot itself stands, if not as it flies
{
	Vector forward, right, up;
	AngleVectors( angles, &forward, &right, &up );
	CGnShot *shot = CREATE_ENTITY( CGnShot, "gauss_charged" );
	shot->m_damage = damage;
	shot->Launch( owner, from + right * 5, turned ? *turned : angles, GN_Spread( forward, right, up, 0.06105f ) * 2000, 0.25f );		// VECTOR_CONE_7DEGREES
}

void GN_BoltShot( CBaseEntity *owner, const Vector &from, const QAngle &angles )
{
	Vector forward, right;
	AngleVectors( angles, &forward, &right, NULL );
	CGnShot *shot = CREATE_ENTITY( CGnShot, "gauss_charged" );
	shot->Launch( owner, from + right * 5, angles, forward * 1450, 1 );
}

//-----------------------------------------------------------------------------
// entity_null: CNullEnt, the beam of a sniper shot. It stands still and fades in ten steps.
//-----------------------------------------------------------------------------
class CGnSniperBeam : public CPointEntity
{
	DECLARE_CLASS( CGnSniperBeam, CPointEntity );
public:
	virtual int ObjectCaps() { return FCAP_DONT_SAVE; }
	virtual void Think()
	{
		if ( m_light < 5 )									// RemoveThink. SetThink would do nothing beside a Think of our own
		{
			UTIL_Remove( this );
			return;
		}
		CReliableBroadcastRecipientFilter filter;
		const float width = m_charged ? 1.6f : 0.8f;		// the original draws its beams that wide to either side
		te->BeamPoints( filter, 0, &GetAbsOrigin(), &m_end, modelinfo->GetModelIndex( "native/gaussbeam1.vmt" ), 0, 0, 0, 0.1f, width, width, 0, 0,
			255, 255, 255, m_light, 0 );
		m_light -= 10;
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	Vector m_end;
	bool m_charged;
	int m_light;
};
LINK_ENTITY_TO_CLASS( entity_null, CGnSniperBeam );

//-----------------------------------------------------------------------------
// The weapon
//-----------------------------------------------------------------------------
class CWeaponGaussPistol : public CGnWeapon
{
	DECLARE_CLASS( CWeaponGaussPistol, CGnWeapon );
	DECLARE_SERVERCLASS();
	DECLARE_DATADESC();
public:
	enum { IDLE, IDLERESTLESS, SINGLESHOT, RAPIDFIRE, CHARGEFIRE, DRAW, HOLSTER, SNIPERIDLE, SNIPERIDLERESTLESS, SNIPERIDLEFIDGET, SNIPERSHOOT, SNIPERDRAW, SNIPERHOLSTER };
	enum { SINGLE = 1, BOLT, RAPID, SNIPER };				// the fire types of the original's menu

	virtual int Id() const { return 30; }					// WEAPON_GAUSSPISTOL
	virtual void Customize( int option, int value )
	{
		if ( option == 1 && value >= SINGLE && value <= SNIPER && ( value != SNIPER || Player()->Weapon_OwnsThisType( "cust_2GaussPistolSniper" ) ) )
			m_setting[0] = value;
	}
	virtual void Precache()
	{
		BaseClass::Precache();
		GN_PrecacheGauss();
		PrecacheSound( "items/9mmclip1.wav" );
		PrecacheModel( "models/guassammo.mdl" );
	}
	virtual bool Deploy() { return Raise( m_body ? SNIPERDRAW : DRAW ); }
	virtual bool Holster( CBaseCombatWeapon *next )
	{
		if ( Player() )
			Cancel( 2 );
		return BaseClass::Holster( next );
	}
	virtual void SecondaryAttack()
	{
		if ( Setting( 1 ) == SNIPER )
			Cancel( 2 );
	}
	virtual void PrimaryAttack()
	{
		if ( ( Setting( 1 ) == SNIPER ) != ( m_body != 0 ) )	// the sniper case has to come on or off first
			return WeaponIdle();
		if ( Setting( 1 ) == SNIPER )
			return ChargeSniper();
		CBasePlayer *player = ToBasePlayer( GetOwner() );
		CSoundEnt::InsertSound( SOUND_COMBAT, GetAbsOrigin(), 600, 0.3f, player );
		const int ammo = player->GetAmmoCount( m_iPrimaryAmmoType );
		const QAngle aim = player->EyeAngles() + player->m_Local.m_vecPunchAngle;
		const Vector from = player->Weapon_ShootPosition();

		if ( Setting( 1 ) == RAPID )							// FireRapid
		{
			// sic: the original asks for less than nothing, so its ammunition goes to -1. Source cannot count that.
			if ( ammo <= 0 )
				return Empty();
			player->RemoveAmmo( 1, m_iPrimaryAmmoType );
			m_flNextPrimaryAttack = gpGlobals->curtime + 0.1f;
			m_flTimeWeaponIdle = gpGlobals->curtime + 1;
			GN_Autoaim( player, 0.0871557427f );
			GN_FastShot( player, from, aim, GN_Skill( "sk_gaussfast_d" ) );
			player->SetAnimation( PLAYER_ATTACK1 );
			Anim( RAPIDFIRE );
			GN_Sound( player, CHAN_WEAPON, "weapons/gauss_fire1.wav" );
			return;
		}
		if ( Setting( 1 ) == BOLT )							// FireBolt
		{
			if ( ammo < 10 )
				return Empty();
			Anim( CHARGEFIRE );
			m_flNextPrimaryAttack = gpGlobals->curtime + 1.5f;
			m_flTimeWeaponIdle = gpGlobals->curtime + 2;
			GN_BoltShot( player, from, player->EyeAngles() + player->m_Local.m_vecPunchAngle );
			player->RemoveAmmo( 10, m_iPrimaryAmmoType );
			player->m_Local.m_vecPunchAngle.SetX( player->m_Local.m_vecPunchAngle->x - 10 );
			player->SetAnimation( PLAYER_ATTACK1 );
			GN_Sound( player, CHAN_WEAPON, "weapons/gauss_fire2.wav" );
			GN_Sound( player, CHAN_ITEM, "weapons/gauss_charge.wav" );
			return;
		}
		if ( ammo < 1 )
			return Empty();
		player->RemoveAmmo( 1, m_iPrimaryAmmoType );

		Vector forward;										// FireSingle, GaussShot
		AngleVectors( aim, &forward );
		trace_t tr;
		UTIL_TraceLine( from, from + forward * 8192, MASK_SHOT, player, COLLISION_GROUP_NONE, &tr );
		Anim( SINGLESHOT );
		GN_Sound( player, CHAN_WEAPON, "weapons/gauss_fire4.wav", 1, 0.8f, 85 + random->RandomInt( 0, 31 ) );
		if ( !tr.allsolid && tr.m_pEnt )
		{
			GN_ShowSingleShot( player, 0, tr );
			if ( tr.m_pEnt->m_takedamage != DAMAGE_NO )
			{
				CTakeDamageInfo info( player, player, GN_Skill( "sk_gaussshot_d" ), DMG_ENERGYBEAM );
				CalculateBulletDamageForce( &info, 0, forward, tr.endpos );
				ClearMultiDamage();
				tr.m_pEnt->DispatchTraceAttack( info, forward, &tr );
				ApplyMultiDamage();
			}
		}
		player->SetAnimation( PLAYER_ATTACK1 );
		m_flTimeWeaponIdle = gpGlobals->curtime + 1;
		float next = 0.15f;
		if ( ++m_shots >= 3 )								// three shots, then a pause
		{
			m_shots = 0;
			next = 0.45f;
		}
		player->SetNextAttack( gpGlobals->curtime + next );
		player->m_Local.m_vecPunchAngle.SetX( player->m_Local.m_vecPunchAngle->x - 1 );
	}
	virtual void WeaponIdle()
	{
		GN_Autoaim( Player(), 0.0871557427f );				// AUTOAIM_5DEGREES. It moves the sight, not the shots
		if ( m_aims )
			FireSniper();
		m_aims = false;
		m_startAim = 0;
		m_emptySound = true;
		m_shots = 0;
		const bool sniper = Setting( 1 ) == SNIPER;
		if ( sniper != ( m_body != 0 ) )
			return ChangeCase( sniper );
		if ( m_flTimeWeaponIdle > gpGlobals->curtime )
			return;
		const bool usual = random->RandomInt( 0, 99 ) < 96, restless = usual && random->RandomInt( 0, 99 ) >= 75;
		if ( sniper )
			Anim( !usual ? SNIPERIDLEFIDGET : restless ? SNIPERIDLERESTLESS : SNIPERIDLE );
		else
			Anim( restless ? IDLERESTLESS : IDLE );
		m_flTimeWeaponIdle = gpGlobals->curtime + ( usual ? random->RandomFloat( 3, 10 ) : 3 );
	}

private:
	void Cancel( float wait )
	{
		CBasePlayer *player = Player();
		m_aims = m_charged = false;
		m_startAim = 0;
		player->SetNextAttack( gpGlobals->curtime + wait );
		GN_ShowZoom( player, 0 );
		GN_Sound( player, CHAN_WEAPON, "common/null.wav" );
	}
	void ChangeCase( bool on )								// the pistol goes down, and comes up with the case on or off
	{
		const float now = gpGlobals->curtime;
		Player()->SetNextAttack( now + ( on ? 1 : 2 ) );
		m_flTimeWeaponIdle = now + ( on ? 2 : 1.5f );
		if ( !m_change )
		{
			Anim( on ? HOLSTER : SNIPERHOLSTER );
			m_change = now + 0.25f;
		}
		else if ( now > m_change )
		{
			m_change = 0;
			m_body = on;
			Anim( on ? SNIPERDRAW : DRAW );
			m_flTimeWeaponIdle = now + ( on ? 0 : 0.25f );
			Player()->SetNextAttack( now + 1 );
		}
	}
	void ChargeSniper()										// while the attack button is held
	{
		CBasePlayer *player = Player();
		const float now = gpGlobals->curtime;
		if ( player->GetAmmoCount( m_iPrimaryAmmoType ) < 20 )
			return Empty();
		m_aims = true;
		if ( !m_startAim )
		{
			m_startAim = now;
			GN_Sound( player, CHAN_WEAPON, "weapons/gsnipe_zoom.wav" );
			GN_ShowZoom( player, 1 );
		}
		player->SetNextAttack( now + 0.01f );
		if ( player->m_nButtons & IN_JUMP )
			Cancel( 3 );
		else if ( now - m_startAim > 0.5f )
			m_charged = true;
	}
	void FireSniper()
	{
		CBasePlayer *player = Player();
		const float now = gpGlobals->curtime;
		Vector forward, right, up;
		AngleVectors( player->EyeAngles() + player->m_Local.m_vecPunchAngle, &forward, &right, &up );
		const Vector from = player->Weapon_ShootPosition();
		Anim( SNIPERSHOOT );
		player->SetAnimation( PLAYER_ATTACK1 );
		GN_ShowZoom( player, m_charged ? 3 : 0 );
		player->RemoveAmmo( m_charged ? 20 : 8, m_iPrimaryAmmoType );
		GN_Sound( player, CHAN_WEAPON, m_charged ? "weapons/sniperzoom.wav" : "weapons/sniperunzoom.wav" );
		player->SetNextAttack( now + ( m_charged ? 0.8f : 0.65f ) );
		const float damage = m_charged ? MIN( ( now - m_startAim ) * 100, 133.0f ) : 40;

		trace_t tr;
		UTIL_TraceLine( from, from + forward * 8192, MASK_SHOT, player, COLLISION_GROUP_NONE, &tr );
		CBaseEntity *hit = tr.m_pEnt;
		if ( tr.allsolid || !hit )
			return;											// sic: then it stays charged
		CSoundEnt::InsertSound( SOUND_COMBAT, tr.endpos, 600, 0.4f, player );
		if ( hit->m_takedamage != DAMAGE_NO )
		{
			CTakeDamageInfo info( player, player, damage, DMG_BULLET | DMG_NEVERGIB );
			CalculateBulletDamageForce( &info, 0, forward, tr.endpos );
			ClearMultiDamage();
			hit->DispatchTraceAttack( info, forward, &tr );
			ApplyMultiDamage();
		}
		const Vector muzzle = from + right + forward * 11 - up;
		CEffectData data;
		data.m_nColor = GN_SNIPERSHOT;
		data.m_vOrigin = tr.endpos;
		data.m_vStart = muzzle;
		data.m_vNormal = tr.plane.normal;
		data.m_nHitBox = m_charged;
		data.m_fFlags = HitFlags( tr );
		data.m_nDamageType = hit->entindex();
		CDisablePredictionFiltering all;
		DispatchEffect( "GnGauss", data );

		CGnSniperBeam *beam = CREATE_ENTITY( CGnSniperBeam, "entity_null" );
		beam->SetAbsOrigin( muzzle );
		beam->m_end = tr.endpos;
		beam->m_charged = m_charged;
		beam->m_light = 90;
		beam->SetNextThink( now + 0.2f );
		m_charged = false;
	}
	int m_shots;
	bool m_aims, m_charged;
	float m_startAim, m_change;
};
LINK_ENTITY_TO_CLASS( weapon_gausspistol, CWeaponGaussPistol );
IMPLEMENT_SERVERCLASS_ST( CWeaponGaussPistol, DT_WeaponGaussPistol )
END_SEND_TABLE()
BEGIN_DATADESC( CWeaponGaussPistol )
	DEFINE_FIELD( m_shots, FIELD_INTEGER ),
	DEFINE_FIELD( m_aims, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_charged, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_startAim, FIELD_TIME ),
	DEFINE_FIELD( m_change, FIELD_TIME ),
END_DATADESC()

class CGnSniperCase : public CGnFound						// CCust2GaussPistolSniper
{
	DECLARE_CLASS( CGnSniperCase, CGnFound );
	DECLARE_SERVERCLASS();
public:
	virtual int Id() const { return 18; }					// WEAPON_CUST_SNIPER
	virtual void Spawn()
	{
		SetClassname( "cust_2GaussPistolSniper" );
		BaseClass::Spawn();
	}
};
GN_WEAPON( cust_2GaussPistolSniper, CGnSniperCase, DT_GnSniperCase )
LINK_ENTITY_TO_CLASS( customization_sniper, CGnSniperCase );
