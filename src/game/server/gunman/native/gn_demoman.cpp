// monster_human_demoman: CDemoman, demoman.cpp of the original. A bandit with a shotgun and a rocket launcher, who throws grenades and
// drops mines.
#include "cbase.h"
#include "ai_hull.h"
#include "ai_motor.h"
#include "ammodef.h"
#include "gamerules.h"
#include "npcevent.h"
#include "player.h"
#include "gn_level.h"
#include "gn_bandit.h"
#include "gn_explosive.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

class CGnDemoman : public CGnBandit
{
	DECLARE_CLASS( CGnDemoman, CGnBandit );
	DECLARE_DATADESC();
	DEFINE_CUSTOM_AI;
public:
	virtual void Precache();
	virtual void Spawn();
	virtual int Species() { return 1; }
	virtual float MaxYawSpeed();
	virtual Vector EyeOffset( Activity ) { return Vector( 0, 0, 68 ); }
	virtual bool FVisible( CBaseEntity *entity, int mask, CBaseEntity **blocker );
	virtual int RangeAttack1Conditions( float dot, float distance );
	virtual int RangeAttack2Conditions( float dot, float distance );
	virtual int TranslateSchedule( int schedule );
	virtual void StartTask( const Task_t *task );
	virtual void RunTask( const Task_t *task );
	virtual void HandleAnimEvent( animevent_t *event );
	virtual void ResolveActivityToSequence( Activity activity, int &sequence, Activity &translated, Activity &weapon );
	virtual void PainSound( const CTakeDamageInfo & )
	{
		GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "demoman/demo_flinch%d.wav", random->RandomInt( 1, 3 ) ), 1, 0.8f, m_pitch );
	}
	virtual void Event_Killed( const CTakeDamageInfo &info )
	{
		if ( m_hasAmmo && random->RandomInt( 0, 99 ) < 30 )		// CDemoman::Killed: sometimes a rocket is left
		{
			Vector at;
			QAngle angles;
			GetAttachment( 1, at, angles );
			CBaseEntity *ammo = CreateNoSpawn( "ammo_dmlsingle", at, angles, NULL );
			if ( ammo )
			{
				DispatchSpawn( ammo );
				ammo->SetAbsVelocity( Vector( random->RandomFloat( -100, 100 ), random->RandomFloat( -100, 100 ), random->RandomFloat( 200, 300 ) ) );
				ammo->SetLocalAngularVelocity( QAngle( 0, random->RandomFloat( 200, 400 ), 0 ) );
			}
		}
		m_hasAmmo = false;
		ThrowsHead( info, FACE, 3 );
		CGnMonster::Event_Killed( info );
	}

private:
	enum { FACE = 1, LAUNCHER = 2 };							// bodygroups
	enum { ROCKET = 1, THROW, MINE, KICK, SHOTGUN = 6, DROP_LAUNCHER = 11 };
	virtual bool HasGrenades() { return true; }
	Vector Shoulder()											// GetGunPosition
	{
		Vector right, up;
		GetVectors( NULL, &right, &up );
		return GetAbsOrigin() + right * 10 + up * 40;
	}
	void Shotgun();
	void Kick();
	bool Muzzle( Vector &at )
	{
		QAngle angles;
		GetAttachment( 1, at, angles );
		return !( UTIL_PointContents( at ) & ( MASK_SOLID | MASK_WATER ) );
	}

	bool m_throw, m_rocket;
	float m_nextGrenade, m_nextRocket;
	bool m_hasAmmo;
	Vector m_toss;
};
LINK_ENTITY_TO_CLASS( monster_human_demoman, CGnDemoman );
BEGIN_DATADESC( CGnDemoman )
	DEFINE_FIELD( m_throw, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_rocket, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_nextGrenade, FIELD_TIME ),
	DEFINE_FIELD( m_nextRocket, FIELD_TIME ),
	DEFINE_FIELD( m_hasAmmo, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_toss, FIELD_VECTOR ),
END_DATADESC()

enum
{
	SCHED_GND_ROCKET = SCHED_GNB_DODGE_RIGHT + 1,
	SCHED_GND_SHOTGUN,
	SCHED_GND_THROW,
	SCHED_GND_GRENADE_COVER,
	SCHED_GND_TOSS_COVER,
};
enum { TASK_GND_FACE_TOSS_DIR = TASK_GNB_ROLL_RIGHT + 1 };

