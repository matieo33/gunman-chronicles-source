// Decorations: decore.cpp, camera.cpp, torch.cpp, butterfly.cpp, decoreexplode.cpp and h_cycler.cpp of the original
#include "cbase.h"
#include "soundent.h"
#include "te_effect_dispatch.h"
#include "gn_decore.h"
#include "gn_flight.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

enum { BREAK_GLASS_ = 1, BREAK_METAL_ = 2 };					// the same in both engines

CSprite *GN_AttachSprite( CBaseAnimating *to, int attachment, const char *name, float scale, float rate, int mode, int fx )
{
	CSprite *sprite = CSprite::SpriteCreate( name, to->GetAbsOrigin(), rate > 0 );
	if ( !sprite )
		return NULL;
	sprite->SetTransparency( mode, 255, 255, 255, 255, fx );
	sprite->SetAttachment( to, attachment );
	sprite->SetScale( scale );
	if ( rate > 0 )
		sprite->m_flSpriteFramerate = rate;
	sprite->AddSpawnFlags( SF_SPRITE_TEMPORARY );
	sprite->TurnOn();
	return sprite;
}

CBeam *GN_AttachBeam( CBaseEntity *to, int from, int end, const char *sprite, int width, int noise, int r, int g, int b, int light, int speed )
{
	CBeam *beam = CBeam::BeamCreate( sprite, width * 0.2f );
	beam->EntsInit( to, to );
	beam->SetStartAttachment( from );
	beam->SetEndAttachment( end );
	beam->SetNoise( noise * 0.01f );
	beam->SetColor( r, g, b );
	beam->SetBrightness( light );
	beam->SetScrollRate( speed );
	beam->AddSpawnFlags( SF_BEAM_TEMPORARY );
	return beam;
}

void GN_PlaySequence( CBaseAnimating *model, const char *name )
{
	const int sequence = model->LookupSequence( name );
	if ( sequence < 0 )
		return;
	if ( model->GetSequence() != sequence || !model->SequenceLoops() )
		model->SetCycle( 0 );
	model->SetSequence( sequence );
	model->ResetSequenceInfo();
}

bool GN_DropToFloor( CBaseEntity *entity )
{
	if ( UTIL_DropToFloor( entity, MASK_SOLID ) )
		return true;
	Warning( "Item %s fell out of level\n", entity->GetClassname() );
	UTIL_Remove( entity );
	return false;
}

// A model that only stands there and moves by itself: decore_icebeak, decore_camflare, a hologram's digits
class CGnModel : public CBaseAnimating
{
	DECLARE_CLASS( CGnModel, CBaseAnimating );
public:
	virtual void Precache() { PrecacheModel( STRING( GetModelName() ) ); }
	virtual void Spawn()
	{
		Precache();
		SetModel( STRING( GetModelName() ) );
		SetSolid( SOLID_NONE );
		SetMoveType( MOVETYPE_NONE );
		SetSequence( 0 );
		ResetSequenceInfo();
		UseClientSideAnimation();
	}
};
LINK_ENTITY_TO_CLASS( gn_model, CGnModel );

CBaseAnimating *GN_ShowModelAt( CBaseEntity *where, const char *name )
{
	CGnModel *model = dynamic_cast<CGnModel *>( CreateEntityByName( "gn_model" ) );
	model->SetAbsOrigin( where->GetAbsOrigin() );
	model->SetAbsAngles( where->GetAbsAngles() );
	model->SetModelName( AllocPooledString( name ) );
	DispatchSpawn( model );
	return model;
}

void CGnDecore::Stand( const char *model, const Vector &mins, const Vector &maxs )
{
	Precache();
	Prepare( model, HULL_HUMAN );
	SetMoveType( MOVETYPE_NONE );
	SetBloodColor( DONT_BLEED );
	UTIL_SetSize( this, mins, maxs );
	m_takedamage = DAMAGE_YES;
	m_iHealth = 20;
	ResetSequenceInfo();
	SetNextThink( gpGlobals->curtime + 0.1f );
}

