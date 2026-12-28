// What falls out of the sky and out of the ground: meteor.cpp, lava.cpp, volcanospew.cpp and cluster.cpp of the original
#include "cbase.h"
#include "gn_decore.h"
#include "gn_flight.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

enum { STREAKER, SMALL, LARGE };

// What flies and is gone when it meets something. In the original it is a trigger, which nothing else can bump into.
static void Flies( CBaseEntity *thing, const Vector &half )
{
	thing->SetSolid( SOLID_BBOX );
	thing->SetCollisionGroup( COLLISION_GROUP_PROJECTILE );
	thing->SetMoveType( MOVETYPE_FLY );
	UTIL_SetSize( thing, -half, half );
}
static bool Meets( CBaseEntity *thing, CBaseEntity *other ) { return !other->IsSolidFlagSet( FSOLID_TRIGGER ) && !thing->IsMarkedForDeletion(); }

//-----------------------------------------------------------------------------
// meteorchip and meteorexplosion: pictures that play once
//-----------------------------------------------------------------------------
class CGnMeteorPicture : public CSprite
{
	DECLARE_CLASS( CGnMeteorPicture, CSprite );
	DECLARE_DATADESC();
public:
	static CGnMeteorPicture *Create( const Vector &at, const char *sprite, float scale, int first, int last, float step )
	{
		CGnMeteorPicture *picture = CREATE_ENTITY( CGnMeteorPicture, "meteorexplosion" );
		picture->SetModelName( AllocPooledString( sprite ) );
		picture->SetAbsOrigin( at );
		DispatchSpawn( picture );
		picture->SetTransparency( kRenderTransAdd, 255, 255, 255, 255, kRenderFxNone );
		picture->SetScale( scale );
		picture->TurnOn();
		picture->m_flFrame = first;
		picture->m_last = last;
		picture->m_step = step;
		picture->SetThink( &CGnMeteorPicture::Play );
		picture->SetNextThink( gpGlobals->curtime + 0.1f );
		return picture;
	}
	void Play()
	{
		SetNextThink( gpGlobals->curtime + m_step );
		m_flFrame += 1;
		if ( m_flFrame >= m_last )
			UTIL_Remove( this );
	}
	virtual void Touch( CBaseEntity *other )
	{
		if ( GetMoveType() == MOVETYPE_FLY && Meets( this, other ) )
			UTIL_Remove( this );
	}
private:
	int m_last;
	float m_step;
};
LINK_ENTITY_TO_CLASS( meteorexplosion, CGnMeteorPicture );
BEGIN_DATADESC( CGnMeteorPicture )
	DEFINE_FIELD( m_last, FIELD_INTEGER ),
	DEFINE_FIELD( m_step, FIELD_FLOAT ),
	DEFINE_FUNCTION( Play ),
END_DATADESC()

//-----------------------------------------------------------------------------
// meteor: CMeteor
//-----------------------------------------------------------------------------
static void PrecacheMeteor()
{
	static const char *const models[] = { "models/rockgibsbig.mdl", "models/lavaball.mdl", "models/asteroid.mdl", "native/smoke.vmt", "sprites/impact.vmt", "sprites/chip.vmt" };
	for ( int i = 0; i < ARRAYSIZE( models ); i++ )
		CBaseEntity::PrecacheModel( models[i] );
	for ( int i = 1; i <= 3; i++ )
		CBaseEntity::PrecacheSound( UTIL_VarArgs( "meteor/meteor_hit%d.wav", i ) );
	GN_PrecacheExplosion();
}