void CGnDemoman::Precache()
{
	static const char *const sounds[] = { "demoman/demo_flinch1.wav", "demoman/demo_flinch2.wav", "demoman/demo_flinch3.wav", "demoman/demo_kick.wav",
		"demoman/demo_diebackwards.wav", "demoman/demo_dieforwards.wav", "demoman/demo_dieheadshot.wav", "demoman/demo_diesimple.wav",
		"demoman/demo_dieviolent.wav", "demoman/demo_dropmine.wav", "demoman/demo_launchrocket.wav", "demoman/demo_run_footstep1.wav",
		"demoman/demo_run_footstep2.wav", "demoman/demo_throwgrenade.wav", "demoman/demo_victorydance.wav", "demoman/demo_walk_footstep1.wav",
		"demoman/demo_walk_footstep2.wav", "demoman/demo_idlelong.wav", "weapons/sbarrel1.wav", "debris/bustflesh1.wav" };
	for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
		PrecacheSound( sounds[i] );
	PrecacheModel( "models/demolitionman.mdl" );
	UTIL_PrecacheOther( "demoman_rocket" );
	UTIL_PrecacheOther( "demoman_mine" );
	UTIL_PrecacheOther( "gn_grenade" );
	UTIL_PrecacheOther( "ammo_dmlsingle" );
	BaseClass::Precache();
}

void CGnDemoman::Spawn()
{
	Precache();
	Prepare( "models/demolitionman.mdl", HULL_HUMAN );
	m_iHealth = GN_Skill( "sk_demoman_h" );
	const int skill = g_pGameRules->GetSkillLevel();
	m_clip = skill == SKILL_HARD ? 6 : skill == SKILL_MEDIUM ? 4 : 3;
	CapabilitiesAdd( bits_CAP_INNATE_RANGE_ATTACK2 );
	SpawnBandit();
	m_armed = false;											// has no pistols to drop
	m_drawn = 0;
	m_throw = m_rocket = false;
	m_hasAmmo = true;
	m_nextRocket = gpGlobals->curtime;
	m_nextGrenade = gpGlobals->curtime + 1;
	m_nSkin = random->RandomInt( 0, 99 ) < 70 ? 0 : 1;
	m_nBody = 0;
	if ( !m_nSkin )
		SetBodygroup( FACE, random->RandomInt( 0, 2 ) );
}

float CGnDemoman::MaxYawSpeed()									// SetYawSpeed
{
	switch ( GetActivity() )
	{
	case ACT_WALK:
	case ACT_TURN_LEFT:
	case ACT_TURN_RIGHT:
		return 130;
	case ACT_RANGE_ATTACK1:
	case ACT_RANGE_ATTACK2:
	case ACT_MELEE_ATTACK1:
	case ACT_MELEE_ATTACK2:
		return 80;
	default:
		return 100;
	}
}

// He looks from his gun
bool CGnDemoman::FVisible( CBaseEntity *entity, int mask, CBaseEntity **blocker )
{
	if ( entity->GetFlags() & FL_NOTARGET )
		return false;
	trace_t tr;
	GN_SightLine( Shoulder(), entity->EyePosition(), MASK_SOLID_BRUSHONLY, this, &tr );
	if ( blocker )
		*blocker = tr.fraction == 1 ? NULL : tr.m_pEnt;
	return tr.fraction == 1;
}

void CGnDemoman::ResolveActivityToSequence( Activity activity, int &sequence, Activity &translated, Activity &weapon )	// SetActivity
{
	const char *name = NULL;
	if ( activity == ACT_RANGE_ATTACK1 )
		name = m_rocket ? "launchrocket" : "shootshotgun";
	else if ( activity == ACT_WALK && m_iHealth <= GN_Skill( "sk_demoman_limp_h" ) )
		name = "limpingwalk";
	else if ( activity == ACT_IDLE && m_NPCState == NPC_STATE_COMBAT )
		name = "idlecombat";
	sequence = name ? LookupSequence( name ) : ACT_INVALID;
	translated = activity;
	weapon = ACT_INVALID;
	if ( sequence == ACT_INVALID )
		CAI_BaseNPC::ResolveActivityToSequence( activity, sequence, translated, weapon );
}

//-----------------------------------------------------------------------------
int CGnDemoman::RangeAttack1Conditions( float dot, float distance )		// CheckRangeAttack1: the shotgun and the rocket launcher
{
	if ( !GetEnemy() || distance >= 4096 || distance <= 64 || dot <= 0.5f || !NoFriendlyFire() || HasCondition( COND_NO_PRIMARY_AMMO ) )
		return COND_NONE;
	if ( distance < 256 )
		m_nextRocket = gpGlobals->curtime + 5;
	return Clear( Shoulder(), 0 ) ? COND_CAN_RANGE_ATTACK1 : COND_NONE;
}

