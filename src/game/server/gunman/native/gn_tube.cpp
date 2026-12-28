// monster_tube (tube.cpp of the original), the tuberocket that it fires (tuberocket.cpp), monster_tubequeen and her mortar (tubequeen.cpp).
// "sic" marks what looks like a mistake there.
#include "cbase.h"
#include "ai_hull.h"
#include "ai_squad.h"
#include "ai_squadslot.h"
#include "movevars_shared.h"
#include "npcevent.h"
#include "player.h"
#include "soundent.h"
#include "Sprite.h"
#include "gn_bandit.h"
#include "gn_decore.h"
#include "gn_explosive.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

//-----------------------------------------------------------------------------
// tuberocket: CTubeRocket, which flies like Half-Life's hornet
//-----------------------------------------------------------------------------
class CGnTubeRocket : public CGnExplosive
{
	DECLARE_CLASS( CGnTubeRocket, CGnExplosive );
	DECLARE_DATADESC();
public:
	virtual GnKind Kind() { return GN_ALIEN_BIOWEAPON; }
	virtual void Precache()
	{
		PrecacheModel( "models/tubeprojectile.mdl" );
		PrecacheModel( "sprites/gsplat.vmt" );
		PrecacheSound( "common/null.wav" );
		for ( int i = 1; i <= 3; i++ )
		{
			PrecacheSound( UTIL_VarArgs( "tube/tubecritter_buzz%d.wav", i ) );
			PrecacheSound( UTIL_VarArgs( "tube/tubecritter_hit%d.wav", i ) );
		}
	}
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/tubeprojectile.mdl" );
		SetMoveType( MOVETYPE_FLY, MOVECOLLIDE_FLY_SLIDE );
		SetSolid( SOLID_BBOX );
		UTIL_SetSize( this, Vector( -2, -2, -2 ), Vector( 2, 2, 2 ) );
		m_takedamage = DAMAGE_NO;
		m_iHealth = 1;
		m_damage = random->RandomInt( 8, 11 );
		m_until = gpGlobals->curtime + 5;
		m_speed = 500;
		m_gain = random->RandomFloat( 0.01f, 0.1f );
		const int skill = g_pGameRules->GetSkillLevel();
		const float fuel = skill == SKILL_HARD ? random->RandomFloat( 1.4f, 2 ) : skill == SKILL_MEDIUM ? random->RandomFloat( 0.7f, 1.4f ) : random->RandomFloat( 0.1f, 1.2f );
		m_fuel = fuel * fuel * fuel + 0.2f;
		GN_ShowOwnTrail( this, GN_PIC_LASERBEAM, 6, 3, Vector( 32, 128, 16 ), 128 );
		ResetSequence( 0 );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	void SeekOut( CBaseEntity *enemy ) { m_enemy = enemy; }
	virtual void Think();
	virtual void Touch( CBaseEntity *other );

private:
	float m_until, m_speed, m_gain;
	float m_fuel;												// each turn burns some; without it flies straight
	bool m_tracks;
	Vector m_aim;
	EHANDLE m_enemy;
};
LINK_ENTITY_TO_CLASS( tuberocket, CGnTubeRocket );
BEGIN_DATADESC( CGnTubeRocket )
	DEFINE_FIELD( m_until, FIELD_TIME ),
	DEFINE_FIELD( m_speed, FIELD_FLOAT ),
	DEFINE_FIELD( m_gain, FIELD_FLOAT ),
	DEFINE_FIELD( m_fuel, FIELD_FLOAT ),
	DEFINE_FIELD( m_tracks, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_aim, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_enemy, FIELD_EHANDLE ),
END_DATADESC()

void CGnTubeRocket::Think()
{
	if ( IsEffectActive( EF_NODRAW ) )							// it has burst
	{
		UTIL_Remove( this );
		return;
	}
	Vector way = GetAbsVelocity();
	if ( !m_tracks )											// StartTrack: forgets an enemy behind it
	{
		m_tracks = true;
		if ( m_enemy && DotProduct( way, m_enemy->WorldSpaceCenter() - GetAbsOrigin() ) < 0 )
			m_enemy = NULL;
	}
	StudioFrameAdvance();										// TrackTarget
	SetMoveType( MOVETYPE_FLY, MOVECOLLIDE_FLY_SLIDE );
	const Vector here = GetAbsOrigin();
	if ( way.Length() < 20 || gpGlobals->curtime > m_until || fabs( here.x ) > 4096 || fabs( here.y ) > 4096 || fabs( here.z ) > 4096 )
	{
		UTIL_Remove( this );
		return;
	}
	const int skill = g_pGameRules->GetSkillLevel();
	SetNextThink( gpGlobals->curtime + ( skill == SKILL_HARD ? 0.1f : random->RandomFloat( 0.1f, skill == SKILL_MEDIUM ? 0.13f : 0.18f ) ) );
	m_speed += ( 1200 - m_speed ) * m_gain;
	QAngle angles;
	VectorAngles( way, angles );
	SetAbsAngles( angles );
	if ( !m_enemy )												// UpdateTarget
		m_enemy = GN_BestInSight( this, 1024 );
	if ( m_enemy && FVisible( m_enemy ) )
		m_aim = GN_BodyOf( m_enemy ) + Vector( 0, 0, skill == SKILL_HARD ? 0 : skill == SKILL_MEDIUM ? 6 : 12 );	// sic: meant to fly past him
	else
		m_aim += way * m_speed * 0.1f;						// sic
	if ( m_fuel > 0 && m_enemy )
	{
		const Vector to = ( m_aim - here ).Normalized();
		VectorNormalize( way );
		float turn = DotProduct( way, to );						// the wider the turn, the slower it goes
		if ( turn < 0.5f )
			GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "tube/tubecritter_buzz%d.wav", random->RandomInt( 1, 3 ) ), 0.5f );
		if ( turn <= 0 )
			turn = 0.25f;
		m_fuel += turn - 1;
		turn *= 1.1f;
		way = ( way + to * turn ).Normalized() * ( turn / 2 * m_speed );
	}
	const float speed = way.Length();
	SetAbsVelocity( way * ( clamp( speed, 300, 1600 ) / speed ) );
}

