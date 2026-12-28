// The beam gun, its ball lightning and what flies off it: beamgun.cpp of the original, and EV_BallLightning of its client.
// "sic" marks what looks like a mistake and is what the original does.
#include "cbase.h"
#include "beam_shared.h"
#include "player.h"
#include "gamerules.h"
#include "soundent.h"
#include "Sprite.h"
#include "te_effect_dispatch.h"
#include "gunman/native/gn_native.h"
#include "gn_level.h"
#include "gn_gauss.h"
#include "gn_explosive.h"
#include "gn_monster.h"
#include "gn_weapon.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static CBaseEntity *World() { return GetContainingEntity( INDEXENT( 0 ) ); }

static int Model( const char *name ) { return modelinfo->GetModelIndex( name ); }

static bool OutOfWorld( const Vector &at ) { return fabs( at.x ) > 4096 || fabs( at.y ) > 4096 || fabs( at.z ) > 4096; }

static void Bolt( const Vector &from, const Vector &to, const char *sprite, float life, float width, int red, int green, int blue, int light )	// TE_BEAMPOINTS
{
	CPASFilter near( from );
	te->BeamPoints( near, 0, &from, &to, Model( sprite ), 0, 0, 0, life, width, width, 0, 0.5f, red, green, blue, light, 0 );
}

static void Pop( const Vector &at, Vector way, CBaseEntity *entity, bool ball )		// EV_BallLightning
{
	VectorNormalize( way );
	const Vector from = at - way * 10;
	trace_t tr;
	UTIL_TraceLine( from, from + way * 2048, MASK_SHOT, entity, COLLISION_GROUP_NONE, &tr );
	GN_ShowHit( GN_BALLPOP, tr, ball );
}

static void GlowSprite( CSprite *sprite, const char *model )
{
	const QAngle angles = sprite->GetAbsAngles();				// CSprite::Spawn turns it to yaw 0
	sprite->SetModelName( AllocPooledString( model ) );
	sprite->CSprite::Spawn();
	sprite->SetAbsAngles( angles );
	sprite->SetTransparency( kRenderGlow, 255, 255, 255, 255, kRenderFxNoDissipation );
	sprite->SetScale( 1 );
	sprite->SetMoveType( MOVETYPE_FLY );
	sprite->SetSolid( SOLID_BBOX );
	sprite->SetCollisionGroup( COLLISION_GROUP_PROJECTILE );
	UTIL_SetSize( sprite, vec3_origin, vec3_origin );
	sprite->m_flFrame = 1;
	sprite->m_takedamage = DAMAGE_NO;
}

