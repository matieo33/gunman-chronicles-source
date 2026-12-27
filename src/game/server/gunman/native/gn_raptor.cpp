// monster_raptor: CRaptor, raptor.cpp of the original, on Source's AI. With skin 1 it carries a saddle and is on the bandits' side.
// At the end of the file: monster_microraptor, its small and simpler cousin.
#include "cbase.h"
#include "ai_hull.h"
#include "ai_motor.h"
#include "ai_memory.h"
#include "ai_senses.h"
#include "movevars_shared.h"
#include "npcevent.h"
#include "player.h"
#include "soundent.h"
#include "gn_monster.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static int ACT_EAT;										// Source has no such activity of its own

class CGnRaptor : public CGnMonster
{
	DECLARE_CLASS( CGnRaptor, CGnMonster );
	DECLARE_DATADESC();
	DEFINE_CUSTOM_AI;
public:
	virtual void Precache()
	{
		static const char *const sounds[] = { "smallflinch", "seeplayer2", "seeplayer1", "idlenormal2", "idlenormal1", "idlechitter2", "idlechitter1",
			"diesimple", "diefight", "bitechunk", "biteattack2", "biteattack1", "bigflinch" };
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( UTIL_VarArgs( "rheptor/%s.wav", sounds[i] ) );
		PrecacheSound( "lg_scorp/lg_scorp_attackb.wav" );
		PrecacheModel( "models/rheptor.mdl" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/rheptor.mdl", HULL_HUMAN );			// it finds its way like a man: the original's hull 1 is 72 high
		m_iHealth = GN_RandomHealth( "sk_raptor_h" );
		m_hurt = gpGlobals->curtime - 20;
		m_relaxed = true;
		m_pitch = random->RandomInt( 97, 103 );
		CapabilitiesAdd( bits_CAP_MOVE_GROUND | bits_CAP_INNATE_MELEE_ATTACK1 | bits_CAP_INNATE_MELEE_ATTACK2 );
		NPCInit();
		UTIL_SetSize( this, Vector( -16, -16, 0 ), Vector( 16, 16, 40 ) );
		const Vector mins( -48, -48, 0 ), maxs( 48, 48, 96 );	// SetObjectCollisionBox: shots meet its parts in here
		CollisionProp()->SetSurroundingBoundsType( USE_SPECIFIED_BOUNDS, &mins, &maxs );
		SetViewOffset( Vector( 0, 0, 48 ) );
		if ( Saddled() )
			SetBodygroup( SADDLE, 1 );
	}
	virtual Vector EyeOffset( Activity ) { return Vector( 0, 0, 48 ); }
	virtual Vector Core() { return GetAbsOrigin() + Vector( 0, 0, 48 ); }
	virtual Vector BodyTarget( const Vector &, bool ) { return Core(); }
	virtual GnKind Kind() { return Saddled() ? GN_HUMAN_MILITARY : GN_ALIEN_PREDATOR; }
	virtual int Species() { return 8; }
	virtual int Relation( CBaseEntity *target )					// it hates nests, unless it is busy with an enemy that isn't one
	{
		if ( !IsNest( target ) )
			return BaseClass::Relation( target );
		return !GetEnemy() || IsNest( GetEnemy() ) ? GN_NEMESIS : GN_INDIFFERENT;
	}
	virtual int GetSoundInterests()
	{
		return SOUND_WORLD | SOUND_COMBAT | SOUND_CARCASS | SOUND_MEAT | SOUND_GARBAGE | SOUND_DANGER | SOUND_PLAYER;
	}
	virtual float MaxYawSpeed()									// SetYawSpeed
	{
		switch ( GetActivity() )
		{
		case ACT_IDLE:
		case ACT_WALK:
			return 90;
		case ACT_TURN_LEFT:
		case ACT_TURN_RIGHT:
			return 270;
		case ACT_RUN:
			return 180;
		case ACT_FLY:
			return 360;
		default:
			return 100;
		}
	}
	virtual float Rate() { return g_iSkillLevel == SKILL_MEDIUM ? 1.0f : g_iSkillLevel == SKILL_HARD ? 1.2f : 0.8f; }	// it moves faster on harder settings
	virtual int MeleeAttack1Conditions( float dot, float distance )
	{
		return distance <= 45 && dot >= 0.7f && GetEnemy() && GetEnemy()->GetFlags() & FL_ONGROUND ? COND_CAN_MELEE_ATTACK1 : COND_NONE;
	}
	virtual int MeleeAttack2Conditions( float dot, float distance )	// the leap
	{
		return m_nextJump <= gpGlobals->curtime && distance <= 128 && distance >= 64 && dot > 0.9f ? COND_CAN_MELEE_ATTACK2 : COND_NONE;
	}
	// SetActivity: "biteattack" at someone tall, "attack" at a nest or someone short
	virtual Activity NPC_TranslateActivity( Activity activity )
	{
		if ( activity == ACT_MELEE_ATTACK2 && GetEnemy() && ( IsNest( GetEnemy() ) || GetEnemy()->CollisionProp()->OBBSize().z <= 48 ) )
			return ACT_MELEE_ATTACK1;
		return BaseClass::NPC_TranslateActivity( activity );
	}
	virtual int OnTakeDamage( const CTakeDamageInfo &info );
	virtual void Event_Killed( const CTakeDamageInfo &info )
	{
		if ( LastHitGroup() == HITGROUP_HEAD && info.GetDamageType() & DMG_BULLET )	// GetDeathActivity
		{
			SetBodygroup( HEAD, 1 );
			SetBodygroup( SADDLE, 0 );
		}
		BaseClass::Event_Killed( info );
	}
	virtual void Touch( CBaseEntity *other );
	virtual void HandleAnimEvent( animevent_t *event );
	virtual void GatherConditions()
	{
		BaseClass::GatherConditions();
		// IgnoreConditions: no time for food when hurt in the last 20 seconds, or when after a nest
		if ( m_NPCState != NPC_STATE_SCRIPT && ( gpGlobals->curtime - m_hurt <= 20 || IsNest( GetEnemy() ) ) )
			ClearCondition( COND_SMELL );
	}
	virtual NPC_STATE SelectIdealState()						// something that hurts it makes it forget a nest
	{
		if ( m_NPCState == NPC_STATE_COMBAT && IsNest( GetEnemy() ) && ( HasCondition( COND_LIGHT_DAMAGE ) || HasCondition( COND_HEAVY_DAMAGE ) ) )
		{
			SetEnemy( NULL );
			return NPC_STATE_ALERT;
		}
		return BaseClass::SelectIdealState();
	}
	virtual bool CanFlinch() { return false; }					// SelectSchedule says when
	virtual int SelectSchedule();
	virtual void StartTask( const Task_t *task );
	virtual void RunTask( const Task_t *task );
	virtual void IdleSound()
	{
		static const char *const sounds[] = { "idlenormal1", "idlenormal2", "idlechitter1", NULL, "idlechitter2" };	// sic: one time in five it stays quiet
		const char *sound = sounds[random->RandomInt( 0, 4 )];
		if ( sound )
			GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "rheptor/%s.wav", sound ), 1, 0.8f, m_pitch );
	}
	virtual void AlertSound() { GN_Sound( this, CHAN_BODY, UTIL_VarArgs( "rheptor/seeplayer%d.wav", random->RandomInt( 1, 2 ) ), 1, 0.8f, m_pitch ); }

