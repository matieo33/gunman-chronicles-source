// Hand grenade, demoman's mine and demoman's rocket: ggrenade.cpp and demoman.cpp of the original on Source's movement and damage.
#include "cbase.h"
#include "baseanimating.h"
#include "soundent.h"
#include "Sprite.h"
#include "te_effect_dispatch.h"
#include "gamerules.h"
#include "movevars_shared.h"
#include "gunman/native/gn_native.h"
#include "gn_level.h"
#include "gn_gauss.h"
#include "gn_explosive.h"
#include "gn_monster.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static void Effect( GnEffect what, const Vector &at, float scale, float framerate )
{
	CEffectData data;
	data.m_nColor = what;
	data.m_vOrigin = at;
	data.m_flScale = scale;
	data.m_flMagnitude = framerate;
	CDisablePredictionFiltering all;						// nothing is predicted here
	DispatchEffect( "GnGauss", data );
}

void GN_ShowEffect( GnEffect what, const Vector &at, float scale, float framerate ) { Effect( what, at, scale, framerate ); }
void GN_Sparks( const Vector &at ) { Effect( GN_SPARKS, at, 0, 0 ); }
void GN_Smoke( const Vector &at, float scale, float framerate ) { Effect( GN_SMOKE, at, scale, framerate ); }

static void Send( const CEffectData &data )
{
	CDisablePredictionFiltering all;
	DispatchEffect( "GnGauss", data );
}

void GN_ShowFireball( const Vector &at, const char *sprite, float scale, float framerate, int flags )
{
	CEffectData data;
	data.m_nColor = GN_FIREBALL;
	data.m_vOrigin = at;
	data.m_nHitBox = modelinfo->GetModelIndex( sprite );
	data.m_flScale = scale;
	data.m_flMagnitude = framerate;
	data.m_fFlags = flags;
	Send( data );
}

void GN_ShowSphere( const Vector &at, float radius, float step, int light, int fade, int flags, float shake, float fadeTime, float hold )
{
	CEffectData data;										// EV_SphereExplode
	data.m_nColor = GN_SPHERE;
	data.m_vOrigin = at;
	data.m_flRadius = radius;
	data.m_flMagnitude = step;
	data.m_flScale = light;
	data.m_nHitBox = fade;
	data.m_fFlags = flags;
	Send( data );
	if ( shake )
		UTIL_ScreenShake( at, 25, 150, shake, 3600, SHAKE_START );
	if ( fadeTime )											// sic: no key sets the colour
	{
		const color32 black = { 0, 0, 0, 150 };
		UTIL_ScreenFadeAll( black, fadeTime, hold, FFADE_IN );
	}
}

void GN_ShowImplosion( const Vector &at, float radius, int count, float life )
{
	CEffectData data;
	data.m_nColor = GN_IMPLOSION;
	data.m_vOrigin = at;
	data.m_flRadius = radius;
	data.m_nHitBox = count;
	data.m_flScale = life;
	Send( data );
}

void GN_ShowModel( const Vector &at, const Vector &velocity, float yaw, const char *model, float life )
{
	CEffectData data;
	data.m_nColor = GN_MODEL;
	data.m_vOrigin = at;
	data.m_vStart = velocity;
	data.m_vAngles.y = yaw;
	data.m_nHitBox = modelinfo->GetModelIndex( model );
	data.m_flScale = life;
	Send( data );
}

void GN_ShowBreak( const Vector &at, const Vector &size, const Vector &velocity, int random_, const char *model, int count, float life, int flags )
{
	CPVSFilter near_( at );
	te->BreakModel( near_, 0, at, vec3_angle, size, velocity, modelinfo->GetModelIndex( model ), random_, count, life, flags );
}

void GN_ShowOwnTrail( CBaseEntity *entity, GnPicture picture, float life, float width, const Vector &color, float light, int attachment )
{
	CEffectData data;
	data.m_nColor = GN_OWNTRAIL;
	data.m_nEntIndex = entity->entindex();
	data.m_nAttachmentIndex = attachment;
	data.m_vOrigin = entity->GetAbsOrigin();
	data.m_nHitBox = picture;
	data.m_flMagnitude = life * 10;
	data.m_flRadius = width;
	data.m_vStart = color;
	data.m_flScale = light / 255;
	CBroadcastRecipientFilter all;
	CDisablePredictionFiltering send;
	te->DispatchEffect( all, 0, data.m_vOrigin, "GnGauss", data );
}