//-----------------------------------------------------------------------------
// lightning_bug: CLightningBug, looks for enemies around the ball lightning that spat it
//-----------------------------------------------------------------------------
class CGnBug : public CSprite
{
	DECLARE_CLASS( CGnBug, CSprite );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "sprites/ballspark.vmt" );
		PrecacheModel( "sprites/ballpop.vmt" );
		PrecacheModel( "native/zbeam5.vmt" );
	}
	virtual void Spawn()
	{
		Precache();
		GlowSprite( this, "sprites/ballspark.vmt" );
		const int skill = g_pGameRules->GetSkillLevel();
		m_energy = skill == SKILL_MEDIUM ? random->RandomFloat( 1, 1.3f ) : skill == SKILL_HARD ? random->RandomFloat( 1.3f, 1.6f ) : random->RandomFloat( 0.7f, 1 );
		m_energy = m_energy * m_energy * m_energy + 1;
		m_damage = skill == SKILL_MEDIUM ? 75 : skill == SKILL_HARD ? 100 : 25;
		m_fast = skill == SKILL_HARD ? 400 : 300;
		m_stop = gpGlobals->curtime + 4;
		SetTouch( &CGnBug::Hit );
		SetThink( &CGnBug::Track );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	void Track();												// TrackTargetBug
	void Hit( CBaseEntity *other )								// DieTouchBug
	{
		if ( other == GetOwnerEntity() || other->GetModelIndex() == GetModelIndex() || ( other->IsSolidFlagSet( FSOLID_TRIGGER ) && other->IsSolidFlagSet( FSOLID_NOT_SOLID ) ) )
			return;
		Pop( GetAbsOrigin(), GetAbsVelocity(), this, false );
		if ( other->m_takedamage != DAMAGE_NO )
			other->TakeDamage( CTakeDamageInfo( this, GetOwnerEntity() ? GetOwnerEntity() : this, other->IsPlayer() ? m_damage : 130, DMG_SHOCK ) );
		AddEffects( EF_NODRAW );
		AddSolidFlags( FSOLID_NOT_SOLID );
		SetTouch( NULL );
		SetThink( &CBaseEntity::SUB_Remove );
		SetNextThink( gpGlobals->curtime + 0.3f );
	}

private:
	int Relation( CBaseEntity *target )							// IRelationship
	{
		return target->GetModelIndex() == GetModelIndex() || target == GetOwnerEntity() || !GetOwnerEntity() ? GN_INDIFFERENT : GN_Relation( GetOwnerEntity(), target );
	}
	CBaseEntity *Look()											// CBaseMonster::Look( 512 ) and BestVisibleEnemy
	{
		CBaseEntity *best = NULL;
		int most = GN_INDIFFERENT;
		float least = 8192;
		for ( CBaseEntity *entity = NULL; ( entity = gEntList.NextEnt( entity ) ) != NULL; )
		{
			if ( !entity->IsPlayer() && !entity->MyNPCPointer() )
				continue;
			const Vector away = entity->WorldSpaceCenter() - GetAbsOrigin(), half = entity->CollisionProp()->OBBSize() * 0.5f;
			if ( fabs( away.x ) > 512 + half.x || fabs( away.y ) > 512 + half.y || fabs( away.z ) > 512 + half.z || !entity->IsAlive() )
				continue;
			const int relation = Relation( entity );
			const float distance = ( entity->GetAbsOrigin() - GetAbsOrigin() ).Length();
			if ( relation < most || relation == GN_INDIFFERENT || ( relation == most && distance > least ) || !Sees( entity ) )
				continue;
			most = relation;
			least = distance;
			best = entity;
		}
		return best;
	}
	bool Sees( CBaseEntity *target )							// FVisible
	{
		trace_t tr;
		GN_SightLine( GetAbsOrigin(), target->EyePosition(), MASK_SOLID_BRUSHONLY, this, &tr );
		return tr.fraction == 1;
	}
	float m_energy, m_damage, m_fast, m_stop, m_nextDamage;
	EHANDLE m_enemy;
	Vector m_last;												// m_vecEnemyLKP
};
LINK_ENTITY_TO_CLASS( lightning_bug, CGnBug );
BEGIN_DATADESC( CGnBug )
	DEFINE_FIELD( m_energy, FIELD_FLOAT ),
	DEFINE_FIELD( m_damage, FIELD_FLOAT ),
	DEFINE_FIELD( m_fast, FIELD_FLOAT ),
	DEFINE_FIELD( m_stop, FIELD_TIME ),
	DEFINE_FIELD( m_nextDamage, FIELD_TIME ),
	DEFINE_FIELD( m_enemy, FIELD_EHANDLE ),
	DEFINE_FIELD( m_last, FIELD_POSITION_VECTOR ),
	DEFINE_ENTITYFUNC( Hit ),
	DEFINE_FUNCTION( Track ),
END_DATADESC()

void CGnBug::Track()
{
	const float now = gpGlobals->curtime;
	const Vector at = GetAbsOrigin();
	CBaseEntity *owner = GetOwnerEntity();
	m_flFrame = m_flFrame >= 17 ? 0 : m_flFrame + 1;
	if ( now > m_stop )
	{
		CSprite *pop = CSprite::SpriteCreate( "sprites/ballpop.vmt", at, true );
		pop->AnimateAndDie( 10 );
		pop->SetTransparency( kRenderGlow, 255, 255, 255, 255, kRenderFxNoDissipation );
		pop->SetScale( 0.3f );
		SetTouch( NULL );
		UTIL_Remove( this );
		return;
	}
	SetNextThink( now + 0.1f );
	if ( m_nextDamage < now )
	{
		CSoundEnt::InsertSound( SOUND_DANGER, at + GetAbsVelocity() * 0.5f, GetAbsVelocity().Length(), 0.1f, this );
		if ( g_pGameRules->GetSkillLevel() != SKILL_EASY )
			GN_RadiusDamage( CTakeDamageInfo( this, owner ? owner : this, 40, DMG_SHOCK ), at, 40 );
		m_nextDamage = now + 0.5f;
	}
	if ( CBaseEntity *ball = gEntList.FindEntityByClassname( NULL, "ball_lightning" ) )		// sic: the first, not its own
	{
		CPASFilter near( at );
		te->BeamPoints( near, 0, &ball->GetAbsOrigin(), &at, Model( "native/zbeam5.vmt" ), 0, 0, 10, 0.1f, 2.8f, 2.8f, 0, 0.5f, 255, 0, 255, 255, 0 );
	}
	if ( owner && !owner->IsPlayer() && m_energy <= 0 )
		return;
	if ( !m_enemy )
		m_enemy = Look();
	if ( m_enemy && Sees( m_enemy ) )
		m_last = GN_BodyTarget( m_enemy );
	else
		m_last += GetAbsVelocity() * m_fast * 0.1f;
	Vector to = m_last - at, way = GetAbsVelocity();
	VectorNormalize( to );
	if ( way.Length() < 0.1f )
		way = to;
	else
		VectorNormalize( way );
	float turn = DotProduct( way, to );							// the wider the turn, the slower
	if ( turn <= 0 )
		turn = 0.25f;
	m_energy += turn - 1;
	Vector dir = way + to;
	VectorNormalize( dir );
	SetAbsVelocity( dir * ( turn * m_fast ) );
}