//-----------------------------------------------------------------------------
// decore_baboon, decore_pipes, decore_swampplants
//-----------------------------------------------------------------------------
class CGnBaboon : public CGnDecore
{
	DECLARE_CLASS( CGnBaboon, CGnDecore );
public:
	virtual void Precache()
	{
		PrecacheModel( "models/baboon.mdl" );
		PrecacheModel( "models/hgibs.mdl" );
		PrecacheSound( "ambience/monkydie.wav" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Stand( "models/baboon.mdl" );
		m_iHealth = 30;
		GN_PlaySequence( this, "deadtwitch" );
		SetBloodColor( BLOOD_COLOR_RED );
	}
	virtual bool CorpseGib( const CTakeDamageInfo & )
	{
		for ( int i = 0; i < 3; i++ )
			ThrowGib( "models/hgibs.mdl", 1, 10 );
		GN_Sound( this, CHAN_VOICE, "ambience/monkydie.wav" );
		return true;
	}
};
LINK_ENTITY_TO_CLASS( decore_baboon, CGnBaboon );

class CGnPipes : public CGnDecore
{
	DECLARE_CLASS( CGnPipes, CGnDecore );
public:
	virtual void Precache()
	{
		PrecacheModel( "models/pipes.mdl" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Stand( "models/pipes.mdl" );
		SetCycle( random->RandomInt( 0, 254 ) / 256.0f );
	}
};
LINK_ENTITY_TO_CLASS( decore_pipes, CGnPipes );

class CGnSwampPlants : public CGnDecore
{
	DECLARE_CLASS( CGnSwampPlants, CGnDecore );
public:
	virtual void Precache()
	{
		PrecacheModel( "models/swampstuff.mdl" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Stand( "models/swampstuff.mdl" );
		AddSolidFlags( FSOLID_NOT_SOLID );
	}
};
LINK_ENTITY_TO_CLASS( decore_swampplants, CGnSwampPlants );

//-----------------------------------------------------------------------------
// decore_mushroom, decore_mushroom2: puff when a player steps on them, burst when they are hurt
//-----------------------------------------------------------------------------
class CGnMushroom : public CGnDecore
{
	DECLARE_CLASS( CGnMushroom, CGnDecore );
	DECLARE_DATADESC();
public:
	bool IsSecond() { return FClassnameIs( this, "decore_mushroom2" ); }
	virtual void Precache()
	{
		PrecacheModel( IsSecond() ? "models/mushroom2.mdl" : "models/mushroom.mdl" );
		PrecacheModel( "sprites/gibmushroom.vmt" );
		for ( int i = 1; i <= 3; i++ )
			PrecacheSound( UTIL_VarArgs( "mushroom/mushroom_hit%d.wav", i ) );
		PrecacheSound( "mushroom/mushroom_pop1.wav" );
		PrecacheSound( "mushroom/mushroom_pop2.wav" );
		BaseClass::Precache();
	}
	virtual void Spawn() { Stand( IsSecond() ? "models/mushroom2.mdl" : "models/mushroom.mdl" ); }
	virtual void Think()
	{
		if ( m_burst )
			UTIL_Remove( this );
		else
			BaseClass::Think();
	}
	virtual int OnTakeDamage( const CTakeDamageInfo & )
	{
		Puff( IsSecond() ? "mushroom/mushroom_pop2.wav" : "mushroom/mushroom_pop1.wav" );
		m_burst = true;
		SetNextThink( gpGlobals->curtime + 0.1f );
		return 0;
	}
protected:
	virtual void PlayerTouch( CBaseEntity * )
	{
		if ( m_touched )
			return;
		m_touched = true;
		Puff( IsSecond() ? "mushroom/mushroom_hit1.wav" : random->RandomInt( 0, 1 ) ? "mushroom/mushroom_hit2.wav" : "mushroom/mushroom_hit3.wav" );	// sic: the second has one sound only
	}
private:
	void Puff( const char *sound )
	{
		GN_ShowSpray( GetAbsOrigin(), Vector( 0, 0, 1 ), "sprites/gibmushroom.vmt", 16, 80, 1 );
		GN_Sound( this, CHAN_ITEM, sound );
	}
	bool m_touched, m_burst;
};
LINK_ENTITY_TO_CLASS( decore_mushroom, CGnMushroom );
LINK_ENTITY_TO_CLASS( decore_mushroom2, CGnMushroom );
BEGIN_DATADESC( CGnMushroom )
	DEFINE_FIELD( m_touched, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_burst, FIELD_BOOLEAN ),
END_DATADESC()

//-----------------------------------------------------------------------------
// decore_gutspile, decore_bodygib, decore_hatgib: CDecoreHumanGibsParts
//-----------------------------------------------------------------------------
class CGnOldRemains : public CGnDecore
{
	DECLARE_CLASS( CGnOldRemains, CGnDecore );
public:
	const char *Model() { return UTIL_VarArgs( "models/%s.mdl", GetClassname() + 7 ); }
	virtual void Precache()
	{
		PrecacheModel( Model() );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Stand( Model(), Vector( -16, -16, 0 ), Vector( 16, 16, 40 ) );
		AddSolidFlags( FSOLID_NOT_SOLID );
		SetBloodColor( BLOOD_COLOR_RED );
		m_iHealth = 400;
		if ( GN_DropToFloor( this ) )
			SetNextThink( gpGlobals->curtime + 10 );
	}
	virtual void Think() { CSoundEnt::InsertSound( SOUND_MEAT, GetAbsOrigin(), 400, 10 ); }	// GutSmell, once
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		if ( random->RandomInt( 0, 1 ) )
			UTIL_BloodDrips( GetAbsOrigin(), UTIL_RandomBloodVector(), BLOOD_COLOR_RED, 10 );
		return BaseClass::OnTakeDamage( info );
	}
};
LINK_ENTITY_TO_CLASS( decore_gutspile, CGnOldRemains );
LINK_ENTITY_TO_CLASS( decore_bodygib, CGnOldRemains );
LINK_ENTITY_TO_CLASS( decore_hatgib, CGnOldRemains );

//-----------------------------------------------------------------------------
// decore_ice: CIce, with decore_icebeak in it
//-----------------------------------------------------------------------------
class CGnIce : public CGnDecore
{
	DECLARE_CLASS( CGnIce, CGnDecore );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "models/ice.mdl" );
		PrecacheModel( "models/icebeak.mdl" );
		PrecacheModel( "models/ceilinggibs.mdl" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Stand( "models/ice.mdl", Vector( -16, -16, 0 ), Vector( 16, 16, 40 ) );
		m_takedamage = DAMAGE_NO;
		SetRenderMode( kRenderTransTexture );
		SetRenderColorA( 200 );
		GN_DropToFloor( this );
	}
	virtual void Think()										// SpawnIceBeak
	{
		if ( m_inside != 1 || m_beak )
			return;
		SetRenderColorA( 180 );
		m_beak = GN_ShowModelAt( this, "models/icebeak.mdl" );
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float )	// Melt
	{
		if ( IsMarkedForDeletion() )
			return;
		if ( m_beak )
			UTIL_Remove( m_beak );
		for ( int i = 0; i < 4; i++ )
			ThrowGib( "models/ceilinggibs.mdl", 1, 0 );
		UTIL_Remove( this );
	}
private:
	int m_inside;
	EHANDLE m_beak;
};
LINK_ENTITY_TO_CLASS( decore_ice, CGnIce );
BEGIN_DATADESC( CGnIce )
	DEFINE_KEYFIELD( m_inside, FIELD_INTEGER, "beakinside" ),
	DEFINE_FIELD( m_beak, FIELD_EHANDLE ),
END_DATADESC()

//-----------------------------------------------------------------------------
// decore_foot: CBigFootCrush
//-----------------------------------------------------------------------------
class CGnFoot : public CGnDecore
{
	DECLARE_CLASS( CGnFoot, CGnDecore );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "models/renesaurfoot.mdl" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Stand( "models/renesaurfoot.mdl", Vector( -1, -1, -1 ), Vector( 1, 1, 1 ) );
		AddSolidFlags( FSOLID_NOT_SOLID );
		m_takedamage = DAMAGE_NO;
		AddEffects( EF_NODRAW );
		SetNextThink( TICK_NEVER_THINK );
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float )
	{
		if ( m_used )
			return;
		m_used = true;
		GN_PlaySequence( this, "footcrush" );
		RemoveEffects( EF_NODRAW );
		SetNextThink( gpGlobals->curtime + 0.1f );				// sic: it stays
	}
private:
	bool m_used;
};
LINK_ENTITY_TO_CLASS( decore_foot, CGnFoot );
BEGIN_DATADESC( CGnFoot )
	DEFINE_FIELD( m_used, FIELD_BOOLEAN ),
END_DATADESC()

