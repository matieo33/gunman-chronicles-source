// monster_critter (critter.cpp of the original), the monster_maggot that it spits (maggot.cpp), monster_gator (gator.cpp) and monster_renesaur
// (renesaur.cpp). "sic" marks what looks like a mistake there.
#include "cbase.h"
#include "ai_hull.h"
#include "ai_motor.h"
#include "ai_navigator.h"
#include "ai_senses.h"
#include "movevars_shared.h"
#include "npcevent.h"
#include "player.h"
#include "soundent.h"
#include "gn_bandit.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static int ACT_EAT, ACT_DETECT_SCENT, ACT_INSPECT_FLOOR;		// Source has no such activities of its own

//-----------------------------------------------------------------------------
// monster_maggot: CMaggot. It leaps at its enemies, and the player squashes it underfoot
//-----------------------------------------------------------------------------
enum { SCHED_GNM_LEAP = LAST_SHARED_SCHEDULE };

class CGnMaggot : public CGnMonster
{
	DECLARE_CLASS( CGnMaggot, CGnMonster );
	DECLARE_DATADESC();
	DEFINE_CUSTOM_AI;
public:
	virtual void Precache()
	{
		static const char *const sounds[] = { "angry1", "angry2", "flinch1", "flinch2", "idle1", "idle2", "idle3", "walk1", "run1" };
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( UTIL_VarArgs( "maggot/maggot_%s.wav", sounds[i] ) );
		PrecacheSound( "debris/bustflesh2.wav" );
		PrecacheSound( "common/smallsplat.wav" );
		PrecacheModel( "models/maggot.mdl" );
		PrecacheModel( "models/larva.mdl" );
		PrecacheModel( "models/deadmaggot.mdl" );
		PrecacheModel( "sprites/greensplash.vmt" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		AddSpawnFlags( SF_NPC_FALL_TO_GROUND );
		Prepare( "models/maggot.mdl", HULL_TINY );
		m_iHealth = GN_Skill( "sk_maggot_h" );
		m_nextDodge = gpGlobals->curtime;
		m_dodges = random->RandomInt( 0, 99 ) < 50;
		m_lives = -1;
		CapabilitiesAdd( bits_CAP_MOVE_GROUND | bits_CAP_INNATE_MELEE_ATTACK1 );
		NPCInit();
		UTIL_SetSize( this, Vector( -12, -12, 0 ), Vector( 12, 12, 8 ) );
		SetViewOffset( Vector( 0, 0, 20 ) );
	}
	void Launch( const Vector &velocity, CBaseEntity *enemy )	// the critter spits it: it flies as a larva and dies by itself after a while
	{
		SetModel( "models/larva.mdl" );
		UTIL_SetSize( this, Vector( -12, -12, 0 ), Vector( 12, 12, 8 ) );
		m_iHealth = 1;
		m_lives = 40;
		m_touch = FLIES;
		SetGroundEntity( NULL );
		SetAbsVelocity( velocity );
		SetLocalAngularVelocity( QAngle( 0, 600, 0 ) );
		SetEnemy( enemy );
	}
	virtual Vector EyeOffset( Activity ) { return Vector( 0, 0, 20 ); }
	virtual Vector Core() { return GetAbsOrigin() + Vector( 0, 0, 10 ); }
	virtual GnKind Kind() { return GN_ALIEN_CRITTER; }
	virtual int Species() { return 21; }
	virtual float MaxYawSpeed() { return 60; }
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		CTakeDamageInfo bursts = info;
		bursts.SetDamageType( DMG_ALWAYSGIB );
		return BaseClass::OnTakeDamage( bursts );
	}
	virtual bool CorpseGib( const CTakeDamageInfo &info )
	{
		if ( m_lives == -1 )
			GN_LeaveRemains( this, "models/deadmaggot.mdl", "dead", NULL, 0, true );
		return BaseClass::CorpseGib( info );
	}
	virtual int MeleeAttack1Conditions( float dot, float distance )
	{
		return GetFlags() & FL_ONGROUND && distance <= 128 && dot >= 0.65f ? COND_CAN_MELEE_ATTACK1 : COND_NONE;
	}
	virtual void Touch( CBaseEntity *other );
	virtual void RunAI();
	virtual void PrescheduleThink()
	{
		BaseClass::PrescheduleThink();
		if ( m_NPCState == NPC_STATE_COMBAT && random->RandomInt( 0, 99 ) < 10 )
			IdleSound();
	}
	virtual int TranslateSchedule( int schedule )				// GetScheduleOfType
	{
		return schedule == SCHED_MELEE_ATTACK1 || schedule == SCHED_MELEE_ATTACK2 || ( schedule == SCHED_FAIL && GetEnemy() ) ? SCHED_GNM_LEAP : BaseClass::TranslateSchedule( schedule );
	}
	virtual void StartTask( const Task_t *task );
	virtual void RunTask( const Task_t *task )
	{
		if ( task->iTask != TASK_MELEE_ATTACK1 )
		{
			BaseClass::RunTask( task );
			return;
		}
		if ( !IsActivityFinished() )
			return;
		TaskComplete();
		m_touch = CRAWLS;
		SetIdealActivity( ACT_IDLE );
	}
	virtual void IdleSound() { Say( CHAN_VOICE, "idle", 3 ); }
	virtual void AlertSound() { Say( CHAN_VOICE, "angry", 2 ); }
	virtual void PainSound( const CTakeDamageInfo & ) { Say( CHAN_BODY, "flinch", 2 ); }

protected:
	virtual void GibSound() { GN_Sound( this, CHAN_WEAPON, "common/smallsplat.wav", 0.3f ); }

private:
	void Say( int channel, const char *what, int count ) { GN_Sound( this, channel, UTIL_VarArgs( "maggot/maggot_%s%d.wav", what, random->RandomInt( 1, count ) ), 1, 2 ); }
	void Bites( CBaseEntity *victim, float damage )
	{
		victim->TakeDamage( CTakeDamageInfo( this, this, damage, DMG_SLASH ) );
		if ( victim->IsPlayer() || victim->IsNPC() )
			Bleed( victim, damage );
		if ( victim->IsPlayer() )
			GN_Sound( victim, CHAN_VOICE, "debris/bustflesh2.wav", 0.4f, 2, 120 );
	}
	enum { CRAWLS, FLIES, LEAPS, DONE };						// which touch function it has
	int m_touch;
	int m_lives;												// how many thoughts are left to one that was spat, or -1
	float m_nextDodge;
	bool m_dodges;												// half of them jump aside when their enemy looks at them
};
LINK_ENTITY_TO_CLASS( monster_maggot, CGnMaggot );
BEGIN_DATADESC( CGnMaggot )
	DEFINE_FIELD( m_touch, FIELD_INTEGER ),
	DEFINE_FIELD( m_lives, FIELD_INTEGER ),
	DEFINE_FIELD( m_nextDodge, FIELD_TIME ),
	DEFINE_FIELD( m_dodges, FIELD_BOOLEAN ),
