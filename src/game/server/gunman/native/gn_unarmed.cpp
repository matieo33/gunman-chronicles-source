// monster_human_unarmed: CFriendlyUnarmed, friendlyunarmed.cpp of the original. He never follows, he only answers.
#include "cbase.h"
#include "ai_hull.h"
#include "gn_level.h"
#include "gn_monster.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

class CGnUnarmed : public CGnMonster
{
	DECLARE_CLASS( CGnUnarmed, CGnMonster );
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
	virtual int ObjectCaps() { return BaseClass::ObjectCaps() | FCAP_IMPULSE_USE; }
	virtual int PlayScriptedSentence( const char *sentence, float delay, float volume, soundlevel_t level, bool concurrent, CBaseEntity *listener )
	{
		const int index = BaseClass::PlayScriptedSentence( sentence, delay, volume, level, concurrent, listener );
		if ( index >= 0 )
			m_quiet = gpGlobals->curtime + engine->SentenceLength( index );	// m_useTime, scripted.cpp
		return index;
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float )	// FollowerUse, DeclineFollowing
	{
		if ( !IsAlive() || m_quiet > gpGlobals->curtime || m_answer == NULL_STRING )
			return;
		SENTENCEG_PlayRndSz( edict(), STRING( m_answer ), 1, SNDLVL_NORM, 0, 100 );
	}
private:
	int m_gun;
	string_t m_answer;
	float m_quiet;
};
LINK_ENTITY_TO_CLASS( monster_human_unarmed, CGnUnarmed );
BEGIN_DATADESC( CGnUnarmed )
	DEFINE_KEYFIELD( m_gun, FIELD_INTEGER, "gunstate" ),
	DEFINE_KEYFIELD( m_answer, FIELD_STRING, "gn_use" ),
	DEFINE_FIELD( m_quiet, FIELD_TIME ),
END_DATADESC()