//-----------------------------------------------------------------------------
// decore_sittingtubemortar
//-----------------------------------------------------------------------------
class CGnSittingMortar : public CGnDecore
{
	DECLARE_CLASS( CGnSittingMortar, CGnDecore );
public:
	virtual void Precache()
	{
		PrecacheModel( "models/tubemortar.mdl" );
		PrecacheModel( "sprites/tubeguts.vmt" );
		PrecacheSound( "tube/tube_explodingdeath.wav" );
		UTIL_PrecacheOther( "tuberocket" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Stand( "models/tubemortar.mdl", Vector( -16, -16, 0 ), Vector( 16, 16, 48 ) );
		GN_PlaySequence( this, "standing" );
		GN_DropToFloor( this );
	}
	virtual int OnTakeDamage( const CTakeDamageInfo & )
	{
		if ( !IsMarkedForDeletion() )
			PlayerTouch( NULL );
		return 0;
	}
protected:
	virtual void PlayerTouch( CBaseEntity * )
	{
		GN_Sound( this, CHAN_BODY, "tube/tube_explodingdeath.wav" );
		Vector way = -GetAbsOrigin();							// sic: towards m_vecEnemyLKP, which nothing sets
		VectorNormalize( way );
		for ( int i = random->RandomInt( 6, 12 ); i > 0; i-- )
		{
			const Vector at = GetAbsOrigin() + way * 25 + Vector( random->RandomFloat( -20, 20 ), random->RandomFloat( -20, 20 ), 16 + random->RandomFloat( 32, 64 ) );
			Vector dir( random->RandomFloat( -0.5f, 0.5f ), random->RandomFloat( -0.5f, 0.5f ), random->RandomFloat( 0.1f, 0.5f ) );
			VectorNormalize( dir );
			QAngle angles;
			VectorAngles( dir, angles );
			CBaseEntity *rocket = CBaseEntity::Create( "tuberocket", at, angles, this );
			if ( !rocket )
				continue;
			rocket->SetAbsVelocity( dir * 300 );
			rocket->m_takedamage = DAMAGE_NO;
			rocket->SetMoveType( MOVETYPE_FLYGRAVITY );
			rocket->SetNextThink( gpGlobals->curtime + 0.3f );
		}
		GN_ShowFireball( GetAbsOrigin(), "sprites/tubeguts.vmt", 1, 15, GN_NOLIGHT | GN_NOSOUND );
		UTIL_Remove( this );
	}
};
LINK_ENTITY_TO_CLASS( decore_sittingtubemortar, CGnSittingMortar );

//-----------------------------------------------------------------------------
// decore_labstuff
//-----------------------------------------------------------------------------
class CGnLabStuff : public CGnDecore
{
	DECLARE_CLASS( CGnLabStuff, CGnDecore );
public:
	virtual int ObjectCaps() { return 0; }
	virtual void Precache()
	{
		PrecacheModel( "models/labstuff.mdl" );
		PrecacheModel( "models/decoregibs.mdl" );
		BaseClass::Precache();
	}
	virtual void Spawn() { Stand( "models/labstuff.mdl" ); }
	virtual int OnTakeDamage( const CTakeDamageInfo & )
	{
		if ( IsMarkedForDeletion() )
			return 0;
		GN_ShowBreak( GetAbsOrigin(), Vector( 10, 10, 10 ), Vector( 10, 10, 32 ), 5, "models/decoregibs.mdl", 5, 2.5f, BREAK_GLASS_ );
		UTIL_Remove( this );
		return 0;
	}
};
LINK_ENTITY_TO_CLASS( decore_labstuff, CGnLabStuff );

//-----------------------------------------------------------------------------
// decore_asteroid and decore_spacedebris
//-----------------------------------------------------------------------------
class CGnAsteroid : public CBaseAnimating
{
	DECLARE_CLASS( CGnAsteroid, CBaseAnimating );
public:
	virtual bool KeyValue( const char *key, const char *value )	// sic: every key after it sets the size back
	{
		m_nBody = FStrEq( key, "asteroidsize" ) ? atoi( value ) : 1;
		return FStrEq( key, "asteroidsize" ) || FStrEq( key, "model" ) || FStrEq( key, "body" ) || BaseClass::KeyValue( key, value );
	}
	virtual void Precache() { PrecacheModel( "models/rockspin.mdl" ); }
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/rockspin.mdl" );
		SetSolid( SOLID_NONE );
		SetMoveType( MOVETYPE_NOCLIP );
		const float spin = ( m_nBody + 1 ) * 10;
		SetLocalAngularVelocity( QAngle( random->RandomFloat( -spin, spin ), random->RandomFloat( -spin, spin ), random->RandomFloat( -spin, spin ) ) );
	}
};
LINK_ENTITY_TO_CLASS( decore_asteroid, CGnAsteroid );

class CGnSpaceDebris : public CBaseAnimating
{
	DECLARE_CLASS( CGnSpaceDebris, CBaseAnimating );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		if ( m_name != NULL_STRING )
			PrecacheModel( STRING( m_name ) );
	}
	virtual void Spawn()
	{
		Precache();
		SetModel( STRING( m_name ) );
		SetSolid( SOLID_NONE );
		SetMoveType( MOVETYPE_NONE );
		AddEffects( EF_NODRAW );
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float )
	{
		CBaseEntity *target = gEntList.FindEntityByName( NULL, m_target );
		if ( target )
			m_place = target->GetAbsOrigin();
		Vector way = m_place - GetAbsOrigin();
		VectorNormalize( way );
		RemoveEffects( EF_NODRAW );
		// It bounces in the original, where a point box still meets the walls
		SetSolid( SOLID_BBOX );
		AddSolidFlags( FSOLID_NOT_SOLID );
		SetCollisionGroup( COLLISION_GROUP_DEBRIS );
		UTIL_SetSize( this, vec3_origin, vec3_origin );
		SetMoveType( MOVETYPE_FLYGRAVITY, MOVECOLLIDE_FLY_BOUNCE );
		SetGravity( 0.001f );
		SetAbsVelocity( way * m_flSpeed );
		SetLocalAngularVelocity( QAngle( random->RandomFloat( -m_spin, m_spin ), random->RandomFloat( -m_spin, m_spin ), random->RandomFloat( -m_spin, m_spin ) ) );
		m_last = GetAbsOrigin();
		SetThink( &CGnSpaceDebris::Drift );
		SetNextThink( gpGlobals->curtime + 0.2f );
	}
	void Drift()												// DebrisRemoveThink
	{
		m_life -= 0.1f;
		if ( m_last == GetAbsOrigin() || m_life <= 0 )
		{
			UTIL_Remove( this );
			return;
		}
		m_last = GetAbsOrigin();
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
private:
	string_t m_name;
	float m_spin, m_life;
	Vector m_place, m_last;
};
LINK_ENTITY_TO_CLASS( decore_spacedebris, CGnSpaceDebris );
BEGIN_DATADESC( CGnSpaceDebris )
	DEFINE_KEYFIELD( m_name, FIELD_MODELNAME, "modelname" ),
	DEFINE_KEYFIELD( m_flSpeed, FIELD_FLOAT, "forwardspeed" ),
	DEFINE_KEYFIELD( m_spin, FIELD_FLOAT, "anglespeed" ),
	DEFINE_KEYFIELD( m_life, FIELD_FLOAT, "debrislife" ),
	DEFINE_FIELD( m_place, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_last, FIELD_POSITION_VECTOR ),
	DEFINE_FUNCTION( Drift ),
END_DATADESC()

//-----------------------------------------------------------------------------
// monster_xenome_embryo, monster_tube_embryo with its sack
//-----------------------------------------------------------------------------
class CGnXenomeEmbryo : public CGnDecore
{
	DECLARE_CLASS( CGnXenomeEmbryo, CGnDecore );
public:
	virtual void Precache()
	{
		PrecacheModel( "models/xmbryo.mdl" );
		PrecacheModel( "models/xenomegibs.mdl" );
		for ( int i = 1; i <= 3; i++ )
			PrecacheSound( UTIL_VarArgs( "xenome/xmbryo_idle%d.wav", i ) );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Stand( "models/xmbryo.mdl", Vector( -6, -6, -6 ), Vector( 6, 6, 12 ) );
		SetBloodColor( BLOOD_COLOR_YELLOW );					// 100
		UseClientSideAnimation();
		SetNextThink( gpGlobals->curtime + random->RandomInt( 0, 6 ) );
	}
	virtual void Think()										// IdleSoundThink
	{
		GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "xenome/xmbryo_idle%d.wav", random->RandomInt( 1, 3 ) ) );
		SetNextThink( gpGlobals->curtime + random->RandomFloat( 1, 25 ) );
	}
	virtual bool ShouldGib( const CTakeDamageInfo & ) { return true; }
	virtual bool CorpseGib( const CTakeDamageInfo &info )
	{
		for ( int i = 0; i < 3; i++ )
			ThrowGib( "models/xenomegibs.mdl", 0.3f, i );
		return BaseClass::CorpseGib( info );
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float )
	{
		if ( !IsMarkedForDeletion() )
			OnTakeDamage( CTakeDamageInfo( this, this, m_iHealth, DMG_ALWAYSGIB ) );
	}
};
LINK_ENTITY_TO_CLASS( monster_xenome_embryo, CGnXenomeEmbryo );

