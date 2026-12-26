// monster_human_bandit on Source's AI: banditgrunt.cpp and bandit.cpp of the original as schedules, tasks and conditions of
// CAI_BaseNPC. Not here: the machine gun ("MechaGunBandit"), grenades and coming down a rope; no bandit of the map has them.
// How the bandit walks, finds paths and cover, sees and hears is Source's own.
#include "cbase.h"
#include "ai_basenpc.h"
#include "ai_moveprobe.h"
#include "ai_motor.h"
#include "ai_navigator.h"
#include "ai_senses.h"
#include "ai_squad.h"
#include "ai_squadslot.h"
#include "ai_hull.h"
#include "ai_memory.h"
#include "basecombatweapon.h"
#include "gib.h"
#include "npcevent.h"
#include "soundent.h"
#include "gunman/native/gn_native.h"
#include "gn_level.h"
#include "gn_gauss.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static const char *const s_sounds[] = { "bandit/bandit_flinch1.wav", "bandit/bandit_flinch2.wav", "bandit/bandit_flinch3.wav", "debris/bustflesh2.wav",
	"bandit/bandit_walkcasual_stepright.wav", "bandit/bandit_walkcasual_stepleft.wav", "bandit/bandit_run_stepright.wav", "bandit/bandit_run_stepleft.wav",
	"bandit/bandit_diesimple.wav", "bandit/bandit_dieviolent.wav", "bandit/bandit_dieforward.wav", "bandit/bandit_diebackwards.wav",
	"bandit/bandit_dieheadshot.wav", "bandit/bandit_footdrag.wav", "bandit/bandit_draw.wav", "bandit/reload.wav" };

static float s_talkWait;									// CTalkMonster::g_talkWaitTime
static int s_question;										// g_fBanditQuestion

class CGnBandit : public CAI_BaseNPC
{
	DECLARE_CLASS( CGnBandit, CAI_BaseNPC );
	DECLARE_DATADESC();
	DEFINE_CUSTOM_AI;
public:
	CGnBandit() { m_drawn = 1; }

	virtual void Precache();
	virtual void Spawn();
	virtual Class_T Classify() { return CLASS_METROPOLICE; }	// at odds with the player and with nobody else here
	virtual float MaxYawSpeed();
	virtual Vector EyeOffset( Activity ) { return Vector( 0, 0, m_standing ? 60 : 32 ); }
	virtual int GetSoundInterests() { return SOUND_WORLD | SOUND_COMBAT | SOUND_PLAYER | SOUND_DANGER; }
	virtual float GetHitgroupDamageMultiplier( int group, const CTakeDamageInfo &info );
	virtual bool FCanCheckAttacks() { return !HasCondition( COND_ENEMY_TOO_FAR ); }
	virtual bool InnateWeaponLOSCondition( const Vector &, const Vector &, bool ) { return true; }	// RangeAttack1Conditions looks for itself
	virtual int RangeAttack1Conditions( float dot, float distance );
	virtual int MeleeAttack1Conditions( float dot, float distance ) { return distance <= 64 && dot >= 0.7f ? COND_CAN_MELEE_ATTACK1 : COND_NONE; }
	virtual void GatherConditions();
	virtual void PrescheduleThink();
	virtual int SelectSchedule();
	virtual int TranslateSchedule( int schedule );
	virtual void StartTask( const Task_t *task );
	virtual void RunTask( const Task_t *task );
	virtual void HandleAnimEvent( animevent_t *event );
	virtual void ResolveActivityToSequence( Activity activity, int &sequence, Activity &translated, Activity &weapon );
	virtual void PainSound( const CTakeDamageInfo &info );
	virtual void IdleSound();
	virtual void Event_Killed( const CTakeDamageInfo &info );
	virtual bool CanBecomeRagdoll() { return false; }
	virtual bool IsLightDamage( const CTakeDamageInfo &info ) { return info.GetDamage() > 0; }
	virtual bool IsHeavyDamage( const CTakeDamageInfo &info ) { return info.GetDamage() >= 20; }

private:
	enum { GUNS = 1, HEAD = 2 };							// bodygroups
	enum { DRAWN = 0, HOLSTERED = 1, NONE = 3, HEADLESS = 4 };
	enum { CLIP = 18 };
	enum { SHOOT_LEFT = 1, SHOOT_RIGHT, DRAW_, HOLSTER, FAST_LEFT, FAST_RIGHT, PUNCH = 11, SOUND_ = 1004 };
	enum Sentence { SAY_NONE = -1, SAY_GREN, SAY_ALERT, SAY_MONSTER, SAY_COVER, SAY_THROW, SAY_CHARGE, SAY_TAUNT };

	Vector GunPosition( int gun );
	Vector Aim( const Vector &from );
	bool NoFriendlyFire();
	bool Clear( const Vector &from, int gun );
	void Shoot( int gun );
	void ShootFast( int gun );
	bool CanRoll( const Vector &to );
	bool OkToSpeak();
	void JustSpoke();
	void Speak();
	void Play( const char *group );
	CGnBandit *Leader();
	void DropGun( int gun );

	bool m_standing, m_close, m_armed, m_firstEncounter;
	int m_drawn, m_firing, m_ammo, m_say, m_pitch;
	bool m_eluded;											// of the leader, for the whole squad
	float m_seen;
	float m_nextRoll;
	Vector m_rollStart;
};
LINK_ENTITY_TO_CLASS( monster_human_bandit, CGnBandit );