END_DATADESC()

void CGnMaggot::Touch( CBaseEntity *other )
{
	BaseClass::Touch( other );
	if ( other->IsSolidFlagSet( FSOLID_TRIGGER ) || IsMarkedForDeletion() )
		return;
	const bool grounded = ( GetFlags() & FL_ONGROUND ) != 0;
	const int touch = m_touch;
	if ( touch == CRAWLS && other->IsPlayer() && grounded )		// SquashTouch
		TakeDamage( CTakeDamageInfo( other, other, 100, DMG_CRUSH ) );
	else if ( touch == LEAPS )									// LeapTouch
	{
		if ( other->m_takedamage == DAMAGE_NO || GN_KindOf( other ) == Kind() )
			return;
		m_touch = CRAWLS;
		if ( !grounded )
			Bites( other, GN_Skill( "sk_maggot_d" ) );
	}
	else if ( touch == FLIES )									// LaunchedTouch
	{
		m_touch = DONE;
		if ( !other->IsWorld() && !FClassnameIs( other, "monster_critter" ) && other->IsAlive() && other->GetHealth() > 0 )
		{
			Bites( other, GN_Skill( "sk_critter_spit_d" ) );
			AddSolidFlags( FSOLID_NOT_SOLID );
			UTIL_Remove( this );
			return;
		}
		trace_t tr;
		UTIL_TraceLine( GetAbsOrigin(), GetAbsOrigin() + GetAbsVelocity() * 128, MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
		GN_ShowBloodDecal( tr, "maggot" );
		if ( g_pGameRules->GetSkillLevel() == SKILL_HARD && random->RandomInt( 0, 99 ) >= 65 )		// it lives on
		{
			SetLocalAngularVelocity( vec3_angle );
			m_touch = CRAWLS;
			return;
		}
		TakeDamage( CTakeDamageInfo( this, this, 1000, DMG_CRUSH ) );
	}
}

void CGnMaggot::RunAI()
{
	BaseClass::RunAI();
	if ( m_lives == 0 )
	{
		TakeDamage( CTakeDamageInfo( this, this, 1000, DMG_CRUSH ) );
		return;
	}
	if ( m_lives > 0 )
		m_lives--;
	if ( m_touch == FLIES )
		GN_ShowSpray( GetAbsOrigin(), GetAbsVelocity().Normalized(), "sprites/greensplash.vmt", 1, ( (int)( GetAbsVelocity().Length() * 1.25f ) & 255 ) * 2, 0.1f );	// sic: a byte
	if ( gpGlobals->curtime < m_nextDodge || !GetEnemy() || !m_dodges )
		return;
	if ( LooksAtMe( 0.97f ) )									// jump aside, turning 30 degrees past the enemy
	{
		m_nextDodge = gpGlobals->curtime + random->RandomInt( 2, 4 );
		const float yaw = GetAbsAngles().y, turn = AngleNormalize( UTIL_VecToYaw( GetEnemy()->GetAbsOrigin() - GetAbsOrigin() ) - yaw );
		GetMotor()->SetIdealYaw( UTIL_AngleMod( yaw + turn + ( turn < 0 ? -30 : 30 ) ) );
		SetSchedule( SCHED_FAIL );
	}
	else if ( LooksAtMe( 0.9f ) )
		Swerve( 128 );
}

void CGnMaggot::StartTask( const Task_t *task )
{
	if ( task->iTask != TASK_MELEE_ATTACK1 )
	{
		BaseClass::StartTask( task );
		return;
	}
	SetIdealActivity( ACT_LEAP );								// the headcrab's jump
	m_touch = LEAPS;
	SetGroundEntity( NULL );
	UTIL_SetOrigin( this, GetLocalOrigin() + Vector( 0, 0, 1 ) );
	Vector jump;
	if ( GetEnemy() )
	{
		const float gravity = MAX( sv_gravity.GetFloat(), 1 );
		jump = GetEnemy()->EyePosition() - GetAbsOrigin();
		const float speed = sqrt( 2 * gravity * MAX( jump.z, 8 ) );
		jump *= gravity / speed;
		jump.z = speed;
		if ( jump.Length() > 350 )
			jump *= 350 / jump.Length();
	}
	else
	{
		Vector forward, up;
		GetVectors( &forward, NULL, &up );
		jump = Vector( forward.x, forward.y, up.z ) * 350;
	}
	if ( random->RandomInt( 0, 2 ) )
		AlertSound();
	SetAbsVelocity( jump );
}

AI_BEGIN_CUSTOM_NPC( monster_maggot, CGnMaggot )
	DEFINE_SCHEDULE( SCHED_GNM_LEAP,							// slMaggotRAFast
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_FACE_IDEAL					0"
		"		TASK_MELEE_ATTACK1				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"	Interrupts"
		"		COND_ENEMY_OCCLUDED"
		"		COND_NO_PRIMARY_AMMO" )
AI_END_CUSTOM_NPC()

//-----------------------------------------------------------------------------
// monster_critter: CCritter, once the bullsquid
//-----------------------------------------------------------------------------
enum { SCHED_GNK_SPIT = LAST_SHARED_SCHEDULE, SCHED_GNK_CHASE, SCHED_GNK_EAT, SCHED_GNK_SNIFF, SCHED_GNK_WALLOW };
enum { TASK_GNK_FED = LAST_SHARED_TASK };						// TASK_EAT: for so many seconds it wants nothing to eat

class CGnCritter : public CGnMonster
{
	DECLARE_CLASS( CGnCritter, CGnMonster );
	DECLARE_DATADESC();
	DEFINE_CUSTOM_AI;
public:
	virtual void Precache()
	{
		static const char *const sounds[] = { "DieSimple", "GAttack_F0", "Gib_Flop", "Idle1_F0", "Idle2_F0", "LargeFlinch_F0", "Scurry", "SmallFlinch_F0", "SeePlayer", "SpitAttack_F0" };
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( UTIL_VarArgs( "critter/Critter_%s.wav", sounds[i] ) );
		PrecacheModel( "models/critter.mdl" );
		PrecacheModel( "models/crittergib.mdl" );
		PrecacheModel( "sprites/tinyspit.vmt" );
		UTIL_PrecacheOther( "monster_maggot" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/critter.mdl", HULL_HUMAN );			// it finds its way like a man: the original's hull 1
		m_iHealth = GN_Skill( "sk_critter_h" );
		CapabilitiesAdd( bits_CAP_MOVE_GROUND | bits_CAP_INNATE_RANGE_ATTACK1 | bits_CAP_INNATE_MELEE_ATTACK1 );
		NPCInit();
		UTIL_SetSize( this, Vector( -32, -32, 0 ), Vector( 32, 32, 64 ) );
		SetViewOffset( Vector( 0, 0, 30 ) );
	}
	virtual Vector EyeOffset( Activity ) { return Vector( 0, 0, 30 ); }
	virtual GnKind Kind() { return GN_ALIEN_CRITTER; }
	virtual int Species() { return 17; }
	virtual float MaxYawSpeed() { return 120; }
	virtual int GetSoundInterests() { return SOUND_WORLD | SOUND_COMBAT | SOUND_CARCASS | SOUND_MEAT | SOUND_GARBAGE | SOUND_PLAYER; }
	virtual float Rate()
	{
		if ( !GetEnemy() || GetActivity() != ACT_RUN )
			return GetActivity() == ACT_RUN ? GetPlaybackRate() : 1;
		return ( GetAbsOrigin() - GetEnemy()->GetAbsOrigin() ).Length2D() < NEAR_ ? 1.75f : 1.5f;	// sprint for the last bit
	}
	virtual bool InnateWeaponLOSCondition( const Vector &, const Vector &, bool ) { return true; }
	virtual int RangeAttack1Conditions( float dot, float distance )
	{
		if ( distance <= 64 || distance > 1024 || dot < 0.5f || gpGlobals->curtime < m_nextSpit || ( GetEnemy() && fabs( GetAbsOrigin().z - GN_PevOrigin( GetEnemy() ).z ) > 256 ) )
			return COND_NONE;
		m_nextSpit = gpGlobals->curtime + 0.5f;
		return COND_CAN_RANGE_ATTACK1;
	}
	virtual int MeleeAttack1Conditions( float dot, float distance ) { return distance <= 85 && dot >= 0.7f ? COND_CAN_MELEE_ATTACK1 : COND_NONE; }
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		if ( GetEnemy() && info.GetAttacker() == GetEnemy() && gpGlobals->curtime > 3 )		// sic: nothing keeps the time of the last hit
			Swerve( NEAR_ );
		CTakeDamageInfo bursts = info;
		bursts.AddDamageType( DMG_ALWAYSGIB );
		return BaseClass::OnTakeDamage( bursts );
	}
	virtual bool CorpseGib( const CTakeDamageInfo &info )
	{
		GN_LeaveRemains( this, "models/crittergib.mdl", "flop", NULL, 90, false );
		GN_Sound( this, CHAN_BODY, "critter/Critter_Gib_Flop.wav", 1, 2 );
		return BaseClass::CorpseGib( info );
	}
	virtual void RunAI()
	{
		BaseClass::RunAI();
		if ( !GetEnemy() || m_nextSwerve >= gpGlobals->curtime || !LooksAtMe( 0.95f ) )
			return;
		m_nextSwerve = gpGlobals->curtime + ( GetNavigator()->IsGoalActive() ? 2 : 0.5f );
		Swerve( 128 );
	}
	virtual void GatherConditions()
	{
		BaseClass::GatherConditions();
		if ( m_NPCState == NPC_STATE_COMBAT && ( m_fed > gpGlobals->curtime || !SmellsFood() ) )		// its chase only stops for food
			ClearCondition( COND_SMELL );
	}
	virtual int SelectSchedule();
	virtual int TranslateSchedule( int schedule )
	{
		return schedule == SCHED_RANGE_ATTACK1 ? SCHED_GNK_SPIT : schedule == SCHED_CHASE_ENEMY ? SCHED_GNK_CHASE : BaseClass::TranslateSchedule( schedule );
	}
	virtual void StartTask( const Task_t *task )
	{
		if ( task->iTask != TASK_GNK_FED )
		{
			BaseClass::StartTask( task );
			return;
		}
		m_fed = gpGlobals->curtime + task->flTaskData;
		TaskComplete();
	}
	virtual void HandleAnimEvent( animevent_t *event );
	virtual void IdleSound()
	{
		const int which = random->RandomInt( 1, 3 );			// sic: one time in three it stays quiet
		if ( which < 3 )
			GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "critter/Critter_Idle%d_F0.wav", which ), 1, 1.5f );
	}
	virtual void AlertSound() { GN_Sound( this, CHAN_VOICE, "critter/Critter_SeePlayer.wav", 1, 1.5f ); }