class CGnMeteor : public CBaseAnimating
{
	DECLARE_CLASS( CGnMeteor, CBaseAnimating );
	DECLARE_DATADESC();
public:
	static CGnMeteor *Create( const Vector &at, int type, Vector dir, bool debris )	// MeteorCreate
	{
		CGnMeteor *meteor = CREATE_ENTITY( CGnMeteor, "meteor" );
		meteor->m_type = type;
		meteor->m_debris = debris;
		meteor->SetAbsOrigin( at );
		DispatchSpawn( meteor );
		dir.x += random->RandomFloat( -0.1f, 0.1f );
		meteor->SetAbsVelocity( dir * random->RandomFloat( -1600, -1200 ) );
		return meteor;
	}
	virtual void Precache() { PrecacheMeteor(); }
	virtual void Spawn()
	{
		Precache();
		SetModel( m_type == STREAKER ? "models/lavaball.mdl" : "models/asteroid.mdl" );
		const float size = m_type * 8;
		Flies( this, Vector( size, size, size ) );
		SetLocalAngularVelocity( QAngle( random->RandomFloat( -150, 150 ), random->RandomFloat( -150, 150 ), random->RandomFloat( -150, 150 ) ) );
		m_nBody = m_type == LARGE;
		if ( m_type == STREAKER )								// StartTrail
			AddEffects( EF_DIMLIGHT );							// EF_LIGHT
		else													// from its first think on
		{
			m_nRenderFX = kRenderFxGlowShell;
			SetRenderColor( 255, 130, 30, 100 );
		}
		GN_ShowOwnTrail( this, GN_PIC_SMOKE, ( m_type + 2 ) / 10.0f, m_type * 2 + 1, Vector( 224, 224, 255 ), 100 );
		SetThink( m_type == STREAKER ? &CGnMeteor::Streak : &CGnMeteor::Smoke );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	void Streak()												// it burns out between a quarter of the way and the ground
	{
		if ( !GN_InRange( GetAbsOrigin() ) )
		{
			UTIL_Remove( this );
			return;
		}
		Vector way = GetAbsVelocity();
		const float speed = VectorNormalize( way );
		trace_t tr;
		UTIL_TraceLine( GetAbsOrigin(), GetAbsOrigin() + way * 4096, MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
		const float time = ( tr.endpos - GetAbsOrigin() ).Length() / MAX( speed, 1 );
		SetThink( &CGnMeteor::BurnOut );
		SetNextThink( gpGlobals->curtime + random->RandomFloat( time * 0.25f, time ) );
	}
	void BurnOut()												// KillMeteorThink
	{
		CGnMeteorPicture *chip = CGnMeteorPicture::Create( GetAbsOrigin(), "sprites/chip.vmt", 1, random->RandomInt( 0, 10 ), 17, 0.1f );
		Flies( chip, Vector( 2, 2, 2 ) );
		chip->SetAbsVelocity( GetAbsVelocity() );
		UTIL_Remove( this );
	}
	void Smoke()												// LittleSmokingMeteorThink, BigSmokingMeteorThink
	{
		static const float puffs[2][3][2] = { { { 32, 5 }, { 128, 3 }, { 256, 1.5f } }, { { 32, 2.5f }, { 256, 7.5f }, { 512, 10 } } };
		if ( !GN_InRange( GetAbsOrigin() ) )
		{
			UTIL_Remove( this );
			return;
		}
		for ( int i = 0, side = 8; i < 3; i++, side *= 2 )
		{
			const float *puff = puffs[m_type == LARGE][i];
			GN_Smoke( GetAbsOrigin() + Vector( random->RandomInt( -side, side ), random->RandomInt( -side, side ), puff[0] ), puff[1], 20 );
		}
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	virtual void Touch( CBaseEntity *other )					// MeteorTouch
	{
		if ( !Meets( this, other ) )
			return;
		GN_RadiusDamage( CTakeDamageInfo( this, this, 50, DMG_CRUSH ), GetAbsOrigin(), 100 );
		if ( m_type != STREAKER )
		{
			Vector way = GetAbsVelocity();
			VectorNormalize( way );
			const Vector at = GetAbsOrigin() - way * ( m_type == LARGE ? random->RandomInt( 128, 156 ) : 50 );
			CBaseEntity *flash = CGnMeteorPicture::Create( at, "sprites/impact.vmt", 3 * ( m_type == LARGE ? random->RandomFloat( 0.7f, 1 ) : random->RandomFloat( 0.2f, 0.4f ) ), 0, 12, 0.075f );
			GN_Sound( flash, m_type == LARGE ? CHAN_STATIC : CHAN_WEAPON, UTIL_VarArgs( "meteor/meteor_hit%d.wav", random->RandomInt( 1, 3 ) ), 1, m_type == LARGE ? 0.8f : 1 );
			if ( m_debris )
				Debris( at );
		}
		UTIL_Remove( this );
	}
	void Debris( Vector at )
	{
		for ( int i = random->RandomInt( 5, 10 ); i > 0; i-- )	// sic: the later ones live longer
		{
			at += Vector( random->RandomInt( -5, 5 ), random->RandomInt( -5, 5 ), random->RandomInt( -5, 5 ) );
			const Vector velocity( random->RandomInt( -200, 200 ), random->RandomInt( -200, 200 ), random->RandomInt( -300, -100 ) );
			GN_ShowModel( at, velocity, GetAbsAngles().y, m_type == LARGE ? "models/rockgibsbig.mdl" : "models/lavaball.mdl", ( 60 / i ) * 0.1f );
		}
	}
private:
	int m_type;
	bool m_debris;
};
LINK_ENTITY_TO_CLASS( meteor, CGnMeteor );
BEGIN_DATADESC( CGnMeteor )
	DEFINE_FIELD( m_type, FIELD_INTEGER ),
	DEFINE_FIELD( m_debris, FIELD_BOOLEAN ),
	DEFINE_FUNCTION( Streak ),
	DEFINE_FUNCTION( BurnOut ),
	DEFINE_FUNCTION( Smoke ),
END_DATADESC()

//-----------------------------------------------------------------------------
// meteor_god: lets them fall. meteor_target: one of them
//-----------------------------------------------------------------------------
class CGnMeteorGod : public CPointEntity
{
	DECLARE_CLASS( CGnMeteorGod, CPointEntity );
	DECLARE_DATADESC();
public:
	CGnMeteorGod() : m_on( true ), m_debris( 0 ), m_streakers( 1 ), m_smalls( 1 ), m_larges( 1 ), m_x( 0 ), m_y( 0 ), m_min( 1 ), m_max( 5 ), m_pitch( -90 ) {}
	virtual void Precache() { PrecacheMeteor(); }
	virtual void Spawn()
	{
		Precache();
		BaseClass::Spawn();
		m_on = !HasSpawnFlags( 1 );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	virtual void Think()
	{
		SetNextThink( gpGlobals->curtime + random->RandomFloat( m_min, m_max ) );
		if ( !m_on )
			return;
		const Vector at = GetAbsOrigin() + Vector( random->RandomInt( -m_x, m_x ), random->RandomInt( -m_y, m_y ), 0 );
		const int pick = random->RandomInt( 0, m_streakers + m_smalls + m_larges );
		Vector dir;
		AngleVectors( QAngle( m_pitch, GetAbsAngles().y, 0 ), &dir );
		CGnMeteor::Create( at, pick <= m_streakers ? STREAKER : pick <= m_streakers + m_smalls ? SMALL : LARGE, dir, m_debris != 1 );	// sic: 1 turns it off
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float ) { m_on = !m_on; }
private:
	bool m_on;
	int m_debris, m_streakers, m_smalls, m_larges;
	float m_x, m_y, m_min, m_max, m_pitch;
};
LINK_ENTITY_TO_CLASS( meteor_god, CGnMeteorGod );
BEGIN_DATADESC( CGnMeteorGod )
	DEFINE_FIELD( m_on, FIELD_BOOLEAN ),
	DEFINE_KEYFIELD( m_debris, FIELD_INTEGER, "debris" ),
	DEFINE_KEYFIELD( m_streakers, FIELD_INTEGER, "typestreak" ),
	DEFINE_KEYFIELD( m_smalls, FIELD_INTEGER, "typesmall" ),
	DEFINE_KEYFIELD( m_larges, FIELD_INTEGER, "typelarge" ),
	DEFINE_KEYFIELD( m_x, FIELD_FLOAT, "dropsizex" ),
	DEFINE_KEYFIELD( m_y, FIELD_FLOAT, "dropsizey" ),
	DEFINE_KEYFIELD( m_min, FIELD_FLOAT, "mindropfreq" ),
	DEFINE_KEYFIELD( m_max, FIELD_FLOAT, "maxdropfreq" ),
	DEFINE_KEYFIELD( m_pitch, FIELD_FLOAT, "pitch" ),
END_DATADESC()

class CGnMeteorTarget : public CPointEntity
{
	DECLARE_CLASS( CGnMeteorTarget, CPointEntity );
	DECLARE_DATADESC();
public:
	virtual bool KeyValue( const char *key, const char *value )
	{
		if ( !FStrEq( key, "pitch" ) )
			return BaseClass::KeyValue( key, value );
		SetLocalAngles( QAngle( atof( value ), GetLocalAngles().y, GetLocalAngles().z ) );
		return true;
	}
	virtual void Precache() { PrecacheMeteor(); }
	virtual void Spawn()
	{
		Precache();
		BaseClass::Spawn();
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float )
	{
		if ( IsMarkedForDeletion() )
			return;
		Vector forward;
		GetVectors( &forward, NULL, NULL );
		const Vector at = GetAbsOrigin();
		trace_t tr;
		UTIL_TraceLine( at, at + forward * m_height, MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
		CGnMeteor::Create( tr.fraction < 1 ? tr.endpos - forward * 64 : at + forward * m_height, m_type, forward, false )->SetAbsVelocity( forward * -1400 );
		UTIL_Remove( this );
	}
private:
	float m_height;
	int m_type;
};
LINK_ENTITY_TO_CLASS( meteor_target, CGnMeteorTarget );
BEGIN_DATADESC( CGnMeteorTarget )
	DEFINE_KEYFIELD( m_height, FIELD_FLOAT, "heightabove" ),
	DEFINE_KEYFIELD( m_type, FIELD_INTEGER, "type" ),
END_DATADESC()

//-----------------------------------------------------------------------------
// lava_god and its lava, entity_volcanospew
//-----------------------------------------------------------------------------
class CGnLava : public CBaseAnimating
{
	DECLARE_CLASS( CGnLava, CBaseAnimating );
public:
	virtual void Precache()
	{
		PrecacheModel( "models/lavaball.mdl" );
		PrecacheModel( "native/laserbeam.vmt" );
	}
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/lavaball.mdl" );
		Flies( this, vec3_origin );
		SetMoveType( MOVETYPE_FLYGRAVITY );
		SetGravity( random->RandomFloat( 0.5f, 1.25f ) );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	virtual void Think()
	{
		SetNextThink( gpGlobals->curtime + 0.1f );
		GN_ShowParticles( GetAbsOrigin(), Vector( 0, 0, -1 ), 2, 20 );
	}
	virtual void Touch( CBaseEntity *other )
	{
		if ( Meets( this, other ) )
			UTIL_Remove( this );
	}
};
LINK_ENTITY_TO_CLASS( lava, CGnLava );

class CGnLavaGod : public CPointEntity
{
	DECLARE_CLASS( CGnLavaGod, CPointEntity );
	DECLARE_DATADESC();
public:
	virtual void Precache() { UTIL_PrecacheOther( "lava" ); }
	virtual void Spawn()
	{
		Precache();
		BaseClass::Spawn();
		m_on = !HasSpawnFlags( 1 );
		SetNextThink( gpGlobals->curtime + 1 );
	}
	virtual void Think()
	{
		SetNextThink( gpGlobals->curtime + random->RandomFloat( m_min, m_max ) );
		if ( !m_on )
			return;
		const Vector at = GetAbsOrigin() + Vector( random->RandomFloat( -1, 1 ), random->RandomFloat( -1, 1 ), 0 ) * random->RandomInt( 0, m_radius );
		CBaseEntity *lava = CBaseEntity::Create( "lava", at, vec3_angle );
		Vector velocity = Vector( random->RandomFloat( -1, 1 ), random->RandomFloat( -1, 1 ), 0 ) * random->RandomInt( 50, 100 );
		velocity.z = random->RandomFloat( 25, m_speed );
		lava->SetAbsVelocity( velocity );
		GN_ShowOwnTrail( lava, GN_PIC_LASERBEAM, 0.6f, random->RandomInt( 2, 6 ), Vector( random->RandomInt( 160, 240 ), random->RandomInt( 20, 80 ), random->RandomInt( 0, 24 ) ), random->RandomInt( 100, 130 ) );
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float ) { m_on = !m_on; }
private:
	bool m_on;
	float m_radius, m_min, m_max, m_speed;
};
LINK_ENTITY_TO_CLASS( lava_god, CGnLavaGod );
BEGIN_DATADESC( CGnLavaGod )
	DEFINE_FIELD( m_on, FIELD_BOOLEAN ),
	DEFINE_KEYFIELD( m_radius, FIELD_FLOAT, "dropradius" ),
	DEFINE_KEYFIELD( m_min, FIELD_FLOAT, "mindropfreq" ),
	DEFINE_KEYFIELD( m_max, FIELD_FLOAT, "maxdropfreq" ),
	DEFINE_KEYFIELD( m_speed, FIELD_FLOAT, "maxvelocity" ),
END_DATADESC()

class CGnVolcanoSpew : public CPointEntity
{
	DECLARE_CLASS( CGnVolcanoSpew, CPointEntity );
	DECLARE_DATADESC();
public:
	virtual void Precache() { PrecacheModel( "sprites/lavaslop.vmt" ); }
	virtual void Spawn()
	{
		Precache();
		BaseClass::Spawn();
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	virtual void Think()										// SprayLava
	{
		if ( m_sprays++ > 5 )
		{
			UTIL_Remove( this );
			return;
		}
		GN_ShowSpray( GetAbsOrigin(), Vector( 0, 0, 1 ), "sprites/lavaslop.vmt", 10, 200, 1.5f );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
private:
	int m_sprays;
};
LINK_ENTITY_TO_CLASS( entity_volcanospew, CGnVolcanoSpew );
BEGIN_DATADESC( CGnVolcanoSpew )
	DEFINE_FIELD( m_sprays, FIELD_INTEGER ),
END_DATADESC()

//-----------------------------------------------------------------------------
// entity_clustergod, env_clusterExplosion: they throw the DML's clusters
//-----------------------------------------------------------------------------
class CGnClusterGod : public CPointEntity
{
	DECLARE_CLASS( CGnClusterGod, CPointEntity );
	DECLARE_DATADESC();
public:
	bool IsGod() { return FClassnameIs( this, "entity_clustergod" ); }
	virtual void Precache()
	{
		UTIL_PrecacheOther( "dml_cluster" );
		PrecacheModel( "models/artillary.mdl" );
	}
	virtual void Spawn()
	{
		Precache();
		BaseClass::Spawn();
		if ( IsGod() )
			SetNextThink( gpGlobals->curtime + 0.1f );
	}
	virtual void Think()
	{
		Throw( 4 );
		UTIL_Remove( this );
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float )
	{
		if ( IsGod() || IsMarkedForDeletion() )
			return;
		Throw( m_count );
		if ( !HasSpawnFlags( 2 ) )
			UTIL_Remove( this );
	}
private:
	void Throw( int count )
	{
		const Vector at = GetAbsOrigin();
		Vector dir, right;
		AngleVectors( QAngle( random->RandomFloat( -90, -70 ), random->RandomFloat( -90, 90 ), 0 ), &dir, &right, NULL );
		trace_t tr;
		UTIL_TraceLine( at, at + dir * 128, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
		if ( tr.fraction < 1 && tr.m_pEnt && !( tr.m_pEnt->GetFlags() & FL_CONVEYOR ) )
		{
			QAngle angles;
			VectorAngles( tr.plane.normal, angles );
			angles.x = -angles.x;								// sic
			AngleVectors( angles, &dir, &right, NULL );
		}
		for ( int i = 0; i < count; i++ )
		{
			const Vector velocity = dir * random->RandomInt( 50, 250 ) + right * random->RandomInt( -200, 200 );
			const Vector from = at + dir * random->RandomInt( 5, 20 ) + right * random->RandomInt( -15, 15 );
			CGnExplosive *cluster = dynamic_cast<CGnExplosive *>( CBaseEntity::Create( "dml_cluster", from, vec3_angle, GetOwnerEntity() ) );
			if ( !cluster )
				continue;
			cluster->SetAbsVelocity( velocity );
			if ( IsGod() )
			{
				cluster->SetModel( "models/artillary.mdl" );
				UTIL_SetSize( cluster, vec3_origin, vec3_origin );
			}
			else
				cluster->SetDamage( m_damage );
		}
	}
	int m_damage, m_count;
};
LINK_ENTITY_TO_CLASS( entity_clustergod, CGnClusterGod );
LINK_ENTITY_TO_CLASS( env_clusterExplosion, CGnClusterGod );
BEGIN_DATADESC( CGnClusterGod )
	DEFINE_KEYFIELD( m_damage, FIELD_INTEGER, "clusterDamage" ),
	DEFINE_KEYFIELD( m_count, FIELD_INTEGER, "numGrenades" ),
END_DATADESC()