void CGnTubeRocket::Touch( CBaseEntity *other )					// TrackTouch and DieTouch
{
	if ( other->IsSolidFlagSet( FSOLID_TRIGGER ) || IsEffectActive( EF_NODRAW ) || GN_KindOf( other ) == Kind() )
		return;
	if ( GN_TableRelation( this, other ) > GN_INDIFFERENT && other->m_takedamage != DAMAGE_NO )
		other->TakeDamage( CTakeDamageInfo( this, this, m_damage, DMG_SLASH ) );
	AddEffects( EF_NODRAW );
	AddSolidFlags( FSOLID_NOT_SOLID );
	SetAbsVelocity( vec3_origin );
	CSprite *splat = CSprite::SpriteCreate( "sprites/gsplat.vmt", GetAbsOrigin(), true );
	if ( splat )
	{
		splat->AnimateAndDie( 10 );
		splat->SetTransparency( kRenderTransAdd, 255, 255, 255, 255, kRenderFxNoDissipation );
		splat->AddSpawnFlags( SF_SPRITE_TEMPORARY );
	}
	if ( other->IsPlayer() )
	{
		GN_Sound( other, CHAN_VOICE, "tube/tubecritter_hit3.wav", 1, 0.8f, 130 );
		GN_StopSound( this, CHAN_VOICE );
	}
	else
		GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "tube/tubecritter_hit%d.wav", random->RandomInt( 1, 2 ) ), 0.7f );
	SetNextThink( gpGlobals->curtime + 0.2f );
}

static CGnTubeRocket *Rocket( CBaseEntity *owner, const Vector &at, const Vector &way, float speed, CBaseEntity *enemy )
{
	QAngle angles;
	VectorAngles( way, angles );
	CGnTubeRocket *rocket = static_cast<CGnTubeRocket *>( CBaseEntity::Create( "tuberocket", at, angles, owner ) );
	if ( !rocket )
		return NULL;
	rocket->SetAbsVelocity( way * speed );
	rocket->SeekOut( enemy );
	return rocket;
}

static CGnTubeRocket *Sprayed( CBaseEntity *owner, const Vector &at, CBaseEntity *enemy )	// one of many, up and to all sides
{
	const Vector there = at + Vector( random->RandomFloat( -20, 20 ), random->RandomFloat( -20, 20 ), random->RandomFloat( 32, 64 ) );
	return Rocket( owner, there, Vector( random->RandomFloat( -0.5f, 0.5f ), random->RandomFloat( -0.5f, 0.5f ), random->RandomFloat( 0.1f, 0.5f ) ).Normalized(), 300, enemy );
}

//-----------------------------------------------------------------------------
// monster_tube: CTube. Damage wears down its mind too, and without it, it blows itself up
//-----------------------------------------------------------------------------
enum
{
	SCHED_GNT_TUBE_SUPPRESS = LAST_SHARED_SCHEDULE, SCHED_GNT_TUBE_SHOOT, SCHED_GNT_TUBE_COVER, SCHED_GNT_TUBE_STANDOFF, SCHED_GNT_TUBE_FAIL, SCHED_GNT_TUBE_COMBAT_FAIL,
};
enum { TASK_GNT_TUBE_SHOOT = LAST_SHARED_TASK };				// TASK_RANGE_ATTACK1_NOTURN