private:
	enum { NEAR_ = 512 };
	enum { BITE = 1, SPIT };									// events
	void Spit();
	float m_nextSpit, m_nextSwerve, m_fed;
};
LINK_ENTITY_TO_CLASS( monster_critter, CGnCritter );
BEGIN_DATADESC( CGnCritter )
	DEFINE_FIELD( m_nextSpit, FIELD_TIME ),
	DEFINE_FIELD( m_nextSwerve, FIELD_TIME ),
	DEFINE_FIELD( m_fed, FIELD_TIME ),
END_DATADESC()

void CGnCritter::Spit()
{
	const Vector from = GetAbsOrigin() + Vector( 0, 0, 32 );
	trace_t tr;
	UTIL_TraceHull( from, from, Vector( -16, -16, -18 ), Vector( 16, 16, 18 ), MASK_SHOT_HULL, this, COLLISION_GROUP_NONE, &tr );	// head_hull
	if ( tr.fraction != 1 || tr.startsolid )
		return;
	CGnMaggot *maggot = static_cast<CGnMaggot *>( CBaseEntity::Create( "monster_maggot", from, GetAbsAngles(), this ) );
	if ( !maggot )
		return;
	const Vector toss = VecCheckThrow( this, from, GN_PevOrigin( GetEnemy() ) + Vector( 0, 0, 16 ), 800, 1 );
	maggot->Launch( toss, GetEnemy() );							// sic: without a way to throw it, it just drops
	GN_ShowSpray( from, toss.Normalized(), "sprites/tinyspit.vmt", 8, 240, 0.15f );
}