protected:
	enum { BITE = 1, CLAW, LEAP, LANDED };						// events
	virtual int Flinches( bool ) { return 10; }					// how many times in a hundred when it is hurt; in combat or not
	virtual void BiteSound() { GN_Sound( this, CHAN_WEAPON, UTIL_VarArgs( "rheptor/biteattack%d.wav", random->RandomInt( 1, 2 ) ), 0.8f, 0.8f, m_pitch ); }
	virtual int Bites() { return SCHED_MELEE_ATTACK2; }
	void CallForHelp( const char *name );
	void LeapAtEnemy();
	bool Leap( const Vector &to );
	float m_nextJump;

private:
	enum { HEAD = 1, SADDLE = 2 };								// bodygroups
	bool Saddled() const { return m_nSkin == 1; }
	static bool IsNest( CBaseEntity *entity ) { return entity && FClassnameIs( entity, "decore_nest" ); }
	float m_hurt;
	int m_pitch;
protected:
	bool m_relaxed;												// no enemy since the last one died: it may go after food
	bool m_leaps;												// whoever it touches now is hurt
};
LINK_ENTITY_TO_CLASS( monster_raptor, CGnRaptor );
LINK_ENTITY_TO_CLASS( monster_rheptor, CGnRaptor );
BEGIN_DATADESC( CGnRaptor )
	DEFINE_FIELD( m_nextJump, FIELD_TIME ),
	DEFINE_FIELD( m_hurt, FIELD_TIME ),
	DEFINE_FIELD( m_pitch, FIELD_INTEGER ),
	DEFINE_FIELD( m_relaxed, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_leaps, FIELD_BOOLEAN ),