class CGnTube : public CGnMonster
{
	DECLARE_CLASS( CGnTube, CGnMonster );
	DECLARE_DATADESC();
	DEFINE_CUSTOM_AI;
public:
	virtual void Precache()
	{
		static const char *const sounds[] = { "Tube_Footstep_Left1", "Tube_Footstep_Right1", "Tube_Flinch", "Tube_Arming", "Tube_Shoot", "Tube_Qkfire", "Tube_DieSimple", "Tube_DieBack",
			"tube_explodingdeath", "tube_idle", "tube_idle2", "tube_idle3", "Tube_SeePlayer", "tube_mourn1", "tube_mourn2", "tube_mourn3" };
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( UTIL_VarArgs( "tube/%s.wav", sounds[i] ) );
		PrecacheModel( "models/tube.mdl" );
		PrecacheModel( "sprites/tubeguts.vmt" );
		UTIL_PrecacheOther( "tuberocket" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/tube.mdl", HULL_HUMAN );				// it finds its way like a man: the original's hull 1
		m_iHealth = GN_Skill( "sk_tube_h" );
		m_nextWord = m_nextSpeech = gpGlobals->curtime + random->RandomInt( 10, 20 );
		m_mind = random->RandomInt( 100, 200 );
		m_swing = 11;
		m_pitch = random->RandomInt( 95, 105 );
		if ( GetOwnerEntity() && FClassnameIs( GetOwnerEntity(), "monster_tubequeen" ) )	// it stays where she holds it
			AddSpawnFlags( SF_NPC_FALL_TO_GROUND );
		CapabilitiesAdd( bits_CAP_MOVE_GROUND | bits_CAP_SQUAD | bits_CAP_INNATE_RANGE_ATTACK1 );
		NPCInit();
		UTIL_SetSize( this, Vector( -32, -32, 0 ), Vector( 32, 32, 64 ) );
		SetViewOffset( Vector( 0, 0, 40 ) );
	}
	virtual Vector EyeOffset( Activity ) { return Vector( 0, 0, 40 ); }
	virtual GnKind Kind() { return GN_ALIEN_TUBE; }
	virtual int Species() { return 18; }
	virtual int GetSoundInterests() { return SOUND_WORLD | SOUND_COMBAT | SOUND_PLAYER | SOUND_DANGER; }
	virtual float MaxYawSpeed() { return GetActivity() == ACT_TURN_LEFT || GetActivity() == ACT_TURN_RIGHT ? 110 : 75; }
	virtual bool FCanCheckAttacks() { return !HasCondition( COND_ENEMY_TOO_FAR ); }
	virtual bool InnateWeaponLOSCondition( const Vector &, const Vector &, bool ) { return true; }
	virtual int RangeAttack1Conditions( float dot, float distance );
	virtual bool CanFlinch() { return false; }					// SelectSchedule says when
	virtual void PrescheduleThink();
	virtual void RunAI()
	{
		if ( IsAlive() && !Sane() )
		{
			TakeDamage( CTakeDamageInfo( this, this, 2000, DMG_ALWAYSGIB ) );
			return;
		}
		BaseClass::RunAI();
	}
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		Forget( bits_MEMORY_INCOVER );
		Unsettle( info.GetDamage() * -2 );
		return BaseClass::OnTakeDamage( info );
	}
	virtual bool CorpseGib( const CTakeDamageInfo &info );
	virtual void HandleAnimEvent( animevent_t *event );
	virtual void StartTask( const Task_t *task )
	{
		if ( task->iTask == TASK_GNT_TUBE_SHOOT )
			ResetIdealActivity( ACT_RANGE_ATTACK1 );
		else
			BaseClass::StartTask( task );
	}
	virtual void RunTask( const Task_t *task )
	{
		if ( task->iTask != TASK_GNT_TUBE_SHOOT )
			BaseClass::RunTask( task );
		else if ( IsActivityFinished() )
			TaskComplete();
	}
	virtual int SelectSchedule();
	virtual int TranslateSchedule( int schedule )				// GetScheduleOfType. SCHED_RANGE_ATTACK2 never comes: the time for it is over after its first moment (sic)
	{
		switch ( schedule )
		{
		case SCHED_TAKE_COVER_FROM_ENEMY:
			return SCHED_GNT_TUBE_COVER;
		case SCHED_RANGE_ATTACK1:
			return SCHED_GNT_TUBE_SHOOT;
		case SCHED_STANDOFF:
			return SCHED_GNT_TUBE_STANDOFF;
		case SCHED_FAIL:
			return GetEnemy() ? SCHED_GNT_TUBE_COMBAT_FAIL : SCHED_GNT_TUBE_FAIL;
		default:
			return BaseClass::TranslateSchedule( schedule );
		}
	}
	virtual void IdleSound()
	{
		static const char *const sounds[] = { "tube_idle", "tube_idle2", "tube_idle3" };
		Say( CHAN_VOICE, sounds[random->RandomInt( 0, 2 )] );
	}
	virtual void AlertSound() { Say( CHAN_VOICE, "Tube_SeePlayer" ); }

private:
	enum { ROCKET = 1, ROCKET2, ROCKET3, MOURNS };				// events
	void Say( int channel, const char *what ) { GN_Sound( this, channel, UTIL_VarArgs( "tube/%s.wav", what ), 1, 0.8f, m_pitch ); }
	Vector Ahead() { return GetEnemy() ? ( LKP() - GetAbsOrigin() ).Normalized() : GetEnemyLKP().Normalized(); }
	bool Sane();
	void Unsettle( int change );								// ChangeMentalHealth
	int m_pitch, m_mind;
	int m_swing;												// m_iResidual: what is still to come of the last change
	float m_unstable;
	float m_nextShot, m_nextWord, m_nextSpeech;
	bool m_shoots;
};
LINK_ENTITY_TO_CLASS( monster_tube, CGnTube );
BEGIN_DATADESC( CGnTube )
	DEFINE_FIELD( m_pitch, FIELD_INTEGER ),
	DEFINE_FIELD( m_mind, FIELD_INTEGER ),
	DEFINE_FIELD( m_swing, FIELD_INTEGER ),
	DEFINE_FIELD( m_unstable, FIELD_FLOAT ),
	DEFINE_FIELD( m_nextShot, FIELD_TIME ),
	DEFINE_FIELD( m_nextWord, FIELD_TIME ),
	DEFINE_FIELD( m_nextSpeech, FIELD_TIME ),
	DEFINE_FIELD( m_shoots, FIELD_BOOLEAN ),
