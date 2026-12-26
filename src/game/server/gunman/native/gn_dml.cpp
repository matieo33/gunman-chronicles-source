// The DML: dml.cpp and dmlrocket.cpp of the original. The launcher, its laser spot, its rockets and their clusters.
// "sic" marks what looks like a mistake and is what the original does.
#include "cbase.h"
#include "beam_shared.h"
#include "player.h"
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

enum { LAUNCH = 1, FLIGHTPATH, DETONATE, PAYLOAD };					// the settings of the menu and their values
enum { LAUNCH_FIRED = 1, LAUNCH_TARGETED };
enum { FLIGHT_GUIDED = 1, FLIGHT_HOMING, FLIGHT_SPIRAL };
enum { DETONATE_IMPACT = 1, DETONATE_PROXIMITY, DETONATE_TIMED, DETONATE_TRIPPED };
enum { PAYLOAD_EXPLOSIVE = 1, PAYLOAD_CLUSTER };

static void ShowEffect( GnEffect what, const Vector &at )
{
	CEffectData data;
	data.m_nColor = what;
	data.m_vOrigin = at;
	data.m_flScale = 2;
	data.m_flMagnitude = 15;
	CDisablePredictionFiltering all;								// nothing is predicted here
	DispatchEffect( "GnGauss", data );
}

static bool Passes( CBaseEntity *other )							// a trigger
{
	return other->IsSolidFlagSet( FSOLID_TRIGGER | FSOLID_VOLUME_CONTENTS ) && other->IsSolidFlagSet( FSOLID_NOT_SOLID );
}

//-----------------------------------------------------------------------------
// dml_cluster: CClusterGrenade
//-----------------------------------------------------------------------------
class CGnCluster : public CGnExplosive
{
	DECLARE_CLASS( CGnCluster, CGnExplosive );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "models/dmlcluster.mdl" );
		PrecacheModel( "sprites/kaboom.vmt" );
		PrecacheModel( "sprites/smokering.vmt" );
		for ( int i = 1; i <= 3; i++ )
		{
			PrecacheSound( UTIL_VarArgs( "weapons/kaboom%d.wav", i ) );
			PrecacheSound( UTIL_VarArgs( "weapons/grenade_hit%d.wav", i ) );
		}
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/dmlcluster.mdl" );
		SetSolid( SOLID_BBOX );
		SetMoveType( MOVETYPE_FLYGRAVITY, MOVECOLLIDE_FLY_CUSTOM );	// MOVETYPE_BOUNCE
		SetCollisionGroup( COLLISION_GROUP_PROJECTILE );
		UTIL_SetSize( this, vec3_origin, vec3_origin );
		SetGravity( 0.5f );
		m_slip = 0.6f;
		SetDamage( GN_Skill( "sk_dml_rocket_d" ) / 2.1f );
		m_takedamage = DAMAGE_NO;
		m_time = gpGlobals->curtime + random->RandomFloat( 0.8f, 4 );
		SetTouch( &CGnExplosive::Bounce );
		SetThink( &CGnCluster::Tumble );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	void Tumble()													// TumbleClusterThink
	{
		if ( !IsInWorld() )
		{
			UTIL_Remove( this );
			return;
		}
		if ( !m_trail )
			GN_ShowTrail( this, GN_TRAIL_SMOKE );
		m_trail = true;
		StudioFrameAdvance();
		SetNextThink( gpGlobals->curtime + 0.1f );
		if ( m_time - 1 < gpGlobals->curtime )
			CSoundEnt::InsertSound( SOUND_DANGER, GetAbsOrigin() + GetAbsVelocity() * ( m_time - gpGlobals->curtime ), 400, 0.1f, this );
		if ( m_time <= gpGlobals->curtime )
			SetThink( &CGnCluster::Burst );
		if ( GetWaterLevel() )
		{
			SetAbsVelocity( GetAbsVelocity() * 0.5f );
			SetPlaybackRate( 0.2f );
		}
	}
	void Burst()													// ClusterDetonate, ClusterExplode
	{
		const Vector at = GetAbsOrigin(), from = at + Vector( 0, 0, 8 );
		trace_t tr;
		UTIL_TraceLine( from, from - Vector( 0, 0, 40 ), MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
		AddSolidFlags( FSOLID_NOT_SOLID );
		SetTouch( NULL );
		ShowEffect( GN_CLUSTEREXPLOSION, at );
		GN_Sound( this, CHAN_WEAPON, UTIL_VarArgs( "weapons/kaboom%d.wav", random->RandomInt( 1, 3 ) ), 1, 0.8f, 85 + random->RandomInt( 0, 31 ) );
		CSoundEnt::InsertSound( SOUND_COMBAT, at, 1024, 3 );
		CBaseEntity *owner = GetOwnerEntity();
		RadiusDamage( CTakeDamageInfo( this, owner ? owner : this, GetDamage(), DMG_BLAST ), at, GetDamage() * 2.5f, CLASS_NONE, NULL );
		if ( random->RandomInt( 0, 1 ) )							// sic: the other half asks for {scorch2, which decals.wad has not got
			GN_ShowScorch( tr );
		AddEffects( EF_NODRAW );
		SetMoveType( MOVETYPE_NONE );
		SetAbsVelocity( vec3_origin );
		SetThink( &CGnCluster::Ring );
		SetNextThink( gpGlobals->curtime );
	}
	void Ring()														// ClusterSmokeThink
	{
		if ( !m_ring )
		{
			CSprite *ring = CSprite::SpriteCreate( "sprites/smokering.vmt", GetAbsOrigin(), false );
			ring->SetTransparency( kRenderTransAlpha, 255, 255, 255, 255, kRenderFxNoDissipation );
			ring->SetScale( m_scale = 0.2f );
			m_ring = ring;
		}
		else
			m_ring->SetScale( m_scale += 0.16f );
		SetNextThink( gpGlobals->curtime + 0.1f );
		if ( m_scale > 1.25f )
		{
			UTIL_Remove( m_ring );
			UTIL_Remove( this );
		}
	}
private:
	bool m_trail;
	float m_scale;
	CHandle<CSprite> m_ring;
};
LINK_ENTITY_TO_CLASS( dml_cluster, CGnCluster );
BEGIN_DATADESC( CGnCluster )
	DEFINE_FIELD( m_trail, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_scale, FIELD_FLOAT ),
	DEFINE_FIELD( m_ring, FIELD_EHANDLE ),
	DEFINE_FUNCTION( Tumble ),
	DEFINE_FUNCTION( Burst ),
	DEFINE_FUNCTION( Ring ),