void GN_ShowParticles( const Vector &at, const Vector &way, int color, int count )
{
	CEffectData data;
	data.m_nColor = GN_PARTICLES;
	data.m_vOrigin = at;
	data.m_vStart = way;
	data.m_nHitBox = color;
	data.m_nDamageType = count;
	Send( data );
}

void GN_ShowBolt( const Vector &from, const Vector &to, const char *sprite, float life, int width, int noise, int r, int g, int b, int light, int speed )
{
	CPVSFilter near_( from );
	te->BeamPoints( near_, 0, &from, &to, modelinfo->GetModelIndex( sprite ), 0, 0, 0, life, width * 0.2f, width * 0.2f, 0, noise * 0.01f, r, g, b, light, speed );
}

// RadiusDamage, combat.cpp. Source's meets the box around somebody, not his body, and is stronger for that; and knows nothing of where it hit.
Vector GN_BodyTarget( CBaseEntity *victim )
{
	if ( CBaseEntity *tank = GN_TankOf( victim ) )
		return tank->GetAbsOrigin();
	Vector to = victim->WorldSpaceCenter();
	if ( victim->IsPlayer() )
		return to + ( victim->GetViewOffset() - Vector( 0, 0, victim->GetFlags() & FL_DUCKING ? 18 : 36 ) ) * random->RandomFloat( 0.5f, 1.1f );
	if ( !victim->MyNPCPointer() )
		return to;
	CGnMonster *monster = dynamic_cast<CGnMonster *>( victim );
	return ( monster ? monster->Core() : to ) * 0.75f + victim->EyePosition() * 0.25f;
}

// Acid is for people and base for aliens, everybody else takes half
static void Chemical( CTakeDamageInfo &info, int chemical, CBaseEntity *victim )
{
	const int kind = GN_KindOf( victim );
	const bool alien = kind == GN_ALIEN_BEAK || kind == GN_ALIEN_TUBE, human = kind == GN_PLAYER || kind == GN_HUMAN_PASSIVE || kind == GN_HUMAN_MILITARY;
	info.ScaleDamage( chemical == 1 ? ( human ? 1 : 0.5f ) : chemical == 2 ? ( alien ? 1 : 0.5f ) : chemical == 5 ? 0.25f : 0.8f );
	info.SetDamageType( chemical == 1 ? DMG_ACID | DMG_NEVERGIB : chemical == 2 ? DMG_BURN | DMG_NEVERGIB : chemical == 5 ? DMG_BLAST | DMG_NEVERGIB : DMG_BLAST );
}

void GN_RadiusDamage( const CTakeDamageInfo &info, const Vector &at, float radius, int chemical )
{
	const float falloff = radius ? info.GetDamage() / radius : 1;
	const bool water = ( UTIL_PointContents( at ) & MASK_WATER ) != 0;
	const Vector from = at + Vector( 0, 0, 1 );
	const Vector reach( radius, radius, radius );
	CBaseEntity *victims[1024];
	const int count = UTIL_EntitiesInBox( victims, ARRAYSIZE( victims ), from - reach, from + reach, 0 );
	for ( int i = 0; i < count; i++ )
	{
		CBaseEntity *victim = victims[i];
		Vector mins, maxs, nearest;
		victim->CollisionProp()->WorldSpaceSurroundingBounds( &mins, &maxs );	// pev->absmin and absmax: some have made theirs much larger (SetObjectCollisionBox)
		if ( victim->CollisionProp()->GetSurroundingBoundsType() != USE_SPECIFIED_BOUNDS )
			victim->CollisionProp()->WorldSpaceAABB( &mins, &maxs );
		CalcClosestPointOnAABB( mins, maxs, from, nearest );
		if ( from.DistTo( nearest ) > radius )
			continue;
		if ( victim->m_takedamage == DAMAGE_NO || victim->GetWaterLevel() == ( water ? 0 : 3 ) )
			continue;
		const Vector to = GN_BodyTarget( victim );
		trace_t tr;
		UTIL_TraceLine( from, to, MASK_SHOT, info.GetInflictor(), COLLISION_GROUP_NONE, &tr );
		if ( tr.fraction != 1 && tr.m_pEnt != victim )
			continue;
		if ( tr.startsolid )
		{
			tr.endpos = from;
			tr.fraction = 0;
		}
		CTakeDamageInfo mine = info;
		mine.SetDamage( MAX( info.GetDamage() - ( from - tr.endpos ).Length() * falloff, 0 ) );
		mine.SetDamagePosition( from );
		if ( chemical )
			Chemical( mine, chemical, victim );
		Vector dir = to - from;
		VectorNormalize( dir );
		CalculateExplosiveDamageForce( &mine, dir, from );
		if ( tr.fraction == 1 || chemical )
		{
			victim->TakeDamage( mine );
			continue;
		}
		ClearMultiDamage();
		victim->DispatchTraceAttack( mine, dir, &tr );
		ApplyMultiDamage();
	}
}

