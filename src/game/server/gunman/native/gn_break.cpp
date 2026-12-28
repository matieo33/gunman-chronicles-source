// How things break: CBreakable of the original, func_break.cpp. Source's own class does the rest and comes here on native maps.
// And CEnvShooter, effects.cpp, which throws pieces that make the same sounds.
#include "cbase.h"
#include "func_break.h"
#include "gib.h"
#include "te_effect_dispatch.h"
#include "gn_level.h"
#include "gn_monster.h"
#include "gn_explosive.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

struct GnMaterial { const char *hit; int hits; const char *bust; int busts; const char *pieces; int flag; };
static const GnMaterial s_materials[] =								// by the number of the material
{
	{ "debris/glass%d.wav", 3, "debris/bustglass%d.wav", 2, "models/glassgibs.mdl", BREAK_GLASS },
	{ "debris/wood%d.wav", 3, "debris/bustcrate%d.wav", 2, "models/woodgibs.mdl", BREAK_WOOD },
	{ "debris/metal%d.wav", 3, "debris/bustmetal%d.wav", 2, "models/metalplategibs.mdl", BREAK_METAL },
	{ "debris/flesh%d.wav", 6, "debris/bustflesh%d.wav", 2, "models/fleshgibs.mdl", BREAK_FLESH },
	{ "debris/concrete%d.wav", 3, "debris/bustconcrete%d.wav", 2, "models/cindergibs.mdl", BREAK_CONCRETE },
	{ NULL, 0, "debris/bustceiling.wav", 1, "models/ceilinggibs.mdl", 0 },
	{ "debris/glass%d.wav", 3, "debris/bustmetal%d.wav", 2, "models/computergibs.mdl", BREAK_METAL },
	{ "debris/glass%d.wav", 3, "debris/bustglass%d.wav", 2, "models/glassgibs.mdl", 0 },
	{ "debris/concrete%d.wav", 3, "debris/bustconcrete%d.wav", 2, "models/rockgibs.mdl", BREAK_CONCRETE },
};
static const GnMaterial *Of( int material ) { return material >= 0 && material < ARRAYSIZE( s_materials ) ? &s_materials[material] : NULL; }

static const char *Name( const char *format, int number, bool flesh = false )
{
	static char s_name[64];
	Q_snprintf( s_name, sizeof( s_name ), format, flesh && number > 3 ? number + 1 : number );	// there is no flesh4 among them
	return s_name;
}

static void PrecacheHits( int material )							// MaterialSoundPrecache
{
	const GnMaterial *what = Of( material );
	for ( int i = 1; what && i <= what->hits; i++ )
		CBaseEntity::PrecacheSound( Name( what->hit, i, material == matFlesh ) );
}

void GN_MaterialSound( CBaseEntity *entity, int material, float volume )	// MaterialSoundRandom
{
	const GnMaterial *what = Of( material );
	if ( entity && what && what->hits )
		GN_Sound( entity, CHAN_BODY, Name( what->hit, random->RandomInt( 1, what->hits ), material == matFlesh ), volume, 1 );
}

void CBreakable::GnPrecache()
{
	const GnMaterial *what = Of( m_Material );
	for ( int i = 1; what && i <= what->busts; i++ )
		PrecacheSound( Name( what->bust, i ) );
	if ( m_Material == matComputer )
	{
		PrecacheSound( "buttons/spark5.wav" );
		PrecacheSound( "buttons/spark6.wav" );
		PrecacheHits( matMetal );
	}
	PrecacheHits( m_Material );
	m_iszModelName = m_iszGibModel != NULL_STRING ? m_iszGibModel : AllocPooledString( what ? what->pieces : "models/woodgibs.mdl" );
	PrecacheModel( STRING( m_iszModelName ) );
	if ( m_iszSpawnObject != NULL_STRING )
		UTIL_PrecacheOther( STRING( m_iszSpawnObject ) );
	if ( m_ExplosionMagnitude > 0 )
		UTIL_PrecacheOther( "gn_explosion" );
}

void CBreakable::GnDamageSound()
{
	const int pitch = random->RandomInt( 0, 2 ) ? 100 : 95 + random->RandomInt( 0, 34 );
	const float volume = random->RandomFloat( 0.75f, 1 );
	const int material = m_Material == matComputer && random->RandomInt( 0, 1 ) ? matMetal : m_Material;
	const GnMaterial *what = Of( material );
	if ( !what || !what->hits )
		return;
	int number = random->RandomInt( 1, what->hits );
	if ( material == matMetal )
		number = random->RandomInt( 0, 1 ) ? 3 : 1;					// sic: never the second
	GN_Sound( this, CHAN_VOICE, Name( what->hit, number, material == matFlesh ), volume, 0.8f, pitch );
}

void CBreakable::GnTraceAttack( const trace_t &tr )
{
	if ( !random->RandomInt( 0, 1 ) )
		return;
	if ( m_Material == matUnbreakableGlass )
		GN_ShowEffect( GN_RICOCHET, tr.endpos, random->RandomFloat( 0.5f, 1.5f ) );
	if ( m_Material != matComputer )
		return;
	GN_Sparks( tr.endpos );
	const float volume = random->RandomFloat( 0.7f, 1 );
	GN_Sound( this, CHAN_VOICE, random->RandomInt( 0, 1 ) ? "buttons/spark5.wav" : "buttons/spark6.wav", volume );
}

