// monster_scorpion, the small one: CScorpion, scorpion.cpp of the original, on Source's AI
#include "cbase.h"
#include "ai_hull.h"
#include "ai_motor.h"
#include "npcevent.h"
#include "player.h"
#include "gn_level.h"
#include "gn_monster.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

class CGnScorpion : public CGnMonster
{
	DECLARE_CLASS( CGnScorpion, CGnMonster );
	DECLARE_DATADESC();
	DEFINE_CUSTOM_AI;
public:
	virtual void Precache()
	{
		static const char *const sounds[] = { "sm_scorp/sm_scorp_attacka.wav", "sm_scorp/sm_scorp_attackb.wav", "sm_scorp/sm_scorp_die.wav",
			"sm_scorp/sm_scorp_flinch.wav", "sm_scorp/sm_scorp_idle1.wav", "sm_scorp/sm_scorp_idle2.wav", "sm_scorp/sm_scorp_scamper.wav",
			"lg_scorp/lg_scorp_attackb.wav", "common/smallsplat.wav" };
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( sounds[i] );
		PrecacheModel( "models/scorpion_small.mdl" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/scorpion_small.mdl", HULL_TINY, BLOOD_COLOR_YELLOW );	// 24 x 24 x 24. The original's yellow is darker (colour 200)
		const float health = GN_Skill( "sk_smlscorp_h" );
		m_iHealth = health + random->RandomFloat( 0, health ) * GN_Skill( "sk_percent_random_h" ) * 0.01f;	// UTIL_RandomizeHealth
		if ( !m_nSkin )
			m_nSkin = m_skin;
		CapabilitiesAdd( bits_CAP_MOVE_GROUND | bits_CAP_INNATE_RANGE_ATTACK1 | bits_CAP_INNATE_MELEE_ATTACK2 );
		NPCInit();
		m_flFieldOfView = VIEW_FIELD_WIDE;						// MonsterInit: gMonsterTypes[10] overrides the .5 of Spawn
		SetViewOffset( Vector( 0, 0, 20 ) );
	}
	virtual Vector EyeOffset( Activity ) { return Vector( 0, 0, 20 ); }
	virtual Class_T Classify() { return CLASS_ANTLION; }		// CLASS_ALIEN_PREDATOR: at odds with the player, his friends and the bandits
	virtual Vector BodyTarget( const Vector &, bool ) { return Middle( this ); }
	virtual int GetSoundInterests() { return SOUND_WORLD | SOUND_COMBAT | SOUND_PLAYER; }
	virtual bool InnateWeaponLOSCondition( const Vector &, const Vector &, bool ) { return true; }
	virtual float MaxYawSpeed()									// SetYawSpeed
	{
		switch ( GetActivity() )
		{
		case ACT_IDLE:
			return 50;
		case ACT_RUN:
		case ACT_WALK:
			return 70;
		case ACT_TURN_LEFT:
		case ACT_TURN_RIGHT:
		case ACT_MELEE_ATTACK1:
		case ACT_MELEE_ATTACK2:
			return 90;
		default:
			return 30;
		}
	}
	virtual void Touch( CBaseEntity *other )					// SquashTouch: a player that touches it squashes it
	{
		BaseClass::Touch( other );
		if ( other->IsPlayer() )
			TakeDamage( CTakeDamageInfo( other, other, 100, DMG_CRUSH ) );
	}
	virtual int RangeAttack1Conditions( float, float distance ) { return distance < 256 && distance > 64 ? COND_CAN_RANGE_ATTACK1 : COND_NONE; }
	virtual int MeleeAttack2Conditions( float dot, float distance )
	{
		return GetFlags() & FL_ONGROUND && distance <= 64 && dot >= 0.65f ? COND_CAN_MELEE_ATTACK2 : COND_NONE;
	}
	virtual int TranslateSchedule( int schedule );
	virtual void PrescheduleThink()
	{
		BaseClass::PrescheduleThink();
		Align();
		if ( GetActivity() == ACT_RUN || GetActivity() == ACT_WALK )	// ScamperSound: every other think
		{
			static bool s_scamper;								// sic: one for all of them
			s_scamper = !s_scamper;
			if ( s_scamper )
				GN_Sound( this, CHAN_BODY, "sm_scorp/sm_scorp_scamper.wav", 0.5f );
		}
	}
	virtual void HandleAnimEvent( animevent_t *event )
	{
		if ( event->event == CLAW || event->event == STING )
			Strike( GN_Skill( event->event == CLAW ? "sk_smlscorp_claw_d" : "sk_smlscorp_sting_d" ) );
		else
			BaseClass::HandleAnimEvent( event );
	}
	virtual void PainSound( const CTakeDamageInfo & ) { GN_Sound( this, CHAN_VOICE, "sm_scorp/sm_scorp_flinch.wav", 1, 2 ); }
	virtual void DeathSound( const CTakeDamageInfo & ) { GN_Sound( this, CHAN_BODY, "sm_scorp/sm_scorp_die.wav", 1, 2 ); }
	virtual void IdleSound()
	{
		GN_Sound( this, CHAN_VOICE, random->RandomInt( 0, 1 ) ? "sm_scorp/sm_scorp_idle2.wav" : "sm_scorp/sm_scorp_idle1.wav", 1, 2 );
	}

protected:
	virtual bool HasGibs() { return false; }
	virtual void GibSound() { GN_Sound( this, CHAN_WEAPON, "common/smallsplat.wav", 0.3f ); }

private:
	enum { CLAW = 1, STING };
	static Vector Middle( CBaseEntity *scorpion ) { return scorpion->GetAbsOrigin() + Vector( 0, 0, 6 ); }

	void Strike( float damage )									// CBaseMonster::CheckEnemyMeleeHit( 64, damage, DMG_SLASH, 3, 0 )
	{
		CBaseEntity *enemy = GetEnemy();
		if ( !enemy || !FInViewCone( enemy ) )
			return;
		const Vector size = enemy->CollisionProp()->OBBSize();
		// the original's players and monsters have their origin in the middle and at the feet
		Vector there = enemy->GetAbsOrigin();
		if ( enemy->IsPlayer() )
			there.z += size.z / 2;
		if ( ( GetAbsOrigin() - there ).Length() - size.x / 2 > 64 )
			return;
		trace_t tr;
		UTIL_TraceLine( GetAbsOrigin() + Vector( 0, 0, 8 ), enemy->WorldSpaceCenter(), MASK_SHOT_HULL, this, COLLISION_GROUP_NONE, &tr );
		CBaseEntity *hit = tr.m_pEnt;
		if ( !hit || damage <= 0 || hit->m_takedamage == DAMAGE_NO )
			return;
		hit->TakeDamage( CTakeDamageInfo( this, this, damage, DMG_SLASH ) );
		if ( hit->IsNPC() || hit->IsPlayer() )
			Bleed( hit, damage );
		CBasePlayer *player = ToBasePlayer( hit );
		if ( !player )
			return;
		player->m_Local.m_vecPunchAngle.SetZ( random->RandomInt( -3, 3 ) );
		player->m_Local.m_vecPunchAngle.SetX( random->RandomInt( -3, 3 ) );
		GN_Sound( player, CHAN_VOICE, "lg_scorp/lg_scorp_attackb.wav", 0.1f, 2, 70 );
	}

	// AlignToGround: it tilts to the slope, by how much it faces along it and across it
	void Align()
	{
		if ( !IsAlive() )
			return;
		trace_t tr;
		UTIL_TraceLine( GetAbsOrigin() + Vector( 0, 0, 8 ), GetAbsOrigin() - Vector( 0, 0, 2048 ), MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
		if ( tr.fraction == 1 || tr.startsolid )
			return;
		const float slope = RAD2DEG( acos( clamp( tr.plane.normal.z, -1.0f, 1.0f ) ) );
		QAngle angles = GetAbsAngles();
		const float turned = AngleNormalize( angles.y - RAD2DEG( atan2( tr.plane.normal.y, tr.plane.normal.x ) ) );
		angles.x = ( 1 - 2 * fabs( turned ) / 180 ) * slope;	// down is positive here, unlike in the original
		angles.z = ( 1 - 2 * fabs( AngleNormalize( turned - 90 ) ) / 180 ) * slope;
		SetAbsAngles( angles );
	}
	int m_skin;
};
LINK_ENTITY_TO_CLASS( monster_scorpion, CGnScorpion );
BEGIN_DATADESC( CGnScorpion )
	DEFINE_KEYFIELD( m_skin, FIELD_INTEGER, "_skin" ),
END_DATADESC()

enum { SCHED_GNS_CHARGE = LAST_SHARED_SCHEDULE };

int CGnScorpion::TranslateSchedule( int schedule )
{
	return schedule == SCHED_RANGE_ATTACK1 ? SCHED_GNS_CHARGE : BaseClass::TranslateSchedule( schedule );
}

AI_BEGIN_CUSTOM_NPC( monster_scorpion, CGnScorpion )
	DEFINE_SCHEDULE( SCHED_GNS_CHARGE,
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_COMBAT_FACE"
		"		TASK_GET_PATH_TO_ENEMY			0"
		"		TASK_RUN_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"	Interrupts"
		"		COND_NEW_ENEMY"
		"		COND_CAN_RANGE_ATTACK1"
		"		COND_CAN_MELEE_ATTACK1"
		"		COND_CAN_RANGE_ATTACK2"
		"		COND_CAN_MELEE_ATTACK2"
		"		COND_ENEMY_OCCLUDED"
		"		COND_NO_PRIMARY_AMMO" )
AI_END_CUSTOM_NPC()