//-----------------------------------------------------------------------------
// ball_lightning: CBallLightning, thrown off by chance at the highest voltage
//-----------------------------------------------------------------------------
class CGnBall : public CSprite
{
	DECLARE_CLASS( CGnBall, CSprite );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "sprites/ballight.vmt" );
		for ( int i = 1; i <= 3; i++ )
		{
			PrecacheSound( UTIL_VarArgs( "flier/flyball_fly%d.wav", i ) );
			PrecacheSound( UTIL_VarArgs( "flier/flyball_hit%d.wav", i ) );
		}
		PrecacheSound( "weapons/ball-fly.wav" );
		PrecacheSound( "weapons/ball-die.wav" );
		engine->PrecacheDecal( "decals/gunman/balburn" );
		engine->PrecacheDecal( "decals/gunman/pulse" );
		UTIL_PrecacheOther( "lightning_bug" );
	}
	virtual void Spawn()
	{
		Precache();
		GlowSprite( this, "sprites/ballight.vmt" );
		SetTouch( &CGnBall::Hit );
		SetThink( &CGnBall::Fly );
		SetNextThink( gpGlobals->curtime + 0.1f );
		m_born = gpGlobals->curtime;
		Sound( "fly" );
	}
	void Fly()													// MoveThink
	{
		m_flFrame = m_flFrame >= 9 ? 0 : m_flFrame + 1;
		const Vector at = GetAbsOrigin();
		if ( OutOfWorld( at ) )
		{
			UTIL_Remove( this );
			return;
		}
		if ( gpGlobals->curtime - m_born > 0.25f )
			Burn( 50 );
		SetNextThink( gpGlobals->curtime + 0.1f );
		if ( m_nextBug >= gpGlobals->curtime )
			return;
		Vector forward, right, up;
		GetVectors( &forward, &right, &up );
		CBaseEntity *bug = Create( "lightning_bug", at + forward * 16 + right * 8 - up * 12, vec3_angle, GetOwnerEntity() );
		Vector dir( random->RandomFloat( -0.5f, 0.5f ), random->RandomFloat( -0.5f, 0.5f ), random->RandomFloat( 0.1f, 0.5f ) );
		VectorNormalize( dir );
		if ( bug )
			bug->SetAbsVelocity( dir * 300 );
		m_nextBug = gpGlobals->curtime + 0.5f;
	}
	void Hit( CBaseEntity *other )								// LightningTouch
	{
		CBaseEntity *owner = GetOwnerEntity();
		if ( other == owner || other->GetOwnerEntity() == owner || ( other->IsSolidFlagSet( FSOLID_TRIGGER ) && other->IsSolidFlagSet( FSOLID_NOT_SOLID ) ) )
			return;
		SetTouch( NULL );
		Sound( "hit" );
		Vector forward;
		GetVectors( &forward, NULL, NULL );
		Pop( GetAbsOrigin(), forward, this, true );
		if ( gpGlobals->curtime - m_born >= 1 || !other->IsWorld() )
			Burn( 40 );
		SetMoveType( MOVETYPE_NONE );
		SetAbsVelocity( vec3_origin );
		AddEffects( EF_NODRAW );
		AddSolidFlags( FSOLID_NOT_SOLID );
		SetThink( &CBaseEntity::SUB_Remove );
		SetNextThink( gpGlobals->curtime + 0.3f );
	}

private:
	void Burn( float radius ) { GN_RadiusDamage( CTakeDamageInfo( this, GetOwnerEntity() ? GetOwnerEntity() : this, 60, DMG_SHOCK ), GetAbsOrigin(), radius ); }
	void Sound( const char *what )
	{
		const char *file = GetOwnerEntity() && GetOwnerEntity()->IsPlayer() ? ( *what == 'f' ? "weapons/ball-fly.wav" : "weapons/ball-die.wav" ) :
			UTIL_VarArgs( "flier/flyball_%s%d.wav", what, random->RandomInt( 1, 3 ) );
		GN_Sound( this, CHAN_WEAPON, file, 1, 0.8f, 80 + random->RandomInt( 0, 63 ) );
	}
	float m_born, m_nextBug;
};
LINK_ENTITY_TO_CLASS( ball_lightning, CGnBall );
BEGIN_DATADESC( CGnBall )
	DEFINE_FIELD( m_born, FIELD_TIME ),
	DEFINE_FIELD( m_nextBug, FIELD_TIME ),
	DEFINE_ENTITYFUNC( Hit ),
	DEFINE_FUNCTION( Fly ),
END_DATADESC()