END_DATADESC()

enum { TASK_GNR_LEAP_START = LAST_SHARED_TASK, TASK_GNR_LEAP_FLY, TASK_GNR_LEAP_LAND, TASK_GNR_LEAP_AWAY, TASK_GNR_EAT };
enum { SCHED_GNR_LEAP = LAST_SHARED_SCHEDULE, SCHED_GNR_URGENT, SCHED_GNR_EAT, SCHED_GNR_PRETEND_EAT };

void CGnRaptor::CallForHelp( const char *name )
{
	if ( GetEnemy() )
		for ( CBaseEntity *it = NULL; ( it = gEntList.FindEntityByClassname( it, name ) ) != NULL; )
			if ( it->MyNPCPointer() && it->IsAlive() && ( it->GetAbsOrigin() - GetAbsOrigin() ).Length() < 1024 )
				it->MyNPCPointer()->UpdateEnemyMemory( GetEnemy(), GetEnemyLKP() );
}

// The others hear of its enemy. Raptors don't hurt each other, and the ourano hurts three times as much.
int CGnRaptor::OnTakeDamage( const CTakeDamageInfo &info )
{
	CallForHelp( "monster_raptor" );
	m_hurt = gpGlobals->curtime;
	CBaseEntity *attacker = info.GetAttacker();
	if ( attacker && ( FClassnameIs( attacker, "monster_raptor" ) || FClassnameIs( attacker, "monster_microraptor" ) ) )
		return 0;
	CTakeDamageInfo mine = info;
	if ( attacker && FClassnameIs( attacker, "monster_ourano" ) )
		mine.ScaleDamage( 3 );
	return BaseClass::OnTakeDamage( mine );
}

void CGnRaptor::HandleAnimEvent( animevent_t *event )
{
	switch ( event->event )
	{
	case BITE:
	case CLAW:
		{
			const float damage = GN_Skill( "sk_raptor_bite_d" );
			CBaseEntity *hit = StrikeEnemy( 70, damage, 10, 5 );
			if ( !hit )
				break;
			if ( hit->IsPlayer() || ( event->event == CLAW && hit->IsNPC() ) )
				Bleed( hit, event->event == BITE ? damage : GN_Skill( "sk_lrgscorp_sting_d" ) );	// sic: as much as after the large scorpion's sting
			if ( hit->IsPlayer() )
				GN_Sound( hit, CHAN_VOICE, "lg_scorp/lg_scorp_attackb.wav", 0.4f, 2, 60 );
		}
		break;
	case LEAP:
		LeapAtEnemy();
		break;
	case LANDED:												// nobody does anything with it
		break;
	default:
		BaseClass::HandleAnimEvent( event );
	}
}

void CGnRaptor::LeapAtEnemy()
{
	m_nextJump = gpGlobals->curtime + random->RandomInt( 5, 7 );
	if ( GetEnemy() )
		Leap( GetEnemy()->GetAbsOrigin() + Vector( 0, 0, !GetEnemy()->IsPlayer() ? 0 : GetEnemy()->GetFlags() & FL_DUCKING ? 18 : 36 ) );
}