void GN_PrecacheExplosion()
{
	for ( int i = 1; i <= 4; i++ )
		CBaseEntity::PrecacheModel( UTIL_VarArgs( "sprites/explosion%d.vmt", i ) );
	CBaseEntity::PrecacheModel( "sprites/steam1.vmt" );
	for ( int i = 1; i <= 3; i++ )
	{
		CBaseEntity::PrecacheSound( UTIL_VarArgs( "weapons/debris%d.wav", i ) );
		CBaseEntity::PrecacheSound( UTIL_VarArgs( "weapons/explode%d.wav", i + 2 ) );
	}
	engine->PrecacheDecal( "decals/gunman/scorch1" );
	CBaseEntity::PrecacheModel( "sprites/richo1.vmt" );
}

//-----------------------------------------------------------------------------
// spark_shower: CShower, explode.cpp
//-----------------------------------------------------------------------------
class CGnShower : public CPointEntity
{
	DECLARE_CLASS( CGnShower, CPointEntity );
public:
	virtual int ObjectCaps() { return FCAP_DONT_SAVE; }
	virtual void Spawn()
	{
		Vector velocity;
		GetVectors( &velocity, NULL, NULL );
		velocity *= random->RandomFloat( 200, 300 );
		velocity.x += random->RandomFloat( -100, 100 );
		velocity.y += random->RandomFloat( -100, 100 );
		velocity.z += velocity.z >= 0 ? 200 : -200;
		SetAbsVelocity( velocity );
		SetMoveType( MOVETYPE_FLYGRAVITY, MOVECOLLIDE_FLY_BOUNCE );
		SetElasticity( 1 );									// Touch slows it down
		SetGravity( 0.5f );
		SetSolid( SOLID_NONE );
		UTIL_SetSize( this, vec3_origin, vec3_origin );
		m_time = random->RandomFloat( 0.5f, 1.5f );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	virtual void Think()
	{
		Effect( GN_SPARKS, GetAbsOrigin(), 0, 0 );
		m_time -= 0.1f;
		if ( m_time > 0 )
			SetNextThink( gpGlobals->curtime + 0.1f );
		else
			UTIL_Remove( this );
		SetGroundEntity( NULL );
	}
	virtual void Touch( CBaseEntity * )
	{
		SetAbsVelocity( GetAbsVelocity() * ( GetFlags() & FL_ONGROUND ? 0.1f : 0.6f ) );
		if ( GetAbsVelocity().Length2DSqr() < 10 )
			m_time = 0;
	}
private:
	float m_time;
};
LINK_ENTITY_TO_CLASS( gn_spark_shower, CGnShower );

//-----------------------------------------------------------------------------
BEGIN_DATADESC( CGnExplosive )
	DEFINE_FIELD( m_exploded, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_damage, FIELD_FLOAT ),
	DEFINE_FIELD( m_time, FIELD_TIME ),
	DEFINE_FIELD( m_warned, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_nextHit, FIELD_TIME ),
	DEFINE_FIELD( m_slip, FIELD_FLOAT ),
	DEFINE_FIELD( m_grounded, FIELD_BOOLEAN ),
	DEFINE_FUNCTION( Detonate ),
	DEFINE_ENTITYFUNC( Bounce ),
	DEFINE_FUNCTION( Smoke ),
END_DATADESC()

void CGnExplosive::Precache()
{
	GN_PrecacheExplosion();
	BaseClass::Precache();
}

int CGnExplosive::OnTakeDamage( const CTakeDamageInfo &info )
{
	if ( m_takedamage == DAMAGE_NO || m_exploded )
		return 0;
	m_iHealth -= info.GetDamage();
	if ( m_iHealth <= 0 )
		Event_Killed( info );
	return 1;
}

void CGnExplosive::Event_Killed( const CTakeDamageInfo & )		// Killed. Later in the same tick, so that two mines do not go off within each other
{
	m_takedamage = DAMAGE_NO;
	SetThink( &CGnExplosive::Detonate );
	SetNextThink( gpGlobals->curtime );
}

void CGnExplosive::Detonate()
{
	trace_t tr;
	const Vector from = GetAbsOrigin() + Vector( 0, 0, 8 );
	UTIL_TraceLine( from, from - Vector( 0, 0, 40 ), MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
	Explode( tr );
}

void CGnExplosive::Explode( const trace_t &tr )
{
	if ( m_exploded )
		return;
	m_exploded = true;
	Stop();
	const float damage = GetDamage();
	AddEffects( EF_NODRAW );
	AddSolidFlags( FSOLID_NOT_SOLID );
	m_takedamage = DAMAGE_NO;
	SetTouch( NULL );
	Vector at = GetAbsOrigin();
	if ( tr.fraction != 1 )										// Pull out of the wall a bit
		SetAbsOrigin( at = tr.endpos + tr.plane.normal * ( damage - 24 ) * 0.6f );
	const bool water = ( UTIL_PointContents( at ) & MASK_WATER ) != 0;
	Effect( GN_EXPLOSION, at, BlastScale(), 20 );
	CSoundEnt::InsertSound( SOUND_COMBAT, at, 1024, 3 );
	CBaseEntity *owner = GetOwnerEntity();
	SetOwnerEntity( NULL );										// can't traceline attack owner if this is set
	GN_RadiusDamage( CTakeDamageInfo( this, owner ? owner : this, damage, DMG_BLAST ), at, damage * 2.5f );
	if ( random->RandomInt( 0, 1 ) )							// sic: the other half asks for {scorch2, which decals.wad has not got
		GN_ShowScorch( tr );
	GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "weapons/debris%d.wav", random->RandomInt( 1, 3 ) ), 0.55f );
	SetMoveType( MOVETYPE_NONE );
	SetAbsVelocity( vec3_origin );
	SetThink( &CGnExplosive::Smoke );
	SetNextThink( gpGlobals->curtime + 0.3f );
	if ( !water )
	{
		QAngle angles;
		VectorAngles( tr.plane.normal, angles );
		for ( int i = random->RandomInt( 0, 3 ); i > 0; i-- )
			CBaseEntity::Create( "gn_spark_shower", at, angles, NULL );
	}
}