END_DATADESC()

bool CGnTube::Sane()											// CheckMentalHealth
{
	if ( m_mind < 0 )
		return false;
	if ( !m_swing )
		return true;
	if ( m_swing > 0 )
	{
		Unsettle( -1 );
		m_swing--;
	}
	if ( m_swing < 0 )
	{
		Unsettle( 1 );
		m_swing++;
		return true;
	}
	Unsettle( m_swing );
	m_swing = 0;
	return true;
}

void CGnTube::Unsettle( int change )
{
	if ( change > 0 )
	{
		m_mind += change;
		return;
	}
	m_mind += change * m_unstable;								// a loss counts by the instability, which grows with every loss
	const int loss = -change;
	if ( loss > m_mind / 2 )
		m_unstable += 0.3f;
	m_unstable += 0.2f;
	m_swing = loss / 2;
	if ( random->RandomInt( 0, 99 ) < 75 )
		m_swing = -m_swing;
}

bool CGnTube::CorpseGib( const CTakeDamageInfo &info )			// a spray of rockets
{
	GN_Sound( this, CHAN_BODY, "tube/tube_explodingdeath.wav" );
	for ( int i = random->RandomInt( 6, 12 ); i > 0; i-- )
	{
		CGnTubeRocket *rocket = Sprayed( this, GetAbsOrigin() + Vector( 0, 0, 48 ), GetEnemy() );
		if ( !rocket || g_pGameRules->GetSkillLevel() == SKILL_EASY )
			continue;
		rocket->SetMoveType( MOVETYPE_FLYGRAVITY, MOVECOLLIDE_FLY_SLIDE );
		rocket->SetNextThink( gpGlobals->curtime + 0.3f );
	}
	GN_ShowFireball( GetAbsOrigin(), "sprites/tubeguts.vmt", 1, 15, GN_NOLIGHT | GN_NOSOUND );
	return BaseClass::CorpseGib( info );
}

void CGnTube::PrescheduleThink()
{
	BaseClass::PrescheduleThink();
	if ( m_nextSpeech > gpGlobals->curtime )					// ShouldSpeak
		return;
	if ( HasSpawnFlags( SF_NPC_GAG ) && m_NPCState != NPC_STATE_COMBAT )
	{
		m_nextSpeech = gpGlobals->curtime + 3;
		return;
	}
	if ( m_nextWord >= gpGlobals->curtime )
		return;
	IdleSound();
	if ( random->RandomInt( 0, 99 ) < 10 )						// StopTalking
		m_nextWord = m_nextSpeech = gpGlobals->curtime + random->RandomInt( 10, 20 );
	else
		m_nextWord = gpGlobals->curtime + random->RandomFloat( 0.5f, 1 );
}

int CGnTube::RangeAttack1Conditions( float dot, float distance )
{
	if ( gpGlobals->curtime < m_nextShot )
		return m_shoots ? COND_CAN_RANGE_ATTACK1 : COND_NONE;
	m_shoots = false;
	m_nextShot = gpGlobals->curtime + 0.2f;
	if ( !HasCondition( COND_SEE_ENEMY ) || distance > 1024 || dot < 0.5f || !NoFriendlyFire() )
		return COND_NONE;
	trace_t tr;
	UTIL_TraceLine( GetAbsOrigin() + Ahead() * 25 + Vector( 0, 0, 16 ), GN_BodyOf( GetEnemy() ), MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction != 1 && tr.m_pEnt != GetEnemy() )
		return COND_NONE;
	m_nextShot = gpGlobals->curtime + random->RandomFloat( 2, 5 );
	m_shoots = true;
	return COND_CAN_RANGE_ATTACK1;
}

void CGnTube::HandleAnimEvent( animevent_t *event )
{
	if ( event->event >= ROCKET && event->event <= ROCKET3 )
	{
		Vector at;
		QAngle angles;
		GetAttachment( 1, at, angles );							// the original's attachment 0
		Rocket( this, at, Ahead(), 500, GetEnemy() );
	}
	else if ( event->event == MOURNS )
		Say( CHAN_BODY, UTIL_VarArgs( "tube_mourn%d", random->RandomInt( 1, 3 ) ) );
	else
		BaseClass::HandleAnimEvent( event );
}