bool CGnRaptor::Leap( const Vector &to )						// VecCheckThrow, h_ai.cpp, at a speed of 600
{
	const Vector from = GetAbsOrigin();
	const float gravity = sv_gravity.GetFloat(), time = ( to - from ).Length() / 600;
	if ( time <= 0 )
		return false;
	Vector top = ( from + to ) * 0.5f;
	top.z += 0.5f * gravity * ( time * 0.5f ) * ( time * 0.5f );
	trace_t tr;
	UTIL_TraceLine( from, top, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction != 1 )
		return false;
	UTIL_TraceLine( to, top, MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction != 1 )
		return false;
	SetGroundEntity( NULL );
	SetAbsVelocity( ( to - from ) / time + Vector( 0, 0, gravity * time * 0.5f ) );
	m_leaps = true;
	return true;
}

void CGnRaptor::Touch( CBaseEntity *other )						// JumpTouch
{
	BaseClass::Touch( other );
	if ( !m_leaps || other->IsSolidFlagSet( FSOLID_TRIGGER ) )
		return;
	if ( !( GetFlags() & FL_ONGROUND ) )
	{
		TaskComplete();
		if ( other->m_takedamage == DAMAGE_NO || GN_KindOf( other ) == Kind() )		// sic: these two leave it as dangerous as before
			return;
		const float damage = GN_Skill( "sk_raptor_jump_d" );
		other->TakeDamage( CTakeDamageInfo( this, this, damage, DMG_SLASH ) );
		if ( other->IsPlayer() || other->IsNPC() )
			Bleed( other, damage );
		if ( other->IsPlayer() )
			GN_Sound( other, CHAN_VOICE, "lg_scorp/lg_scorp_attackb.wav", 0.5f, 2, 50 );
	}
	m_leaps = false;
}

void CGnRaptor::StartTask( const Task_t *task )
{
	switch ( task->iTask )
	{
	case TASK_GNR_LEAP_START:
		SetIdealActivity( ACT_HOP );							// its first frame is the jump: LEAP
		break;
	case TASK_GNR_LEAP_FLY:
		SetIdealActivity( ACT_FLY );
		break;
	case TASK_GNR_LEAP_LAND:
		SetIdealActivity( ACT_LAND );
		break;
	case TASK_GNR_EAT:
		SetIdealActivity( (Activity)ACT_EAT );
		break;
	case TASK_GNR_LEAP_AWAY:
		{
			if ( HasCondition( COND_SEE_ENEMY ) )
			{
				TaskFail( "Sees its enemy" );
				break;
			}
			SetIdealActivity( ACT_IDLE );						// the original asks for ACT_LEAP. The model has none, and so shows its first sequence
			Vector velocity;
			GetVectors( &velocity, NULL, NULL );
			velocity *= 100 * random->RandomFloat( -1, 1 );
			velocity.z += random->RandomFloat( 0.1f, 0.4f ) * sv_gravity.GetFloat() * 0.5f;
			velocity.x += random->RandomFloat( -0.4f, 0.4f ) * sv_gravity.GetFloat() * 0.5f;
			SetGroundEntity( NULL );
			SetAbsVelocity( velocity );
		}
		break;
	case TASK_MELEE_ATTACK1:									// sic: this one makes the claw's sound too, but the bite's replaces it at once
	case TASK_MELEE_ATTACK2:
		BiteSound();
		BaseClass::StartTask( task );
		break;
	default:
		BaseClass::StartTask( task );
	}
}

void CGnRaptor::RunTask( const Task_t *task )
{
	switch ( task->iTask )
	{
	case TASK_GNR_LEAP_START:
		if ( IsActivityFinished() )
			TaskComplete();
		break;
	case TASK_GNR_LEAP_FLY:
		GetMotor()->UpdateYaw();
		if ( GetFlags() & FL_ONGROUND )
			TaskComplete();
		break;
	case TASK_GNR_LEAP_LAND:
		GetMotor()->SetIdealYawToTargetAndUpdate( GetEnemyLKP() );
		if ( IsActivityFinished() )
			TaskComplete();
		break;
	case TASK_GNR_LEAP_AWAY:
		if ( GetFlags() & FL_ONGROUND || IsActivityFinished() )
			TaskComplete();
		break;
	case TASK_GNR_EAT:											// sic: it eats until something interrupts it
		break;
	default:
		BaseClass::RunTask( task );
	}
}