void CGnCritter::HandleAnimEvent( animevent_t *event )
{
	if ( event->event == SPIT )
	{
		if ( GetEnemy() )
			Spit();
	}
	else if ( event->event == BITE )
	{
		CBaseEntity *victim = Blow( 70, 15, 10 );
		if ( !victim )
			return;
		Vector forward;
		GetVectors( &forward, NULL, NULL );
		victim->SetAbsVelocity( victim->GetAbsVelocity() + forward * 100 + Vector( 0, 0, 100 ) );
		if ( victim->IsPlayer() )
			HitSound( victim );
	}
	else
		BaseClass::HandleAnimEvent( event );
}

int CGnCritter::SelectSchedule()								// GetSchedule
{
	if ( m_NPCState == NPC_STATE_ALERT && HasCondition( COND_SMELL ) )
	{
		CSound *scent = GetBestScent();
		if ( SmellsFood() && m_fed <= gpGlobals->curtime )
			return scent && ( !FInViewCone( scent->GetSoundOrigin() ) || !FVisible( scent->GetSoundOrigin() ) ) ? SCHED_GNK_SNIFF : SCHED_GNK_EAT;
		if ( scent )											// something stinky
			return SCHED_GNK_WALLOW;
	}
	else if ( m_NPCState == NPC_STATE_COMBAT && !HasCondition( COND_ENEMY_DEAD ) )
		return HasCondition( COND_NEW_ENEMY ) || HasCondition( COND_CAN_RANGE_ATTACK1 ) ? SCHED_RANGE_ATTACK1 : HasCondition( COND_CAN_MELEE_ATTACK1 ) ? SCHED_MELEE_ATTACK1 : SCHED_CHASE_ENEMY;
	return BaseClass::SelectSchedule();
}