int CGnTube::SelectSchedule()									// GetSchedule
{
	if ( HasCondition( COND_HEAR_DANGER ) && m_NPCState != NPC_STATE_SCRIPT )
		return SCHED_TAKE_COVER_FROM_BEST_SOUND;
	if ( m_NPCState != NPC_STATE_COMBAT || HasCondition( COND_ENEMY_DEAD ) )
		return BaseClass::SelectSchedule();
	if ( HasCondition( COND_NEW_ENEMY ) )
		return random->RandomInt( 0, 99 ) < 15 ? SCHED_GNT_TUBE_SUPPRESS : SCHED_WAKE_ANGRY;
	if ( HasCondition( COND_HEAVY_DAMAGE ) )
		return SCHED_SMALL_FLINCH;
	if ( HasCondition( COND_CAN_RANGE_ATTACK1 ) && OccupyStrategySlotRange( SQUAD_SLOT_ATTACK1, SQUAD_SLOT_ATTACK2 ) )	// bits_SLOTS_AGRUNT_HORNET
		return SCHED_RANGE_ATTACK1;
	if ( OccupyStrategySlot( SQUAD_SLOT_SPECIAL_ATTACK ) )		// bits_SLOT_AGRUNT_CHASE
		return SCHED_CHASE_ENEMY;
	return OccupyStrategySlotRange( SQUAD_SLOT_ATTACK1, SQUAD_SLOT_ATTACK2 ) ? SCHED_RANGE_ATTACK1 : BaseClass::SelectSchedule();	// sic: even when it can't
}

AI_BEGIN_CUSTOM_NPC( monster_tube, CGnTube )
	DECLARE_TASK( TASK_GNT_TUBE_SHOOT )

	DEFINE_SCHEDULE( SCHED_GNT_TUBE_SUPPRESS,					// four times two rockets at a new enemy
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_GNT_TUBE_SHOOT				0"
		"		TASK_GNT_TUBE_SHOOT				0"
		"		TASK_GNT_TUBE_SHOOT				0"
		"		TASK_GNT_TUBE_SHOOT				0"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GNT_TUBE_SHOOT,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_FACE_ENEMY					0"
		"		TASK_PLAY_SEQUENCE				ACTIVITY:ACT_ARM"
		"		TASK_GNT_TUBE_SHOOT				0"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GNT_TUBE_COVER,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_WAIT						0.2"
		"		TASK_FIND_COVER_FROM_ENEMY		0"
		"		TASK_RUN_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"		TASK_REMEMBER					MEMORY:INCOVER"
		"		TASK_FACE_ENEMY					0"
		"	Interrupts"
		"		COND_NEW_ENEMY" )
	DEFINE_SCHEDULE( SCHED_GNT_TUBE_STANDOFF,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"		TASK_WAIT_FACE_ENEMY			2"
		"	Interrupts"
		"		COND_SEE_ENEMY"
		"		COND_CAN_RANGE_ATTACK1"
		"		COND_NEW_ENEMY"
		"		COND_HEAR_DANGER" )
	DEFINE_SCHEDULE( SCHED_GNT_TUBE_FAIL,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"		TASK_WAIT						2"
		"		TASK_WAIT_PVS					0"
		"	Interrupts"
		"		COND_CAN_RANGE_ATTACK1" )
	DEFINE_SCHEDULE( SCHED_GNT_TUBE_COMBAT_FAIL,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"		TASK_WAIT_FACE_ENEMY			2"
		"		TASK_WAIT_PVS					0"
		"	Interrupts"
		"		COND_CAN_RANGE_ATTACK1" )
AI_END_CUSTOM_NPC()

//-----------------------------------------------------------------------------
// tubequeen_mortar: CTubeMortar
//-----------------------------------------------------------------------------
class CGnTubeMortar : public CGnExplosive
{
	DECLARE_CLASS( CGnTubeMortar, CGnExplosive );
	DECLARE_DATADESC();
public:
	virtual GnKind Kind() { return GN_ALIEN_BIOWEAPON; }
	virtual void Precache()
	{
		PrecacheModel( "models/tubemortar.mdl" );
		PrecacheModel( "sprites/tubeguts.vmt" );
		PrecacheSound( "tubequeen/tq_mortarhit1.wav" );
		PrecacheSound( "tubequeen/tq_mortarhit2.wav" );
		UTIL_PrecacheOther( "tuberocket" );
	}
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/tubemortar.mdl" );
		SetMoveType( MOVETYPE_FLYGRAVITY );
		SetSolid( SOLID_BBOX );
		UTIL_SetSize( this, Vector( -16, -16, -16 ), Vector( 16, 16, 16 ) );
		GN_ShowOwnTrail( this, GN_PIC_LASERBEAM, 5, 8, Vector( 32, 128, 16 ), 200 );
		m_takedamage = DAMAGE_YES;
		m_iHealth = 1;
		GN_PlaySequence( this, "wiggle" );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	virtual void Think()
	{
		if ( IsMarkedForDeletion() )
			return;
		StudioFrameAdvance();
		QAngle angles;
		VectorAngles( GetAbsVelocity(), angles );
		SetAbsAngles( angles );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		if ( info.GetInflictor() == this || m_takedamage == DAMAGE_NO )
			return 0;
		m_iHealth -= info.GetDamage();
		if ( m_iHealth <= 0 )
			Burst();
		return 1;
	}
	virtual void Touch( CBaseEntity *other )
	{
		if ( !other->IsSolidFlagSet( FSOLID_TRIGGER ) && m_takedamage != DAMAGE_NO )
			Burst();
	}
	EHANDLE m_enemy;

private:
	void Burst();												// DecoreTouch
};
LINK_ENTITY_TO_CLASS( tubequeen_mortar, CGnTubeMortar );
BEGIN_DATADESC( CGnTubeMortar )
	DEFINE_FIELD( m_enemy, FIELD_EHANDLE ),