//-----------------------------------------------------------------------------
// tracer: CLightningTracer, a spark that wanders off the beam and does nothing. Sic: it never finds an enemy and never buzzes.
//-----------------------------------------------------------------------------
class CGnTracer : public CGnExplosive
{
	DECLARE_CLASS( CGnTracer, CGnExplosive );
public:
	virtual GnKind Kind() { return GetOwnerEntity() && GetOwnerEntity()->IsPlayer() ? GN_PLAYER_BIOWEAPON : GN_ALIEN_BIOWEAPON; }
	virtual void Precache() { PrecacheModel( "native/zbeam5.vmt" ); }
	virtual void Spawn()
	{
		Precache();
		SetSolid( SOLID_BBOX );
		AddSolidFlags( FSOLID_NOT_SOLID );
		SetMoveType( MOVETYPE_FLY );
		UTIL_SetSize( this, Vector( -4, -4, -4 ), Vector( 4, 4, 4 ) );
		AddEffects( EF_NODRAW );
		m_takedamage = DAMAGE_YES;
		m_iHealth = 1;
		m_time = gpGlobals->curtime + 3.5f;
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	virtual void Event_Killed( const CTakeDamageInfo & )			// the chain lightning may meet it
	{
		m_lifeState = LIFE_DEAD;
		m_takedamage = DAMAGE_NO;
	}
	virtual void Think()										// TrackTarget
	{
		const float now = gpGlobals->curtime;
		const Vector at = GetAbsOrigin();
		if ( m_time < now )
		{
			UTIL_Remove( this );
			return;
		}
		m_last += GetAbsVelocity() * 30;
		Vector to = m_last - at, way = GetAbsVelocity();
		VectorNormalize( to );
		if ( way.Length() < 0.1f )
			way = to;
		else
			VectorNormalize( way );
		float turn = DotProduct( way, to );
		if ( turn <= 0 )
			turn = 0.25f;
		Vector dir = way + to;
		VectorNormalize( dir );
		SetAbsVelocity( dir * ( 300 * turn ) );
		SetNextThink( now + random->RandomFloat( 0.1f, 0.3f ) );
		if ( m_nextHit >= now )									// DrawTrail
			return;
		m_nextHit = now + 0.5f;
		if ( m_from.x )
			Bolt( m_from, at, "native/zbeam5.vmt", 0.3f, 5, 255, 255, 128, 200 );
		m_from = at;
	}
private:
	Vector m_last, m_from;
};
LINK_ENTITY_TO_CLASS( tracer, CGnTracer );

//-----------------------------------------------------------------------------
// weapon_beamgun: CBeamGun
//-----------------------------------------------------------------------------
class CWeaponBeamGun : public CGnWeapon
{
	DECLARE_CLASS( CWeaponBeamGun, CGnWeapon );
	DECLARE_SERVERCLASS();
	DECLARE_DATADESC();
public:
	enum { ARM, IDLESUBDUEL, IDLEBLADE, IDLEINSPECT, FIRE, SHOOTSINGLE, CONFIG, CHARGE };
	enum { FREQUENCY = 1, CURRENT, VOLTAGE };

	virtual int Id() const { return 14; }						// WEAPON_BEAMGUN
	virtual void Spawn()
	{
		SetClassname( "weapon_beamgun" );
		BaseClass::Spawn();
		m_setting[FREQUENCY - 1] = 3;
		m_setting[CURRENT - 1] = 2;
		m_setting[VOLTAGE - 1] = 1;
		m_heat = 1;
	}
	virtual void Precache()
	{
		static const char *const sounds[] = { "egon_off1", "egon_run3", "egon_windup2", "electro4", "overheat", "357_cock1" };
		static const char *const models[] = { "native/beamlight2.vmt", "native/xbeam1.vmt", "sprites/gorebot.vmt" };
		BaseClass::Precache();
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( UTIL_VarArgs( "weapons/%s.wav", sounds[i] ) );
		for ( int i = 0; i < ARRAYSIZE( models ); i++ )
			PrecacheModel( models[i] );
		UTIL_PrecacheOther( "ball_lightning" );
		UTIL_PrecacheOther( "tracer" );
	}
	virtual bool Deploy() { return Raise( ARM ); }
	virtual bool Holster( CBaseCombatWeapon *next )
	{
		if ( Player() )
		{
			GN_ShowHeat( Player(), 0 );
			if ( m_fires )
				EndAttack();
		}
		m_fires = false;
		m_jolt = 0;
		const bool done = BaseClass::Holster( next );
		PutAway( 0.5f );
		return done;
	}
	virtual void UpdateOnRemove()
	{
		DropBeam();
		BaseClass::UpdateOnRemove();
	}
	virtual void Customize( int option, int value )
	{
		if ( option >= FREQUENCY && option <= VOLTAGE )
			m_setting[option - 1] = value;
		if ( gpGlobals->curtime - m_lastCustom <= 5 )
			return;
		m_lastCustom = gpGlobals->curtime;
		Anim( CONFIG );
	}
	virtual void SecondaryAttack() { WeaponIdle(); }
	virtual void InventoryFrame();
	virtual void PrimaryAttack();
	virtual void WeaponIdle();
	virtual int Heat() const { return m_heat; }

private:
	struct Beam { float damage, shock, cone, range; bool burst; };
	int Voltage() { return Setting( VOLTAGE ) + 1; }
	int Ammo() { return Player()->GetAmmoCount( m_iPrimaryAmmoType ); }
	void UseAmmo( int count ) { Player()->RemoveAmmo( MIN( count, Ammo() ), m_iPrimaryAmmoType ); }
	void Sound( const char *name, float volume = 0.98f, int pitch = 100 ) { GN_Sound( Player(), CHAN_WEAPON, UTIL_VarArgs( "weapons/%s.wav", name ), volume, 0.8f, pitch ); }
	bool OnGround() { return ( Player()->GetFlags() & FL_ONGROUND ) != 0; }
	bool JoltIsOver()
	{
		if ( !m_jolt || gpGlobals->curtime <= m_jolt )
			return false;
		m_fires = false;
		m_jolt = 0;
		Player()->SetNextAttack( gpGlobals->curtime + 1 );
		return true;
	}
	void Cool()
	{
		GN_ShowHeat( Player(), 0 );
		Anim( IDLESUBDUEL );
		m_startHeat = 0;
	}
	void Overheat();
	Beam WorkOut();
	void Discharge( const Vector &from, const QAngle &aim );
	void Fire( const Beam &beam, const Vector &from, const QAngle &aim );
	void Burst( const Beam &beam, const Vector &from, const QAngle &aim, const trace_t &tr );
	void ShowBeam( const Vector &end, const QAngle &aim );
	void DropBeam()
	{
		if ( m_beam )
			UTIL_Remove( m_beam );
		m_beam = NULL;
	}
	void ChainLightning( Vector from, float damage );
	void EndAttack();
	void BeamToHand( const Vector &end, float framerate, float width, float noise );