void CGnExplosive::Bounce( CBaseEntity *other )
{												// CGrenade::BounceTouch
	if ( other == GetOwnerEntity() )
		return;
	const Vector velocity = GetAbsVelocity();
	if ( m_nextHit < gpGlobals->curtime && velocity.Length() > 100 )
	{
		if ( GetOwnerEntity() && other->m_takedamage != DAMAGE_NO )
			other->TakeDamage( CTakeDamageInfo( this, GetOwnerEntity(), 1, DMG_CLUB ) );
		m_nextHit = gpGlobals->curtime + 1;
	}
	if ( !m_warned && Vector( velocity.x, velocity.y, velocity.z * 0.45f ).Length() <= 60 )
	{
		CSoundEnt::InsertSound( SOUND_DANGER, GetAbsOrigin(), GetDamage() / 0.4f, 0.3f, this );
		m_warned = true;
	}
	if ( m_grounded )
		SetAbsVelocity( velocity * 0.8f );
	else if ( velocity.Length() > 24 )
		GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "weapons/grenade_hit%d.wav", random->RandomInt( 1, 3 ) ), 0.25f );
	const float rate = MIN( velocity.Length() / 200, 1.0f );
	SetPlaybackRate( rate < 0.5f ? 0 : rate );
}
// SV_Physics_Toss (hw.dll) for MOVETYPE_BOUNCE: only the speed into the wall is turned round, what slides along it stays. True: it goes on
bool GN_Bounce( CBaseEntity *thing, const trace_t &trace, float slip, bool *grounded )
{
	const Vector &normal = trace.plane.normal;
	Vector velocity = thing->GetAbsVelocity();
	velocity -= normal * ( DotProduct( velocity, normal ) * ( 2 - slip ) );
	for ( int i = 0; i < 3; i++ )
		if ( fabs( velocity[i] ) < 0.1f )
			velocity[i] = 0;
	const float speed = velocity.LengthSqr();
	if ( normal.z > 0.7f && velocity.z < sv_gravity.GetFloat() * gpGlobals->frametime )
		velocity.z = 0;
	if ( grounded )
		*grounded = normal.z > 0.7f && velocity.z == 0;				// FL_ONGROUND, which Source would stop it with
	thing->SetAbsVelocity( velocity );
	if ( normal.z <= 0.7f )
		return false;
	if ( speed >= 900 )
		return true;
	thing->SetGroundEntity( trace.m_pEnt );
	thing->SetAbsVelocity( vec3_origin );
	thing->SetLocalAngularVelocity( vec3_angle );
	return false;
}