class CGnTubeEmbryo : public CGnDecore
{
	DECLARE_CLASS( CGnTubeEmbryo, CGnDecore );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "models/tubryo.mdl" );
		PrecacheModel( "models/sack.mdl" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Stand( "models/tubryo.mdl", Vector( -6, -6, -6 ), Vector( 6, 6, 12 ) );
		SetBloodColor( BLOOD_COLOR_YELLOW );					// 50
		m_iHealth = 30;
	}
	virtual void Think()
	{
		if ( !m_sack )											// SpawnSack
		{
			CBaseAnimating *sack = GN_ShowModelAt( this, "models/sack.mdl" );
			sack->SetRenderMode( kRenderTransTexture );
			sack->SetRenderColorA( 180 );
			m_sack = sack;
			UTIL_SetSize( this, Vector( -12, -12, -16 ), Vector( 12, 12, 24 ) );
			SetSequence( MAX( SelectWeightedSequence( ACT_IDLE ), 0 ) );
			ResetSequenceInfo();
		}
		if ( IsSequenceFinished() )								// after the shock it stands idle again
		{
			SetSequence( MAX( SelectWeightedSequence( ACT_IDLE ), 0 ) );
			ResetSequenceInfo();
		}
		BaseClass::Think();
	}
	virtual int OnTakeDamage( const CTakeDamageInfo &info )		// Killed: CBaseEntity's own, it is simply gone
	{
		if ( IsMarkedForDeletion() )
			return 0;
		m_iHealth -= info.GetDamage();
		if ( m_iHealth <= 0 )
		{
			if ( m_sack )
				UTIL_Remove( m_sack );
			UTIL_Remove( this );
		}
		return 1;
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float )	// ShockAnim
	{
		GN_PlaySequence( this, "shock" );
		if ( CBaseAnimating *sack = dynamic_cast<CBaseAnimating *>( m_sack.Get() ) )
			GN_PlaySequence( sack, "shock" );
	}
private:
	EHANDLE m_sack;
};
LINK_ENTITY_TO_CLASS( monster_tube_embryo, CGnTubeEmbryo );
BEGIN_DATADESC( CGnTubeEmbryo )
	DEFINE_FIELD( m_sack, FIELD_EHANDLE ),
END_DATADESC()

//-----------------------------------------------------------------------------
// decore_cam: CRustCamera
//-----------------------------------------------------------------------------
class CGnWallCamera : public CBaseAnimating
{
	DECLARE_CLASS( CGnWallCamera, CBaseAnimating );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "models/camera.mdl" );
		PrecacheModel( "models/cameracone.mdl" );
		PrecacheModel( "sprites/camled.vmt" );
		PrecacheModel( "sprites/cameye.vmt" );
	}
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/camera.mdl" );
		SetSolid( SOLID_NONE );
		SetMoveType( MOVETYPE_NONE );
		ResetSequenceInfo();
		SetThink( &CGnWallCamera::Look );
		SetNextThink( gpGlobals->curtime + 0.2f );
	}
	virtual void Activate()
	{
		BaseClass::Activate();
		if ( !m_led )
			m_led = GN_AttachSprite( this, 1, "sprites/camled.vmt", 0.2f, 10, kRenderTransAdd, kRenderFxNone );
		if ( !m_flare )
			m_flare = GN_AttachSprite( this, 3, "sprites/cameye.vmt", 0.3f, 9, kRenderTransAdd, kRenderFxNone );
		if ( !m_cone )
		{
			CBaseAnimating *cone = GN_ShowModelAt( this, "models/cameracone.mdl" );
			cone->SetRenderMode( kRenderTransAdd );
			cone->SetRenderColorA( 120 );
			cone->m_nRenderFX = kRenderFxGlowShell;
			m_cone = cone;
		}
		Show();
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float )	// ToggleToOn
	{
		m_on = !m_on;
		Show();
	}
	void Look()													// RunAI
	{
		SetNextThink( gpGlobals->curtime + 0.1f );
		StudioFrameAdvance();
		CBaseEntity *target = m_target == NULL_STRING ? NULL : gEntList.FindEntityByName( NULL, m_target );
		if ( !target || !target->IsAlive() )
			target = UTIL_GetLocalPlayer();
		if ( !target )
			return;
		const Vector way = GN_BodyTarget( target ) - GetAbsOrigin();
		const float up = RAD2DEG( atan2f( way.z, way.Length2D() ) );
		m_pitch += (int)clamp( AngleDiff( up, m_pitch + GetAbsAngles().x ), -10.0f, 10.0f );	// TurnTo
		QAngle angles = GetAbsAngles();
		angles.y = UTIL_Approach( 0, AngleDiff( angles.y, UTIL_VecToYaw( way ) ), 40 * 10 * gpGlobals->interval_per_tick ) + UTIL_VecToYaw( way );	// ChangeYaw
		CBaseAnimating *both[] = { this, dynamic_cast<CBaseAnimating *>( m_cone.Get() ) };
		for ( int i = 0; i < 2; i++ )
			if ( both[i] )
			{
				GN_SetController( both[i], 1, -m_pitch );
				both[i]->SetAbsAngles( angles );
			}
	}
private:
	void Show()
	{
		CBaseEntity *both[] = { m_flare, m_cone };
		for ( int i = 0; i < 2; i++ )
			if ( both[i] && m_on )
				both[i]->RemoveEffects( EF_NODRAW );
			else if ( both[i] )
				both[i]->AddEffects( EF_NODRAW );
	}
	EHANDLE m_led, m_flare, m_cone;
	int m_pitch;
	bool m_on;
};
LINK_ENTITY_TO_CLASS( decore_cam, CGnWallCamera );
BEGIN_DATADESC( CGnWallCamera )
	DEFINE_FIELD( m_led, FIELD_EHANDLE ),
	DEFINE_FIELD( m_flare, FIELD_EHANDLE ),
	DEFINE_FIELD( m_cone, FIELD_EHANDLE ),
	DEFINE_FIELD( m_pitch, FIELD_INTEGER ),
	DEFINE_FIELD( m_on, FIELD_BOOLEAN ),
	DEFINE_FUNCTION( Look ),
END_DATADESC()

//-----------------------------------------------------------------------------
// decore_torch: CTorch with its CFlame
//-----------------------------------------------------------------------------
class CGnTorch : public CBaseAnimating
{
	DECLARE_CLASS( CGnTorch, CBaseAnimating );
public:
	virtual int ObjectCaps() { return BaseClass::ObjectCaps() & ~FCAP_ACROSS_TRANSITION; }
	virtual void Precache()
	{
		PrecacheModel( "models/torch.mdl" );
		PrecacheModel( "sprites/flames.vmt" );
	}
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/torch.mdl" );
		SetSolid( SOLID_NONE );
		SetMoveType( MOVETYPE_NONE );
		CSprite *flame = CSprite::SpriteCreate( "sprites/flames.vmt", GetAbsOrigin() + Vector( 0, 0, 32 ), true );
		flame->SetTransparency( kRenderTransAdd, 255, 255, 255, 255, kRenderFxNone );
		flame->SetScale( 0.75f );
		flame->m_flFrame = random->RandomInt( 0, 20 );
		flame->m_flSpriteFramerate = 10;
		flame->TurnOn();
	}
};
LINK_ENTITY_TO_CLASS( decore_torch, CGnTorch );