AI_BEGIN_CUSTOM_NPC( monster_critter, CGnCritter )
	DECLARE_ACTIVITY( ACT_EAT )
	DECLARE_ACTIVITY( ACT_DETECT_SCENT )
	DECLARE_ACTIVITY( ACT_INSPECT_FLOOR )
	DECLARE_TASK( TASK_GNK_FED )

	DEFINE_SCHEDULE( SCHED_GNK_SPIT,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_FACE_IDEAL					0"
		"		TASK_RANGE_ATTACK1				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"	Interrupts"
		"		COND_NEW_ENEMY"
		"		COND_ENEMY_DEAD"
		"		COND_HEAVY_DAMAGE"
		"		COND_ENEMY_OCCLUDED"
		"		COND_NO_PRIMARY_AMMO" )
	DEFINE_SCHEDULE( SCHED_GNK_CHASE,
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_RANGE_ATTACK1"
		"		TASK_GET_PATH_TO_ENEMY			0"
		"		TASK_RUN_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"	Interrupts"
		"		COND_NEW_ENEMY"
		"		COND_ENEMY_DEAD"
		"		COND_SMELL"
		"		COND_CAN_RANGE_ATTACK1"
		"		COND_CAN_MELEE_ATTACK1"
		"		COND_TASK_FAILED"
		"		COND_HEAR_DANGER" )
	DEFINE_SCHEDULE( SCHED_GNK_EAT,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_GNK_FED					10"						// in case it can't get to the food
		"		TASK_STORE_LASTPOSITION			0"
		"		TASK_GET_PATH_TO_BESTSCENT		0"
		"		TASK_WALK_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"		TASK_PLAY_SEQUENCE				ACTIVITY:ACT_EAT"
		"		TASK_PLAY_SEQUENCE				ACTIVITY:ACT_EAT"
		"		TASK_PLAY_SEQUENCE				ACTIVITY:ACT_EAT"
		"		TASK_GNK_FED					50"
		"		TASK_GET_PATH_TO_LASTPOSITION	0"
		"		TASK_WALK_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"		TASK_CLEAR_LASTPOSITION			0"
		"	Interrupts"
		"		COND_LIGHT_DAMAGE"
		"		COND_HEAVY_DAMAGE"
		"		COND_NEW_ENEMY" )
	DEFINE_SCHEDULE( SCHED_GNK_SNIFF,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_GNK_FED					10"
		"		TASK_PLAY_SEQUENCE				ACTIVITY:ACT_DETECT_SCENT"
		"		TASK_STORE_LASTPOSITION			0"
		"		TASK_GET_PATH_TO_BESTSCENT		0"
		"		TASK_WALK_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"		TASK_PLAY_SEQUENCE				ACTIVITY:ACT_EAT"
		"		TASK_PLAY_SEQUENCE				ACTIVITY:ACT_EAT"
		"		TASK_PLAY_SEQUENCE				ACTIVITY:ACT_EAT"
		"		TASK_GNK_FED					50"
		"		TASK_GET_PATH_TO_LASTPOSITION	0"
		"		TASK_WALK_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"		TASK_CLEAR_LASTPOSITION			0"
		"	Interrupts"
		"		COND_LIGHT_DAMAGE"
		"		COND_HEAVY_DAMAGE"
		"		COND_NEW_ENEMY" )
	DEFINE_SCHEDULE( SCHED_GNK_WALLOW,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_GNK_FED					10"
		"		TASK_STORE_LASTPOSITION			0"
		"		TASK_GET_PATH_TO_BESTSCENT		0"
		"		TASK_WALK_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"		TASK_PLAY_SEQUENCE				ACTIVITY:ACT_INSPECT_FLOOR"
		"		TASK_GNK_FED					50"
		"		TASK_GET_PATH_TO_LASTPOSITION	0"
		"		TASK_WALK_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"		TASK_CLEAR_LASTPOSITION			0"
		"	Interrupts"
		"		COND_LIGHT_DAMAGE"
		"		COND_HEAVY_DAMAGE"
		"		COND_NEW_ENEMY" )