void CGnExplosive::ResolveFlyCollisionCustom( trace_t &trace, Vector & )
{
	trace_t push;
	if ( GN_Bounce( this, trace, m_slip, &m_grounded ) )
		PhysicsPushEntity( GetAbsVelocity() * ( ( 1 - trace.fraction ) * gpGlobals->frametime * 0.9f ), &push );
}

void CGnExplosive::Smoke()
{
	const Vector at = GetAbsOrigin();
	if ( UTIL_PointContents( at ) & MASK_WATER )
		UTIL_Bubbles( at - Vector( 64, 64, 64 ), at + Vector( 64, 64, 64 ), 100 );
	else
		GN_Smoke( at, MAX( (int)( ( GetDamage() - 50 ) * 0.8f ), 20 ) * 0.1f, 12 );
	UTIL_Remove( this );
}

//-----------------------------------------------------------------------------
// The hand grenade that the demoman throws: CGrenade::ShootTimed
//-----------------------------------------------------------------------------
class CGnGrenade : public CGnExplosive
{
	DECLARE_CLASS( CGnGrenade, CGnExplosive );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "models/w_grenade.mdl" );
		for ( int i = 1; i <= 3; i++ )
			PrecacheSound( UTIL_VarArgs( "weapons/grenade_hit%d.wav", i ) );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/w_grenade.mdl" );
		SetSolid( SOLID_BBOX );
		SetMoveType( MOVETYPE_FLYGRAVITY, MOVECOLLIDE_FLY_CUSTOM );	// MOVETYPE_BOUNCE
		UTIL_SetSize( this, vec3_origin, vec3_origin );
		SetCollisionGroup( COLLISION_GROUP_PROJECTILE );
		SetGravity( 0.5f );
		m_slip = 0.8f;
		SetDamage( 100 );
		m_takedamage = DAMAGE_NO;
		ResetSequence( 0 );										// it asks for 3 to 6, but the model has only this one
		SetTouch( &CGnExplosive::Bounce );
		SetThink( &CGnGrenade::Tumble );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	void Tumble()
	{
		if ( !IsInWorld() )
		{
			UTIL_Remove( this );
			return;
		}
		StudioFrameAdvance();
		SetNextThink( gpGlobals->curtime + 0.1f );
		if ( m_time - 1 < gpGlobals->curtime )
			CSoundEnt::InsertSound( SOUND_DANGER, GetAbsOrigin() + GetAbsVelocity() * ( m_time - gpGlobals->curtime ), 400, 0.1f, this );
		if ( m_time <= gpGlobals->curtime )
			SetThink( &CGnExplosive::Detonate );
	}
	void Fuse( float time ) { m_time = gpGlobals->curtime + time; }
};
LINK_ENTITY_TO_CLASS( gn_grenade, CGnGrenade );
BEGIN_DATADESC( CGnGrenade )
	DEFINE_FUNCTION( Tumble ),