BEGIN_DATADESC( CGnBandit )
	DEFINE_FIELD( m_standing, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_close, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_armed, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_firstEncounter, FIELD_BOOLEAN ),
	DEFINE_KEYFIELD( m_drawn, FIELD_INTEGER, "StartDrawn" ),
	DEFINE_FIELD( m_firing, FIELD_INTEGER ),
	DEFINE_FIELD( m_ammo, FIELD_INTEGER ),
	DEFINE_FIELD( m_say, FIELD_INTEGER ),
	DEFINE_FIELD( m_pitch, FIELD_INTEGER ),
	DEFINE_FIELD( m_eluded, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_seen, FIELD_TIME ),
	DEFINE_FIELD( m_nextRoll, FIELD_TIME ),
	DEFINE_FIELD( m_rollStart, FIELD_POSITION_VECTOR ),
END_DATADESC()

enum
{
	SCHED_GNB_FAIL = LAST_SHARED_SCHEDULE,
	SCHED_GNB_COMBAT_FAIL,
	SCHED_GNB_VICTORY_DANCE,
	SCHED_GNB_ELOF_FAIL,
	SCHED_GNB_TAKECOVER_FAILED,
	SCHED_GNB_WAIT_IN_COVER,
	SCHED_GNB_SWEEP,
	SCHED_GNB_ESTABLISH_LINE_OF_FIRE,
	SCHED_GNB_FOUND_ENEMY,
	SCHED_GNB_COMBAT_FACE,
	SCHED_GNB_SIGNAL_SUPPRESS,
	SCHED_GNB_SUPPRESS,
	SCHED_GNB_TAKE_COVER,
	SCHED_GNB_TAKE_COVER_FROM_BEST_SOUND,
	SCHED_GNB_HIDE_RELOAD,
	SCHED_GNB_RELOAD,
	SCHED_GNB_RANGE_STAND,
	SCHED_GNB_RANGE_CROUCH,
	SCHED_GNB_DRAW,
	SCHED_GNB_DODGE_LEFT,
	SCHED_GNB_DODGE_RIGHT,
};
enum
{
	TASK_GNB_CHECK_FIRE = LAST_SHARED_TASK,
	TASK_GNB_SPEAK_SENTENCE,
	TASK_GNB_ROLL_LEFT,
	TASK_GNB_ROLL_RIGHT,
};
enum { COND_GNB_NOFIRE = LAST_SHARED_CONDITION };

//-----------------------------------------------------------------------------
void CGnBandit::Precache()
{
	PrecacheModel( "models/bandit.mdl" );
	PrecacheModel( "models/humanskull.mdl" );
	PrecacheModel( "models/hgibs.mdl" );
	for ( int i = 0; i < ARRAYSIZE( s_sounds ); i++ )
		PrecacheSound( s_sounds[i] );
	UTIL_PrecacheOther( "weapon_gausspistol" );
	BaseClass::Precache();
}

void CGnBandit::Spawn()
{
	const int body = m_nBody;
	Precache();
	SetModel( "models/bandit.mdl" );
	SetHullType( HULL_HUMAN );
	SetHullSizeNormal();
	SetSolid( SOLID_BBOX );
	AddSolidFlags( FSOLID_NOT_STANDABLE );
	SetMoveType( MOVETYPE_STEP );
	SetBloodColor( BLOOD_COLOR_RED );
	m_iHealth = GN_Skill( "sk_bandit_h" );
	m_flFieldOfView = 0.2f;
	m_NPCState = NPC_STATE_NONE;
	CapabilitiesAdd( bits_CAP_SQUAD | bits_CAP_DOORS_GROUP | bits_CAP_MOVE_GROUND | bits_CAP_INNATE_RANGE_ATTACK1 | bits_CAP_INNATE_MELEE_ATTACK1 );

	m_standing = m_armed = m_firstEncounter = true;
	m_close = m_eluded = false;
	m_firing = 0;
	m_say = SAY_NONE;
	m_pitch = random->RandomInt( 0, 1 ) ? 90 + random->RandomInt( 0, 7 ) : 90;
	m_ammo = CLIP;
	m_nextRoll = m_seen = gpGlobals->curtime;
	s_talkWait = 0;

	NPCInit();
	m_flDistTooFar = 4096;
	SetViewOffset( EyeOffset( ACT_IDLE ) );
	m_nBody = 0;
	SetBodygroup( HEAD, body == 0 ? random->RandomInt( 0, 2 ) : body - 1 );
	SetBodygroup( GUNS, m_drawn != 1 ? HOLSTERED : DRAWN );
	// The original picks one of two skins, but the model has only one, and in ours the second is the additive one.
	m_nSkin = 0;
}

float CGnBandit::MaxYawSpeed()								// SetYawSpeed
{
	switch ( GetActivity() )
	{
	case ACT_IDLE:
	case ACT_RUN:
		return 100;
	case ACT_WALK:
	case ACT_TURN_LEFT:
	case ACT_TURN_RIGHT:
		return 130;
	case ACT_RANGE_ATTACK1:
	case ACT_MELEE_ATTACK1:
		return 80;
	default:
		return 120;
	}
}

float CGnBandit::GetHitgroupDamageMultiplier( int group, const CTakeDamageInfo &info )	// CBaseMonster::TraceAttack
{
	switch ( group )
	{
	case HITGROUP_HEAD:
	case 11:												// CBaseBandit::TraceAttack
		return GN_Skill( "sk_monster_head" );
	case HITGROUP_CHEST:
		return GN_Skill( "sk_monster_chest" );
	case HITGROUP_STOMACH:
		return GN_Skill( "sk_monster_stomach" );
	case HITGROUP_LEFTARM:
	case HITGROUP_RIGHTARM:
		return GN_Skill( "sk_monster_arm" );
	case HITGROUP_LEFTLEG:
	case HITGROUP_RIGHTLEG:
		return GN_Skill( "sk_monster_leg" );
	default:
		return 1;
	}
}