//-----------------------------------------------------------------------------
// monster_dragonfly and decore_butterflyflock with its monster_butterfly: butterfly.cpp. Nothing can hurt them.
//-----------------------------------------------------------------------------
class CGnInsect : public CBaseAnimating
{
	DECLARE_CLASS( CGnInsect, CBaseAnimating );
	DECLARE_DATADESC();
public:
	enum { TURN = 120, FLY = 75, CLOSE = 40, FAR_ = 256 };
	virtual void Precache()
	{
		PrecacheModel( "models/butterfly.mdl" );
		PrecacheModel( "models/dragonfly.mdl" );
	}
	virtual void Spawn()
	{
		Precache();
		m_dragon = FClassnameIs( this, "monster_dragonfly" );
		SetModel( m_dragon ? "models/dragonfly.mdl" : "models/butterfly.mdl" );
		m_nSkin = random->RandomInt( 0, m_dragon ? 2 : 9 );
		SetSolid( SOLID_BBOX );
		AddSolidFlags( FSOLID_NOT_SOLID );
		SetCollisionGroup( COLLISION_GROUP_DEBRIS );
		SetMoveType( MOVETYPE_FLY );
		UTIL_SetSize( this, m_dragon ? Vector( -5, -5, 0 ) : Vector( -5, -5, -5 ), m_dragon ? Vector( 5, 5, 2 ) : Vector( 5, 5, 5 ) );
		SetThink( &CGnInsect::Wait );
		SetNextThink( gpGlobals->curtime + 0.2f );
	}
	void Wait()													// IdleThink, Start
	{
		SetNextThink( gpGlobals->curtime + 0.2f );
		if ( !UTIL_FindClientInPVS( edict() ) )
			return;
		SetSequence( MAX( SelectWeightedSequence( ACT_FLY ), 0 ) );
		ResetSequenceInfo();
		m_flSpeed = m_dragon ? 200 : FLY;
		SetThink( &CGnInsect::Fly );
		Beat();
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	void Fly()
	{
		SetNextThink( gpGlobals->curtime + 0.1f );
		if ( m_dragon )
			Dragon();
		else if ( Leads() || m_leadsUntil >= gpGlobals->curtime )
			Lead();
		else if ( GetAbsVelocity().Length() < 5 )				// stalled: leads for a while
			m_leadsUntil = gpGlobals->curtime + random->RandomInt( 5, 24 );
		else
			Follow();
	}
	EHANDLE m_leader, m_next;

private:
	bool Leads() { return !m_leader || m_leader == this; }
	CGnInsect *Next() { return dynamic_cast<CGnInsect *>( m_next.Get() ); }
	CGnInsect *Leader() { return dynamic_cast<CGnInsect *>( m_leader.Get() ); }
	void Beat()													// BoidAdvanceFrame
	{
		const float beat = clamp( fabs( m_flSpeed - m_lastSpeed ) / 2, 0.25f, 1.9f );
		m_lastSpeed = m_lastSpeed * 0.8f + m_flSpeed * 0.2f;
		SetPlaybackRate( m_dragon ? 1.5f : beat );
		QAngle turn = GetLocalAngularVelocity();
		const QAngle angles = GetAbsAngles();
		turn.x = -( AngleNormalize( angles.x ) + beat * 5 );
		if ( !m_dragon )
			turn.z = -( AngleNormalize( angles.z ) + turn.y );
		SetLocalAngularVelocity( turn );
		StudioFrameAdvance();
	}
	float Clear( const Vector &from, const Vector &way, Vector *normal = NULL )
	{
		trace_t tr;
		UTIL_TraceLine( from, from + way, MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
		if ( normal )
			*normal = tr.plane.normal;
		return tr.fraction;
	}
	bool Blocked( float reach, const Vector &forward, const Vector &right, bool sidesToo )
	{
		const Vector at = GetAbsOrigin();
		bool blocked = Clear( at, forward * reach, &m_wall ) < 1;
		if ( !blocked || sidesToo )
			for ( int side = 1; side >= -1; side -= 2 )
				blocked |= Clear( at + right * ( 12 * side ), forward * reach, &m_wall ) < 1;
		return blocked;
	}
	void Turn( float y )
	{
		QAngle turn = GetLocalAngularVelocity();
		turn.y = y;
		SetLocalAngularVelocity( turn );
	}
	void Dragon()												// CDragonfly::FlockLeaderThink
	{
		Vector forward, right, up;
		GetVectors( &forward, &right, &up );
		Beat();
		bool blocked = Blocked( 125, forward, right, false );
		if ( !blocked && random->RandomInt( 0, 99 ) < 5 )		// now and then for no reason
		{
			m_wall = forward;
			blocked = true;
		}
		if ( m_turning && DotProduct( forward, m_wall ) < 0 )
			blocked = true;
		if ( !blocked )
		{
			if ( m_turning )
				Turn( 0 );
			m_turning = false;
			if ( m_flSpeed <= 200 )
				m_flSpeed += 5;
			forward.z = 0;
			SetAbsVelocity( forward * m_flSpeed );
			return;
		}
		if ( !m_turning )
			Turn( Clear( GetAbsOrigin(), right * 125 ) > Clear( GetAbsOrigin(), right * -125 ) ? -TURN : TURN );
		m_turning = true;
		SetAbsVelocity( vec3_origin );							// it hovers while it turns
		m_flSpeed = 0;
	}
	void Lead()													// CButterfly::FlockLeaderThink
	{
		Vector forward, right, up;
		GetVectors( &forward, &right, &up );
		const float time = gpGlobals->curtime;
		bool blocked = m_fakeBlocked > time;
		if ( !blocked )
		{
			blocked = Blocked( 192, forward, right, true );
			if ( !blocked && time - m_lastBlocked > 6 )
				m_fakeBlocked = time + random->RandomInt( 1, 3 );
		}
		if ( !blocked )
		{
			if ( m_turning )
				Turn( 0 );
			m_turning = false;
			if ( m_flSpeed <= FLY )
				m_flSpeed += 5;
			SetAbsVelocity( forward * m_flSpeed );
			Beat();
			return;
		}
		m_lastBlocked = time;
		if ( !m_turning )
		{
			const float a = Clear( GetAbsOrigin(), right * 192 ), b = Clear( GetAbsOrigin(), right * -192 );
			Turn( a > b || ( a == b && random->RandomInt( 0, 1 ) ) ? -TURN : TURN );
			m_turning = true;
		}
		if ( Leads() )											// SpreadFlock
			for ( CGnInsect *other = Next(); other; other = other->Next() )
			{
				Vector way = other->GetAbsOrigin() - GetAbsOrigin();
				if ( VectorNormalize( way ) > CLOSE )
					continue;
				Vector velocity = other->GetAbsVelocity();
				const float speed = VectorNormalize( velocity );
				other->SetAbsVelocity( ( velocity + way ) * 0.5f * speed );
			}
		Vector velocity = forward * m_flSpeed;
		if ( velocity.z < 0 && Clear( GetAbsOrigin(), up * -16 ) < 1 )
			velocity.z = 0;
		SetAbsVelocity( velocity );
		Beat();
	}
	void Follow()												// FlockFollowerThink
	{
		Vector to = Leader()->GetAbsOrigin() - GetAbsOrigin(), velocity = GetAbsVelocity();
		const float distance = VectorNormalize( to );
		m_flSpeed = VectorNormalize( velocity );
		QAngle angles;
		VectorAngles( velocity + to, angles );
		SetAbsAngles( angles );
		Vector forward;
		AngleVectors( angles, &forward );
		Vector2D flat = to.AsVector2D(), look = forward.AsVector2D();
		Vector2DNormalize( flat );
		Vector2DNormalize( look );
		const float his = Leader()->GetAbsVelocity().Length();
		if ( flat.Dot( look ) <= 0.2f || distance < CLOSE )		// out of its view, or too close
			m_goalSpeed = his * 0.5f;
		else if ( distance > FAR_ )
			m_goalSpeed = his * 1.5f;
		for ( CGnInsect *other = Leader(); other; other = other->Next() )	// SpreadFlock2. Sic: before the velocity is normalized
		{
			Vector way = GetAbsOrigin() - other->GetAbsOrigin();
			if ( other != this && VectorNormalize( way ) <= CLOSE )
				velocity = velocity * m_flSpeed + way, m_flSpeed = VectorNormalize( velocity );
		}
		if ( distance > FAR_ )
			velocity = ( velocity + to ) * 0.5f;
		m_goalSpeed = MIN( m_goalSpeed, FLY * 2 );
		if ( m_flSpeed < m_goalSpeed )
			m_flSpeed += 2;
		else if ( m_flSpeed > m_goalSpeed )
			m_flSpeed -= 2;
		SetAbsVelocity( velocity * m_flSpeed );
		Beat();
	}
	bool m_dragon, m_turning;
	float m_lastSpeed, m_goalSpeed, m_leadsUntil, m_lastBlocked, m_fakeBlocked;
	Vector m_wall;
};
LINK_ENTITY_TO_CLASS( monster_dragonfly, CGnInsect );
LINK_ENTITY_TO_CLASS( monster_butterfly, CGnInsect );
BEGIN_DATADESC( CGnInsect )
	DEFINE_FIELD( m_leader, FIELD_EHANDLE ),
	DEFINE_FIELD( m_next, FIELD_EHANDLE ),
	DEFINE_FIELD( m_dragon, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_turning, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_lastSpeed, FIELD_FLOAT ),
	DEFINE_FIELD( m_goalSpeed, FIELD_FLOAT ),
	DEFINE_FIELD( m_leadsUntil, FIELD_TIME ),
	DEFINE_FIELD( m_lastBlocked, FIELD_TIME ),
	DEFINE_FIELD( m_fakeBlocked, FIELD_TIME ),
	DEFINE_FIELD( m_wall, FIELD_VECTOR ),
	DEFINE_FUNCTION( Wait ),
	DEFINE_FUNCTION( Fly ),
END_DATADESC()

class CGnFlock : public CPointEntity
{
	DECLARE_CLASS( CGnFlock, CPointEntity );
	DECLARE_DATADESC();
public:
	CGnFlock() : m_size( 15 ), m_radius( 100 ) {}
	virtual void Precache() { UTIL_PrecacheOther( "monster_butterfly" ); }
	virtual void Spawn()
	{
		Precache();
		CGnInsect *leader = NULL;
		for ( int i = 0; i < m_size; i++ )
		{
			const Vector at = GetAbsOrigin() + Vector( random->RandomFloat( -m_radius, m_radius ), random->RandomFloat( -m_radius, m_radius ), random->RandomFloat( 0, 16 ) );
			CGnInsect *one = dynamic_cast<CGnInsect *>( CBaseEntity::Create( "monster_butterfly", at, GetAbsAngles() ) );
			if ( !leader )
				leader = one;
			one->m_leader = leader;
			if ( one != leader )
			{
				one->m_next = leader->m_next;
				leader->m_next = one;
			}
		}
		UTIL_Remove( this );
	}
private:
	int m_size;
	float m_radius;
};
LINK_ENTITY_TO_CLASS( decore_butterflyflock, CGnFlock );
BEGIN_DATADESC( CGnFlock )
	DEFINE_KEYFIELD( m_size, FIELD_INTEGER, "iFlockSize" ),
	DEFINE_KEYFIELD( m_radius, FIELD_FLOAT, "flFlockRadius" ),
END_DATADESC()

//-----------------------------------------------------------------------------
// monster_trainingbot: CDummyBot
//-----------------------------------------------------------------------------
class CGnTrainingBot : public CGnDecore
{
	DECLARE_CLASS( CGnTrainingBot, CGnDecore );
	DECLARE_DATADESC();
public:
	enum { NO_RING = 1024 };
	virtual GnKind Kind() { return GN_ROBOT; }
	virtual void Precache()
	{
		static const char *const models[] = { "models/batterybot.mdl", "models/battgib.mdl", "native/xbeam1.vmt", "sprites/hugeball.vmt", "sprites/explosion4.vmt", "sprites/dmlsmoke.vmt" };
		for ( int i = 0; i < ARRAYSIZE( models ); i++ )
			PrecacheModel( models[i] );
		PrecacheSound( "drone/drone_idle.wav" );
		PrecacheSound( "drone/drone_flinch1.wav" );
		PrecacheSound( "drone/drone_flinch2.wav" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Stand( "models/batterybot.mdl", Vector( -32, -32, -32 ), Vector( 32, 32, 32 ) );
		SetMoveType( MOVETYPE_FLY );
		AddFlag( FL_NPC );
		SetBloodColor( BLOOD_COLOR_YELLOW );					// 156
		m_iHealth = 60;
		if ( m_target == NULL_STRING )
			m_target = AllocPooledString( "bot1" );
		m_flSpeed = random->RandomFloat( 75, 175 ) * 2;
		m_slowDown = gpGlobals->curtime + 4;
		GN_PlaySequence( this, "idle" );
		SetLocalAngularVelocity( QAngle( 0, random->RandomFloat( -20, 20 ), 0 ) );
		GN_Sound( this, CHAN_VOICE, "drone/drone_idle.wav", 0.65f, 0.5f );
	}
	virtual void Think()
	{
		SetNextThink( gpGlobals->curtime + 0.1f );
		if ( m_falls )											// SmokeFallThink
		{
			GN_ShowSpray( GetAbsOrigin(), Vector( 0, 0, 1 ), "sprites/dmlsmoke.vmt", 1, 200, 0.2f );
			return;
		}
		if ( m_slowDown && m_slowDown < gpGlobals->curtime )	// FloatThink
		{
			m_slowDown = 0;
			m_flSpeed /= 2;
		}
		StudioFrameAdvance();
		if ( !m_beam[0] )
			Beams();
		if ( !m_goal )
			m_goal = gEntList.FindEntityByName( NULL, m_target );
		if ( m_goal && ( GetAbsOrigin() - m_goal->GetAbsOrigin() ).Length() < 40 )
			m_goal = m_goal->m_target == NULL_STRING ? NULL : gEntList.FindEntityByName( NULL, m_goal->m_target );
		if ( m_goal )
		{
			Vector way = m_goal->GetAbsOrigin() - GetAbsOrigin();
			VectorNormalize( way );
			SetAbsVelocity( way * m_flSpeed );
		}
		if ( !HasSpawnFlags( NO_RING ) )
		{
			CEffectData data;
			data.m_nColor = GN_BOTRING;
			data.m_vOrigin = GetAbsOrigin();
			data.m_nEntIndex = entindex();
			DispatchEffect( "GnGauss", data );
		}
	}
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		if ( m_takedamage == DAMAGE_NO )
			return 0;
		m_iHealth -= info.GetDamage();
		if ( m_iHealth <= 0 )
			Die();
		return 1;
	}
	virtual void Touch( CBaseEntity *other )					// BotExplodeTouch
	{
		if ( !m_falls || other->IsSolidFlagSet( FSOLID_TRIGGER ) || IsMarkedForDeletion() )
			return;
		Burst();
		m_lifeState = LIFE_DEAD;
		if ( GetOwnerEntity() )
			GetOwnerEntity()->DeathNotice( this );
		SetOwnerEntity( NULL );
		UTIL_Remove( this );
	}
	virtual void UpdateOnRemove()
	{
		NoBeams();
		BaseClass::UpdateOnRemove();
	}
private:
	void Die()													// Killed
	{
		m_takedamage = DAMAGE_NO;
		m_onDeath.FireOutput( this, this );						// what is called "bradybunch"
		NoBeams();
		GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "drone/drone_flinch%d.wav", random->RandomInt( 1, 2 ) ), 0.65f, 0.5f );
		if ( m_iHealth <= -30 && random->RandomInt( 0, 6 ) )
		{
			Burst();
			m_lifeState = LIFE_DEAD;
			CorpseGib( CTakeDamageInfo() );
			UTIL_Remove( this );								// which tells its maker
			return;
		}
		m_iHealth = 1;
		m_falls = true;
		SetMoveType( MOVETYPE_FLYGRAVITY, MOVECOLLIDE_FLY_BOUNCE );
		SetLocalAngularVelocity( QAngle( random->RandomFloat( -150, 150 ), random->RandomFloat( -150, 150 ), random->RandomFloat( -150, 150 ) ) );
	}
	void Burst()												// BotExplode
	{
		const Vector at = GetAbsOrigin();
		GN_ShowSphere( at, 100, 2, 255, 7, GN_TRACERS | GN_SHOCKWAVE );
		GN_ShowSphere( at, 25, 0.5f, 220, 3 );
		GN_ShowFireball( at, "sprites/explosion4.vmt", 1.2f, 15 );
		for ( int i = 0; i < 4; i++ )
			ThrowGib( "models/battgib.mdl", 1, i );
	}
	void Beams()												// CreateBeams
	{
		for ( int i = 0; i < 3; i++ )
		{
			CBeam *beam = GN_AttachBeam( this, i + 2, 1, "native/xbeam1.vmt", 25, 50, 80, 120, 255, 255, 5 );
			beam->SetBeamFlags( FBEAM_SHADEOUT );
			m_beam[i] = beam;
		}
		m_glow = GN_AttachSprite( this, 1, "sprites/hugeball.vmt", 0.2f, 10 );
	}
	void NoBeams()
	{
		for ( int i = 0; i < 3; i++ )
			if ( m_beam[i] )
				UTIL_Remove( m_beam[i] );
		if ( m_glow )
			UTIL_Remove( m_glow );
	}
	EHANDLE m_goal, m_beam[3], m_glow;
	float m_slowDown;
	bool m_falls;
	COutputEvent m_onDeath;
};
LINK_ENTITY_TO_CLASS( monster_trainingbot, CGnTrainingBot );
BEGIN_DATADESC( CGnTrainingBot )
	DEFINE_FIELD( m_goal, FIELD_EHANDLE ),
	DEFINE_ARRAY( m_beam, FIELD_EHANDLE, 3 ),
	DEFINE_FIELD( m_glow, FIELD_EHANDLE ),
	DEFINE_FIELD( m_slowDown, FIELD_TIME ),
	DEFINE_FIELD( m_falls, FIELD_BOOLEAN ),
	DEFINE_OUTPUT( m_onDeath, "OnBotDeath" ),