END_DATADESC()

void CGnTubeMortar::Burst()
{
	GN_Sound( this, CHAN_BODY, UTIL_VarArgs( "tubequeen/tq_mortarhit%d.wav", random->RandomInt( 1, 2 ) ) );
	m_takedamage = DAMAGE_NO;
	const int skill = g_pGameRules->GetSkillLevel();
	const Vector here = GetAbsOrigin();
	GN_RadiusDamage( CTakeDamageInfo( this, this, skill == SKILL_HARD ? 100 : skill == SKILL_MEDIUM ? 90 : 70, DMG_GENERIC ), here, skill == SKILL_HARD ? 180 : skill == SKILL_MEDIUM ? 140 : 80 );
	const Vector way = ( -here ).Normalized();					// sic: towards m_vecEnemyLKP, which nothing sets
	for ( int i = random->RandomInt( 8, 12 ); i > 0; i-- )
		Sprayed( this, here + way * 25 + Vector( 0, 0, 16 ), m_enemy );
	GN_ShowFireball( here, "sprites/tubeguts.vmt", 1, 15, GN_NOLIGHT | GN_NOSOUND );
	UTIL_Remove( this );
}

//-----------------------------------------------------------------------------
// monster_tubequeen: CTubeQueen. She sits in her pit and climbs away when she has had enough
//-----------------------------------------------------------------------------
enum { SCHED_GNQ_PULL_TUBE = LAST_SHARED_SCHEDULE, SCHED_GNQ_CLIMB_AWAY };
enum { TASK_GNQ_CLIMB_AWAY = LAST_SHARED_TASK };

static Vector VecToss( CBaseEntity *thrower, const Vector &from, Vector to )	// VecCheckToss, h_ai.cpp
{
	const float gravity = sv_gravity.GetFloat();
	if ( to.z - from.z > 500 )
		return vec3_origin;
	Vector forward, right;
	thrower->GetVectors( &forward, &right, NULL );
	to += right * ( random->RandomFloat( -8, 8 ) + random->RandomFloat( -16, 16 ) ) + forward * ( random->RandomFloat( -8, 8 ) + random->RandomFloat( -16, 16 ) );
	const Vector middle = ( from + to ) * 0.5f;
	trace_t tr;
	UTIL_TraceLine( middle, middle + Vector( 0, 0, 500 ), MASK_SOLID_BRUSHONLY, thrower, COLLISION_GROUP_NONE, &tr );
	const float top = tr.endpos.z - 15;
	if ( top < from.z || top < to.z )
		return vec3_origin;
	const float up = sqrt( ( top - from.z ) / ( 0.5f * gravity ) ), down = sqrt( ( top - to.z ) / ( 0.5f * gravity ) );
	if ( up < 0.1f )
		return vec3_origin;
	Vector velocity = ( to - from ) / ( up + down );
	velocity.z = gravity * up;
	Vector apex = from + velocity * up;
	apex.z = top;
	UTIL_TraceLine( from, apex, MASK_SHOT, thrower, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction != 1 )
		return vec3_origin;
	UTIL_TraceLine( to, apex, MASK_SOLID_BRUSHONLY, thrower, COLLISION_GROUP_NONE, &tr );
	return tr.fraction == 1 ? velocity : vec3_origin;
}