void CBreakable::GnDie()
{
	int pitch = 95 + random->RandomInt( 0, 29 );
	if ( pitch > 97 && pitch < 103 )
		pitch = 100;
	const float volume = MIN( random->RandomFloat( 0.85f, 1 ) + abs( (int)m_iHealth ) / 100.0f, 1.0f );
	const GnMaterial *what = Of( m_Material );
	if ( what && m_Material != matUnbreakableGlass )
		GN_Sound( this, CHAN_VOICE, Name( what->bust, random->RandomInt( 1, what->busts ) ), volume, 0.8f, pitch );
	// The pieces do not fly off in any direction: no map says "directed". Their number is the original client's (hw.dll 100154C0)
	const Vector at = WorldSpaceCenter(), size = CollisionProp()->OBBSize();
	const int count = ( size.x * size.y + size.y * size.z + size.z * size.x ) / ( 3 * 12 * 12 * 3 );
	if ( count > 0 )
		GN_ShowBreak( at, size, vec3_origin, 10, STRING( m_iszModelName ), MIN( count, 100 ), 2.5f, what ? what->flag : 0 );
	ResetOnGroundFlags();
	SetName( NULL_STRING );										// Don't fire something that could fire myself
	AddSolidFlags( FSOLID_NOT_SOLID );
	m_OnBreak.FireOutput( m_hBreaker, this );
	VPhysicsDestroyObject();
	SetThink( &CBreakable::SUB_Remove );
	SetNextThink( gpGlobals->curtime + 0.1f );
	if ( m_iszSpawnObject != NULL_STRING )
		CBaseEntity::Create( STRING( m_iszSpawnObject ), at, GetAbsAngles(), this );
	if ( m_ExplosionMagnitude <= 0 )
		return;
	CBaseEntity *explosion = CBaseEntity::CreateNoSpawn( "gn_explosion", at, GetAbsAngles(), this );
	explosion->KeyValue( "iMagnitude", UTIL_VarArgs( "%d", m_ExplosionMagnitude ) );
	DispatchSpawn( explosion );
	explosion->AcceptInput( "Explode", this, this, variant_t(), 0 );
}

//-----------------------------------------------------------------------------
// env_shooter
//-----------------------------------------------------------------------------
class CGnShooter : public CPointEntity
{
	DECLARE_CLASS( CGnShooter, CPointEntity );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( STRING( m_model ) );
		static const int materials[] = { matGlass, matWood, matMetal, matFlesh, matRocks };
		m_material = m_sounds >= 0 && m_sounds < ARRAYSIZE( materials ) ? materials[m_sounds] : matNone;
		PrecacheHits( m_material );
	}
	virtual void Spawn()
	{
		Precache();
		if ( !m_delay )
			m_delay = 0.1f;
		if ( !m_life )
			m_life = 25;
		m_capacity = m_count;
		AngleVectors( GetAbsAngles(), &m_way );
		SetAbsAngles( vec3_angle );								// SetMovedir
	}
	void InputShoot( inputdata_t & )
	{
		SetThink( &CGnShooter::Shoot );
		SetNextThink( gpGlobals->curtime );
	}
	void Shoot()
	{
		// sic: the original spreads them along whatever directions were worked out last; these are the world's
		Vector way = m_way + RandomVector( -1, 1 ) * m_variance;
		VectorNormalize( way );
		const int parts = modelinfo->GetModelFrameCount( modelinfo->GetModel( modelinfo->GetModelIndex( STRING( m_model ) ) ) );
		CGib *gib = GN_MakeGib( STRING( m_model ), parts > 1 ? random->RandomInt( 0, parts - 1 ) : 0, DONT_BLEED, m_life * random->RandomFloat( 0.95f, 1.05f ) );
		gib->m_material = m_material;
		gib->SetRenderMode( GetRenderMode() );
		gib->m_nRenderFX = m_nRenderFX;
		gib->SetRenderColorA( GetRenderColor().a );
		gib->SetAbsOrigin( GetAbsOrigin() );
		gib->SetAbsVelocity( way * m_speed );
		gib->SetLocalAngularVelocity( QAngle( random->RandomFloat( 100, 200 ), random->RandomFloat( 100, 300 ), 0 ) );
		SetNextThink( gpGlobals->curtime + m_delay );
		if ( --m_count > 0 )
			return;
		if ( !HasSpawnFlags( 1 ) )								// SF_GIBSHOOTER_REPEATABLE
		{
			UTIL_Remove( this );
			return;
		}
		m_count = m_capacity;
		SetThink( NULL );
	}

private:
	string_t m_model;
	int m_count, m_capacity, m_sounds, m_material;
	float m_speed, m_variance, m_life, m_delay;
	Vector m_way;
};
LINK_ENTITY_TO_CLASS( gn_shooter, CGnShooter );
BEGIN_DATADESC( CGnShooter )
	DEFINE_KEYFIELD( m_model, FIELD_STRING, "shootmodel" ),
	DEFINE_KEYFIELD( m_count, FIELD_INTEGER, "m_iGibs" ),
	DEFINE_KEYFIELD( m_sounds, FIELD_INTEGER, "shootsounds" ),
	DEFINE_KEYFIELD( m_speed, FIELD_FLOAT, "m_flVelocity" ),
	DEFINE_KEYFIELD( m_variance, FIELD_FLOAT, "m_flVariance" ),
	DEFINE_KEYFIELD( m_life, FIELD_FLOAT, "m_flGibLife" ),
	DEFINE_KEYFIELD( m_delay, FIELD_FLOAT, "delay" ),
	DEFINE_FIELD( m_capacity, FIELD_INTEGER ),
	DEFINE_FIELD( m_material, FIELD_INTEGER ),
	DEFINE_FIELD( m_way, FIELD_VECTOR ),
	DEFINE_FUNCTION( Shoot ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Shoot", InputShoot ),
END_DATADESC()