END_DATADESC()

//-----------------------------------------------------------------------------
// decore_explodable, and gib_dropship that it throws: decoreexplode.cpp
//-----------------------------------------------------------------------------
class CGnDropshipGib : public CBaseAnimating
{
	DECLARE_CLASS( CGnDropshipGib, CBaseAnimating );
public:
	virtual void Precache()
	{
		PrecacheModel( "models/dropshipgib.mdl" );
		PrecacheModel( "models/plategibs.mdl" );
		PrecacheModel( "sprites/flame.vmt" );
		PrecacheModel( "sprites/fexplo.vmt" );
		GN_PrecacheExplosion();
	}
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/dropshipgib.mdl" );
		SetSolid( SOLID_BBOX );
		SetCollisionGroup( COLLISION_GROUP_DEBRIS );
		SetMoveType( MOVETYPE_FLYGRAVITY, MOVECOLLIDE_FLY_BOUNCE );
		UTIL_SetSize( this, vec3_origin, vec3_origin );
		for ( int i = 0; i < 2; i++ )
			m_flame[i] = GN_AttachSprite( this, i + 1, "sprites/flame.vmt", 2, 15 );
	}
	virtual void Touch( CBaseEntity *other )
	{
		if ( other->IsSolidFlagSet( FSOLID_TRIGGER ) || IsMarkedForDeletion() )
			return;
		const Vector at = GetAbsOrigin();
		GN_ShowEffect( GN_EXPLOSION, at, 4, 15 );
		GN_ShowFireball( at + Vector( 0, 0, 170 ), "sprites/fexplo.vmt", 8, 15 );
		GN_ShowBreak( at + Vector( 0, 0, 64 ), Vector( 400, 400, 128 ), Vector( 0, 0, 50 ), 30, "models/plategibs.mdl", 6, 10, BREAK_METAL_ );
		UTIL_Remove( this );
	}
	virtual void UpdateOnRemove()
	{
		for ( int i = 0; i < 2; i++ )
			if ( m_flame[i] )
				UTIL_Remove( m_flame[i] );
		BaseClass::UpdateOnRemove();
	}