AI_END_CUSTOM_NPC()

//-----------------------------------------------------------------------------
// monster_gator: CGator
//-----------------------------------------------------------------------------
enum { SCHED_GNA_CHASE = LAST_SHARED_SCHEDULE };

class CGnGator : public CGnMonster
{
	DECLARE_CLASS( CGnGator, CGnMonster );
	DECLARE_DATADESC();
	DEFINE_CUSTOM_AI;
public:
	virtual void Precache()
	{
		static const char *const sounds[] = { "gator_footstep1", "gator_footstep2", "gator_idleroarlow_f0", "gator_idlenormal_f0", "Gator_Sflinch_F0", "Gator_SeePlayer_F0",
			"Gator_BiteAttack", "Gator_BiteAttack_1", "Gator_BiteAttack_2_F0", "gator_diesimple" };
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( UTIL_VarArgs( "gator/%s.wav", sounds[i] ) );
		PrecacheModel( "models/gator.mdl" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/gator.mdl", HULL_HUMAN );				// it finds its way like a man: the original's hull 1
		m_iHealth = GN_RandomHealth( "sk_gator_h" );
		m_hurt = gpGlobals->curtime + 60;						// sic: MonsterInit
		CapabilitiesAdd( bits_CAP_MOVE_GROUND | bits_CAP_INNATE_MELEE_ATTACK1 );
		NPCInit();
		UTIL_SetSize( this, Vector( -16, -16, 0 ), Vector( 16, 16, 25 ) );
		SetViewOffset( Vector( 0, 0, 20 ) );
		const Vector mins( -48, -48, 0 ), maxs( 48, 48, 32 );
		CollisionProp()->SetSurroundingBoundsType( USE_SPECIFIED_BOUNDS, &mins, &maxs );
	}
	virtual Vector EyeOffset( Activity ) { return Vector( 0, 0, 20 ); }
	virtual GnKind Kind() { return GN_HUMAN_MILITARY; }			// sic: a soldier
	virtual int Species() { return 6; }
	virtual int GetSoundInterests() { return SOUND_WORLD | SOUND_COMBAT | SOUND_CARCASS | SOUND_MEAT | SOUND_GARBAGE | SOUND_PLAYER; }
	virtual float MaxYawSpeed() { return Yaw( GetActivity() ); }
	virtual float Rate()
	{
		return GetEnemy() && GetActivity() == ACT_RUN && ( GetAbsOrigin() - GetEnemy()->GetAbsOrigin() ).Length2D() < NEAR_ ? 1.25f : GetActivity() == ACT_RUN ? GetPlaybackRate() : 1;
	}
	virtual int MeleeAttack1Conditions( float dot, float distance ) { return distance <= 64 && dot >= 0.7f ? COND_CAN_MELEE_ATTACK1 : COND_NONE; }
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		if ( GetEnemy() && info.GetAttacker() == GetEnemy() && gpGlobals->curtime - m_hurt > 3 )
			Swerve( NEAR_ );
		m_hurt = gpGlobals->curtime;
		return BaseClass::OnTakeDamage( info );
	}
	virtual int SelectSchedule();
	virtual int TranslateSchedule( int schedule ) { return schedule == SCHED_CHASE_ENEMY ? SCHED_GNA_CHASE : BaseClass::TranslateSchedule( schedule ); }
	virtual bool CanFlinch() { return false; }					// SelectSchedule says when
	virtual void HandleAnimEvent( animevent_t *event );
	virtual void AlertSound() { GN_Sound( this, CHAN_VOICE, "gator/Gator_SeePlayer_F0.wav" ); }
	virtual void PainSound( const CTakeDamageInfo & ) { GN_Sound( this, CHAN_VOICE, "gator/Gator_Sflinch_F0.wav" ); }

private:
	enum { NEAR_ = 256 };
	enum { STEP_LEFT = 3, STEP_RIGHT, SNAPS = 7, BITE };		// events
	static float Yaw( Activity activity );
	float m_hurt;
};
LINK_ENTITY_TO_CLASS( monster_gator, CGnGator );
BEGIN_DATADESC( CGnGator )
	DEFINE_FIELD( m_hurt, FIELD_TIME ),