END_DATADESC()

//-----------------------------------------------------------------------------
// laser_spot: what a guided rocket flies to. CLaserSpot, rpg.cpp
//-----------------------------------------------------------------------------
class CGnSpot : public CSprite
{
	DECLARE_CLASS( CGnSpot, CSprite );
public:
	virtual int ObjectCaps() { return FCAP_DONT_SAVE; }
	virtual void Precache() { PrecacheModel( "sprites/laserdot.vmt" ); }
	virtual void Spawn()
	{
		Precache();
		SetModelName( AllocPooledString( "sprites/laserdot.vmt" ) );
		BaseClass::Spawn();
		SetSolid( SOLID_NONE );
		SetMoveType( MOVETYPE_NONE );
		SetTransparency( kRenderGlow, 255, 255, 255, 255, kRenderFxNoDissipation );
		SetScale( 1 );
		TurnOn();
	}
};
LINK_ENTITY_TO_CLASS( laser_spot, CGnSpot );

//-----------------------------------------------------------------------------
// dmlRocket: CDmlRocket
//-----------------------------------------------------------------------------
class CGnDmlRocket : public CGnExplosive
{
	DECLARE_CLASS( CGnDmlRocket, CGnExplosive );
	DECLARE_DATADESC();
public:
	int m_setting[CGnWeapon::SETTINGS];
	EHANDLE m_enemy, m_brother;
	int m_which;													// of the two of a spiral: 1 the little brother, 2 the big one
	QAngle m_ownerAngles;

	virtual void Precache()
	{
		static const char *const models[] = { "models/dmlrocket.mdl", "sprites/flame.vmt", "sprites/part1.vmt",
			"sprites/part2.vmt", "native/dustyred.vmt" };
		for ( int i = 0; i < ARRAYSIZE( models ); i++ )
			PrecacheModel( models[i] );
		for ( int i = 1; i <= 3; i++ )
		{
			PrecacheSound( UTIL_VarArgs( "weapons/kabam%d.wav", i ) );
			PrecacheSound( UTIL_VarArgs( "weapons/grenade_hit%d.wav", i ) );
		}
		PrecacheSound( "weapons/dml_fragment.wav" );
		engine->PrecacheDecal( "decals/gunman/crater3" );
		UTIL_PrecacheOther( "dml_cluster" );
		BaseClass::Precache();
	}
	virtual void Spawn();
	virtual int OnTakeDamage( const CTakeDamageInfo &info );
	virtual void Stop();
	void Hit( CBaseEntity *other );									// RocketTouch
	void HitWhileTimed( CBaseEntity *other );						// BounceSoundTouch
	void Fly();														// RocketThink
	void Follow();													// FollowThink
	void Track();													// TrackTarget
	void Spiral();													// BigThink
	void Tumble();													// TumbleThink
	void PowerUp();													// PowerupThink
	void Watch();													// BeamBreakThink
	void Die();														// DelayDeathThink

private:
	int Set( int option ) const { return m_setting[option - 1]; }
	bool TimeIsUp() const { return Set( DETONATE ) == DETONATE_TIMED && m_time < gpGlobals->curtime; }
	QAngle Stored() const											// pev->angles: a model of GoldSrc has its pitch the other way round
	{
		return QAngle( -GetAbsAngles().x, GetAbsAngles().y, GetAbsAngles().z );
	}
	bool Sees( CBaseEntity *entity );
	CBaseEntity *Look();											// Look( 125 ), BestVisibleEnemy
	void Pull( CGnDmlRocket *rocket );
	void Bounces( float slip, float gravity );
	void Wait();
	void Boom();													// ExplodeThink
	void Scatter();													// ShootClusterGrenades
	void Stick();													// BecomeTripmine
	void SetOff();
	Vector Away( Vector &right );

	CHandle<CSprite> m_flame;
	CHandle<CBeam> m_beam;
	EHANDLE m_realOwner;
	Vector m_lastKnown, m_dir, m_end;
	float m_stopHoming, m_nextSound, m_powerUp, m_length;
	bool m_stuck;
};
LINK_ENTITY_TO_CLASS( dmlRocket, CGnDmlRocket );
BEGIN_DATADESC( CGnDmlRocket )
	DEFINE_ARRAY( m_setting, FIELD_INTEGER, CGnWeapon::SETTINGS ),
	DEFINE_FIELD( m_enemy, FIELD_EHANDLE ),
	DEFINE_FIELD( m_brother, FIELD_EHANDLE ),
	DEFINE_FIELD( m_which, FIELD_INTEGER ),
	DEFINE_FIELD( m_ownerAngles, FIELD_VECTOR ),
	DEFINE_FIELD( m_flame, FIELD_EHANDLE ),
	DEFINE_FIELD( m_beam, FIELD_EHANDLE ),
	DEFINE_FIELD( m_realOwner, FIELD_EHANDLE ),
	DEFINE_FIELD( m_lastKnown, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_dir, FIELD_VECTOR ),
	DEFINE_FIELD( m_end, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_stopHoming, FIELD_TIME ),
	DEFINE_FIELD( m_nextSound, FIELD_TIME ),
	DEFINE_FIELD( m_powerUp, FIELD_TIME ),
	DEFINE_FIELD( m_length, FIELD_FLOAT ),
	DEFINE_FIELD( m_stuck, FIELD_BOOLEAN ),
	DEFINE_ENTITYFUNC( Hit ),
	DEFINE_ENTITYFUNC( HitWhileTimed ),
	DEFINE_FUNCTION( Fly ),
	DEFINE_FUNCTION( Follow ),
	DEFINE_FUNCTION( Track ),
	DEFINE_FUNCTION( Spiral ),
	DEFINE_FUNCTION( Tumble ),
	DEFINE_FUNCTION( PowerUp ),
	DEFINE_FUNCTION( Watch ),
	DEFINE_FUNCTION( Die ),