private:
	EHANDLE m_flame[2];
};
LINK_ENTITY_TO_CLASS( gib_dropship, CGnDropshipGib );

class CGnExplodable : public CGnDecore
{
	DECLARE_CLASS( CGnExplodable, CGnDecore );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		if ( m_name != NULL_STRING )
			PrecacheModel( STRING( m_name ) );
		if ( m_gib != NULL_STRING )
			PrecacheModel( STRING( m_gib ) );
		PrecacheModel( "native/firebeam.vmt" );
		PrecacheModel( "native/white2.vmt" );
		UTIL_PrecacheOther( "gib_dropship" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Stand( STRING( m_name ), Vector( -16, -16, -36 ), Vector( 16, 16, 36 ) );
		AddSolidFlags( FSOLID_NOT_SOLID );
		m_takedamage = DAMAGE_NO;
		m_iHealth = 8;
		if ( m_idle != NULL_STRING )
			GN_PlaySequence( this, STRING( m_idle ) );
		SetNextThink( TICK_NEVER_THINK );						// nothing moves it on but the client, by the frame rate
		SetPlaybackRate( 1 );
		UseClientSideAnimation();
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float )
	{
		if ( IsMarkedForDeletion() )
			return;
		if ( m_action != NULL_STRING && !FStrEq( STRING( m_action ), "none" ) )
		{
			GN_PlaySequence( this, STRING( m_action ) );
			ResetClientsideFrame();
			m_action = NULL_STRING;
			return;
		}
		const Vector at = GetAbsOrigin(), above = at + Vector( 0, 0, 30 );
		GN_ShowSphere( above, 450, 8, 255, 5, GN_TRACERS | GN_SHOCKWAVE, 2.5f, 1, 0.1f );
		GN_ShowSphere( above, 120, 2, 220, 5 );
		GN_ShowEffect( GN_EXPLOSION, at, 4, 15 );
		GN_ShowEffect( GN_EXPLOSION, above, 6, 10 );
		GN_ShowBreak( at + Vector( 0, 0, 64 ), Vector( 400, 400, 128 ), Vector( 0, 0, 200 ), 30, "models/plategibs.mdl", 18, 20, BREAK_METAL_ );
		if ( m_gib == NULL_STRING )
			return;												// sic: it explodes again at every use
		for ( int i = 1; i <= 2; i++ )							// sic: to the right and up of whoever was looked at last
			ThrowGib( STRING( m_gib ), 4, i, true )->SetAbsOrigin( at + Vector( 0, 0, i == 1 ? 50 : 0 ) );
		CBaseEntity *gib = CBaseEntity::Create( "gib_dropship", at + Vector( 0, 0, 50 ), vec3_angle );
		gib->SetAbsVelocity( Vector( random->RandomFloat( -50, 50 ), random->RandomFloat( -50, 50 ), MIN( random->RandomFloat( 200, 300 ), 249 ) ) * 6 );	// at most 1500
		gib->SetLocalAngularVelocity( QAngle( random->RandomFloat( 100, 200 ), random->RandomFloat( 100, 300 ), 0 ) );
		for ( int i = 1; i <= 2; i++ )
		{
			GN_ShowOwnTrail( gib, GN_PIC_FIREBEAM, 4 - i, 25, Vector( 224, 224, 100 ), 255, i );
			GN_ShowOwnTrail( gib, GN_PIC_WHITE2, 0.9f, 3, Vector( 255, 255, 255 ), 150, i );
		}
		UTIL_Remove( this );
	}
private:
	string_t m_name, m_gib, m_idle, m_action;
};
LINK_ENTITY_TO_CLASS( decore_explodable, CGnExplodable );
BEGIN_DATADESC( CGnExplodable )
	DEFINE_KEYFIELD( m_name, FIELD_MODELNAME, "decoremodel" ),
	DEFINE_KEYFIELD( m_gib, FIELD_MODELNAME, "decoregib" ),
	DEFINE_KEYFIELD( m_idle, FIELD_STRING, "decoreidle" ),
	DEFINE_KEYFIELD( m_action, FIELD_STRING, "decoreaction" ),