END_DATADESC()

float CGnGator::Yaw( Activity activity )						// SetYawSpeed
{
	switch ( activity )
	{
	case ACT_WALK:
	case ACT_RUN:
		return 60;
	case ACT_TURN_LEFT:
	case ACT_TURN_RIGHT:
		return 75;
	default:
		return 60;
	}
}

void CGnGator::HandleAnimEvent( animevent_t *event )
{
	CBaseEntity *victim;
	switch ( event->event )
	{
	case SNAPS:													// sic: it bites with both
		GN_Sound( this, CHAN_WEAPON, random->RandomInt( 0, 1 ) ? "gator/Gator_BiteAttack.wav" : "gator/Gator_BiteAttack_1.wav", 0.7f );
	case BITE:
		victim = StrikeEnemy( 72, (int)GN_Skill( "sk_gator_bite_d" ), 15, 30 );
		if ( victim && ( victim->IsPlayer() || victim->IsNPC() ) )
			GN_Sound( victim, CHAN_VOICE, "gator/Gator_BiteAttack_2_F0.wav" );
		break;
	case STEP_LEFT:
	case STEP_RIGHT:
		GN_Sound( this, CHAN_BODY, event->event == STEP_LEFT ? "gator/gator_footstep1.wav" : "gator/gator_footstep2.wav" );
		break;
	default:
		BaseClass::HandleAnimEvent( event );
	}
}