// Which sequence shows an activity (SetActivity)
void CGnBandit::ResolveActivityToSequence( Activity activity, int &sequence, Activity &translated, Activity &weapon )
{
	const char *name = NULL;
	const bool limps = m_iHealth <= GN_Skill( "sk_bandit_limp_h" );
	switch ( activity )
	{
	case ACT_RANGE_ATTACK1:
		name = m_close ? ( m_standing ? "rapidfire" : "crouchrapidfire" ) : m_standing ? "shooting" : "crouchfire";
		break;
	case ACT_RELOAD:
		name = m_standing ? "reload" : "crouchreload";
		break;
	case ACT_IDLE:
		name = m_standing ? NULL : "crouch#idle";
		break;
	case ACT_WALK:
		name = limps ? "limpwalk" : NULL;
		break;
	case ACT_RUN:
		name = limps ? "limprun" : NULL;
		break;
	case ACT_CROUCH:
		name = "crouch#tocrouch";
		break;
	}
	sequence = name ? LookupSequence( name ) : ACT_INVALID;
	translated = activity;
	weapon = ACT_INVALID;
	if ( sequence == ACT_INVALID )
		BaseClass::ResolveActivityToSequence( activity, sequence, translated, weapon );
}

//-----------------------------------------------------------------------------
// Aiming
//-----------------------------------------------------------------------------
Vector CGnBandit::GunPosition( int gun )					// sic: not where the guns are drawn
{
	Vector right;
	GetVectors( NULL, &right, NULL );
	return GetAbsOrigin() + Vector( 0, 0, 54 ) + right * ( gun ? -10 : 10 );
}

static Vector BodyOf( CBaseEntity *enemy )					// CBaseMonster::BodyTarget; that of the player goes a little about
{
	if ( enemy->IsPlayer() )								// CBasePlayer::BodyTarget: Center() + view_ofs * RANDOM_FLOAT( 0.5, 1.1 )
	{
		const bool ducked = ( enemy->GetFlags() & FL_DUCKING ) != 0;
		const float middle = ducked ? 18 : 36;
		return enemy->GetAbsOrigin() + Vector( 0, 0, middle + ( enemy->GetViewOffset().z - middle ) * random->RandomFloat( 0.5f, 1.1f ) );
	}
	return enemy->WorldSpaceCenter() * 0.75f + enemy->EyePosition() * 0.25f;
}

Vector CGnBandit::Aim( const Vector &from )					// ShootAtEnemy
{
	Vector dir;
	CBaseEntity *enemy = GetEnemy();
	if ( !enemy )
	{
		GetVectors( &dir, NULL, NULL );
		return dir;
	}
	dir = BodyOf( enemy ) - enemy->GetAbsOrigin() + GetEnemyLKP() - from;
	VectorNormalize( dir );
	return dir;
}

bool CGnBandit::NoFriendlyFire()							// CSquadMonster::NoFriendlyFire
{
	if ( !GetEnemy() )
		return false;
	Vector way = GetEnemy()->WorldSpaceCenter() - WorldSpaceCenter(), forward, right;
	QAngle angles;
	VectorAngles( way, angles );
	AngleVectors( angles, &forward, &right, NULL );
	CAI_BaseNPC **npcs = g_AI_Manager.AccessAIs();
	for ( int i = 0; i < g_AI_Manager.NumAIs(); i++ )
	{
		if ( npcs[i] == this || !npcs[i]->IsAlive() || npcs[i]->Classify() != Classify() )
			continue;
		const Vector to = npcs[i]->GetAbsOrigin() - GetAbsOrigin();
		if ( DotProduct( to, forward ) > 0 && fabs( DotProduct( to, right ) ) < 32 )
			return false;
	}
	return true;
}

bool CGnBandit::Clear( const Vector &from, int gun )
{
	trace_t tr;
	UTIL_TraceLine( from, BodyOf( GetEnemy() ), MASK_SHOT & ~CONTENTS_WINDOW, this, COLLISION_GROUP_NONE, &tr );
	return tr.fraction == 1 || tr.m_pEnt == GetEnemy();
}

int CGnBandit::RangeAttack1Conditions( float dot, float distance )	// CheckRangeAttack1
{
	if ( !GetEnemy() || HasCondition( COND_NO_PRIMARY_AMMO ) || distance >= 4096 || dot <= 0.1f || !NoFriendlyFire() )
		return COND_NONE;
	const Vector lower( 0, 0, 20 );
	if ( distance > 512 || !m_standing )
	{
		const bool first = Clear( GunPosition( 0 ) - lower, 0 );
		if ( first )
			m_firing = 1;
		if ( Clear( GunPosition( 1 ) - lower, 1 ) )
		{
			m_firing = 2;
			if ( first )
			{
				m_standing = false;
				return COND_CAN_RANGE_ATTACK1;
			}
		}
	}
	m_standing = true;
	const bool first = Clear( GunPosition( 0 ), 0 );
	if ( first )
		m_firing = 1;
	const bool second = Clear( GunPosition( 1 ), 1 );
	if ( second )
		m_firing = 1;										// sic
	if ( !first )
		return COND_NONE;
	// close up, the two guns fire fast
	m_close = second && distance <= 512 && random->RandomInt( 0, 99 ) >= 10;
	return COND_CAN_RANGE_ATTACK1;
}