	bool m_fires, m_overheated;
	int m_heat;
	float m_jolt, m_startAttack, m_shootTime, m_ammoTime, m_damageTime, m_nextHeat, m_startHeat, m_nextCooling, m_nextIdleAnim, m_attackAnim, m_nextTracers,
		m_lastCustom, m_nextChain, m_nextRing;
	CHandle<CBeam> m_beam;
};
GN_WEAPON( weapon_beamgun, CWeaponBeamGun, DT_WeaponBeamGun )
LINK_ENTITY_TO_CLASS( weapon_polarisblade, CWeaponBeamGun );
BEGIN_DATADESC( CWeaponBeamGun )
	DEFINE_FIELD( m_fires, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_overheated, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_heat, FIELD_INTEGER ),
	DEFINE_FIELD( m_jolt, FIELD_TIME ),
	DEFINE_FIELD( m_startAttack, FIELD_TIME ),
	DEFINE_FIELD( m_shootTime, FIELD_TIME ),
	DEFINE_FIELD( m_ammoTime, FIELD_TIME ),
	DEFINE_FIELD( m_damageTime, FIELD_TIME ),
	DEFINE_FIELD( m_nextHeat, FIELD_TIME ),
	DEFINE_FIELD( m_startHeat, FIELD_TIME ),
	DEFINE_FIELD( m_nextCooling, FIELD_TIME ),
	DEFINE_FIELD( m_nextIdleAnim, FIELD_TIME ),
	DEFINE_FIELD( m_attackAnim, FIELD_TIME ),
	DEFINE_FIELD( m_nextTracers, FIELD_TIME ),
	DEFINE_FIELD( m_lastCustom, FIELD_TIME ),
	DEFINE_FIELD( m_nextChain, FIELD_TIME ),
END_DATADESC()

void CWeaponBeamGun::InventoryFrame()
{
	const float now = gpGlobals->curtime;
	if ( m_overheated && now - m_startHeat >= 5 )
	{
		m_overheated = false;
		m_heat = 70;
	}
	else if ( m_nextCooling >= now )
		return;
	else if ( !m_overheated )
		m_heat = MAX( m_heat - 1, 1 );
	m_nextCooling = now + 0.2f;
	if ( m_overheated || Player()->GetActiveWeapon() == this )
		GN_ShowTemperature( Player(), Id(), m_heat );
}

void CWeaponBeamGun::PrimaryAttack()
{
	CBasePlayer *player = Player();
	const float now = gpGlobals->curtime;
	if ( JoltIsOver() )
		return;
	if ( m_startHeat && now - m_startHeat > 0.5f )
		Cool();
	if ( m_overheated )
		return;
	if ( player->GetWaterLevel() == 3 )							// don't fire underwater
	{
		if ( m_beam )
			EndAttack();
		else
			Empty();
		return;
	}
	if ( m_startAttack > now )
		return;
	const QAngle aim = GN_Autoaim( player, 0.0871557427f );
	const Vector from = player->Weapon_ShootPosition();
	if ( !m_fires )
	{
		if ( Ammo() <= 0 )
		{
			m_flNextPrimaryAttack = m_flNextSecondaryAttack = now + 0.25f;
			Empty();
			return;
		}
		m_ammoTime = now;
		Anim( CHARGE );
		CSoundEnt::InsertSound( SOUND_COMBAT, player->GetAbsOrigin(), 450, 0.3f, player );	// m_iWeaponVolume
		m_flTimeWeaponIdle = now + 0.1f;
		m_shootTime = now + 1.34f;
		Sound( "egon_windup2", 0.98f, 125 );
		m_damageTime = now + 0.1f;
		m_fires = true;
		m_nextRing = now + 0.5f;
		m_startAttack = now + 0.73f;
		return;
	}
	Discharge( from, aim );
	if ( m_shootTime && now > m_shootTime )
	{
		if ( now > m_jolt )
			GN_Sound( player, CHAN_STATIC, "weapons/egon_run3.wav", 0.98f, 0.8f, 125 );
		m_shootTime = 0;
	}
	if ( Ammo() <= 0 )
	{
		EndAttack();
		m_fires = false;
		m_flNextPrimaryAttack = m_flNextSecondaryAttack = now + 1;
	}
}

CWeaponBeamGun::Beam CWeaponBeamGun::WorkOut()
{
	static const float cones[] = { 0.00873f, 0.0349f, 0.06105f, 0.08716f };
	const int frequency = Setting( FREQUENCY ), current = Setting( CURRENT );
	Beam beam;
	beam.damage = current * 2.5f + ( frequency <= 3 ? 1 : 0 );
	beam.shock = Voltage() * 4 + ( frequency == 1 ? 155 : frequency == 2 ? 100 : 0 );
	if ( beam.damage + beam.shock < 8 )
		beam.damage = 8;
	beam.cone = frequency == 1 ? 0.13053f : frequency == 2 ? 0.08716f : cones[clamp( current, 1, 4 ) - 1];
	beam.range = frequency == 1 ? 100 : frequency == 2 ? 200 : frequency == 3 ? 880 : 8192;
	beam.burst = frequency < 3;									// m_iFireType
	return beam;
}

void CWeaponBeamGun::Overheat()
{
	CBasePlayer *player = Player();
	m_heat = 100;
	m_overheated = true;
	m_startHeat = gpGlobals->curtime;
	EndAttack();
	Sound( "electro4", 1, 80 + random->RandomInt( 0, 63 ) );
	m_flTimeWeaponIdle = gpGlobals->curtime + 0.2f;
	player->SetNextAttack( gpGlobals->curtime + 5 );
	CBaseEntity *world = World();
	player->TakeDamage( CTakeDamageInfo( world, world, 40, DMG_SHOCK ) );
	GN_ShowHeat( player, 2 );
}

void CWeaponBeamGun::Discharge( const Vector &from, const QAngle &aim )
{
	CBasePlayer *player = Player();
	const float now = gpGlobals->curtime;
	const Beam beam = WorkOut();
	if ( Voltage() > 3 && random->RandomFloat( 0, 1 ) < 0.1f && Ammo() >= 10 )
	{
		UseAmmo( 20 );
		m_heat = m_heat <= 75 ? 90 : 100;
		CBaseEntity *ball = Create( "ball_lightning", from, player->EyeAngles(), player );
		Vector forward;
		AngleVectors( player->EyeAngles(), &forward );
		if ( ball )
			ball->SetAbsVelocity( forward * 400 );
		player->SetNextAttack( now + 2 );
		EndAttack();
		if ( m_heat >= 100 )
			return Overheat();
	}
	else
	{
		if ( m_heat >= 80 )
		{
			if ( !m_startHeat )
				GN_ShowHeat( player, 2 );
			m_startHeat = now;
		}
		Fire( beam, from, aim );
	}
	if ( m_nextHeat >= now )
		return;
	m_heat += clamp( Setting( CURRENT ), 1, 4 );
	if ( m_heat >= 100 )
		return Overheat();
	m_nextHeat = now + 0.1f;
}

void CWeaponBeamGun::Fire( const Beam &beam, const Vector &from, const QAngle &aim )
{
	CBasePlayer *player = Player();
	const float now = gpGlobals->curtime;
	if ( m_attackAnim < now )
	{
		Anim( FIRE );
		m_attackAnim = now + 0.25f;
	}
	Vector forward, right, up;
	AngleVectors( aim, &forward, &right, &up );
	trace_t tr;
	UTIL_TraceLine( from, from + GN_Spread( forward, right, up, beam.cone ) * beam.range, MASK_SHOT, player, COLLISION_GROUP_NONE, &tr );
	CSoundEnt::InsertSound( SOUND_COMBAT, player->GetAbsOrigin(), 1000, 0.1f, player );
	CBaseEntity *hit = tr.m_pEnt;
	if ( tr.allsolid )
		return;
	if ( hit && hit->IsWorld() && tr.fraction < 1 )
		GN_ShowSpray( tr.endpos, Vector( 0, 0, 1 ), "sprites/gorebot.vmt", 1, 100, 2 );
	if ( !hit )
		hit = World();									// what a trace of the original says it has hit when it has not
	if ( m_damageTime < now )
	{
		ClearMultiDamage();
		const bool hurts = hit->m_takedamage != DAMAGE_NO;
		if ( hurts && beam.burst )								// one big jolt, then nothing until the shot is over
		{
			if ( !m_jolt )
			{
				CTakeDamageInfo info( player, player, beam.shock, DMG_ENERGYBEAM );
				CalculateMeleeDamageForce( &info, forward, tr.endpos );
				hit->DispatchTraceAttack( info, forward, &tr );
				Sound( "overheat" );
				m_jolt = now + 0.8f;
			}
			GN_StopSound( player, CHAN_STATIC, "weapons/egon_run3.wav" );
		}
		else if ( !beam.burst || !m_jolt )
		{
			if ( hurts )
			{
				CTakeDamageInfo info( player, player, beam.damage, DMG_ENERGYBEAM );
				CalculateMeleeDamageForce( &info, forward, tr.endpos );
				hit->DispatchTraceAttack( info, forward, &tr );
				info.SetDamage( beam.shock / 2 );
				info.SetDamageType( DMG_SHOCK );
				hit->DispatchTraceAttack( info, forward, &tr );
			}
			m_damageTime = now + 0.1f;
		}
		ApplyMultiDamage();
		if ( !player->IsAlive() )
			return;
		if ( now >= m_ammoTime )
		{
			UseAmmo( 1 );
			m_ammoTime = now + ( beam.burst ? ( m_jolt ? 0.1f : 0.2f ) : Voltage() == 1 ? 0.15f : Voltage() == 2 ? 0.12f : 0.1f );
		}
	}
	if ( m_nextChain < now && OnGround() && Voltage() > 2 )
	{
		m_nextChain = now + random->RandomFloat( 0.5f, 1 );
		ChainLightning( tr.endpos, MIN( beam.shock * 2, 8 ) );
	}
	if ( beam.burst && now < m_jolt )
		return Burst( beam, from, aim, tr );
	ShowBeam( tr.endpos, aim );
}

void CWeaponBeamGun::BeamToHand( const Vector &end, float framerate, float width, float noise )		// TE_BEAMENTPOINT
{
	CPVSFilter near( end );
	CBaseEntity *hand = Player()->GetViewModel();
	te->BeamEntPoint( near, 0, ( hand ? hand->entindex() : Player()->entindex() ) | 0x1000, NULL, 0, &end, Model( "native/beamlight2.vmt" ), 0, 0, framerate, 0.1f, width, width,
		0, noise, 255, 255, 128, 200, 0 );
}

void CWeaponBeamGun::ShowBeam( const Vector &end, const QAngle &aim )		// UpdateEffect
{
	CBasePlayer *player = Player();
	const int frequency = Setting( FREQUENCY ), current = Setting( CURRENT ), voltage = Voltage();
	if ( !m_beam )
	{
		int noise = MAX( (int)( ( current - voltage ) * 1.3f ) + ( frequency - voltage ) * 2, 0 );
		int width = 45 + current * 6;
		if ( frequency < 3 )
		{
			noise += 50;
			width -= 20;
		}
		CBeam *beam = CBeam::BeamCreate( "native/xbeam1.vmt", ( width + 10 ) * 0.2f );
		beam->PointEntInit( end, player->GetViewModel() ? (CBaseEntity *)player->GetViewModel() : player );
		beam->SetEndAttachment( 1 );
		beam->AddSpawnFlags( SF_BEAM_TEMPORARY );
		beam->SetScrollRate( 1 );
		beam->SetNoise( noise * 0.01f );
		m_beam = beam;
	}
	m_beam->SetAbsStartPos( end );
	m_beam->SetBrightness( 230 );
	m_beam->SetColor( clamp( voltage * 120 - current * 5, 0, 255 ), clamp( current * 114 - voltage * 13 - frequency, 0, 255 ), clamp( frequency * 100 - current * 10, 0, 255 ) );
	m_beam->RelinkBeam();
	if ( m_nextRing <= gpGlobals->curtime && OnGround() )
	{
		BeamToHand( end, 10, 5, 0.2f );
		m_nextRing = gpGlobals->curtime + 0.085f;
	}
	if ( m_nextTracers >= gpGlobals->curtime || !OnGround() || voltage <= 2 )
		return;
	m_nextTracers = gpGlobals->curtime + 1;
	Vector forward, right, up;
	AngleVectors( player->EyeAngles(), &forward, &right, &up );
	for ( int i = 0; i < 3; i++ )								// ShootTracer. Sic: its spread is an integer and stays 0
	{
		CBaseEntity *tracer = Create( "tracer", player->Weapon_ShootPosition() + forward * 16 + right * 8 - up * 12, player->GetAbsAngles(), player );
		if ( tracer )
			tracer->SetAbsVelocity( forward * 600 );
	}
}

void CWeaponBeamGun::Burst( const Beam &beam, const Vector &from, const QAngle &aim, const trace_t &tr )		// ShotgunLightning
{
	CBasePlayer *player = Player();
	DropBeam();
	if ( JoltIsOver() )
		return;
	QAngle angles;
	VectorAngles( tr.plane.normal, angles );
	Create( "gn_spark_shower", tr.endpos, angles, NULL );
	const color32 white = { 255, 255, 255, 150 };
	UTIL_ScreenFade( player, white, 1, 0.1f, FFADE_IN | FFADE_PURGE );
	m_startHeat = gpGlobals->curtime;
	Vector forward, right, up;
	AngleVectors( aim, &forward, &right, &up );
	for ( int i = 0; i < 7; i++ )
	{
		trace_t bolt;
		UTIL_TraceLine( from, from + GN_Spread( forward, right, up, 0.2f ) * beam.range, MASK_SHOT, player, COLLISION_GROUP_NONE, &bolt );
		BeamToHand( bolt.endpos, 0, 7, 0.15f );
	}
}

void CWeaponBeamGun::ChainLightning( Vector from, float damage )		// from where the beam hits to the nearest living thing, and on from there
{
	CBasePlayer *player = Player();
	CUtlVector<CBaseEntity *> met;								// sic: also those that were nearest only for a while
	CBaseEntity *last = player;
	for ( int link = 0; link < 4; link++ )
	{
		CBaseEntity *target = NULL;
		int least = 8120;
		for ( CBaseEntity *entity = NULL; ( entity = gEntList.NextEnt( entity ) ) != NULL; )
		{
			if ( ( !entity->IsPlayer() && !entity->MyNPCPointer() && !FClassnameIs( entity, "tracer" ) ) || !entity->IsAlive() || entity->m_takedamage == DAMAGE_NO ||
				GN_Relation( player, entity ) <= GN_INDIFFERENT || met.Find( entity ) != met.InvalidIndex() )
				continue;
			const Vector away = entity->WorldSpaceCenter() - from, half = entity->CollisionProp()->OBBSize() * 0.5f;
			if ( fabs( away.x ) > 512 + half.x || fabs( away.y ) > 512 + half.y || fabs( away.z ) > 512 + half.z )
				continue;
			const int distance = ( GN_BodyTarget( entity ) - from ).Length();
			if ( distance > least )
				continue;
			target = entity;
			least = distance;
			met.AddToTail( entity );
		}
		if ( !target )
			return;
		const Vector to = GN_BodyTarget( target );
		trace_t tr;
		UTIL_TraceLine( from, to, MASK_SHOT, last, COLLISION_GROUP_NONE, &tr );
		if ( to == from || tr.m_pEnt != target )
			return;
		Bolt( from, to, "native/beamlight2.vmt", 0.7f, 5, 255, 255, 128, 200 );
		if ( target != player )
			target->TakeDamage( CTakeDamageInfo( player, player, damage, DMG_SHOCK ) );
		from = to;
		last = target;
	}
}

void CWeaponBeamGun::EndAttack()
{
	const float now = gpGlobals->curtime;
	GN_StopSound( Player(), CHAN_STATIC, "weapons/egon_run3.wav" );
	if ( now > m_jolt )
		Sound( "egon_off1" );
	m_fires = false;
	m_flTimeWeaponIdle = now + 2;
	m_flNextPrimaryAttack = m_flNextSecondaryAttack = now + 0.5f;
	DropBeam();
}

void CWeaponBeamGun::WeaponIdle()
{
	CBasePlayer *player = Player();
	const float now = gpGlobals->curtime;
	m_emptySound = true;
	GN_Autoaim( player, 0.0871557427f );
	m_startAttack = 0;
	if ( JoltIsOver() )
		return;
	if ( m_startHeat && ( now - m_startHeat > 0.5f || !m_overheated ) )
		Cool();
	if ( now < m_jolt )											// the burst goes on while the trigger is up
	{
		const Beam beam = WorkOut();
		const QAngle aim = player->EyeAngles() + player->m_Local.m_vecPunchAngle;
		const Vector from = player->Weapon_ShootPosition();
		Vector forward;
		AngleVectors( aim, &forward );
		trace_t tr;
		UTIL_TraceLine( from, from + forward * beam.range, MASK_SHOT, player, COLLISION_GROUP_NONE, &tr );
		Burst( beam, from, aim, tr );
		if ( m_ammoTime <= now )
		{
			UseAmmo( 1 );
			m_ammoTime = now + 0.1f;
		}
	}
	else if ( m_flTimeWeaponIdle <= now )
	{
		if ( m_fires )
			EndAttack();
		if ( m_nextIdleAnim >= now )
			return;
		const int which = random->RandomInt( 0, 16 );
		Anim( which == 0 ? IDLEBLADE : which == 1 ? IDLEINSPECT : IDLESUBDUEL );
		m_flTimeWeaponIdle = now;
		m_nextIdleAnim = now + 2.5f;
	}
}