class CGnTubeQueen : public CGnMonster
{
	DECLARE_CLASS( CGnTubeQueen, CGnMonster );
	DECLARE_DATADESC();
	DEFINE_CUSTOM_AI;
public:
	virtual void Precache()
	{
		static const char *const sounds[] = { "bigflinch", "bigflinch2", "clawattack", "clawattack_left", "clawattack_right", "climbaway", "flinchviolent", "grabtube1", "grabtube2",
			"grabtube3", "idle1", "idle1a", "idle1b", "idle2", "inspectbelly", "smallflinch", "smallflinch2", "mortarfire1", "mortarfire2", "mortarfire3" };
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( UTIL_VarArgs( "tubequeen/tq_%s.wav", sounds[i] ) );
		PrecacheModel( "models/tubequeen.mdl" );
		UTIL_PrecacheOther( "monster_tube" );
		UTIL_PrecacheOther( "tubequeen_mortar" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/tubequeen.mdl", HULL_TINY );
		const int skill = g_pGameRules->GetSkillLevel();
		m_iHealth = m_iMaxHealth = skill == SKILL_HARD ? 900 : skill == SKILL_MEDIUM ? 1200 : 800;		// sic
		m_nextFlinch = m_nextMortar = gpGlobals->curtime;
		CapabilitiesAdd( bits_CAP_INNATE_RANGE_ATTACK1 );
		NPCInit();
		const Vector mins( -1024, -1024, 0 ), maxs( 1024, 1024, 2048 );
		CollisionProp()->SetSurroundingBoundsType( USE_SPECIFIED_BOUNDS, &mins, &maxs );
	}
	virtual GnKind Kind() { return GN_ALIEN_TUBE; }
	virtual int Species() { return 24; }
	virtual int GetSoundInterests() { return SOUND_NONE; }
	virtual float MaxYawSpeed() { return 0; }
	virtual bool CanFlinch() { return false; }					// SelectSchedule says when
	virtual bool InnateWeaponLOSCondition( const Vector &, const Vector &, bool ) { return true; }
	virtual int RangeAttack1Conditions( float dot, float distance );
	virtual void Use( CBaseEntity *, CBaseEntity *caller, USE_TYPE, float )	// UseQueen: a trigger named after a claw makes her slap with it
	{
		if ( !Idles() || !caller )
			return;
		static const char *const names[][2] = { { "clawcenter", "clawattack" }, { "clawleft", "clawattackleft" }, { "clawright", "clawattackright" } };
		for ( int i = 0; i < 3; i++ )
			if ( caller->NameMatches( names[i][0] ) )
				GN_PlaySequence( this, names[i][1] );
	}
	virtual void RunAI();
	virtual void Event_Killed( const CTakeDamageInfo & ) {}		// she doesn't die
	virtual int OnTakeDamage( const CTakeDamageInfo &info );
	virtual void HandleAnimEvent( animevent_t *event );
	virtual void StartTask( const Task_t *task );
	virtual void RunTask( const Task_t *task )
	{
		if ( task->iTask != TASK_GNQ_CLIMB_AWAY )
			BaseClass::RunTask( task );
		else if ( IsSequenceFinished() )
			UTIL_Remove( this );
	}
	virtual int SelectSchedule();

private:
	enum { SHAKES = 1, GRABS = 9, PULLS, GONE = 30 };			// events; the others are sounds
	void Say( const char *what ) { GN_Sound( this, CHAN_STATIC, UTIL_VarArgs( "tubequeen/tq_%s.wav", what ), 1, 0.8f, 90 ); }
	bool Idles() { return GetSequence() == LookupSequence( "idle1" ) || GetSequence() == LookupSequence( "idle2" ); }
	float m_nextMortar, m_nextFlinch;
	int m_slaps;												// thoughts into the current slap
	COutputEvent m_onClimbAway;									// "tubeblocker"
};
LINK_ENTITY_TO_CLASS( monster_tubequeen, CGnTubeQueen );
BEGIN_DATADESC( CGnTubeQueen )
	DEFINE_FIELD( m_nextMortar, FIELD_TIME ),
	DEFINE_FIELD( m_nextFlinch, FIELD_TIME ),
	DEFINE_FIELD( m_slaps, FIELD_INTEGER ),
	DEFINE_OUTPUT( m_onClimbAway, "OnClimbAway" ),
END_DATADESC()

void CGnTubeQueen::RunAI()										// the claws hurt what is near them from the seventh thought of a slap on
{
	BaseClass::RunAI();
	const char *name = GetSequenceName( GetSequence() );
	const bool both = FStrEq( name, "clawattack" ), left = both || FStrEq( name, "clawattackleft" ), right = both || FStrEq( name, "clawattackright" );
	if ( !left && !right )
		m_slaps = 0;
	else if ( ++m_slaps > 6 )
		for ( int i = 0; i < 2; i++ )
			if ( i ? right : left )
			{
				Vector claw;
				QAngle angles;
				GetAttachment( i ? 2 : 3, claw, angles );		// the original's 1 and 2
				GN_RadiusDamage( CTakeDamageInfo( this, this, 100, DMG_GENERIC ), claw, 80 );
			}
}

int CGnTubeQueen::OnTakeDamage( const CTakeDamageInfo &info )
{
	if ( info.GetAttacker() == this || info.GetInflictor() == this )
		return 0;
	CTakeDamageInfo mine = info;
	if ( info.GetDamageType() & ( DMG_SHOCK | DMG_ENERGYBEAM ) )
		mine.ScaleDamage( 0.1f );
	BaseClass::OnTakeDamage( mine );
	if ( m_iHealth < m_iMaxHealth / 3 )							// her skin shows the wounds
		m_nSkin = 2;
	else if ( m_iHealth < m_iMaxHealth / 1.5f )
		m_nSkin = 1;
	return 1;
}

void CGnTubeQueen::HandleAnimEvent( animevent_t *event )
{
	static const struct { int event, count; const char *sounds[3]; } said[] =
	{
		{ 2, 1, { "clawattack" } }, { 4, 1, { "clawattack_left" } }, { 6, 1, { "clawattack_right" } }, { 11, 2, { "smallflinch", "smallflinch2" } }, { 12, 2, { "bigflinch", "bigflinch2" } },
		{ 14, 3, { "idle1", "idle1a", "idle1b" } }, { 15, 1, { "idle2" } }, { 16, 1, { "inspectbelly" } }, { 17, 1, { "clawattack" } }, { 18, 1, { "clawattack_left" } },
		{ 19, 1, { "clawattack_right" } }, { 20, 3, { "grabtube1", "grabtube2", "grabtube3" } },		// sic: 13 names a sound that there is not
	};
	for ( int i = 0; i < ARRAYSIZE( said ); i++ )
		if ( said[i].event == event->event )
		{
			Say( said[i].sounds[random->RandomInt( 0, said[i].count - 1 )] );
			return;
		}
	switch ( event->event )
	{
	case SHAKES:
		UTIL_ScreenShake( GetAbsOrigin(), 24, 7, 0.5f, 2400, SHAKE_START );
		break;
	case GRABS:
		SetBodygroup( 1, 1 );
		break;
	case PULLS:
		{
			const Vector there( 563, 147, -580 );				// sic: a fixed spot in rust6d
			GN_RadiusDamage( CTakeDamageInfo( this, this, 1000, DMG_CRUSH ), there, 64 );
			CBaseEntity::Create( "monster_tube", there, GetAbsAngles(), this );
			SetBodygroup( 1, 0 );
		}
		break;
	case GONE:
		UTIL_Remove( this );
		break;
	case 3: case 5: case 7: case 8: case 13:
		break;
	default:
		BaseClass::HandleAnimEvent( event );
	}
}

void CGnTubeQueen::StartTask( const Task_t *task )
{
	if ( task->iTask != TASK_GNQ_CLIMB_AWAY )
	{
		BaseClass::StartTask( task );
		return;
	}
	SetName( NULL_STRING );										// no script can have her any more
	GN_PlaySequence( this, "climbaway" );
	Say( "climbaway" );
	UTIL_ScreenShake( GetAbsOrigin(), 24, 7, 8, 3600, SHAKE_START );
	m_onClimbAway.FireOutput( this, this );
}

int CGnTubeQueen::SelectSchedule()								// GetSchedule. Nothing ever asks for her violent flinch (sic)
{
	if ( m_iHealth < 0 )
		return SCHED_GNQ_CLIMB_AWAY;
	if ( m_NPCState == NPC_STATE_SCRIPT )
		return BaseClass::SelectSchedule();
	if ( gpGlobals->curtime > m_nextFlinch )
	{
		const bool badly = HasCondition( COND_HEAVY_DAMAGE );
		if ( badly || ( HasCondition( COND_LIGHT_DAMAGE ) && !HasMemory( bits_MEMORY_FLINCHED ) ) )
		{
			m_nextFlinch = gpGlobals->curtime + random->RandomInt( 8, 12 );
			if ( !badly )
				Remember( bits_MEMORY_FLINCHED );
			return badly ? SCHED_BIG_FLINCH : SCHED_SMALL_FLINCH;
		}
	}
	return GetEnemy() && Idles() ? SCHED_GNQ_PULL_TUBE : SCHED_IDLE_STAND;
}

int CGnTubeQueen::RangeAttack1Conditions( float, float distance )	// she throws a mortar here; the attack itself never comes up (sic)
{
	if ( distance <= 256 || distance >= 1024 || m_nextMortar > gpGlobals->curtime || !GetEnemy() )
		return COND_NONE;
	Vector from, right;
	QAngle angles;
	GetAttachment( 1, from, angles );							// the original's attachment 0
	GetVectors( NULL, &right, NULL );
	from += right * ( 68 * random->RandomInt( -1, 1 ) );
	const Vector toss = VecToss( this, from, random->RandomInt( 0, 1 ) ? GetEnemy()->WorldSpaceCenter() * Vector( 1, 1, 0 ) + Vector( 0, 0, GetEnemy()->CollisionProp()->OBBMins().z + GetEnemy()->GetAbsOrigin().z ) : LKP() );
	if ( toss == vec3_origin )
		return COND_NONE;
	const int sound = random->RandomInt( 1, 3 );				// sic: the third one never plays
	if ( sound < 3 )
		Say( sound == 1 ? "mortarfire1" : "mortarfire2" );
	CGnTubeMortar *mortar = static_cast<CGnTubeMortar *>( CBaseEntity::Create( "tubequeen_mortar", from, GetAbsAngles(), this ) );
	if ( mortar )
	{
		mortar->SetAbsVelocity( toss );
		mortar->m_enemy = GetEnemy();
	}
	m_nextMortar = gpGlobals->curtime + random->RandomFloat( 2, 4 );
	return COND_NONE;
}

AI_BEGIN_CUSTOM_NPC( monster_tubequeen, CGnTubeQueen )
	DECLARE_TASK( TASK_GNQ_CLIMB_AWAY )

	DEFINE_SCHEDULE( SCHED_GNQ_PULL_TUBE,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_PLAY_SEQUENCE				ACTIVITY:ACT_SPECIAL_ATTACK1"
		"		TASK_SET_SCHEDULE				SCHEDULE:SCHED_IDLE_STAND"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GNQ_CLIMB_AWAY,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_GNQ_CLIMB_AWAY				0"
		"	Interrupts" )
AI_END_CUSTOM_NPC()