void CGnBandit::Shoot( int gun )							// ShootGauss, FireGauss
{
	if ( !GetEnemy() )
		return;
	Vector from, right, up;
	QAngle angles;
	GetAttachment( gun + 1, from, angles );
	GetVectors( NULL, &right, &up );
	const Vector dir = GN_Spread( Aim( from ), right, up, 0.06976f );	// VECTOR_CONE_8DEGREES
	trace_t tr;
	UTIL_TraceLine( from, from + dir * 8192, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
	m_ammo--;
	GN_Sound( this, CHAN_WEAPON, "weapons/gauss_fire1.wav" );
	if ( tr.allsolid || !tr.m_pEnt )
		return;
	GN_ShowSingleShot( this, gun + 1, tr );
	if ( tr.m_pEnt->m_takedamage == DAMAGE_NO )
		return;
	CTakeDamageInfo info( this, this, GN_Skill( "sk_bandit_bolt_d" ), DMG_BULLET );
	CalculateBulletDamageForce( &info, 0, dir, tr.endpos );
	ClearMultiDamage();
	tr.m_pEnt->DispatchTraceAttack( info, dir, &tr );
	ApplyMultiDamage();
	if ( tr.m_pEnt->IsPlayer() )
		GN_Sound( tr.m_pEnt, CHAN_VOICE, "weapons/gauss_fire3.wav", 0.25f, 0.8f, 120 );
}

void CGnBandit::ShootFast( int gun )						// ShootFastShot
{
	if ( !GetEnemy() )
		return;
	Vector from;
	QAngle angles;
	GetAttachment( gun + 1, from, angles );
	const Vector dir = Aim( from );
	GN_FastShot( this, from, QAngle( dir.x, dir.y, dir.z ), GN_Skill( "sk_bandit_fast_d" ) );	// sic: the direction, not the angles
	GN_Sound( this, CHAN_WEAPON, "weapons/gauss_fire1.wav" );
	m_ammo--;
}

void CGnBandit::HandleAnimEvent( animevent_t *event )
{
	switch ( event->event )
	{
	case SHOOT_LEFT:
	case SHOOT_RIGHT:
		Shoot( event->event - SHOOT_LEFT );
		break;
	case FAST_LEFT:
	case FAST_RIGHT:
		ShootFast( event->event - FAST_LEFT );
		break;
	case DRAW_:
		m_drawn = 1;
		SetBodygroup( GUNS, DRAWN );
		break;
	case HOLSTER:
		m_drawn = 2;
		SetBodygroup( GUNS, HOLSTERED );
		break;
	case PUNCH:
		{
			CBaseEntity *hurt = CheckTraceHullAttack( 128, Vector( -16, -16, -16 ), Vector( 16, 16, 16 ), GN_Skill( "sk_bandit_melee_d" ), DMG_SLASH );
			if ( !hurt )
				break;
			Vector forward, up;
			GetVectors( &forward, NULL, &up );
			hurt->ViewPunch( vec3_angle );
			CBasePlayer *player = ToBasePlayer( hurt );
			if ( player )
			{
				player->m_Local.m_vecPunchAngle.SetZ( random->RandomInt( -15, 14 ) );
				player->m_Local.m_vecPunchAngle.SetX( random->RandomInt( -15, 14 ) );
				GN_Sound( player, CHAN_VOICE, "debris/bustflesh2.wav", 0.5f, 0.8f, 50 );
			}
			hurt->SetAbsVelocity( hurt->GetAbsVelocity() - forward * 30 + up * 30 );
		}
		break;
	case SOUND_:
		if ( event->options[0] )
			GN_Sound( this, CHAN_BODY, event->options );
		break;
	default:
		BaseClass::HandleAnimEvent( event );
	}
}

//-----------------------------------------------------------------------------
// Voice
//-----------------------------------------------------------------------------
bool CGnBandit::OkToSpeak() { return gpGlobals->curtime > s_talkWait && m_pSquad && m_pSquad->NumMembers() > 1; }

void CGnBandit::JustSpoke()
{
	s_talkWait = gpGlobals->curtime + random->RandomFloat( 2, 3.5f );
	m_say = SAY_NONE;
}

void CGnBandit::Play( const char *group ) { SENTENCEG_PlayRndSz( edict(), group, 0.25f, SNDLVL_NORM, 0, m_pitch ); }

void CGnBandit::Speak()										// SpeakSentence
{
	static const char *const groups[] = { "HG_GREN", "HG_ALERT", "HG_MONST", "HG_COVER", "HG_THROW", "HG_CHARGE", "HG_TAUNT" };
	if ( m_say == SAY_NONE || !OkToSpeak() )
		return;
	Play( groups[m_say] );
	JustSpoke();
}

void CGnBandit::IdleSound()
{
	if ( !OkToSpeak() || !( s_question || random->RandomInt( 0, 1 ) ) )
		return;
	if ( s_question )
	{
		Play( s_question == 1 ? "HG_CLEAR" : "HG_ANSWER" );
		s_question = 0;
	}
	else
	{
		static const char *const groups[] = { "HG_CHECK", "HG_QUEST", "HG_IDLE" };
		const int which = random->RandomInt( 0, 2 );
		Play( groups[which] );
		s_question = which < 2 ? which + 1 : 0;
	}
	JustSpoke();
}

void CGnBandit::PainSound( const CTakeDamageInfo & ) { GN_Sound( this, CHAN_VOICE, s_sounds[random->RandomInt( 0, 2 )], 1, 0.8f, m_pitch ); }

//-----------------------------------------------------------------------------
// Deciding
//-----------------------------------------------------------------------------
CGnBandit *CGnBandit::Leader()								// MySquadLeader
{
	CGnBandit *leader = m_pSquad ? dynamic_cast<CGnBandit *>( m_pSquad->GetLeader() ) : NULL;
	return leader ? leader : this;
}

void CGnBandit::GatherConditions()
{
	if ( m_ammo <= 0 )										// CheckAmmo
		SetCondition( COND_NO_PRIMARY_AMMO );
	else
		ClearCondition( COND_NO_PRIMARY_AMMO );
	BaseClass::GatherConditions();
}

void CGnBandit::PrescheduleThink()
{
	BaseClass::PrescheduleThink();
	SetPlaybackRate( GetActivity() == ACT_ROLL_LEFT || GetActivity() == ACT_ROLL_RIGHT ? 1.5f : 1 );		// RunAI
	if ( m_pSquad && GetEnemy() )
	{
		if ( HasCondition( COND_SEE_ENEMY ) )
			Leader()->m_seen = gpGlobals->curtime;			// update the squad's last enemy sighting time.
		else if ( gpGlobals->curtime - Leader()->m_seen > 5 )
			Leader()->m_eluded = true;						// been a while since we've seen the enemy
	}
}

bool CGnBandit::CanRoll( const Vector &to )
{
	return GetMoveProbe()->MoveLimit( NAV_GROUND, GetAbsOrigin(), to, MASK_NPCSOLID, GetEnemy() );
}

int CGnBandit::SelectSchedule()								// GetSchedule
{
	if ( m_drawn == 1 && GetBodygroup( GUNS ) == HOLSTERED )
		SetBodygroup( GUNS, DRAWN );
	if ( ( m_NPCState == NPC_STATE_COMBAT || m_NPCState == NPC_STATE_ALERT ) && m_drawn == 2 )
		return SCHED_GNB_DRAW;
	m_say = SAY_NONE;

	// grunts place HIGH priority on running away from danger sounds.
	if ( HasCondition( COND_HEAR_DANGER ) )
	{
		m_say = SAY_GREN;
		Speak();
		return SCHED_TAKE_COVER_FROM_BEST_SOUND;
	}
	if ( !HasCondition( COND_SEE_ENEMY ) && ( HasCondition( COND_HEAR_PLAYER ) || HasCondition( COND_HEAR_COMBAT ) ) )
	{
		CSound *sound = GetBestSound();
		if ( sound )
			GetMotor()->SetIdealYawToTarget( sound->GetSoundReactOrigin() );
	}
	if ( m_NPCState != NPC_STATE_COMBAT || HasCondition( COND_ENEMY_DEAD ) || !GetEnemy() )
		return BaseClass::SelectSchedule();

	const bool squad = m_pSquad && m_pSquad->NumMembers() > 1;
	if ( HasCondition( COND_NEW_ENEMY ) )
	{
		if ( squad )
		{
			Leader()->m_eluded = false;
			if ( Leader() != this )
				return SCHED_TAKE_COVER_FROM_ENEMY;
			m_say = GetEnemy()->IsPlayer() ? SAY_ALERT : SAY_MONSTER;
			Speak();
			return HasCondition( COND_CAN_RANGE_ATTACK1 ) ? SCHED_GNB_SUPPRESS : SCHED_GNB_ESTABLISH_LINE_OF_FIRE;
		}
	}
	else if ( HasCondition( COND_NO_PRIMARY_AMMO ) )
		return SCHED_GNB_HIDE_RELOAD;
	else if ( HasCondition( COND_LIGHT_DAMAGE ) )
	{
		// flinch the first time, then think about cover
		if ( !HasMemory( bits_MEMORY_FLINCHED ) )
		{
			Remember( bits_MEMORY_FLINCHED );
			return SCHED_SMALL_FLINCH;
		}
		if ( random->RandomInt( 0, 99 ) < 50 && OkToSpeak() )
		{
			JustSpoke();									// sic: clears the sentence it just cued
			return SCHED_TAKE_COVER_FROM_ENEMY;
		}
	}
	else if ( HasCondition( COND_CAN_MELEE_ATTACK1 ) )
		return SCHED_MELEE_ATTACK1;
	else if ( HasCondition( COND_CAN_RANGE_ATTACK1 ) )
	{
		// if the enemy has eluded the squad and a squad member has just located the enemy and the enemy does not see the squad
		// member, waste a little time and give the player a chance to turn.
		if ( squad && Leader()->m_eluded && !HasCondition( COND_ENEMY_FACING_ME ) )
		{
			Leader()->m_eluded = false;
			return SCHED_GNB_FOUND_ENEMY;
		}
		Vector forward, right;
		GetVectors( &forward, &right, NULL );
		const Vector enemy = GetEnemy()->GetAbsOrigin(), here = GetAbsOrigin();
		const Vector rightside = here + right * 40, leftside = here - right * 40;
		// roll out from behind cover, toward the side a gun is on
		if ( HasCondition( COND_ENEMY_OCCLUDED ) && m_firing && random->RandomInt( 0, 99 ) < 50 )
		{
			Vector way = here - enemy;
			VectorNormalize( way );
			if ( DotProduct( way, forward ) <= -0.9f )
			{
				if ( m_firing == 1 && CanRoll( rightside ) )
					return SCHED_GNB_DODGE_RIGHT;
				if ( m_firing == 2 && CanRoll( leftside ) )
					return SCHED_GNB_DODGE_LEFT;
			}
		}
		// roll out of the enemy's aim
		if ( m_nextRoll < gpGlobals->curtime && m_firing && HasCondition( COND_ENEMY_FACING_ME ) )
		{
			Vector way = rightside - enemy;
			VectorNormalize( way );
			const float dotright = DotProduct( way, forward );
			way = leftside - enemy;
			VectorNormalize( way );
			const float dotleft = DotProduct( way, forward );
			m_nextRoll = gpGlobals->curtime + random->RandomInt( 6, 18 );
			if ( dotright <= -0.98f && dotright < dotleft && CanRoll( rightside ) )
				return SCHED_GNB_DODGE_RIGHT;
			if ( dotleft <= -0.98f && dotleft < dotright && CanRoll( leftside ) )
				return SCHED_GNB_DODGE_LEFT;
			m_nextRoll = gpGlobals->curtime + 1;
		}
		return OccupyStrategySlotRange( SQUAD_SLOT_ATTACK1, SQUAD_SLOT_ATTACK2 ) ? SCHED_RANGE_ATTACK1 : SCHED_TAKE_COVER_FROM_ENEMY;
	}
	else if ( HasCondition( COND_ENEMY_OCCLUDED ) )
	{
		const bool speak = OkToSpeak() && random->RandomInt( 0, 99 ) < 50;
		if ( OccupyStrategySlotRange( SQUAD_SLOT_ATTACK1, SQUAD_SLOT_ATTACK2 ) )
		{
			if ( speak )
				m_say = SAY_CHARGE;
			return SCHED_GNB_ESTABLISH_LINE_OF_FIRE;
		}
		if ( speak )
		{
			m_say = SAY_TAUNT;
			Speak();
		}
		return SCHED_STANDOFF;
	}
	if ( HasCondition( COND_SEE_ENEMY ) && !HasCondition( COND_CAN_RANGE_ATTACK1 ) )
		return SCHED_GNB_ESTABLISH_LINE_OF_FIRE;
	return BaseClass::SelectSchedule();
}

int CGnBandit::TranslateSchedule( int schedule )			// GetScheduleOfType
{
	switch ( schedule )
	{
	case SCHED_TAKE_COVER_FROM_ENEMY:
	case SCHED_GNB_ELOF_FAIL:
		return SCHED_GNB_TAKE_COVER;
	case SCHED_TAKE_COVER_FROM_BEST_SOUND:
		return SCHED_GNB_TAKE_COVER_FROM_BEST_SOUND;
	case SCHED_GNB_TAKECOVER_FAILED:
		if ( HasCondition( COND_CAN_RANGE_ATTACK1 ) && !HasCondition( COND_ENEMY_OCCLUDED ) && OccupyStrategySlotRange( SQUAD_SLOT_ATTACK1, SQUAD_SLOT_ATTACK2 ) )
			return TranslateSchedule( SCHED_RANGE_ATTACK1 );
		return TranslateSchedule( SCHED_FAIL );
	case SCHED_RANGE_ATTACK1:
		return m_standing ? SCHED_GNB_RANGE_STAND : SCHED_GNB_RANGE_CROUCH;
	case SCHED_COMBAT_FACE:
		return SCHED_GNB_COMBAT_FACE;
	case SCHED_RELOAD:
		return SCHED_GNB_RELOAD;
	case SCHED_VICTORY_DANCE:
		return Leader() != this ? SCHED_GNB_FAIL : SCHED_GNB_VICTORY_DANCE;
	case SCHED_GNB_SUPPRESS:
		if ( GetEnemy() && GetEnemy()->IsPlayer() && m_firstEncounter )
		{
			m_firstEncounter = false;						// after first encounter, leader won't issue handsigns anymore
			return SCHED_GNB_SIGNAL_SUPPRESS;
		}
		return schedule;
	case SCHED_FAIL:
		return GetEnemy() ? SCHED_GNB_COMBAT_FAIL : SCHED_GNB_FAIL;
	}
	return BaseClass::TranslateSchedule( schedule );
}

void CGnBandit::StartTask( const Task_t *task )
{
	switch ( task->iTask )
	{
	case TASK_GNB_CHECK_FIRE:
		if ( !NoFriendlyFire() )
			SetCondition( COND_GNB_NOFIRE );
		TaskComplete();
		break;
	case TASK_GNB_SPEAK_SENTENCE:
		Speak();
		TaskComplete();
		break;
	case TASK_GNB_ROLL_LEFT:
	case TASK_GNB_ROLL_RIGHT:
		{
			Vector right;
			GetVectors( NULL, &right, NULL );
			const bool left = task->iTask == TASK_GNB_ROLL_LEFT;
			m_rollStart = GetAbsOrigin();
			if ( CanRoll( m_rollStart + right * ( left ? -40 : 40 ) ) )
				ResetIdealActivity( left ? ACT_ROLL_LEFT : ACT_ROLL_RIGHT );
			else
				TaskFail( FAIL_NO_ROUTE );
		}
		break;
	default:
		BaseClass::StartTask( task );
	}
}

void CGnBandit::RunTask( const Task_t *task )
{
	switch ( task->iTask )
	{
	case TASK_GNB_ROLL_LEFT:
	case TASK_GNB_ROLL_RIGHT:
		AutoMovement();										// sideways, as fast as the sequence itself moves
		if ( ( GetAbsOrigin() - m_rollStart ).Length2D() > 39 || IsActivityFinished() )
		{
			m_standing = false;								// Crouch
			SetViewOffset( EyeOffset( ACT_CROUCH ) );
			TaskComplete();
		}
		break;
	case TASK_RELOAD:
		if ( IsSequenceFinished() )							// on the run too, where the end of a step counts
		{
			m_ammo = CLIP;
			ClearCondition( COND_NO_PRIMARY_AMMO );
			TaskComplete();
		}
		break;
	default:
		BaseClass::RunTask( task );
	}
}

//-----------------------------------------------------------------------------
void CGnBandit::DropGun( int gun )
{
	CBaseEntity *weapon = CreateNoSpawn( "weapon_gausspistol", GunPosition( gun ), vec3_angle, NULL );
	if ( !weapon )
		return;
	DispatchSpawn( weapon );
	weapon->SetAbsVelocity( Vector( random->RandomFloat( -48, 48 ), random->RandomFloat( -48, 48 ), random->RandomFloat( 100, 200 ) ) );
	weapon->SetLocalAngularVelocity( QAngle( 0, random->RandomFloat( 200, 400 ), 0 ) );
}

void CGnBandit::Event_Killed( const CTakeDamageInfo &info )
{
	if ( m_armed )
	{
		m_armed = false;
		SetBodygroup( GUNS, NONE );
		DropGun( 0 );
		DropGun( 1 );
	}
	if ( ( LastHitGroup() == HITGROUP_HEAD || LastHitGroup() == 11 ) && info.GetDamageType() & DMG_BULLET )	// GetDeathActivity: a head shot takes the head off
	{
		SetBodygroup( HEAD, HEADLESS );
		static const char *const gibs[] = { "models/humanskull.mdl", "models/hgibs.mdl" };
		for ( int i = 0; i < ARRAYSIZE( gibs ); i++ )
		{
			CGib *gib = CREATE_ENTITY( CGib, "gib" );
			gib->Spawn( gibs[i] );
			gib->m_nBody = i ? 8 : 0;
			gib->SetBloodColor( BLOOD_COLOR_RED );
			gib->SetAbsOrigin( EyePosition() + RandomVector( -4, 4 ) );
			gib->SetAbsVelocity( Vector( random->RandomFloat( -100, 100 ), random->RandomFloat( -100, 100 ), random->RandomFloat( 200, 300 ) ) );
			gib->SetLocalAngularVelocity( QAngle( random->RandomFloat( 100, 200 ), random->RandomFloat( 100, 300 ), 0 ) );
		}
	}
	BaseClass::Event_Killed( info );
}

//-----------------------------------------------------------------------------
AI_BEGIN_CUSTOM_NPC( monster_human_bandit, CGnBandit )
	DECLARE_TASK( TASK_GNB_CHECK_FIRE )
	DECLARE_TASK( TASK_GNB_SPEAK_SENTENCE )
	DECLARE_TASK( TASK_GNB_ROLL_LEFT )
	DECLARE_TASK( TASK_GNB_ROLL_RIGHT )
	DECLARE_CONDITION( COND_GNB_NOFIRE )

	// These two only stand for others, see TranslateSchedule
	DEFINE_SCHEDULE( SCHED_GNB_ELOF_FAIL, "	Tasks TASK_WAIT 1 Interrupts" )
	DEFINE_SCHEDULE( SCHED_GNB_TAKECOVER_FAILED, "	Tasks TASK_WAIT 1 Interrupts" )

	DEFINE_SCHEDULE( SCHED_GNB_FAIL,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"		TASK_WAIT						2"
		"		TASK_WAIT_PVS					0"
		"	Interrupts"
		"		COND_CAN_RANGE_ATTACK1"
		"		COND_CAN_MELEE_ATTACK1" )
	DEFINE_SCHEDULE( SCHED_GNB_COMBAT_FAIL,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"		TASK_WAIT_FACE_ENEMY			2"
		"		TASK_WAIT_PVS					0"
		"	Interrupts"
		"		COND_CAN_RANGE_ATTACK1" )
	DEFINE_SCHEDULE( SCHED_GNB_VICTORY_DANCE,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_FACE_ENEMY					0"
		"		TASK_WAIT						1.5"
		"		TASK_GET_PATH_TO_ENEMY_CORPSE	0"
		"		TASK_WALK_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"		TASK_FACE_ENEMY					0"
		"		TASK_PLAY_SEQUENCE				ACTIVITY:ACT_VICTORY_DANCE"
		"	Interrupts"
		"		COND_NEW_ENEMY"
		"		COND_LIGHT_DAMAGE"
		"		COND_HEAVY_DAMAGE" )
	DEFINE_SCHEDULE( SCHED_GNB_WAIT_IN_COVER,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"		TASK_WAIT_FACE_ENEMY			1"
		"	Interrupts"
		"		COND_NEW_ENEMY"
		"		COND_HEAR_DANGER"
		"		COND_CAN_RANGE_ATTACK1"
		"		COND_CAN_MELEE_ATTACK1" )
	DEFINE_SCHEDULE( SCHED_GNB_SWEEP,
		"	Tasks"
		"		TASK_TURN_LEFT					179"
		"		TASK_WAIT						1"
		"		TASK_TURN_LEFT					179"
		"		TASK_WAIT						1"
		"	Interrupts"
		"		COND_NEW_ENEMY"
		"		COND_LIGHT_DAMAGE"
		"		COND_HEAVY_DAMAGE"
		"		COND_CAN_RANGE_ATTACK1"
		"		COND_HEAR_WORLD"
		"		COND_HEAR_DANGER"
		"		COND_HEAR_PLAYER" )
	DEFINE_SCHEDULE( SCHED_GNB_ESTABLISH_LINE_OF_FIRE,
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_GNB_ELOF_FAIL"
		"		TASK_GET_PATH_TO_ENEMY			0"
		"		TASK_GNB_SPEAK_SENTENCE			0"
		"		TASK_RUN_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"	Interrupts"
		"		COND_NEW_ENEMY"
		"		COND_ENEMY_DEAD"
		"		COND_CAN_RANGE_ATTACK1"
		"		COND_CAN_MELEE_ATTACK1"
		"		COND_HEAR_DANGER" )
	DEFINE_SCHEDULE( SCHED_GNB_FOUND_ENEMY,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_FACE_ENEMY					0"
		"		TASK_WAIT_RANDOM				0.3"
		"	Interrupts"
		"		COND_HEAR_DANGER" )
	DEFINE_SCHEDULE( SCHED_GNB_COMBAT_FACE,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"		TASK_FACE_ENEMY					0"
		"		TASK_WAIT						1.5"
		"		TASK_SET_SCHEDULE				SCHEDULE:SCHED_GNB_SWEEP"
		"	Interrupts"
		"		COND_NEW_ENEMY"
		"		COND_ENEMY_DEAD"
		"		COND_CAN_RANGE_ATTACK1" )
#define GNB_FIVE_SHOTS \
		"		TASK_FACE_ENEMY					0" \
		"		TASK_GNB_CHECK_FIRE				0" \
		"		TASK_RANGE_ATTACK1				0" \
		"		TASK_FACE_ENEMY					0" \
		"		TASK_GNB_CHECK_FIRE				0" \
		"		TASK_RANGE_ATTACK1				0" \
		"		TASK_FACE_ENEMY					0" \
		"		TASK_GNB_CHECK_FIRE				0" \
		"		TASK_RANGE_ATTACK1				0" \
		"		TASK_FACE_ENEMY					0" \
		"		TASK_GNB_CHECK_FIRE				0" \
		"		TASK_RANGE_ATTACK1				0" \
		"		TASK_FACE_ENEMY					0" \
		"		TASK_GNB_CHECK_FIRE				0" \
		"		TASK_RANGE_ATTACK1				0" \
		"	Interrupts" \
		"		COND_ENEMY_DEAD" \
		"		COND_LIGHT_DAMAGE" \
		"		COND_HEAVY_DAMAGE" \
		"		COND_HEAR_DANGER" \
		"		COND_GNB_NOFIRE" \
		"		COND_NO_PRIMARY_AMMO"
	DEFINE_SCHEDULE( SCHED_GNB_SIGNAL_SUPPRESS,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_FACE_IDEAL					0"
		"		TASK_PLAY_SEQUENCE_FACE_ENEMY	ACTIVITY:ACT_COMBAT_IDLE"
		"		TASK_WAIT_RANDOM				0.2"
		GNB_FIVE_SHOTS )
	DEFINE_SCHEDULE( SCHED_GNB_SUPPRESS,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		GNB_FIVE_SHOTS )
	DEFINE_SCHEDULE( SCHED_GNB_TAKE_COVER,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_GNB_TAKECOVER_FAILED"
		"		TASK_WAIT						0.2"
		"		TASK_FIND_COVER_FROM_ENEMY		0"
		"		TASK_GNB_SPEAK_SENTENCE			0"
		"		TASK_RUN_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"		TASK_REMEMBER					MEMORY:INCOVER"
		"		TASK_SET_SCHEDULE				SCHEDULE:SCHED_GNB_WAIT_IN_COVER"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GNB_TAKE_COVER_FROM_BEST_SOUND,
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_COWER"
		"		TASK_STOP_MOVING				0"
		"		TASK_FIND_COVER_FROM_BEST_SOUND	0"
		"		TASK_RUN_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"		TASK_REMEMBER					MEMORY:INCOVER"
		"		TASK_TURN_LEFT					179"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GNB_HIDE_RELOAD,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_GNB_RELOAD"
		"		TASK_FIND_COVER_FROM_ENEMY		0"
		"		TASK_RUN_PATH					0"
		"		TASK_RELOAD						0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"		TASK_REMEMBER					MEMORY:INCOVER"
		"		TASK_FACE_ENEMY					0"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GNB_RELOAD,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_RELOAD						0"
		"		TASK_FACE_ENEMY					0"
		"	Interrupts" )
#define GNB_RANGE_INTERRUPTS \
		"		TASK_GNB_CHECK_FIRE				0" \
		"		TASK_RANGE_ATTACK1				0" \
		"		TASK_FACE_ENEMY					0" \
		"	Interrupts" \
		"		COND_NEW_ENEMY" \
		"		COND_ENEMY_DEAD" \
		"		COND_HEAVY_DAMAGE" \
		"		COND_ENEMY_OCCLUDED" \
		"		COND_NO_PRIMARY_AMMO" \
		"		COND_GNB_NOFIRE"
	DEFINE_SCHEDULE( SCHED_GNB_RANGE_STAND,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		GNB_RANGE_INTERRUPTS )
	DEFINE_SCHEDULE( SCHED_GNB_RANGE_CROUCH,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_PLAY_SEQUENCE_FACE_ENEMY	ACTIVITY:ACT_CROUCH"
		GNB_RANGE_INTERRUPTS )
	DEFINE_SCHEDULE( SCHED_GNB_DRAW,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_PLAY_SEQUENCE_FACE_ENEMY	ACTIVITY:ACT_ARM"
		"		TASK_FACE_ENEMY					0"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GNB_DODGE_LEFT,
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_RANGE_ATTACK1"
		"		TASK_STOP_MOVING				0"
		"		TASK_GNB_ROLL_LEFT				0"
		"		TASK_FACE_ENEMY					0"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GNB_DODGE_RIGHT,
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_RANGE_ATTACK1"
		"		TASK_STOP_MOVING				0"
		"		TASK_GNB_ROLL_RIGHT				0"
		"		TASK_FACE_ENEMY					0"
		"	Interrupts" )
AI_END_CUSTOM_NPC()