END_DATADESC()

static const float SPEED = 900, SPIRAL_IN = 1.6f, SPIRAL_UP = 75;

void CGnDmlRocket::Spawn()
{
	Precache();
	SetModel( "models/dmlrocket.mdl" );
	SetMoveType( MOVETYPE_FLY );
	SetSolid( SOLID_BBOX );
	SetCollisionGroup( COLLISION_GROUP_PROJECTILE );
	UTIL_SetSize( this, vec3_origin, vec3_origin );
	m_takedamage = DAMAGE_YES;
	m_iHealth = 1;
	SetDamage( GN_Skill( "sk_dml_rocket_d" ) );
	GN_ShowTrail( this, GN_TRAIL_FIRE );
	GN_ShowTrail( this, GN_TRAIL_WHITE );
	SetTouch( &CGnDmlRocket::Hit );
	if ( Set( FLIGHTPATH ) == FLIGHT_GUIDED )
		SetThink( &CGnDmlRocket::Follow );
	else if ( Set( FLIGHTPATH ) == FLIGHT_HOMING )
		SetThink( &CGnDmlRocket::Track );
	else
		SetThink( &CGnDmlRocket::Fly );
	SetNextThink( gpGlobals->curtime + 0.1f );
	CSprite *flame = CSprite::SpriteCreate( "sprites/flame.vmt", GetAbsOrigin(), true );	// CreateFlame
	flame->SetTransparency( kRenderTransAdd, 255, 255, 255, 255, kRenderFxNoDissipation );
	flame->SetAttachment( this, 1 );
	flame->SetScale( 1 );
	flame->m_flSpriteFramerate = 15;
	flame->TurnOn();
	m_flame = flame;
	m_stopHoming = gpGlobals->curtime + 3;
	GetVectors( &m_dir, NULL, NULL );
}

void CGnDmlRocket::Stop()											// the flame
{
	if ( m_flame )
		UTIL_Remove( m_flame );
	m_flame = NULL;
}

//-----------------------------------------------------------------------------
// What it sees
//-----------------------------------------------------------------------------
bool CGnDmlRocket::Sees( CBaseEntity *entity )						// FVisible
{
	if ( GetWaterLevel() != 3 ? entity->GetWaterLevel() == 3 : entity->GetWaterLevel() == 0 )
		return false;
	trace_t tr;
	UTIL_TraceLine( GetAbsOrigin(), entity->EyePosition(), MASK_OPAQUE, this, COLLISION_GROUP_NONE, &tr );
	return tr.fraction == 1;
}

CBaseEntity *CGnDmlRocket::Look()
{
	const Vector at = GetAbsOrigin(), reach( 125, 125, 125 );
	Vector forward;
	GetVectors( &forward, NULL, NULL );
	CBaseEntity *list[100], *best = NULL;
	const int count = UTIL_EntitiesInBox( list, ARRAYSIZE( list ), at - reach, at + reach, FL_CLIENT | FL_NPC );
	int hatred = 0, nearest = 8192;
	for ( int i = 0; i < count; i++ )
	{
		CBaseEntity *entity = list[i];
		// Row CLASS_PLAYER_BIOWEAPON of the table in monsters.cpp: scorpions (CLASS_ANTLION here) are its nemesis, everybody else, the player
		// too, it dislikes
		const Class_T kind = entity->Classify();
		const int relation = kind == CLASS_NONE ? 0 : kind == CLASS_ANTLION ? 3 : 1;
		const CGnMonster *monster = dynamic_cast<CGnMonster *>( entity );
		if ( ( monster && monster->IsPrisoner() ) || !relation || relation < hatred || entity->GetHealth() <= 0 || !entity->IsAlive() || entity->GetFlags() & FL_NOTARGET )
			continue;
		Vector2D to = ( entity->GetAbsOrigin() - at ).AsVector2D();	// FInViewCone
		to.NormalizeInPlace();
		if ( to.Dot( forward.AsVector2D() ) <= 0.9f || !Sees( entity ) )
			continue;
		const int distance = ( entity->GetAbsOrigin() - at ).Length();
		if ( relation == hatred && distance > nearest )
			continue;
		hatred = relation;
		nearest = distance;
		best = entity;
	}
	return best;
}

//-----------------------------------------------------------------------------
// The flight paths
//-----------------------------------------------------------------------------
void CGnDmlRocket::Track()
{
	if ( Set( DETONATE ) == DETONATE_PROXIMITY )
	{
		CBaseEntity *enemy = Look();
		if ( enemy && GN_Relation( enemy ) > 0 )
			return Hit( NULL );
	}
	if ( TimeIsUp() )
		return Hit( NULL );
	if ( !m_enemy || m_stopHoming < gpGlobals->curtime )
	{
		SetThink( &CGnDmlRocket::Fly );								// sic: without a time for it, so it never thinks again
		return;
	}
	const Vector at = GetAbsOrigin();
	Vector way = GetAbsVelocity();
	if ( Sees( m_enemy ) )
		m_lastKnown = m_enemy->WorldSpaceCenter();					// BodyTarget
	else
		m_lastKnown += way * SPEED * 0.1f;							// sic
	Vector to = m_lastKnown - at;
	VectorNormalize( to );
	if ( way.Length() < 0.1f )
		way = to;
	else
		VectorNormalize( way );
	float turn = DotProduct( way, to );								// the wider the turn, the slower
	if ( turn <= 0 )
		turn = 0.25f;
	Vector velocity = way + to;
	VectorNormalize( velocity );
	velocity *= SPEED * turn;
	SetAbsVelocity( velocity );
	QAngle angles;
	VectorAngles( velocity, angles );
	SetAbsAngles( angles );
	SetNextThink( gpGlobals->curtime + 0.1f );
}