int CGnDemoman::RangeAttack2Conditions( float dot, float distance )		// CheckRangeAttack2: can a grenade get there?
{
	CBaseEntity *enemy = GetEnemy();
	if ( !enemy || distance > 1024 )
	{
		m_nextGrenade = gpGlobals->curtime + 1;
		return COND_NONE;
	}
	if ( gpGlobals->curtime < m_nextGrenade )					// assume things haven't changed too much since last time
		return m_throw ? COND_CAN_RANGE_ATTACK2 : COND_NONE;
	m_throw = false;
	if ( !( enemy->GetFlags() & FL_ONGROUND ) && enemy->GetWaterLevel() == 0 && GetEnemyLKP().z > WorldAlignMaxs().z + GetAbsOrigin().z )
		return COND_NONE;										// don't throw at anything that isn't on the ground!
	m_nextGrenade = gpGlobals->curtime + 1;
	const Vector target = random->RandomInt( 0, 1 ) ? enemy->GetAbsOrigin() : GetEnemyLKP();
	// The original asks about its squad here and then goes on all the same (sic)
	if ( ( target - GetAbsOrigin() ).Length2D() <= 256 )
		return COND_NONE;
	m_toss = random->RandomInt( 0, 10 ) > 7 ? VecCheckToss( this, Shoulder(), target, -1, 0.5f, false ) :
		VecCheckThrow( this, Shoulder(), target, GN_Skill( "sk_gren_speed" ), 0.5f );
	if ( m_toss == vec3_origin )
		return COND_NONE;
	m_throw = true;
	m_nextGrenade = gpGlobals->curtime + 0.3f;
	return COND_CAN_RANGE_ATTACK2;
}

int CGnDemoman::TranslateSchedule( int schedule )				// GetScheduleOfType
{
	switch ( schedule )
	{
	case SCHED_RANGE_ATTACK1:
		m_rocket = GetEnemy() && ( GetEnemy()->GetAbsOrigin() - GetAbsOrigin() ).Length() > 128 && m_nextRocket < gpGlobals->curtime;
		if ( m_rocket )
			m_nextRocket = gpGlobals->curtime + random->RandomInt( 5, 8 );
		return m_rocket ? SCHED_GND_ROCKET : SCHED_GND_SHOTGUN;
	case SCHED_RANGE_ATTACK2:
		return SCHED_GND_THROW;
	case SCHED_TAKE_COVER_FROM_ENEMY:
		if ( !m_pSquad || m_pSquad->NumMembers() < 2 )
			return random->RandomInt( 0, 99 ) < 75 ? SCHED_GND_GRENADE_COVER : SCHED_GNB_TAKE_COVER;
		if ( g_pGameRules->GetSkillLevel() == SKILL_HARD && HasCondition( COND_CAN_RANGE_ATTACK2 ) && OccupyStrategySlot( SQUAD_SLOT_SPECIAL_ATTACK ) )
		{
			if ( OkToSpeak() )
			{
				m_say = SAY_THROW;
				Speak();
			}
			return SCHED_GND_TOSS_COVER;
		}
		return SCHED_GNB_TAKE_COVER;
	}
	return BaseClass::TranslateSchedule( schedule );
}

void CGnDemoman::StartTask( const Task_t *task )
{
	if ( task->iTask == TASK_GND_FACE_TOSS_DIR )
		return;
	BaseClass::StartTask( task );
}

void CGnDemoman::RunTask( const Task_t *task )
{
	if ( task->iTask != TASK_GND_FACE_TOSS_DIR )
	{
		BaseClass::RunTask( task );
		return;
	}
	GetMotor()->SetIdealYawToTargetAndUpdate( GetAbsOrigin() + m_toss * 64, AI_KEEP_YAW_SPEED );
	if ( FacingIdeal() )
		TaskComplete();
}

//-----------------------------------------------------------------------------
void CGnDemoman::Shotgun()										// CBaseBandit::Shotgun
{
	GN_Sound( this, CHAN_WEAPON, "weapons/sbarrel1.wav" );
	if ( !GetEnemy() )
		return;
	const Vector from = Shoulder();
	const Vector dir = Aim( from );
	const float damage = GN_Skill( "sk_demoman_sg_d" );
	Vector muzzle;
	QAngle angles;
	GetAttachment( 1, muzzle, angles );
	GN_MonsterShotgun( this, 6, from, dir, damage, DMG_BULLET | ( damage > 16 ? DMG_ALWAYSGIB : DMG_NEVERGIB ), muzzle );
	VectorAngles( dir, angles );
	GN_SetBlending( this, -angles.x );
	m_ammo--;
}