END_DATADESC()

//-----------------------------------------------------------------------------
// cycler: CCycler, h_cycler.cpp. Source's own is another one.
//-----------------------------------------------------------------------------
class CGnOldCycler : public CGnDecore
{
	DECLARE_CLASS( CGnOldCycler, CGnDecore );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( STRING( GetModelName() ) );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		const int sequence = GetSequence();
		Stand( STRING( GetModelName() ), Vector( -16, -16, 0 ), Vector( 16, 16, 72 ) );
		m_iHealth = 80000;
		SetSequence( sequence );
		ResetSequenceInfo();
		m_plays = sequence == 0;
		SetPlaybackRate( m_plays );
	}
	virtual void Think()
	{
		if ( m_plays )
			StudioFrameAdvance();
		if ( IsSequenceFinished() && !SequenceLoops() )
		{
			SetCycle( 0 );
			ResetSequenceInfo();
			SetPlaybackRate( m_plays );
		}
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float )
	{
		m_plays = !m_plays;
		SetPlaybackRate( m_plays );
	}
	virtual int OnTakeDamage( const CTakeDamageInfo & )
	{
		if ( m_plays )
		{
			SetSequence( GetSequence() + 1 < GetNumSequences_() ? GetSequence() + 1 : 0 );
			ResetSequenceInfo();
			SetCycle( 0 );
		}
		else
		{
			SetPlaybackRate( 1 );
			StudioFrameAdvanceManual( 0.1f );
			SetPlaybackRate( 0 );
		}
		return 0;
	}
private:
	int GetNumSequences_() { return GetModelPtr() ? GetModelPtr()->GetNumSeq() : 1; }
	bool m_plays;
};
LINK_ENTITY_TO_CLASS( gn_cycler, CGnOldCycler );
BEGIN_DATADESC( CGnOldCycler )
	DEFINE_FIELD( m_plays, FIELD_BOOLEAN ),
END_DATADESC()

//-----------------------------------------------------------------------------
// env_bubbles: CBubbling, and env_funnel: CEnvFunnel, effects.cpp
//-----------------------------------------------------------------------------
class CGnBubbles : public CBaseEntity
{
	DECLARE_CLASS( CGnBubbles, CBaseEntity );
	DECLARE_DATADESC();
public:
	virtual int ObjectCaps() { return BaseClass::ObjectCaps() & ~FCAP_ACROSS_TRANSITION; }
	virtual void Precache() { PrecacheModel( "sprites/bubble.vmt" ); }
	virtual void Spawn()
	{
		Precache();
		SetModel( STRING( GetModelName() ) );
		SetSolid( SOLID_NONE );
		AddEffects( EF_NODRAW );
		m_on = !HasSpawnFlags( 1 );
		if ( m_on )
			Run( 2 );
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float )
	{
		m_on = !m_on;
		if ( m_on )
			Run( 0.1f );
		else
			SetThink( NULL );
	}
	void Fizz()
	{
		CEffectData data;
		data.m_nColor = GN_FIZZ;
		data.m_vOrigin = GetAbsOrigin() + CollisionProp()->OBBMins();
		data.m_vStart = GetAbsOrigin() + CollisionProp()->OBBMaxs();
		data.m_vAngles.y = GetAbsAngles().y;
		data.m_nHitBox = modelinfo->GetModelIndex( "sprites/bubble.vmt" );
		data.m_nDamageType = m_density;
		data.m_flMagnitude = m_current;
		CPASFilter filter( WorldSpaceCenter() );
		te->DispatchEffect( filter, 0, WorldSpaceCenter(), "GnGauss", data );
		Run( m_frequency > 19 ? 0.5f : 2.5f - 0.1f * m_frequency );
	}
private:
	void Run( float time )
	{
		SetThink( &CGnBubbles::Fizz );
		SetNextThink( gpGlobals->curtime + time );
	}
	int m_density, m_frequency, m_current;
	bool m_on;
};
LINK_ENTITY_TO_CLASS( gn_bubbles, CGnBubbles );
BEGIN_DATADESC( CGnBubbles )
	DEFINE_KEYFIELD( m_density, FIELD_INTEGER, "density" ),
	DEFINE_KEYFIELD( m_frequency, FIELD_INTEGER, "frequency" ),
	DEFINE_KEYFIELD( m_current, FIELD_INTEGER, "current" ),
	DEFINE_FIELD( m_on, FIELD_BOOLEAN ),
	DEFINE_FUNCTION( Fizz ),
END_DATADESC()

class CGnFunnel : public CPointEntity
{
	DECLARE_CLASS( CGnFunnel, CPointEntity );
public:
	virtual void Precache() { PrecacheModel( "sprites/flare6.vmt" ); }
	virtual void Spawn()
	{
		Precache();
		BaseClass::Spawn();
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float )
	{
		CEffectData data;
		data.m_nColor = GN_FUNNEL;
		data.m_vOrigin = GetAbsOrigin();
		data.m_nHitBox = modelinfo->GetModelIndex( "sprites/flare6.vmt" );
		data.m_fFlags = HasSpawnFlags( 1 );
		CBroadcastRecipientFilter all;
		te->DispatchEffect( all, 0, GetAbsOrigin(), "GnGauss", data );
		UTIL_Remove( this );
	}
};
LINK_ENTITY_TO_CLASS( gn_funnel, CGnFunnel );