void CGnDmlRocket::Follow()
{
	const Vector at = GetAbsOrigin();
	Vector forward;
	GetVectors( &forward, NULL, NULL );
	Vector target = forward;
	float least = 4096;
	for ( CBaseEntity *spot = NULL; ( spot = gEntList.FindEntityByClassname( spot, "laser_spot" ) ) != NULL; )
	{
		trace_t tr;
		UTIL_TraceLine( at, spot->GetAbsOrigin(), MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
		if ( tr.fraction < 0.9f )
			continue;
		Vector to = spot->GetAbsOrigin() - at;
		const float distance = VectorNormalize( to ), dot = DotProduct( forward, to );
		if ( dot > 0 && distance * ( 1 - dot ) < least )
		{
			least = distance * ( 1 - dot );
			target = to;
		}
	}
	QAngle angles;
	VectorAngles( target, angles );
	SetAbsAngles( angles );
	// this acceleration and turning math is totally wrong, but it seems to respond well (a remark of the original)
	Vector velocity = GetAbsVelocity();
	const float speed = velocity.Length();
	if ( gpGlobals->curtime < 1 )									// sic: m_flIgniteTime is never set, so in the first second of a map only
	{
		velocity = velocity * 0.2f + target * ( speed * 0.8f + 400 );
		const float most = GetWaterLevel() == 3 ? 300 : 2000;
		if ( velocity.Length() > most )
		{
			VectorNormalize( velocity );
			velocity *= most;
		}
	}
	else
		velocity = velocity * 0.3f + target * speed * 0.798f;
	SetAbsVelocity( velocity );
	if ( ( Set( DETONATE ) == DETONATE_PROXIMITY && Look() ) || TimeIsUp() )
		return Hit( NULL );
	SetNextThink( gpGlobals->curtime + 0.1f );
}

void CGnDmlRocket::Fly()
{
	if ( m_which )
		Stop();
	if ( !m_enemy )
		m_enemy = Look();
	if ( m_enemy || TimeIsUp() )									// sic: near an enemy whatever the menu says
		return Hit( NULL );
	SetNextThink( gpGlobals->curtime + 0.1f );
	if ( !m_which )
		return;
	Vector forward, up;
	AngleVectors( Stored(), &forward, NULL, &up );
	const float rise = m_which == 2 ? -SPIRAL_UP : SPIRAL_UP;
	SetAbsVelocity( Vector( forward.x * SPEED + up.x * rise, forward.y * SPEED + up.y * rise, -forward.z * SPEED - up.z * rise ) );
	if ( m_which == 2 )
		SetThink( &CGnDmlRocket::Spiral );
	else
		SetNextThink( TICK_NEVER_THINK );							// LittleThink only waits for a brother that is NULL, which he never is
}

// One of the pair is drawn to rockets near it. Sic: the further away they are the more, and only under conditions on the speed along y.
void CGnDmlRocket::Pull( CGnDmlRocket *rocket )
{
	for ( CBaseEntity *entity = NULL; ( entity = gEntList.FindEntityInSphere( entity, rocket->GetAbsOrigin(), 50 ) ) != NULL; )
		if ( entity->m_takedamage != DAMAGE_NO && entity != GetOwnerEntity() && entity != rocket && FClassnameIs( entity, GetClassname() ) &&
			( entity->GetAbsVelocity().y >= 1 || GetAbsVelocity().y <= -1 ) )
			rocket->SetAbsVelocity( rocket->GetAbsVelocity() + ( entity->GetAbsOrigin() - rocket->GetAbsOrigin() ) * SPIRAL_IN );
}

void CGnDmlRocket::Spiral()
{
	if ( Set( DETONATE ) == DETONATE_PROXIMITY )
	{
		if ( !m_enemy )
			m_enemy = Look();
		if ( m_enemy )
			return Hit( NULL );
	}
	if ( TimeIsUp() )
		return Hit( NULL );
	Pull( this );
	if ( m_brother )
		Pull( static_cast<CGnDmlRocket *>( m_brother.Get() ) );
	SetNextThink( gpGlobals->curtime + 0.1f );
}

//-----------------------------------------------------------------------------
// The end
//-----------------------------------------------------------------------------
void CGnDmlRocket::Bounces( float slip, float gravity )				// MOVETYPE_BOUNCE until the time is up
{
	SetTouch( &CGnDmlRocket::HitWhileTimed );
	SetThink( &CGnDmlRocket::Tumble );
	SetNextThink( gpGlobals->curtime + 0.1f );
	SetMoveType( MOVETYPE_FLYGRAVITY, MOVECOLLIDE_FLY_CUSTOM );
	m_slip = slip;
	SetGravity( gravity );
}

void CGnDmlRocket::Wait()											// RemoveThink in five seconds
{
	SetTouch( NULL );
	SetThink( &CBaseEntity::SUB_Remove );
	SetNextThink( gpGlobals->curtime + 5 );
	AddEffects( EF_NODRAW );
}

void CGnDmlRocket::Hit( CBaseEntity *other )
{
	if ( other && Passes( other ) )
		return;
	Stop();
	Vector way = GetAbsVelocity();
	VectorNormalize( way );
	const Vector from = GetAbsOrigin() - way * 32;
	trace_t tr;
	UTIL_TraceLine( from, from + way * 64, MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
	if ( other && other->IsWorld() && tr.surface.flags & SURF_SKY )	// CONTENTS_SKY
	{
		SetTouch( NULL );
		SetThink( &CBaseEntity::SUB_Remove );
		SetNextThink( gpGlobals->curtime );
		return;
	}
	if ( Set( DETONATE ) == DETONATE_TIMED && m_time >= gpGlobals->curtime )
	{
		Bounces( 0, 1.1f );
		SetAbsVelocity( GetAbsVelocity() / 3.8f );
		SetLocalAngularVelocity( QAngle( random->RandomFloat( -700, 700 ), random->RandomFloat( -700, 700 ), random->RandomFloat( -700, 700 ) ) );
		return;
	}
	if ( Set( DETONATE ) == DETONATE_TRIPPED && other && other->IsWorld() )
	{
		SetTouch( NULL );
		if ( !m_stuck )
			Stick();
		m_stuck = true;
		return;
	}
	if ( Set( PAYLOAD ) != PAYLOAD_CLUSTER )						// RocketDecal
	{
		if ( GN_IsMetal( tr.surface.name ) )
			GN_ShowScorch( tr, true );
		else if ( random->RandomInt( 0, 1 ) )						// sic: {scorch2 again, see CGnCluster
			GN_ShowScorch( tr );
	}
	Wait();
	Boom();
}

void CGnDmlRocket::HitWhileTimed( CBaseEntity *other )
{
	if ( !other->IsWorld() || m_nextSound >= gpGlobals->curtime )
		return;
	GN_Sound( this, CHAN_WEAPON, UTIL_VarArgs( "weapons/grenade_hit%d.wav", random->RandomInt( 1, 3 ) ) );
	m_nextSound = gpGlobals->curtime + 0.5f;
}

void CGnDmlRocket::Tumble()
{
	if ( !IsInWorld() )
	{
		UTIL_Remove( this );
		return;
	}
	if ( m_time - 1 < gpGlobals->curtime )
		CSoundEnt::InsertSound( SOUND_DANGER, GetAbsOrigin() + GetAbsVelocity() * ( m_time - gpGlobals->curtime ), 400, 0.1f, this );
	if ( m_time <= gpGlobals->curtime )
	{
		m_time = gpGlobals->curtime - 0.01f;						// the tests in what follows ask whether it is later than this
		if ( Set( PAYLOAD ) == PAYLOAD_CLUSTER )
			Scatter();
		else
			Hit( NULL );											// sic: it is then removed in a tenth of a second and not in five
	}
	else if ( GetWaterLevel() )
		SetAbsVelocity( GetAbsVelocity() * 0.5f );
	SetNextThink( gpGlobals->curtime + 0.1f );
}

void CGnDmlRocket::Boom()
{
	if ( Set( PAYLOAD ) == PAYLOAD_CLUSTER )
		return Scatter();
	Stop();
	const Vector at = GetAbsOrigin();
	Vector forward;
	AngleVectors( m_ownerAngles, &forward );
	ShowEffect( GN_ROCKETEXPLOSION, at - forward * 32 );
	CSprite *smoke = CSprite::SpriteCreate( "sprites/part2.vmt", at + Vector( 0, 0, 16 ), true );
	smoke->SetScale( 4 );
	smoke->AnimateAndDie( 10 );
	smoke->SetTransparency( kRenderTransAlpha, 255, 255, 255, 255, kRenderFxNoDissipation );
	const float damage = GetDamage() * ( Set( DETONATE ) == DETONATE_PROXIMITY ? 1.5f : 1 );
	GN_Sound( this, CHAN_WEAPON, UTIL_VarArgs( "weapons/kabam%d.wav", random->RandomInt( 1, 3 ) ) );
	CBaseEntity *owner = GetOwnerEntity();
	RadiusDamage( CTakeDamageInfo( this, owner ? owner : this, damage, DMG_BLAST | DMG_ALWAYSGIB ), at, damage * 2, CLASS_NONE, NULL );
}

// Where clusters and the beam of a tripmine go: away from a wall that is near. Sic: the pitch is the wrong way round in both cases.
Vector CGnDmlRocket::Away( Vector &right )
{
	const Vector at = GetAbsOrigin();
	Vector dir;
	AngleVectors( Stored(), &dir, &right, NULL );
	trace_t tr;
	UTIL_TraceLine( at, at + dir * 128, MASK_SHOT, GetOwnerEntity() ? GetOwnerEntity() : this, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction < 1 && tr.m_pEnt && !( tr.m_pEnt->GetFlags() & FL_CONVEYOR ) )
	{
		QAngle angles;
		VectorAngles( tr.plane.normal, angles );
		angles.x = -angles.x;
		AngleVectors( angles, &dir, &right, NULL );
	}
	return dir;
}

void CGnDmlRocket::Scatter()
{
	Stop();
	if ( Set( DETONATE ) == DETONATE_TIMED )
	{
		if ( m_time >= gpGlobals->curtime )
			return Bounces( 0.8f, 1 );
		SetAbsAngles( QAngle( random->RandomFloat( 70, 90 ), random->RandomFloat( -90, 90 ), 0 ) );	// Stored() turns the pitch round: up
	}
	Vector right;
	const Vector dir = Away( right );
	for ( int i = 0; i < 4; i++ )
	{
		const Vector velocity = dir * random->RandomInt( 50, 250 ) + right * random->RandomInt( -200, 200 );
		const Vector at = GetAbsOrigin() + dir * random->RandomInt( 5, 20 ) + right * random->RandomInt( -15, 15 );
		CBaseEntity *cluster = CBaseEntity::Create( "dml_cluster", at, vec3_angle, GetOwnerEntity() );
		if ( cluster )
			cluster->SetAbsVelocity( velocity );
	}
	GN_Sound( this, CHAN_ITEM, "weapons/dml_fragment.wav" );
	SetTouch( NULL );
	SetThink( NULL );
	UTIL_Remove( this );
}

//-----------------------------------------------------------------------------
// The tripmine
//-----------------------------------------------------------------------------
void CGnDmlRocket::Stick()
{
	SetMoveType( MOVETYPE_FLY );
	AddSolidFlags( FSOLID_NOT_SOLID );
	SetAbsVelocity( vec3_origin );
	SetLocalAngularVelocity( vec3_angle );
	UTIL_SetSize( this, Vector( -8, -8, -8 ), Vector( 8, 8, 8 ) );
	m_powerUp = gpGlobals->curtime + 1;
	SetThink( &CGnDmlRocket::PowerUp );
	SetNextThink( gpGlobals->curtime + 0.2f );
	Vector right;
	m_dir = Away( right );
	m_end = GetAbsOrigin() + m_dir * 2048;
	m_realOwner = GetOwnerEntity();
	QAngle angles;
	VectorAngles( -m_dir, angles );
	SetAbsAngles( angles );
}

void CGnDmlRocket::PowerUp()
{
	SetOwnerEntity( NULL );
	SetNextThink( gpGlobals->curtime + 0.1f );
	if ( gpGlobals->curtime <= m_powerUp )
		return;
	RemoveSolidFlags( FSOLID_NOT_SOLID );
	const Vector at = GetAbsOrigin();								// MakeBeam
	trace_t tr;
	UTIL_TraceLine( at, m_end, MASK_SOLID, this, COLLISION_GROUP_NONE, &tr );
	m_length = tr.fraction;
	CBeam *beam = CBeam::BeamCreate( "native/dustyred.vmt", 2 );	// 10 tenths of a unit to either side
	beam->PointEntInit( at + m_dir * 2048 * m_length, this );
	beam->SetColor( 255, 0, 0 );
	beam->SetScrollRate( 15 );										// 150 tenths
	beam->SetBrightness( 255 );
	beam->AddSpawnFlags( SF_BEAM_TEMPORARY );
	m_beam = beam;
	SetThink( &CGnDmlRocket::Watch );
}

void CGnDmlRocket::Watch()
{
	if ( !m_beam )													// after loading a game
		return PowerUp();
	trace_t tr;
	UTIL_TraceLine( GetAbsOrigin(), m_end, MASK_SOLID, this, COLLISION_GROUP_NONE, &tr );
	if ( fabs( m_length - tr.fraction ) > 0.001f )
		return SetOff();
	SetNextThink( gpGlobals->curtime + 0.1f );
}

int CGnDmlRocket::OnTakeDamage( const CTakeDamageInfo & )
{
	// Sic: one that hit a monster is hurt by its own explosion and goes off a second time
	if ( Set( DETONATE ) == DETONATE_TRIPPED && m_takedamage != DAMAGE_NO )
		SetOff();
	return 0;
}

void CGnDmlRocket::SetOff()											// Killed
{
	SetOwnerEntity( m_realOwner );
	m_takedamage = DAMAGE_NO;
	SetThink( &CGnDmlRocket::Die );
	SetNextThink( gpGlobals->curtime + random->RandomFloat( 0.1f, 0.3f ) );
	if ( m_beam )
		UTIL_Remove( m_beam );
	m_beam = NULL;
}

void CGnDmlRocket::Die()
{
	SetOwnerEntity( m_realOwner );
	Wait();
	Boom();
}

//-----------------------------------------------------------------------------
// weapon_dml: CDml
//-----------------------------------------------------------------------------
class CWeaponDml : public CGnWeapon
{
	DECLARE_CLASS( CWeaponDml, CGnWeapon );
	DECLARE_SERVERCLASS();
	DECLARE_DATADESC();
public:
	enum { IDLE, IDLEFIDGET, RELOADBOTH, RELOADLEFT, RELOADRIGHT, FIRE, CUSTOMIZE, DRAW };

	CWeaponDml()
	{
		m_side = m_firstSide = -1;
		m_spotActive = true;
		m_homingState = 1;
	}
	virtual int Id() const { return 16; }							// WEAPON_DML
	virtual void Precache()
	{
		static const char *const sounds[] = { "weapons/dml_fire.wav", "weapons/dml_reload.wav", "weapons/dml_customize.wav", "weapons/dryfire.wav",
			"weapons/dml_lock.wav", "weapons/357_cock1.wav" };
		BaseClass::Precache();
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( sounds[i] );
		UTIL_PrecacheOther( "dmlRocket" );
		UTIL_PrecacheOther( "laser_spot" );
	}
	virtual bool Deploy()
	{
		if ( Setting( FLIGHTPATH ) == FLIGHT_GUIDED )
			m_spotActive = true;
		return Raise( DRAW );
	}
	virtual bool Holster( CBaseCombatWeapon *next )
	{
		CBasePlayer *player = Player();
		m_spotActive = false;
		RemoveSpot();
		if ( player && m_sight )
			ShowSight( 0 );
		m_sight = false;
		const bool done = BaseClass::Holster( next );
		if ( player )
			player->SetNextAttack( gpGlobals->curtime + 0.5f );
		return done;
	}
	virtual void Customize( int option, int value );
	virtual void InventoryFrame()
	{
		if ( Player()->GetActiveWeapon() != this )
			RemoveSpot();
		else if ( Setting( FLIGHTPATH ) == FLIGHT_GUIDED )
			UpdateSpot();
	}
	virtual void PrimaryAttack();
	virtual void SecondaryAttack() {}
	virtual bool Reload();
	virtual void WeaponIdle();
	virtual void UpdateOnRemove()
	{
		RemoveSpot();
		BaseClass::UpdateOnRemove();
	}

private:
	void ShowSight( int state ) { GN_ShowLock( Player(), state ); }
	void SetBody( int body ) { m_body = body + ( Player()->GetAmmoCount( m_iPrimaryAmmoType ) ? 0 : 1 ); }
	void RandomBody()
	{
		static const int bodies[] = { 0, 2, 6, 8 };
		SetBody( bodies[random->RandomInt( 0, 3 )] );
	}
	void Sound( int channel, const char *file ) { GN_Sound( Player(), channel, file, random->RandomFloat( 0.95f, 1 ), 0.8f, 93 + random->RandomInt( 0, 15 ) ); }
	void UpdateSpot();
	void RemoveSpot()
	{
		if ( m_spot )
			UTIL_Remove( m_spot );
		m_spot = NULL;
	}
	CBaseEntity *FindTarget( bool homing );
	CGnDmlRocket *CreateRocket( int side );
	void FireSingle();
	void FireSpiral();

	int m_side, m_firstSide, m_homingState;
	bool m_spotActive, m_sight, m_locked;
	EHANDLE m_spot, m_target;
	float m_nextCustomize, m_lastAttack, m_nextBody;
};
LINK_ENTITY_TO_CLASS( weapon_dml, CWeaponDml );
IMPLEMENT_SERVERCLASS_ST( CWeaponDml, DT_WeaponDml )
END_SEND_TABLE()
BEGIN_DATADESC( CWeaponDml )										// as the original: not whether the sight is shown and on something
	DEFINE_FIELD( m_side, FIELD_INTEGER ),
	DEFINE_FIELD( m_firstSide, FIELD_INTEGER ),
	DEFINE_FIELD( m_homingState, FIELD_INTEGER ),
	DEFINE_FIELD( m_spotActive, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_nextCustomize, FIELD_TIME ),
	DEFINE_FIELD( m_lastAttack, FIELD_TIME ),
	DEFINE_FIELD( m_nextBody, FIELD_TIME ),
END_DATADESC()

void CWeaponDml::Customize( int option, int value )
{
	static const int most[SETTINGS] = { 2, 3, 4, 2 };
	if ( option < 1 || option > SETTINGS )
		return;
	RandomBody();
	m_target = NULL;
	if ( m_sight )
	{
		GN_ForgetAutoaim();
		m_sight = false;
		ShowSight( 0 );
	}
	m_setting[option - 1] = clamp( value, 1, most[option - 1] );	// the menu sends no others
	if ( option == FLIGHTPATH )
	{
		m_spotActive = value == FLIGHT_GUIDED;
		if ( !m_spotActive )
			RemoveSpot();
	}
	if ( m_nextCustomize < gpGlobals->curtime )
	{
		Anim( CUSTOMIZE );
		m_nextCustomize = gpGlobals->curtime + 4;
		Sound( CHAN_WEAPON, "weapons/dml_customize.wav" );
	}
}

void CWeaponDml::UpdateSpot()
{
	if ( !m_spotActive )
		return;
	CBasePlayer *player = Player();
	Vector forward;
	player->EyeVectors( &forward );
	const Vector from = player->Weapon_ShootPosition();
	trace_t tr;
	UTIL_TraceLine( from, from + forward * 8192, MASK_SHOT, player, COLLISION_GROUP_NONE, &tr );
	if ( !m_spot )
		m_spot = CBaseEntity::Create( "laser_spot", tr.endpos, vec3_angle );
	if ( m_spot )
		m_spot->SetAbsOrigin( tr.endpos );
}

CBaseEntity *CWeaponDml::FindTarget( bool homing )
{
	CBasePlayer *player = Player();
	Vector forward;
	player->EyeVectors( &forward );
	Vector dir = forward;
	if ( homing )
	{
		GnFound found;												// GetAutoaimVector( AUTOAIM_10DEGREES ), and what AutoaimDeflection tells the sight
		dir = GN_StickyAutoaim( player, 0.1736481776669f, found );
		if ( found && m_homingState != 3 && !m_locked )
			ShowSight( m_homingState = 3 );
		else if ( !found && m_homingState && !m_locked )
		{
			m_homingState = 0;
			ShowSight( 1 );
		}
		if ( ( forward - dir ).Length() > 0.05f )					// sic: past this the help is ignored
			dir = forward;
	}
	const Vector from = player->Weapon_ShootPosition();
	trace_t tr;
	UTIL_TraceLine( from, from + dir * 8192, MASK_SHOT, player, COLLISION_GROUP_NONE, &tr );
	CBaseEntity *hit = tr.allsolid ? NULL : tr.m_pEnt;
	return hit && hit->m_takedamage != DAMAGE_NO && hit->IsAlive() && hit->GetHealth() > 0 && GN_Relation( hit ) > 0 ? hit : NULL;
}

CGnDmlRocket *CWeaponDml::CreateRocket( int side )					// with OffsetRocket: to the left or right barrel, or neither
{
	CBasePlayer *player = Player();
	const QAngle angles = player->EyeAngles() + player->m_Local.m_vecPunchAngle;
	Vector forward, right, up;
	AngleVectors( angles, &forward, &right, &up );
	CGnDmlRocket *rocket = CREATE_ENTITY( CGnDmlRocket, "dmlRocket" );
	rocket->SetAbsOrigin( player->Weapon_ShootPosition() - up * 2 + right * ( side * 5 ) );
	rocket->SetAbsAngles( angles );
	rocket->SetOwnerEntity( player );
	V_memcpy( rocket->m_setting, m_setting, sizeof( m_setting ) );
	rocket->m_ownerAngles.Init( -AngleNormalize( player->EyeAngles().x ) / 3, player->EyeAngles().y, 0 );	// pev->angles of a player
	DispatchSpawn( rocket );
	rocket->SetAbsVelocity( forward * ( player->GetWaterLevel() == 3 ? 600 : SPEED ) );
	rocket->SetLocalAngularVelocity( QAngle( 0, 0, 10 ) );
	if ( Setting( DETONATE ) == DETONATE_TIMED )
		rocket->SetTime( gpGlobals->curtime + 2 );

	if ( !m_iClip1 && !player->GetAmmoCount( m_iPrimaryAmmoType ) )
		player->SetSuitUpdate( "!HEV_AMO0", false, 0 );
	m_flNextPrimaryAttack = gpGlobals->curtime + 0.75f;
	m_flTimeWeaponIdle = m_iClip1 ? gpGlobals->curtime + 5 : 0.75f;	// sic: not a time, so it idles at once
	return rocket;
}

void CWeaponDml::FireSingle()
{
	CBasePlayer *player = Player();
	m_iClip1 -= 1;
	Anim( FIRE );
	Sound( CHAN_WEAPON, "weapons/dml_fire.wav" );
	if ( !player->GetAmmoCount( m_iPrimaryAmmoType ) )
		Sound( CHAN_ITEM, "weapons/dryfire.wav" );
	player->SetAnimation( PLAYER_ATTACK1 );
	CGnDmlRocket *rocket = CreateRocket( m_side );
	m_side = -m_side;
	if ( Setting( FLIGHTPATH ) == FLIGHT_HOMING )
		rocket->m_enemy = FindTarget( true );
	player->m_Local.m_vecPunchAngle.SetX( player->m_Local.m_vecPunchAngle->x - 2 );
}

void CWeaponDml::FireSpiral()
{
	CBasePlayer *player = Player();
	if ( m_iClip1 < 2 )												// only one left: it flies straight
	{
		Anim( FIRE );
		m_iClip1 -= 1;
		Sound( CHAN_WEAPON, "weapons/dml_fire.wav" );
		CreateRocket( 0 );
		return;
	}
	m_iClip1 -= 2;
	Sound( CHAN_WEAPON, "weapons/dml_fire.wav" );
	if ( !player->GetAmmoCount( m_iPrimaryAmmoType ) )				// sic: otherwise the launcher does not move
		Anim( FIRE );
	player->SetAnimation( PLAYER_ATTACK1 );
	CGnDmlRocket *big = CreateRocket( -1 ), *little = CreateRocket( 1 );
	big->m_brother = little;
	big->m_which = 2;
	little->m_brother = big;
	little->m_which = 1;
	player->m_Local.m_vecPunchAngle.SetX( player->m_Local.m_vecPunchAngle->x - 2 );
}

void CWeaponDml::PrimaryAttack()
{
	CBasePlayer *player = Player();
	const bool targeted = Setting( LAUNCH ) == LAUNCH_TARGETED;
	m_target = NULL;
	RandomBody();
	if ( !m_iClip1 )
	{
		if ( targeted && player->GetAmmoCount( m_iPrimaryAmmoType ) && gpGlobals->curtime - m_lastAttack > 2 )
			Reload();
		else
			Empty();
		return;
	}
	m_lastAttack = gpGlobals->curtime;
	CSoundEnt::InsertSound( SOUND_COMBAT, player->GetAbsOrigin(), 1000, 0.2f, player );	// LOUD_GUN_VOLUME
	if ( targeted )													// it only fires at something
	{
		const bool homing = Setting( FLIGHTPATH ) == FLIGHT_HOMING;
		CBaseEntity *target = FindTarget( homing );
		if ( homing && target )
			ShowSight( m_homingState = 2 );
		m_flNextPrimaryAttack = gpGlobals->curtime + 0.1f;
		if ( !target )
			return;
	}
	if ( Setting( FLIGHTPATH ) == FLIGHT_SPIRAL )
		FireSpiral();
	else
		FireSingle();
}

bool CWeaponDml::Reload()
{
	CBasePlayer *player = Player();
	const int left = player->GetAmmoCount( m_iPrimaryAmmoType );
	if ( left - 2 + m_iClip1 < 1 )
		m_body = 1;
	const bool one = m_iClip1 == 1 || left < 2;
	if ( !StartReload( !one ? RELOADBOTH : m_side == -1 ? RELOADRIGHT : RELOADLEFT, 1.4f ) )
		return false;
	if ( !one )
		m_side = m_firstSide = m_firstSide == 1 ? -1 : 1;
	Sound( CHAN_ITEM, "weapons/dml_reload.wav" );
	return true;
}

void CWeaponDml::WeaponIdle()
{
	CBasePlayer *player = Player();
	const float now = gpGlobals->curtime;
	if ( Setting( FLIGHTPATH ) == FLIGHT_HOMING )
	{
		if ( !m_sight )
		{
			m_sight = true;
			ShowSight( 1 );
			m_locked = false;
			m_homingState = 1;
		}
		if ( FindTarget( true ) )
		{
			if ( !m_locked )
			{
				m_locked = true;
				ShowSight( m_homingState = 2 );
				SetBody( 4 );
				GN_Sound( player, CHAN_ITEM, "weapons/dml_lock.wav" );
				Anim( IDLE );
			}
		}
		else if ( m_locked )
		{
			m_locked = false;
			ShowSight( m_homingState = 1 );
			SetBody( 0 );
			Anim( IDLE );
		}
		CBaseEntity *target = FindTarget( true );
		if ( !target && m_target )
		{
			ShowSight( m_homingState = 1 );
			SetBody( 0 );
			Anim( IDLE );
		}
		m_target = target;
	}
	else if ( m_sight )
	{
		m_sight = false;
		ShowSight( 0 );
	}
	if ( m_nextBody < now && Setting( FLIGHTPATH ) != FLIGHT_HOMING )
	{
		RandomBody();
		m_nextBody = now + 1;
	}
	if ( now - m_lastAttack > 2 && m_iClip1 < 2 && player->GetAmmoCount( m_iPrimaryAmmoType ) )
	{
		Reload();
		return;
	}
	m_emptySound = true;
	if ( m_nextCustomize <= now && m_flTimeWeaponIdle < now )
	{
		const bool fidget = random->RandomFloat( 0, 1 ) < 0.5f;
		Anim( fidget ? IDLEFIDGET : IDLE );
		m_flTimeWeaponIdle = now + ( fidget ? random->RandomFloat( 5, 12 ) : random->RandomFloat( 3, 10 ) );
	}
}