int CGnRaptor::SelectSchedule()									// GetSchedule
{
	const bool hurt = HasCondition( COND_LIGHT_DAMAGE ) || HasCondition( COND_HEAVY_DAMAGE );
	if ( m_NPCState == NPC_STATE_COMBAT )
	{
		if ( HasCondition( COND_ENEMY_DEAD ) )
			m_relaxed = true;
		else
		{
			if ( hurt )
			{
				m_relaxed = false;
				if ( random->RandomInt( 0, 99 ) < Flinches( true ) )
					return SCHED_SMALL_FLINCH;
			}
			if ( HasCondition( COND_CAN_MELEE_ATTACK1 ) )
				return Bites();
			if ( HasCondition( COND_CAN_MELEE_ATTACK2 ) )
				return SCHED_GNR_LEAP;
			if ( hurt && !HasCondition( COND_NEW_ENEMY ) && !HasMemory( bits_MEMORY_FLINCHED ) )	// CBaseMonster::GetSchedule
				return SCHED_SMALL_FLINCH;
		}
	}
	else if ( m_NPCState == NPC_STATE_ALERT )
	{
		if ( HasCondition( COND_HEAR_COMBAT ) || HasCondition( COND_HEAR_DANGER ) || HasCondition( COND_HEAR_BULLET_IMPACT ) )
		{
			CSound *sound = GetBestSound();
			if ( sound && sound->SoundType() & ( SOUND_COMBAT | SOUND_DANGER ) )
			{
				m_relaxed = false;
				GetMotor()->SetIdealYawToTarget( sound->GetSoundOrigin() );
				return SCHED_GNR_URGENT;
			}
		}
		if ( hurt )
		{
			m_relaxed = false;
			return random->RandomInt( 0, 99 ) < Flinches( false ) ? SCHED_SMALL_FLINCH : SCHED_TAKE_COVER_FROM_ORIGIN;
		}
		if ( HasCondition( COND_SMELL ) && m_relaxed )
		{
			CSound *scent = GetBestScent();
			if ( scent && scent->SoundType() & ( SOUND_CARCASS | SOUND_MEAT ) )		// bits_COND_SMELL_FOOD
				return SCHED_GNR_EAT;
		}
	}
	return BaseClass::SelectSchedule();
}

AI_BEGIN_CUSTOM_NPC( monster_raptor, CGnRaptor )
	DECLARE_ACTIVITY( ACT_EAT )
	DECLARE_TASK( TASK_GNR_LEAP_START )
	DECLARE_TASK( TASK_GNR_LEAP_FLY )
	DECLARE_TASK( TASK_GNR_LEAP_LAND )
	DECLARE_TASK( TASK_GNR_LEAP_AWAY )
	DECLARE_TASK( TASK_GNR_EAT )

	DEFINE_SCHEDULE( SCHED_GNR_LEAP,						// slJumpAir, defaultai.cpp
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_GNR_LEAP_START				0"
		"		TASK_GNR_LEAP_FLY				0"
		"		TASK_STOP_MOVING				0"
		"		TASK_GNR_LEAP_LAND				0"
		"		TASK_FACE_ENEMY					0"
		"	Interrupts"
		"		COND_LIGHT_DAMAGE"
		"		COND_HEAVY_DAMAGE" )
	DEFINE_SCHEDULE( SCHED_GNR_URGENT,
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_CHASE_ENEMY_FAILED"
		"		TASK_GNR_LEAP_AWAY				0"
		"		TASK_SET_SCHEDULE				SCHEDULE:SCHED_TAKE_COVER_FROM_ORIGIN"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GNR_EAT,
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_GNR_PRETEND_EAT"
		"		TASK_STOP_MOVING				0"
		"		TASK_STORE_LASTPOSITION			0"
		"		TASK_GET_PATH_TO_BESTSCENT		0"
		"		TASK_WALK_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"		TASK_GNR_EAT					0"
		"	Interrupts"
		"		COND_LIGHT_DAMAGE"
		"		COND_HEAVY_DAMAGE"
		"		COND_HEAR_COMBAT"
		"		COND_HEAR_DANGER" )
	DEFINE_SCHEDULE( SCHED_GNR_PRETEND_EAT,					// it goes to its leader first, but is never in a squad (no bits_CAP_SQUAD) and so its own
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_IDLE_STAND"
		"		TASK_STOP_MOVING				0"
		"		TASK_STORE_LASTPOSITION			0"
		"		TASK_GNR_EAT					0"
		"	Interrupts"
		"		COND_LIGHT_DAMAGE"
		"		COND_HEAVY_DAMAGE"
		"		COND_HEAR_COMBAT"
		"		COND_HEAR_DANGER" )
