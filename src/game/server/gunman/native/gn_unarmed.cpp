// monster_human_unarmed: CFriendlyUnarmed, friendlyunarmed.cpp of the original. He never follows, he only talks.
#include "cbase.h"
#include "ai_hull.h"
#include "gn_talk.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

class CGnUnarmed : public CGnTalker
{
	DECLARE_CLASS( CGnUnarmed, CGnTalker );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "models/gunmantrooper_ng.mdl" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/gunmantrooper_ng.mdl", HULL_HUMAN );
		SetBloodColor( BLOOD_COLOR_RED );
		m_iHealth = 80;
		m_flFieldOfView = VIEW_FIELD_WIDE;
		CapabilitiesAdd( bits_CAP_MOVE_GROUND | bits_CAP_DOORS_GROUP );
		NPCInit();
		SetViewOffset( EyeOffset( ACT_IDLE ) );
		SetBodygroup( 0, 0 );
		SetBodygroup( 1, m_gun == 2 ? 2 : 0 );
		SetBodygroup( 2, 0 );
	}
	virtual Vector EyeOffset( Activity ) { return Vector( 0, 0, 70 ); }	// the model's: its Spawn says 50, but MonsterInit comes after
	virtual GnKind Kind() { return GN_PLAYER_ALLY; }
	virtual float MaxYawSpeed() { return GetActivity() == ACT_RUN ? 90 : 70; }
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float )	// FollowerUse, DeclineFollowing
	{
		if ( IsAlive() && m_quiet <= gpGlobals->curtime )
			Say( USE_, 2, 0.8f );
	}
private:
	int m_gun;
};
LINK_ENTITY_TO_CLASS( monster_human_unarmed, CGnUnarmed );
BEGIN_DATADESC( CGnUnarmed )
	DEFINE_KEYFIELD( m_gun, FIELD_INTEGER, "gunstate" ),
END_DATADESC()