int CGnGator::SelectSchedule()									// GetSchedule
{
	const bool hurt = HasCondition( COND_LIGHT_DAMAGE ) || HasCondition( COND_HEAVY_DAMAGE );
	if ( m_NPCState == NPC_STATE_ALERT && hurt )
		return SCHED_SMALL_FLINCH;
	if ( m_NPCState == NPC_STATE_COMBAT && !HasCondition( COND_ENEMY_DEAD ) )
	{
		if ( hurt && GetEnemy() && ( GetAbsOrigin() - LKP() ).Length() >= 300 && random->RandomInt( 0, 99 ) <= 20 )	// far from where it last saw him
			return SCHED_SMALL_FLINCH;
		if ( HasCondition( COND_NEW_ENEMY ) )
			return SCHED_WAKE_ANGRY;
		if ( HasCondition( COND_CAN_MELEE_ATTACK1 ) )
			return SCHED_MELEE_ATTACK1;
	}
	return BaseClass::SelectSchedule();
}

AI_BEGIN_CUSTOM_NPC( monster_gator, CGnGator )
	DEFINE_SCHEDULE( SCHED_GNA_CHASE,
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_IDLE_STAND"
		"		TASK_GET_PATH_TO_ENEMY			0"
		"		TASK_RUN_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"	Interrupts"
		"		COND_NEW_ENEMY"
		"		COND_ENEMY_DEAD"
		"		COND_CAN_MELEE_ATTACK1"
		"		COND_TASK_FAILED"
		"		COND_HEAR_DANGER" )
AI_END_CUSTOM_NPC()

//-----------------------------------------------------------------------------
// monster_renesaur: CRenesaur, only a head, which the scripts move. Whatever comes near its jaw is bitten
//-----------------------------------------------------------------------------
class CGnRenesaur : public CGnMonster
{
	DECLARE_CLASS( CGnRenesaur, CGnMonster );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		for ( int i = 0; i < ARRAYSIZE( s_sounds ); i++ )
			PrecacheSound( UTIL_VarArgs( "renesaur/ren_%s.wav", s_sounds[i] ) );
		PrecacheModel( "models/renesaurhead.mdl" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/renesaurhead.mdl", HULL_HUMAN );
		SetBloodColor( BLOOD_COLOR_RED );
		m_iHealth = 8;
		m_flFieldOfView = 0;
		NPCInit();
		SetMoveType( MOVETYPE_NONE );
		AddSolidFlags( FSOLID_NOT_SOLID );
		m_takedamage = DAMAGE_NO;
		m_jaw = LookupBone( "Bone21" );							// the original's bone 18
	}
	virtual float MaxYawSpeed() { return 0; }
	virtual int GetSoundInterests() { return SOUND_NONE; }
	virtual void HandleAnimEvent( animevent_t *event )
	{
		const int sound = event->event - 50;
		if ( sound >= 0 && sound < ARRAYSIZE( s_sounds ) )
			GN_Sound( this, CHAN_STATIC, UTIL_VarArgs( "renesaur/ren_%s.wav", s_sounds[sound] ), 1, 0.8f, 90 );
		else
			BaseClass::HandleAnimEvent( event );
	}
	virtual void RunAI()
	{
		BaseClass::RunAI();
		if ( m_nextBite >= gpGlobals->curtime || m_jaw < 0 )
			return;
		const int skill = g_pGameRules->GetSkillLevel();
		Vector jaw;
		QAngle angles;
		GetBonePosition( m_jaw, jaw, angles );
		CBaseEntity *victim;
		for ( CEntitySphereQuery sphere( jaw, 200 ); ( victim = sphere.GetCurrentEntity() ) != NULL; sphere.NextEntity() )
		{
			if ( victim->m_takedamage != DAMAGE_NO )
				victim->TakeDamage( CTakeDamageInfo( this, this, skill == SKILL_HARD ? random->RandomFloat( 20, 40 ) : random->RandomFloat( 10, 20 ), DMG_CRUSH ) );
			if ( victim->IsPlayer() )
				m_nextBite = gpGlobals->curtime + ( skill == SKILL_HARD ? 0.1f : skill == SKILL_MEDIUM ? 0.3f : 0.7f );
		}
	}
private:
	static const char *const s_sounds[13];						// by event, from 50 on
	int m_jaw;
	float m_nextBite;
};
const char *const CGnRenesaur::s_sounds[13] = { "bite1", "bite2", "bite3", "bitedoor", "bitehand", "down1", "down2", "down3", "bitedebris2", "bitedebris1", "roar1", "roar2", "roar3" };
LINK_ENTITY_TO_CLASS( monster_renesaur, CGnRenesaur );
BEGIN_DATADESC( CGnRenesaur )
	DEFINE_FIELD( m_jaw, FIELD_INTEGER ),
	DEFINE_FIELD( m_nextBite, FIELD_TIME ),
END_DATADESC()