AI_END_CUSTOM_NPC()

//-----------------------------------------------------------------------------
// monster_microraptor: CMicroRaptor, microraptor.cpp. The original derives it from its squad monsters, but it is never in a squad.
//-----------------------------------------------------------------------------
class CGnMicroRaptor : public CGnRaptor
{
	DECLARE_CLASS( CGnMicroRaptor, CGnRaptor );
public:
	virtual void Precache()
	{
		static const char *const sounds[] = { "BigFlinch_F0", "BiteChunk_F0", "ChewChunk_F0", "DieFight", "DieSimple", "FootStep1", "FootStep2", "IdleChitter_F0",
			"IdleNormal_F0", "IdleNormal_F02", "LeapStartMiddleEnd_F0", "RoarAngry_F0", "Run_F0", "SeePlayer", "SeePlayer2", "SmallFlinch_F0" };
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( UTIL_VarArgs( "raptor/Raptor_%s.wav", sounds[i] ) );
		PrecacheSound( "lg_scorp/lg_scorp_attackb.wav" );
		PrecacheModel( "models/raptor.mdl" );
		CGnMonster::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/raptor.mdl", HULL_HUMAN );				// as the raptor: the original's hull 1
		m_iHealth = 12;
		m_relaxed = true;
		CapabilitiesAdd( bits_CAP_MOVE_GROUND | bits_CAP_INNATE_MELEE_ATTACK1 | bits_CAP_INNATE_MELEE_ATTACK2 );
		NPCInit();
		UTIL_SetSize( this, Vector( -12, -12, 0 ), Vector( 12, 12, 32 ) );
		SetViewOffset( Vector( 0, 0, 24 ) );
	}
	virtual Vector EyeOffset( Activity ) { return Vector( 0, 0, 24 ); }
	virtual Vector Core() { return WorldSpaceCenter(); }
	virtual GnKind Kind() { return GN_ALIEN_PREDATOR; }
	virtual int Species() { return 9; }
	virtual int Relation( CBaseEntity *target ) { return GN_TableRelation( this, target ); }		// nests are nothing to it
	virtual float MaxYawSpeed()
	{
		switch ( GetActivity() )
		{
		case ACT_IDLE:
			return 40;
		case ACT_WALK:
			return 90;
		case ACT_RUN:
			return 120;
		case ACT_TURN_LEFT:
		case ACT_TURN_RIGHT:
			return 160;
		case ACT_LEAP:
			return 0;
		default:
			return 100;
		}
	}
	virtual float Rate()
	{
		const Activity now = GetActivity();
		return now == ACT_RUN || now == ACT_WALK || now == ACT_FLY || now == ACT_HOP || now == ACT_LAND ? 1.6f : 1.0f;
	}
	virtual int MeleeAttack1Conditions( float dot, float distance )
	{
		return distance <= 64 && dot >= 0.7f && GetEnemy() && GetEnemy()->GetFlags() & FL_ONGROUND ? COND_CAN_MELEE_ATTACK1 : COND_NONE;
	}
	virtual int MeleeAttack2Conditions( float dot, float distance )
	{
		return m_nextJump <= gpGlobals->curtime && distance <= 256 && distance > 64 && dot > 0.9f ? COND_CAN_MELEE_ATTACK2 : COND_NONE;
	}
	virtual Activity NPC_TranslateActivity( Activity activity ) { return CGnMonster::NPC_TranslateActivity( activity ); }
	virtual void GatherConditions() { CGnMonster::GatherConditions(); }		// nothing spoils its appetite
	virtual NPC_STATE SelectIdealState() { return CGnMonster::SelectIdealState(); }
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		CBaseEntity *attacker = info.GetAttacker();
		if ( attacker && ( FClassnameIs( attacker, "monster_raptor" ) || FClassnameIs( attacker, "monster_microraptor" ) ) )
			return 0;
		CallForHelp( "monster_microraptor" );
		return CGnMonster::OnTakeDamage( info );
	}
	virtual void Event_Killed( const CTakeDamageInfo &info ) { CGnMonster::Event_Killed( info ); }
	virtual Activity GetDeathActivity() { return random->RandomInt( 0, 3 ) ? ACT_DIESIMPLE : ACT_DIEVIOLENT; }
	virtual void Touch( CBaseEntity *other )					// JumpTouch
	{
		CGnMonster::Touch( other );
		if ( !m_leaps || other->IsSolidFlagSet( FSOLID_TRIGGER ) )
			return;
		if ( !( GetFlags() & FL_ONGROUND ) )
		{
			if ( other->m_takedamage == DAMAGE_NO || GN_KindOf( other ) == Kind() )		// sic: these two leave it as dangerous as before
				return;
			TaskComplete();
			other->TakeDamage( CTakeDamageInfo( this, this, 3, DMG_SLASH ) );
			if ( other->IsPlayer() || other->IsNPC() )
			{
				Bleed( other, 3 );
				HitSound( other );
			}
		}
		m_leaps = false;
	}
	virtual void HandleAnimEvent( animevent_t *event )
	{
		if ( event->event == BITE || event->event == CLAW )
		{
			CBaseEntity *hit = StrikeEnemy( 70, 5, 5, 0 );
			if ( hit && ( hit->IsPlayer() || hit->IsNPC() ) )
			{
				Bleed( hit, 5 );
				HitSound( hit );
			}
		}
		else if ( event->event == LEAP )
		{
			GN_Sound( this, CHAN_WEAPON, "raptor/Raptor_LeapStartMiddleEnd_F0.wav" );
			LeapAtEnemy();
		}
		else if ( event->event != LANDED )
			CGnMonster::HandleAnimEvent( event );
	}
	virtual void StartTask( const Task_t *task )
	{
		if ( task->iTask == TASK_DIE )
			AddSolidFlags( FSOLID_NOT_SOLID );
		BaseClass::StartTask( task );
	}
	virtual void IdleSound()
	{
		static const char *const sounds[] = { "IdleChitter_F0", "IdleNormal_F0", "IdleNormal_F02" };
		const int sound = random->RandomInt( 0, 4 );			// sic: two times in five it stays quiet
		if ( sound < 3 )
			GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "raptor/Raptor_%s.wav", sounds[sound] ) );
	}
	virtual void AlertSound() { GN_Sound( this, CHAN_VOICE, random->RandomInt( 0, 1 ) ? "raptor/Raptor_SeePlayer2.wav" : "raptor/Raptor_SeePlayer.wav" ); }

protected:
	virtual int Flinches( bool combat ) { return combat ? 5 : 30; }
	virtual int Bites() { return SCHED_MELEE_ATTACK1; }
	virtual void BiteSound() {}

private:
	static void HitSound( CBaseEntity *victim ) { GN_Sound( victim, CHAN_VOICE, "lg_scorp/lg_scorp_attackb.wav", 0.25f, 2, 60 ); }	// CBaseMonster::AttackHitSound
};
LINK_ENTITY_TO_CLASS( monster_microraptor, CGnMicroRaptor );
