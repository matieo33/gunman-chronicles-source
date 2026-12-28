// gn_water: func_water of the original (CBaseDoor, doors.cpp). It moves like a door and nothing is ever stopped by it.
// What it is made of is looked up in the original's collision tree of its model, wherever it is.
#include "cbase.h"
#include "doors.h"
#include "gunman/native/gn_native.h"
#include "gn_level.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

class CGnWater;
static CUtlVector<CGnWater *> s_waters;

class CGnWater : public CBaseDoor
{
	DECLARE_CLASS( CGnWater, CBaseDoor );
	DECLARE_DATADESC();
	DECLARE_SERVERCLASS();
public:
	CGnWater() { s_waters.AddToTail( this ); }
	~CGnWater() { s_waters.FindAndRemove( this ); }
	virtual void Precache()
	{
		BaseClass::Precache();
		PrecacheSound( "player/pl_wade1.wav" );
		PrecacheSound( "player/pl_wade2.wav" );
		PrecacheSound( "player/pl_wade3.wav" );
		PrecacheSound( "player/pl_wade4.wav" );
	}
	virtual void Spawn()
	{
		const bool open = HasSpawnFlags( SF_DOOR_START_OPEN_OBSOLETE );
		RemoveSpawnFlags( SF_DOOR_START_OPEN_OBSOLETE );
		BaseClass::Spawn();
		SetSolid( SOLID_NONE );
		SetTouch( NULL );
		if ( open )												// the places change roles, unlike with Source's door
		{
			V_swap( m_vecPosition1, m_vecPosition2 );
			UTIL_SetOrigin( this, m_vecPosition1 );
		}
	}
	virtual bool CreateVPhysics() { return false; }
	int At( const Vector &at ) const
	{
		return GN_ModelContents( m_model, at - GetAbsOrigin() ) == GN_EMPTY ? GN_EMPTY : m_liquid;
	}
private:
	CNetworkVar( float, m_flWave );
	CNetworkVar( bool, m_adds );
	int m_model, m_liquid;
};
LINK_ENTITY_TO_CLASS( gn_water, CGnWater );
IMPLEMENT_SERVERCLASS_ST( CGnWater, DT_GnWater )
	SendPropFloat( SENDINFO( m_flWave ), 0, SPROP_NOSCALE ),
	SendPropBool( SENDINFO( m_adds ) ),
END_SEND_TABLE()
BEGIN_DATADESC( CGnWater )
	DEFINE_KEYFIELD( m_flWave, FIELD_FLOAT, "wave" ),
	DEFINE_KEYFIELD( m_adds, FIELD_BOOLEAN, "adds" ),
	DEFINE_KEYFIELD( m_model, FIELD_INTEGER, "number" ),
	DEFINE_KEYFIELD( m_liquid, FIELD_INTEGER, "liquid" ),
END_DATADESC()

int GN_PoolAt( const Vector &at )
{
	for ( int i = 0; i < s_waters.Count(); i++ )
	{
		const int contents = s_waters[i]->At( at );
		if ( contents != GN_EMPTY )
			return contents;
	}
	return GN_EMPTY;
}

int GN_PointContents( const Vector &at )						// for UTIL_PointContents: Source knows the world only
{
	const int liquid = s_waters.Count() && GN_Native() ? GN_PoolAt( at ) : GN_EMPTY;
	return liquid == GN_EMPTY ? 0 : liquid == GN_WATER ? CONTENTS_WATER : CONTENTS_SLIME;
}

// What is made under water was not outside before: SV_CheckWaterTransition only notes where it is the first time. Monsters go through
// SV_CheckWater before that, so theirs is not the first.
bool GN_FirstWater( CBaseEntity *entity )
{
	const int known = 1 << 16;									// no EFL_ of Source's
	if ( !GN_Native() || entity->IsEFlagSet( known ) )
		return false;
	entity->AddEFlags( known );
	return entity->GetMoveType() != MOVETYPE_STEP;
}

bool GN_CrossWater( CBaseEntity *entity, bool in )			// SV_CheckWaterTransition: two sounds and no splash
{
	if ( !GN_Native() )
		return false;
	GN_Sound( entity, CHAN_AUTO, in ? "player/pl_wade1.wav" : "player/pl_wade2.wav", 1, 1 );
	if ( entity->GetMoveType() == MOVETYPE_STEP && entity->GetHealth() >= 0 && ( !in || ( entity->GetWaterType() & CONTENTS_WATER ) ) )
		GN_Sound( entity, CHAN_BODY, UTIL_VarArgs( "player/pl_wade%d.wav", random->RandomInt( 1, 4 ) ) );	// SV_WaterMove, hw.dll 1008B010
	return true;
}