END_DATADESC()

void GN_ThrowGrenade( CBaseEntity *owner, const Vector &from, const Vector &velocity, float time )
{
	QAngle angles;
	VectorAngles( velocity, angles );
	CGnGrenade *grenade = static_cast<CGnGrenade *>( CBaseEntity::Create( "gn_grenade", from, angles, owner ) );
	if ( !grenade )
		return;
	grenade->SetAbsVelocity( velocity );
	grenade->Fuse( time );
}

//-----------------------------------------------------------------------------
// demoman_mine: CDemomanMine
//-----------------------------------------------------------------------------
class CGnMine : public CGnExplosive
{
	DECLARE_CLASS( CGnMine, CGnExplosive );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "models/demomine.mdl" );
		PrecacheModel( "sprites/camled.vmt" );
		PrecacheSound( "weapons/dml_lock.wav" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/demomine.mdl" );
		SetSolid( SOLID_BBOX );
		SetMoveType( MOVETYPE_FLYGRAVITY );
		UTIL_SetSize( this, Vector( -4, -4, 0 ), Vector( 4, 4, 8 ) );
		SetDamage( GN_Skill( "sk_mine_d" ) );
		m_takedamage = DAMAGE_YES;
		m_iHealth = 0;											// any hit sets it off
		ResetSequence( 0 );
		SetThink( &CGnMine::Wait );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	virtual GnKind Kind() { return GN_HUMAN_MILITARY; }
	virtual void Stop()
	{
		if ( m_led )
			UTIL_Remove( m_led );
		m_led = NULL;
	}
	void Wait()													// WaitToExplode
	{
		if ( !m_warned )
		{
			SetNextThink( gpGlobals->curtime + 0.3f );
			Look();
			return;
		}
		if ( !m_led )
		{
			CSprite *led = CSprite::SpriteCreate( "sprites/camled.vmt", GetAbsOrigin() + Vector( 0, 0, 4 ), true );
			led->SetTransparency( kRenderTransAdd, 255, 255, 255, 255, kRenderFxNone );
			led->SetScale( 0.4f );
			led->TurnOn();
			m_led = led;
		}
		if ( gpGlobals->curtime > m_blink )
		{
			GN_Sound( this, CHAN_ITEM, "weapons/dml_lock.wav" );
			if ( m_led->IsEffectActive( EF_NODRAW ) )
				m_led->RemoveEffects( EF_NODRAW );
			else
				m_led->AddEffects( EF_NODRAW );
			m_blink = gpGlobals->curtime + ( m_time - gpGlobals->curtime ) / 20;	// faster as the time runs out
		}
		SetNextThink( gpGlobals->curtime + 0.1f );
		if ( m_time <= gpGlobals->curtime )
			Detonate();
	}

private:
	void Look()
	{
		const Vector from = GetAbsOrigin() + Vector( 0, 0, 1 );
		for ( CBaseEntity *entity = NULL; ( entity = gEntList.FindEntityInSphere( entity, from, 50 ) ) != NULL; )
		{
			if ( entity->m_takedamage == DAMAGE_NO || !entity->IsAlive() )
				continue;
			if ( GN_Relation( this, entity ) <= GN_INDIFFERENT )
				continue;
			trace_t tr;
			UTIL_TraceLine( from, entity->WorldSpaceCenter(), MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
			if ( tr.fraction != 1 && tr.m_pEnt != entity )
				continue;
			m_warned = true;
			CSoundEnt::InsertSound( SOUND_DANGER, GetAbsOrigin(), GetDamage() * 2.5f, 0.3f, this );
			m_time = gpGlobals->curtime + ( g_pGameRules->GetSkillLevel() == SKILL_HARD ? 1 : g_pGameRules->GetSkillLevel() == SKILL_MEDIUM ? 1.5f : 2.5f );
			m_blink = ( m_time - gpGlobals->curtime ) / 20;		// sic: not from now on
			CSoundEnt::InsertSound( SOUND_DANGER, GetAbsOrigin(), 400, 2, this );
			return;
		}
	}
	CHandle<CSprite> m_led;
	float m_blink;
};
LINK_ENTITY_TO_CLASS( demoman_mine, CGnMine );
BEGIN_DATADESC( CGnMine )
	DEFINE_FIELD( m_led, FIELD_EHANDLE ),
	DEFINE_FIELD( m_blink, FIELD_TIME ),
	DEFINE_FUNCTION( Wait ),
END_DATADESC()

//-----------------------------------------------------------------------------
// demoman_rocket: CDemomanRocket. It steers toward players near its path, less and less as it flies.
//-----------------------------------------------------------------------------
class CGnRocket : public CGnExplosive
{
	DECLARE_CLASS( CGnRocket, CGnExplosive );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "models/dmlrocket.mdl" );
		PrecacheModel( "native/white2.vmt" );
		PrecacheModel( "sprites/flame.vmt" );
		PrecacheSound( "weapons/rocket1.wav" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/dmlrocket.mdl" );
		SetSolid( SOLID_BBOX );
		SetMoveType( MOVETYPE_FLY );
		UTIL_SetSize( this, vec3_origin, vec3_origin );
		SetDamage( GN_Skill( "sk_demoman_rocket_d" ) );
		m_takedamage = DAMAGE_NO;
		m_seek = 0.5f;
		SetTouch( &CGnRocket::Hit );
		SetThink( &CGnRocket::Ignite );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	virtual void Stop()
	{
		if ( m_flare )
			UTIL_Remove( m_flare );
		m_flare = NULL;
		GN_StopSound( this, CHAN_VOICE );
	}
	void Hit( CBaseEntity *other )								// ExplodeTouch
	{
		if ( other->IsSolidFlagSet( FSOLID_TRIGGER | FSOLID_VOLUME_CONTENTS ) && other->IsSolidFlagSet( FSOLID_NOT_SOLID ) )
			return;
		Vector way = GetAbsVelocity();
		VectorNormalize( way );
		const Vector from = GetAbsOrigin() - way * 32;
		trace_t tr;
		UTIL_TraceLine( from, from + way * 64, MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
		Explode( tr );
	}
	void Ignite()
	{
		CSprite *flare = CSprite::SpriteCreate( "sprites/flame.vmt", GetAbsOrigin(), true );
		flare->SetTransparency( kRenderTransAdd, 255, 255, 255, 255, kRenderFxNone );
		flare->SetAttachment( this, 1 );
		flare->m_flSpriteFramerate = 10;
		flare->TurnOn();
		m_flare = flare;
		GN_Sound( this, CHAN_VOICE, "weapons/rocket1.wav", 0.5f, 0.5f );
		GN_ShowTrail( this, GN_TRAIL_FIRE_SHORT );
		GN_ShowTrail( this, GN_TRAIL_WHITE );
		SetThink( &CGnRocket::Accelerate );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	void Accelerate()
	{
		const Vector at = GetAbsOrigin();
		if ( fabs( at.x ) > 4096 || fabs( at.y ) > 4096 || fabs( at.z ) > 4096 )
		{
			Stop();
			UTIL_Remove( this );
			return;
		}
		Vector velocity = GetAbsVelocity(), way = velocity;
		CBasePlayer *player = UTIL_GetLocalPlayer();
		m_seek *= 0.95f;
		if ( player && player->IsAlive() && ( PlayerOrigin( player ) - at ).Length() <= 1024 )
		{
			Vector to = PlayerOrigin( player ) - at;
			VectorNormalize( to );
			to.x *= 0.7f;
			to.y *= 0.7f;
			VectorNormalize( to );
			VectorNormalize( velocity );
			velocity += to * m_seek;							// sic: the speed is gone, and comes back as the least below
		}
		way = velocity;
		VectorNormalize( way );
		float speed = velocity.Length() + 50;
		speed = speed > 1500 ? 1400 : speed < 1200 ? 1200 : speed;
		SetAbsVelocity( way * speed );
		QAngle angles;
		VectorAngles( way, angles );
		SetAbsAngles( angles );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}

private:
	static Vector PlayerOrigin( CBasePlayer *player )			// the original's is in the middle of the box
	{
		return player->GetAbsOrigin() + Vector( 0, 0, player->GetFlags() & FL_DUCKING ? 18 : 36 );
	}
	CHandle<CSprite> m_flare;
	float m_seek;
};
LINK_ENTITY_TO_CLASS( demoman_rocket, CGnRocket );
BEGIN_DATADESC( CGnRocket )
	DEFINE_FIELD( m_flare, FIELD_EHANDLE ),
	DEFINE_FIELD( m_seek, FIELD_FLOAT ),
	DEFINE_ENTITYFUNC( Hit ),
	DEFINE_FUNCTION( Ignite ),
	DEFINE_FUNCTION( Accelerate ),
END_DATADESC()

void GN_ShootRocket( CBaseEntity *owner, const Vector &from )
{
	GN_Smoke( from, 1.3f, 12 );
	Vector forward;
	owner->GetVectors( &forward, NULL, NULL );
	CBaseEntity *rocket = CBaseEntity::Create( "demoman_rocket", from, owner->GetAbsAngles(), owner );
	if ( rocket )
		rocket->SetAbsVelocity( owner->GetAbsVelocity() + forward * 100 );
}

//-----------------------------------------------------------------------------
// env_explosion: CEnvExplosion, explode.cpp
//-----------------------------------------------------------------------------
class CGnExplosion : public CPointEntity
{
	DECLARE_CLASS( CGnExplosion, CPointEntity );
	DECLARE_DATADESC();
public:
	enum { NO_DAMAGE = 1, REPEATABLE = 2, NO_FIREBALL = 4, NO_SMOKE = 8, NO_DECAL = 16, NO_SPARKS = 32 };
	virtual void Precache() { GN_PrecacheExplosion(); }
	virtual void Spawn() { Precache(); }
	void InputExplode( inputdata_t & )
	{
		trace_t tr;
		const Vector from = GetAbsOrigin() + Vector( 0, 0, 8 );
		UTIL_TraceLine( from, from - Vector( 0, 0, 40 ), MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
		if ( tr.fraction != 1 )										// Pull out of the wall a bit. Sic: also down, and again each time
			SetAbsOrigin( tr.endpos + tr.plane.normal * ( m_magnitude - 24 ) * 0.6f );
		const Vector at = GetAbsOrigin();
		if ( !HasSpawnFlags( NO_DECAL ) && random->RandomInt( 0, 1 ) )	// sic, see Explode
			GN_ShowScorch( tr );
		Effect( GN_EXPLOSION, at, HasSpawnFlags( NO_FIREBALL ) ? 0 : Scale(), 15 );
		if ( !HasSpawnFlags( NO_DAMAGE ) )
			GN_RadiusDamage( CTakeDamageInfo( this, this, m_magnitude, DMG_BLAST ), at, m_magnitude * 2.5f );
		SetThink( &CGnExplosion::Smoke );
		SetNextThink( gpGlobals->curtime + 0.3f );
		if ( HasSpawnFlags( NO_SPARKS ) )
			return;
		QAngle angles;
		VectorAngles( tr.plane.normal, angles );
		for ( int i = random->RandomInt( 0, 3 ); i > 0; i-- )
			CBaseEntity::Create( "gn_spark_shower", at, angles, NULL );
	}
	void Smoke()
	{
		if ( !HasSpawnFlags( NO_SMOKE ) )
			GN_Smoke( GetAbsOrigin(), Scale(), 12 );
		if ( !HasSpawnFlags( REPEATABLE ) )
			UTIL_Remove( this );
	}
private:
	float Scale() const { return (unsigned char)(int)MAX( ( m_magnitude - 50 ) * 0.6f, 10.0f ) * 0.1f; }	// sic: more than 25.5 begins again at 0
	int m_magnitude;
};
LINK_ENTITY_TO_CLASS( gn_explosion, CGnExplosion );
BEGIN_DATADESC( CGnExplosion )
	DEFINE_KEYFIELD( m_magnitude, FIELD_INTEGER, "iMagnitude" ),
	DEFINE_FUNCTION( Smoke ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Explode", InputExplode ),
END_DATADESC()
