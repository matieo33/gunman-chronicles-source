// The people who talk or used to: monster_scientist (scientist.cpp of the original), monster_human_gunman (friendlygunman.cpp),
// monster_human_scientist (hostilescientist.cpp) and monster_aigirl (aigirl.cpp). "sic" marks what looks like a mistake there.
#include "cbase.h"
#include "ai_hull.h"
#include "ai_motor.h"
#include "ai_navigator.h"
#include "ammodef.h"
#include "IEffects.h"
#include "npcevent.h"
#include "player.h"
#include "scripted.h"
#include "soundent.h"
#include "gn_bandit.h"
#include "gn_explosive.h"
#include "gn_talk.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static float ScientistYaw( Activity activity )					// SetYawSpeed of both
{
	switch ( activity )
	{
	case ACT_IDLE:
		return 120;
	case ACT_WALK:
		return 180;
	case ACT_RUN:
		return 150;
	case ACT_TURN_LEFT:
	case ACT_TURN_RIGHT:
		return 140;
	default:
		return 90;
	}
}

//-----------------------------------------------------------------------------
// monster_scientist: CScientist. Until something calms him down (sic) he is scared; from then on he is against the player.
//-----------------------------------------------------------------------------
class CGnScientist : public CGnTalker
{
	DECLARE_CLASS( CGnScientist, CGnTalker );
	DECLARE_DATADESC();
	DEFINE_CUSTOM_AI;
public:
	CGnScientist() { m_scared = m_active = true; }
	virtual bool KeyValue( const char *key, const char *value )
	{
		if ( FStrEq( key, "IsScared" ) )
			m_scared = m_scared && !atoi( value );				// sic
		else if ( FStrEq( key, "DefautAIState" ) )
			m_active = atoi( value ) != 1;
		else
			return BaseClass::KeyValue( key, value );
		return true;
	}
	virtual void Precache()
	{
		static const char *const sounds[] = { "gscientist/scientist_diebackwards.wav", "gscientist/scientist_dieforwards.wav", "gscientist/scientist_diesimple.wav",
			"gscientist/scientist_dieviolent.wav", "gscientist/scientist_dieheadshot.wav", "gscientist/hurt1.wav", "gscientist/hurt5.wav", "gscientist/hurt6.wav",
			"common/npc_step1.wav", "common/npc_step2.wav", "common/npc_step3.wav", "common/npc_step4.wav", "common/null.wav",
			"buttons/latchunlocked1.wav", "buttons/latchunlocked2.wav", "debris/bustflesh1.wav" };
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( sounds[i] );
		PrecacheModel( "models/scientist.mdl" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		static const int pitches[] = { 105, 100, 95 };
		m_pitch = m_nBody < 0 ? 90 : pitches[m_nBody % 3];		// sic: by three heads of four
		Precache();
		const int head = m_nBody;
		Prepare( "models/scientist.mdl", HULL_HUMAN );
		m_iHealth = GN_Skill( "sk_scientist_h" );
		if ( head >= -1 && head < 4 )
			SetBodygroup( 1, head < 0 ? random->RandomInt( 0, 3 ) : head );
		CapabilitiesAdd( bits_CAP_MOVE_GROUND | bits_CAP_DOORS_GROUP | bits_CAP_INNATE_MELEE_ATTACK1 );
		if ( m_knife )
		{
			SetBodygroup( 2, 1 );
			CalmDown();
		}
		NPCInit();
		SetViewOffset( EyeOffset( ACT_IDLE ) );
	}
	virtual Vector EyeOffset( Activity ) { return Vector( 0, 0, 50 ); }
	virtual GnKind Kind() { return m_scared ? GN_HUMAN_PASSIVE : GN_HUMAN_MILITARY; }
	virtual int Species() { return 20; }
	virtual float MaxYawSpeed() { return ScientistYaw( GetActivity() ); }
	virtual float CoverRadius() { return 1200; }
	virtual int GetSoundInterests() { return SOUND_WORLD | SOUND_COMBAT | SOUND_DANGER | SOUND_PLAYER; }
	virtual bool FCanCheckAttacks() { return !HasCondition( COND_ENEMY_TOO_FAR ); }
	virtual int MeleeAttack1Conditions( float dot, float distance )
	{
		return m_knife && GetEnemy() && distance <= 64 && dot >= 0.7f && ( GetEnemy()->IsPlayer() || GetEnemy()->IsNPC() ) ? COND_CAN_MELEE_ATTACK1 : COND_NONE;
	}
	virtual void Use( CBaseEntity *, CBaseEntity *caller, USE_TYPE, float )	// ToggleUse
	{
		if ( !IsAlive() )
			return;
		if ( caller && caller->IsPlayer() )
			Say( USE_, 2, 0.8f );
		else
			m_active = !m_active;
	}
	virtual void GatherConditions();
	virtual void PrescheduleThink();
	virtual int SelectSchedule();
	virtual int TranslateSchedule( int schedule );
	virtual void StartTask( const Task_t *task );
	virtual void RunTask( const Task_t *task );
	virtual void HandleAnimEvent( animevent_t *event );
	virtual void ResolveActivityToSequence( Activity activity, int &sequence, Activity &translated, Activity &weapon );
	virtual int OnTakeDamage_Alive( const CTakeDamageInfo &info )
	{
		Hurts();
		CTakeDamageInfo shot = info;
		shot.AddDamageType( DMG_BULLET );						// sic: every hit counts as one
		return BaseClass::OnTakeDamage_Alive( shot );
	}
	virtual void PainSound( const CTakeDamageInfo & ) {}

protected:
	virtual int StandingIdle() { return SCHED_GNT_STAND; }
private:
	enum { STAB = 4, STAB_AGAIN };								// events
	void Hurts()												// PainSound
	{
		if ( !IsAlive() || fabs( gpGlobals->curtime - m_hurt ) < 1 || m_NPCState == NPC_STATE_SCRIPT || m_NPCState == NPC_STATE_NONE )
			return;
		static const char *const sounds[] = { "gscientist/hurt1.wav", "gscientist/hurt5.wav", "gscientist/hurt6.wav" };
		m_hurt = gpGlobals->curtime;
		GN_Sound( this, CHAN_VOICE, sounds[random->RandomInt( 0, 2 )], 1, 0.8f, Pitch() );
	}
	void CalmDown()
	{
		if ( m_clearsVoice )
			GN_Sound( this, CHAN_VOICE, "common/null.wav" );
		m_scared = false;
		m_onCalm.FireOutput( this, this );
	}
	void Scream()												// SC_SCREAM is not among the sentences: he only takes the time for it
	{
		if ( !OkToSpeak() )
			return;
		m_talksTo = GetEnemy();
		Say( "SC_SCREAM", random->RandomFloat( 3, 6 ), 0.8f );
	}

	bool m_scared, m_active, m_clearsVoice, m_blocksSound, m_knife;
	float m_hurt, m_startled;
	COutputEvent m_onCalm;										// CalmDown uses the "TriggerTarget"
};
LINK_ENTITY_TO_CLASS( monster_scientist, CGnScientist );
BEGIN_DATADESC( CGnScientist )
	DEFINE_FIELD( m_scared, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_active, FIELD_BOOLEAN ),
	DEFINE_KEYFIELD( m_clearsVoice, FIELD_BOOLEAN, "clearvoice" ),
	DEFINE_KEYFIELD( m_blocksSound, FIELD_BOOLEAN, "blocksound" ),
	DEFINE_KEYFIELD( m_knife, FIELD_BOOLEAN, "knife" ),
	DEFINE_FIELD( m_hurt, FIELD_TIME ),
	DEFINE_FIELD( m_startled, FIELD_TIME ),
	DEFINE_OUTPUT( m_onCalm, "OnCalm" ),
END_DATADESC()

enum
{
	SCHED_GNS_COVER = LAST_GNT_SCHEDULE,
	SCHED_GNS_HIDE,
	SCHED_GNS_STARTLE,
	SCHED_GNS_COVER_FROM_SOUND,
};
enum { TASK_GNS_RUN_SCARED = LAST_GNT_TASK, TASK_GNS_RANDOM_SCREAM };

void CGnScientist::GatherConditions()							// IgnoreConditions
{
	BaseClass::GatherConditions();
	if ( !m_active )
	{
		ClearCondition( COND_SEE_ENEMY );
		ClearCondition( COND_NEW_ENEMY );
		ClearCondition( COND_LIGHT_DAMAGE );
		ClearCondition( COND_HEAVY_DAMAGE );
	}
	if ( !m_active || m_blocksSound )
		for ( int i = COND_HEAR_DANGER; i <= COND_HEAR_SPOOKY; i++ )
			ClearCondition( i );
}

// GetIdealState: pain and noise put an end to his fear, and to his scripts with it (slScientistWalkToScript and so on)
void CGnScientist::PrescheduleThink()
{
	BaseClass::PrescheduleThink();
	static const int breaks[] = { COND_LIGHT_DAMAGE, COND_HEAVY_DAMAGE, COND_HEAR_COMBAT, COND_HEAR_BULLET_IMPACT, COND_HEAR_DANGER };
	const bool script = m_NPCState == NPC_STATE_SCRIPT;
	bool broken = false;
	for ( int i = 0; i < ARRAYSIZE( breaks ) && m_scared && m_active; i++ )
		broken |= HasCondition( breaks[i] ) && ( script || ConditionInterruptsCurSchedule( breaks[i] ) );
	if ( !broken )
		return;
	CalmDown();
	if ( !script )
		return;
	ExitScriptedSequence();
	SetIdealState( NPC_STATE_COMBAT );
}

int CGnScientist::SelectSchedule()								// GetSchedule
{
	if ( m_NPCState == NPC_STATE_SCRIPT )
		return BaseClass::SelectSchedule();
	if ( !m_active )
		return SCHED_IDLE_STAND;
	const bool heard = HasCondition( COND_HEAR_COMBAT ) || HasCondition( COND_HEAR_BULLET_IMPACT ) || HasCondition( COND_HEAR_DANGER );
	if ( m_NPCState == NPC_STATE_COMBAT )
	{
		CalmDown();
		if ( HasCondition( COND_CAN_MELEE_ATTACK1 ) )
			return SCHED_MELEE_ATTACK1;
		if ( !m_knife && HasCondition( COND_SEE_ENEMY ) )
			return SCHED_GNS_COVER;
		if ( !m_knife && ( heard || HasCondition( COND_HEAR_WORLD ) || HasCondition( COND_HEAR_PLAYER ) ) )
			return SCHED_GNS_COVER_FROM_SOUND;
		return GetEnemy() ? BaseClass::SelectSchedule() : SCHED_COMBAT_FACE;
	}
	if ( HasCondition( COND_LIGHT_DAMAGE ) || HasCondition( COND_HEAVY_DAMAGE ) )
	{
		CalmDown();
		return SCHED_SMALL_FLINCH;
	}
	if ( m_knife && ( heard || HasCondition( COND_HEAR_WORLD ) || HasCondition( COND_HEAR_PLAYER ) ) )
		return SCHED_ALERT_FACE_BESTSOUND;
	CSound *sound = heard ? GetBestSound() : NULL;
	if ( sound && sound->SoundType() & ( SOUND_DANGER | SOUND_COMBAT ) )
	{
		trace_t tr;												// only when he can see where it came from
		UTIL_TraceLine( GetAbsOrigin(), sound->GetSoundOrigin(), MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
		if ( tr.fraction == 1 )
		{
			CalmDown();
			if ( gpGlobals->curtime - m_startled > 3 )
			{
				m_startled = gpGlobals->curtime;
				return SCHED_GNS_STARTLE;
			}
		}
	}
	if ( HasCondition( COND_GNT_PUSH ) )
		return SCHED_GNT_MOVE_AWAY;
	TrySmellTalk();
	return BaseClass::SelectSchedule();
}

int CGnScientist::TranslateSchedule( int schedule )
{
	return schedule == SCHED_CHASE_ENEMY && !m_knife ? SCHED_GNS_COVER : BaseClass::TranslateSchedule( schedule );
}

void CGnScientist::StartTask( const Task_t *task )
{
	switch ( task->iTask )
	{
	case TASK_GNS_RUN_SCARED:
		GetNavigator()->SetMovementActivity( ACT_RUN );
		break;
	case TASK_GNS_RANDOM_SCREAM:
		if ( random->RandomFloat( 0, 1 ) < task->flTaskData )
			Scream();
		TaskComplete();
		break;
	default:
		BaseClass::StartTask( task );
	}
}

void CGnScientist::RunTask( const Task_t *task )
{
	if ( task->iTask != TASK_GNS_RUN_SCARED )
	{
		BaseClass::RunTask( task );
		return;
	}
	if ( !GetNavigator()->IsGoalActive() )
		TaskComplete();
	if ( random->RandomInt( 0, 99 ) < 10 )
		Scream();
}

void CGnScientist::ResolveActivityToSequence( Activity activity, int &sequence, Activity &translated, Activity &weapon )	// SetActivity
{
	const char *name = NULL;
	if ( activity == ACT_WALK )
		name = "walk";											// sic: always, even when he is about to die
	else if ( activity == ACT_RUN && ( m_iHealth > 10 || m_knife ) )
		name = "run";
	else if ( ( activity == ACT_IDLE || activity == ACT_IDLE_ANGRY || activity == ACT_COMBAT_IDLE ) && m_knife )
		name = "idlenormal";
	sequence = name ? LookupSequence( name ) : activity == ACT_RUN ? SelectWeightedSequence( ACT_WALK_HURT ) : ACT_INVALID;
	translated = activity;
	weapon = ACT_INVALID;
	if ( sequence == ACT_INVALID )
		BaseClass::ResolveActivityToSequence( activity, sequence, translated, weapon );
}

// The knife of the one and the fist of the other
static CBaseEntity *Stabbed( CBaseEntity *victim )
{
	CBasePlayer *player = ToBasePlayer( victim );
	if ( player )
	{
		player->m_Local.m_vecPunchAngle.SetZ( random->RandomInt( -4, 3 ) );
		player->m_Local.m_vecPunchAngle.SetX( random->RandomInt( -4, 3 ) );
	}
	return victim && ( player || victim->IsNPC() ) ? victim : NULL;
}

void CGnScientist::HandleAnimEvent( animevent_t *event )
{
	if ( event->event != STAB && event->event != STAB_AGAIN )
	{
		BaseClass::HandleAnimEvent( event );
		return;
	}
	CBaseEntity *victim = Stabbed( StrikeAhead( 64, 15, DMG_SLASH ) );
	if ( !victim )
		return;
	Bleed( victim, GN_Skill( "sk_xenomemelee_d" ) );			// sic: the xenome's
	HitSound( victim );
}

AI_BEGIN_CUSTOM_NPC( monster_scientist, CGnScientist )
	DECLARE_TASK( TASK_GNS_RUN_SCARED )
	DECLARE_TASK( TASK_GNS_RANDOM_SCREAM )

	DEFINE_SCHEDULE( SCHED_GNS_COVER,
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_GNS_HIDE"
		"		TASK_STOP_MOVING				0"
		"		TASK_FIND_COVER_FROM_ENEMY		0"
		"		TASK_GNS_RUN_SCARED				0"
		"		TASK_TURN_LEFT					179"
		"	Interrupts"
		"		COND_NEW_ENEMY" )
	DEFINE_SCHEDULE( SCHED_GNS_HIDE,
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_GNS_COVER"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_CROUCH"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_CROUCHIDLE"
		"		TASK_WAIT_RANDOM				20"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GNS_STARTLE,
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_GNS_COVER"
		"		TASK_GNS_RANDOM_SCREAM			0.3"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_CROUCH"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_CROUCHIDLE"
		"		TASK_WAIT_RANDOM				10"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GNS_COVER_FROM_SOUND,				// slTakeCoverFromBestSound
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_FIND_COVER_FROM_BEST_SOUND	0"
		"		TASK_RUN_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"		TASK_REMEMBER					MEMORY:INCOVER"
		"		TASK_TURN_LEFT					179"
		"	Interrupts"
		"		COND_NEW_ENEMY" )
AI_END_CUSTOM_NPC()

//-----------------------------------------------------------------------------
// monster_human_gunman: CFriendlyGunman. He never follows either.
//-----------------------------------------------------------------------------
class CGnGunman : public CGnTalker
{
	DECLARE_CLASS( CGnGunman, CGnTalker );
	DECLARE_DATADESC();
public:
	CGnGunman() { m_life = 80; m_gun = 1; }
	virtual void Precache()
	{
		PrecacheModel( "models/gunmantrooper.mdl" );
		PrecacheModel( "models/shotgunshell.mdl" );
		PrecacheSound( "weapons/sbarrel1.wav" );
		PrecacheSound( "common/null.wav" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/gunmantrooper.mdl", HULL_HUMAN );
		m_iHealth = m_life;
		CapabilitiesAdd( bits_CAP_MOVE_GROUND | bits_CAP_DOORS_GROUP | bits_CAP_INNATE_RANGE_ATTACK1 );
		NPCInit();
		SetViewOffset( EyeOffset( ACT_IDLE ) );
		SetBodygroup( 1, m_gun == 2 );
	}
	virtual Vector EyeOffset( Activity ) { return Vector( 0, 0, 70 ); }	// SetEyePosition: the model's
	virtual GnKind Kind() { return GN_PLAYER_ALLY; }
	virtual int Species() { return 23; }
	virtual float MaxYawSpeed() { return GetActivity() == ACT_RUN ? 90 : 70; }
	virtual int GetSoundInterests() { return SOUND_WORLD | SOUND_COMBAT | SOUND_CARCASS | SOUND_MEAT | SOUND_GARBAGE | SOUND_DANGER | SOUND_PLAYER; }
	virtual bool InnateWeaponLOSCondition( const Vector &, const Vector &, bool ) { return true; }
	virtual int RangeAttack1Conditions( float dot, float distance )
	{
		if ( !GetEnemy() || distance > 1024 || dot < 0.5f )
			return COND_NONE;
		if ( gpGlobals->curtime > m_check )
		{
			trace_t tr;
			UTIL_TraceLine( GetAbsOrigin() + Vector( 0, 0, 55 ), GN_BodyOf( GetEnemy() ) - GetEnemy()->GetAbsOrigin() + GetEnemyLKP(), MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
			m_check = gpGlobals->curtime + 1.5f;
			m_clear = tr.fraction == 1 || tr.m_pEnt == GetEnemy();
		}
		return m_clear ? COND_CAN_RANGE_ATTACK1 : COND_NONE;
	}
	virtual void AlertSound()
	{
		if ( GetEnemy() && OkToSpeak() )
			Say( ATTACK, random->RandomFloat( 2.8f, 3.2f ) );
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float )	// FollowerUse, DeclineFollowing
	{
		if ( IsAlive() && m_quiet <= gpGlobals->curtime )
			Say( USE_, 2, 0.8f );
	}
	virtual int SelectSchedule();
	virtual void HandleAnimEvent( animevent_t *event );
	virtual int OnTakeDamage_Alive( const CTakeDamageInfo &info );
	virtual void TraceAttack( const CTakeDamageInfo &info, const Vector &dir, trace_t *tr, CDmgAccumulator *sum );
	virtual float GetHitgroupDamageMultiplier( int group, const CTakeDamageInfo &info )
	{
		return BaseClass::GetHitgroupDamageMultiplier( group == 10 ? HITGROUP_HEAD : group, info );
	}

protected:
	virtual int StandingIdle() { return SCHED_GNT_STAND; }
private:
	enum { SHOOT = 1 };
	int m_life, m_gun;
	float m_check;
	bool m_clear;
};
LINK_ENTITY_TO_CLASS( monster_human_gunman, CGnGunman );
BEGIN_DATADESC( CGnGunman )
	DEFINE_KEYFIELD( m_life, FIELD_INTEGER, "healthvalue" ),
	DEFINE_KEYFIELD( m_gun, FIELD_INTEGER, "gunstate" ),
	DEFINE_FIELD( m_check, FIELD_TIME ),
	DEFINE_FIELD( m_clear, FIELD_BOOLEAN ),
END_DATADESC()

int CGnGunman::SelectSchedule()									// GetSchedule
{
	if ( m_NPCState == NPC_STATE_SCRIPT )
		return BaseClass::SelectSchedule();
	if ( HasCondition( COND_HEAR_DANGER ) )
		return SCHED_TAKE_COVER_FROM_BEST_SOUND;
	if ( HasCondition( COND_ENEMY_DEAD ) && OkToSpeak() )
		Say( KILL, 4, 0.8f );
	const bool hurt = HasCondition( COND_LIGHT_DAMAGE ), badly = HasCondition( COND_HEAVY_DAMAGE );
	if ( m_NPCState == NPC_STATE_COMBAT )
	{
		if ( HasCondition( COND_ENEMY_DEAD ) )
			return BaseClass::SelectSchedule();
		if ( HasCondition( COND_NEW_ENEMY ) && hurt )
			return SCHED_SMALL_FLINCH;
		if ( badly )
			return SCHED_TAKE_COVER_FROM_ENEMY;
	}
	else
	{
		if ( hurt || badly )
			return SCHED_SMALL_FLINCH;
		if ( HasCondition( COND_GNT_PUSH ) )
			return SCHED_GNT_MOVE_AWAY;
		TrySmellTalk();
	}
	return BaseClass::SelectSchedule();
}

void CGnGunman::HandleAnimEvent( animevent_t *event )
{
	if ( event->event != SHOOT )
	{
		BaseClass::HandleAnimEvent( event );
		return;
	}
	GN_Sound( this, CHAN_WEAPON, "weapons/sbarrel1.wav" );
	if ( !GetEnemy() )
		return;
	const Vector from = GetAbsOrigin() + Vector( 0, 0, 55 );	// GetGunPosition
	const float damage = GN_Skill( "sk_buckshot" );
	Vector muzzle;
	QAngle angles;
	GetAttachment( 1, muzzle, angles );
	GN_MonsterShotgun( this, damage, from, GN_ShootAt( GetEnemy(), GetEnemyLKP(), from ), damage, DMG_BULLET, muzzle );	// sic: as many pellets as one does damage
	GN_SetBlending( this, 0 );									// sic: level, wherever he aims (friendlygunman.cpp:356)
}

int CGnGunman::OnTakeDamage_Alive( const CTakeDamageInfo &info )
{
	const int result = BaseClass::OnTakeDamage_Alive( info );
	if ( !IsAlive() || !info.GetAttacker() || !info.GetAttacker()->IsPlayer() || ( GetEnemy() && GetEnemy()->IsPlayer() ) )
		return result;
	if ( !GetEnemy() )											// with one it may just be the crossfire
	{
		if ( m_suspicious )
			m_provoked = true;
		m_suspicious = true;
	}
	Say( NOSHOOT, 4, 0.8f );
	return result;
}

void CGnGunman::TraceAttack( const CTakeDamageInfo &info, const Vector &dir, trace_t *tr, CDmgAccumulator *sum )
{
	enum { HELMET = 10 };
	CTakeDamageInfo less = info;
	const int type = info.GetDamageType();
	if ( ( tr->hitgroup == HITGROUP_CHEST || tr->hitgroup == HITGROUP_STOMACH ) && type & ( DMG_BULLET | DMG_SLASH | DMG_BLAST ) )
		less.ScaleDamage( 0.5f );
	else if ( tr->hitgroup == HELMET )
	{
		if ( type & ( DMG_BULLET | DMG_SLASH | DMG_CLUB ) )
			less.SetDamage( info.GetDamage() > 20 ? info.GetDamage() - 20 : 0.01f );
		if ( less.GetDamage() < 1 )
			GN_ShowEffect( GN_RICOCHET, tr->endpos, 1 );
		tr->hitgroup = HITGROUP_HEAD;
	}
	BaseClass::TraceAttack( less, dir, tr, sum );
}

//-----------------------------------------------------------------------------
// monster_human_scientist: CHostileScientist, a bandit who throws what the chemical gun mixes
//-----------------------------------------------------------------------------
class CGnHostileScientist : public CGnBandit
{
	DECLARE_CLASS( CGnHostileScientist, CGnBandit );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		static const char *const sounds[] = { "gscientist/scientist_diebackwards.wav", "gscientist/scientist_dieforwards.wav", "gscientist/scientist_diesimple.wav",
			"gscientist/scientist_dieviolent.wav", "gscientist/scientist_dieheadshot.wav", "gscientist/hurtmask1.wav", "gscientist/hurtmask2.wav",
			"gscientist/hurtmask3.wav", "gscientist/hurtmask4.wav", "debris/bustflesh1.wav", "common/npc_step1.wav", "common/npc_step2.wav", "common/npc_step3.wav", "common/npc_step4.wav" };
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( sounds[i] );
		PrecacheModel( "models/evil_scientist.mdl" );
		UTIL_PrecacheOther( "weapon_SPchemicalgun" );
		UTIL_PrecacheOther( "chem_grenade" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/evil_scientist.mdl", HULL_HUMAN );
		m_iHealth = (int)GN_Skill( "sk_scientist_h" ) * 2;
		m_mixture = random->RandomInt( 0, 3 );
		SpawnBandit();
		SetViewOffset( EyeOffset( ACT_IDLE ) );
		m_hasGun = m_lifeState == LIFE_ALIVE;
		m_armed = false;										// no pistols to drop
		m_drawn = 1;
	}
	virtual Vector EyeOffset( Activity ) { return Vector( 0, 0, 50 ); }
	virtual int Species() { return 25; }
	virtual float MaxYawSpeed() { return ScientistYaw( GetActivity() ); }
	virtual int MeleeAttack1Conditions( float, float distance ) { return GetEnemy() && distance < 48 ? COND_CAN_MELEE_ATTACK1 : COND_NONE; }
	virtual int RangeAttack1Conditions( float dot, float distance );
	virtual void HandleAnimEvent( animevent_t *event );
	virtual void ResolveActivityToSequence( Activity activity, int &sequence, Activity &translated, Activity &weapon )
	{
		CGnMonster::ResolveActivityToSequence( activity, sequence, translated, weapon );
	}
	virtual void PainSound( const CTakeDamageInfo & ) {}
	virtual void AlertSound() {}
	virtual int OnTakeDamage_Alive( const CTakeDamageInfo &info )
	{
		if ( gpGlobals->curtime >= m_hurt && IsAlive() && m_NPCState != NPC_STATE_SCRIPT && m_NPCState != NPC_STATE_NONE )
		{
			m_hurt = gpGlobals->curtime + random->RandomFloat( 0.5f, 0.75f );
			GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "gscientist/hurtmask%d.wav", random->RandomInt( 1, 4 ) ) );
		}
		return BaseClass::OnTakeDamage_Alive( info );
	}
	virtual void Event_Killed( const CTakeDamageInfo &info )
	{
		if ( m_hasGun )
		{
			m_hasGun = false;
			SetBodygroup( 3, 1 );
			Vector at;
			QAngle angles;
			GetAttachment( 1, at, angles );
			CBaseEntity *weapon = CreateNoSpawn( "weapon_SPchemicalgun", at, angles, NULL );
			DispatchSpawn( weapon );
			weapon->SetAbsVelocity( Vector( random->RandomFloat( -100, 100 ), random->RandomFloat( -100, 100 ), random->RandomFloat( 200, 300 ) ) );
			weapon->SetLocalAngularVelocity( QAngle( 0, random->RandomFloat( 200, 400 ), 0 ) );
		}
		ThrowsHead( info, 1, 1 );
		CGnMonster::Event_Killed( info );
	}

private:
	enum { THROW = 1, PUNCH_ = 4, PUNCH_AGAIN };				// events
	bool m_hasGun, m_throw;
	int m_mixture;												// which one the next throw is
	float m_hurt, m_nextThrow;
	Vector m_toss;
};
LINK_ENTITY_TO_CLASS( monster_human_scientist, CGnHostileScientist );
BEGIN_DATADESC( CGnHostileScientist )
	DEFINE_FIELD( m_hasGun, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_throw, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_mixture, FIELD_INTEGER ),
	DEFINE_FIELD( m_hurt, FIELD_TIME ),
	DEFINE_FIELD( m_nextThrow, FIELD_TIME ),
	DEFINE_FIELD( m_toss, FIELD_VECTOR ),
END_DATADESC()

int CGnHostileScientist::RangeAttack1Conditions( float, float )
{
	CBaseEntity *enemy = GetEnemy();
	if ( !enemy )
		return COND_NONE;
	if ( gpGlobals->curtime < m_nextThrow )
		return m_throw ? COND_CAN_RANGE_ATTACK1 : COND_NONE;
	m_throw = false;
	if ( !( enemy->GetFlags() & FL_ONGROUND ) && enemy->GetWaterLevel() == 0 )
		return COND_NONE;
	Vector target = GetEnemyLKP() + GN_BodyOf( enemy ) - enemy->GetAbsOrigin(), from;
	if ( HasCondition( COND_SEE_ENEMY ) )
		target += enemy->GetAbsVelocity() * ( ( target - GetAbsOrigin() ).Length() / 900 );
	QAngle angles;
	GetAttachment( 1, from, angles );
	m_toss = VecCheckThrow( this, from, target, 600, 1.5f );
	m_throw = m_toss != vec3_origin;
	m_nextThrow = gpGlobals->curtime + ( m_throw ? 0.3f : 0.2f );
	return m_throw ? COND_CAN_RANGE_ATTACK1 : COND_NONE;
}

void CGnHostileScientist::HandleAnimEvent( animevent_t *event )
{
	switch ( event->event )
	{
	case THROW:													// ThrowChemical
		{
			const int skill = g_pGameRules->GetSkillLevel();
			static const int strengths[] = { 30, 40, 30, 50 };
			Vector at;
			QAngle angles;
			GetAttachment( 1, at, angles );
			GN_ThrowChemical( this, at, m_toss, m_mixture, (int)( ( skill == SKILL_HARD ? 1.3f : skill == SKILL_MEDIUM ? 1.0f : 0.7f ) * strengths[m_mixture]
				+ ( skill == SKILL_HARD ? 40 : skill == SKILL_MEDIUM ? 30 : 20 ) ) );
			if ( !random->RandomInt( 0, 5 ) )
				m_mixture = random->RandomInt( 0, 3 );
			m_nextThrow = gpGlobals->curtime + random->RandomFloat( 2, 5 );
			m_throw = false;
		}
		break;
	case PUNCH_:
	case PUNCH_AGAIN:
		if ( CBaseEntity *victim = Stabbed( StrikeAhead( 64, 10, DMG_SLASH ) ) )
		{
			Bleed( victim, GN_Skill( "sk_xenomemelee_d" ) );	// sic
			if ( victim->IsPlayer() )
				GN_Sound( victim, CHAN_VOICE, "debris/bustflesh1.wav", 0.3f, 2, 110 );
		}
		break;
	default:
		CGnMonster::HandleAnimEvent( event );
	}
}

//-----------------------------------------------------------------------------
// monster_aigirl: CAIGirl, a picture of light that looks at whoever she talks to
//-----------------------------------------------------------------------------
class CGnAiGirl : public CGnMonster
{
	DECLARE_CLASS( CGnAiGirl, CGnMonster );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "models/aigirl.mdl" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/aigirl.mdl", HULL_HUMAN );
		SetBloodColor( DONT_BLEED );
		m_iHealth = 100;
		m_flFieldOfView = 0.5f;
		CapabilitiesAdd( bits_CAP_MOVE_GROUND );
		NPCInit();
	}
	virtual float MaxYawSpeed() { return 90; }
	virtual int GetSoundInterests() { return SOUND_NONE; }
	virtual int SelectSchedule() { return m_NPCState == NPC_STATE_SCRIPT ? BaseClass::SelectSchedule() : SCHED_IDLE_STAND; }
	virtual void GatherConditions()								// IgnoreConditions
	{
		BaseClass::GatherConditions();
		ClearCondition( COND_SEE_ENEMY );
		ClearCondition( COND_NEW_ENEMY );
	}
	virtual int PlayScriptedSentence( const char *sentence, float time, float volume, soundlevel_t level, bool concurrent, CBaseEntity *listener )
	{
		const int index = BaseClass::PlayScriptedSentence( sentence, 0, volume, level, concurrent, listener );
		m_talkUntil = gpGlobals->curtime + ( time > 0 ? time : index >= 0 ? engine->SentenceLength( index ) : 0 );
		m_talksTo = listener;
		return index;
	}
	virtual void RunTask( const Task_t *task )
	{
		CBaseEntity *to = task->iTask != TASK_WAIT ? NULL : m_talkUntil > gpGlobals->curtime && m_talksTo ? m_talksTo.Get() :
			GetSequence() == 0 ? UTIL_GetLocalPlayer() : NULL;	// a "safe" idle animation
		GN_SetController( this, 0, to ? AngleNormalize( UTIL_VecToYaw( to->GetAbsOrigin() - GetAbsOrigin() ) - GetAbsAngles().y ) : 0 );
		BaseClass::RunTask( task );
	}
	virtual int OnTakeDamage( const CTakeDamageInfo & )			// a hit only lights her up
	{
		GN_Shell( this, 16 );
		m_shell = 20;
		return 1;
	}
	virtual void RunAI()
	{
		BaseClass::RunAI();
		if ( m_shell )
			m_shell--;
		GN_Shell( this, m_shell * m_shell * 0.075f );
	}
	virtual void TraceAttack( const CTakeDamageInfo &info, const Vector &, trace_t *, CDmgAccumulator * ) { AddMultiDamage( info, this ); }
private:
	int m_shell;												// m_iShellTime
	float m_talkUntil;
	EHANDLE m_talksTo;
};
LINK_ENTITY_TO_CLASS( monster_aigirl, CGnAiGirl );
BEGIN_DATADESC( CGnAiGirl )
	DEFINE_FIELD( m_shell, FIELD_INTEGER ),
	DEFINE_FIELD( m_talkUntil, FIELD_TIME ),
	DEFINE_FIELD( m_talksTo, FIELD_EHANDLE ),
END_DATADESC()