void CGnDemoman::Kick()
{
	Vector forward, up;
	GetVectors( &forward, NULL, &up );
	const Vector from = GetAbsOrigin() + Vector( 0, 0, 36 );
	trace_t tr;
	UTIL_TraceHull( from, from + forward * 70, Vector( -16, -16, -18 ), Vector( 16, 16, 18 ), MASK_SHOT_HULL, this, COLLISION_GROUP_NONE, &tr );
	CBaseEntity *hurt = tr.m_pEnt;
	if ( !hurt || hurt->m_takedamage == DAMAGE_NO )
		return;
	hurt->SetAbsVelocity( hurt->GetAbsVelocity() + forward * 100 + up * 50 );
	const float damage = GN_Skill( "sk_human_kick_d" );
	hurt->TakeDamage( CTakeDamageInfo( this, this, damage, DMG_CLUB ) );
	if ( hurt->IsNPC() || hurt->IsPlayer() )
		Bleed( hurt, damage );
	CBasePlayer *player = ToBasePlayer( hurt );
	if ( !player )
		return;
	player->m_Local.m_vecPunchAngle.SetX( 15 );
	GN_Sound( player, CHAN_VOICE, "debris/bustflesh1.wav", 0.4f, 2, 120 );
}

void CGnDemoman::HandleAnimEvent( animevent_t *event )
{
	Vector at, forward;
	switch ( event->event )
	{
	case SHOTGUN:
		Shotgun();
		break;
	case ROCKET:
		if ( Muzzle( at ) )
			GN_ShootRocket( this, at );
		break;
	case THROW:
		GetVectors( &forward, NULL, NULL );
		GN_ThrowGrenade( this, GetAbsOrigin() + forward * 34 + Vector( 0, 0, 32 ), m_toss, 3.5f );
		m_throw = false;
		m_nextGrenade = gpGlobals->curtime + 6;
		break;
	case MINE:
		if ( Muzzle( at ) )
		{
			GN_Sound( this, CHAN_VOICE, "demoman/demo_dropmine.wav" );
			CBaseEntity::Create( "demoman_mine", at, vec3_angle, this );
		}
		break;
	case KICK:
		Kick();
		break;
	case DROP_LAUNCHER:
		SetBodygroup( LAUNCHER, 2 );
		break;
	default:
		CGnMonster::HandleAnimEvent( event );
	}
}

//-----------------------------------------------------------------------------
AI_BEGIN_CUSTOM_NPC( monster_human_demoman, CGnDemoman )
	DECLARE_TASK( TASK_GND_FACE_TOSS_DIR )

	// The original also looks for cover after the rocket, but never runs there
	DEFINE_SCHEDULE( SCHED_GND_ROCKET,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_GNB_CHECK_FIRE				0"
		"		TASK_RANGE_ATTACK1				0"
		"	Interrupts"
		"		COND_NEW_ENEMY"
		"		COND_HEAVY_DAMAGE"
		"		COND_ENEMY_OCCLUDED"
		"		COND_NO_PRIMARY_AMMO"
		"		COND_GNB_NOFIRE" )
	DEFINE_SCHEDULE( SCHED_GND_SHOTGUN,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_FACE_ENEMY					0"
		"		TASK_GNB_CHECK_FIRE				0"
		"		TASK_RANGE_ATTACK1				0"
		"	Interrupts"
		"		COND_NEW_ENEMY"
		"		COND_HEAVY_DAMAGE"
		"		COND_ENEMY_OCCLUDED"
		"		COND_NO_PRIMARY_AMMO"
		"		COND_GNB_NOFIRE" )
	DEFINE_SCHEDULE( SCHED_GND_THROW,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_GND_FACE_TOSS_DIR			0"
		"		TASK_PLAY_SEQUENCE				ACTIVITY:ACT_RANGE_ATTACK2"
		"		TASK_SET_SCHEDULE				SCHEDULE:SCHED_GNB_WAIT_IN_COVER"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GND_GRENADE_COVER,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_FIND_COVER_FROM_ENEMY		99"
		"		TASK_FIND_FAR_NODE_COVER_FROM_ENEMY	384"
		"		TASK_PLAY_SEQUENCE				ACTIVITY:ACT_SPECIAL_ATTACK1"
		"		TASK_CLEAR_MOVE_WAIT			0"
		"		TASK_RUN_PATH					0"
		"		TASK_WAIT_FOR_MOVEMENT			0"
		"		TASK_SET_SCHEDULE				SCHEDULE:SCHED_GNB_WAIT_IN_COVER"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GND_TOSS_COVER,
		"	Tasks"
		"		TASK_FACE_ENEMY					0"
		"		TASK_RANGE_ATTACK2				0"
		"		TASK_SET_SCHEDULE				SCHEDULE:SCHED_TAKE_COVER_FROM_ENEMY"
		"	Interrupts" )
AI_END_CUSTOM_NPC()
