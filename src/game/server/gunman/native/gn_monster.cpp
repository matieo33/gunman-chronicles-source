// What all monsters of the original have in common: monsters.cpp, monsterstate.cpp and combat.cpp, as far as Source does it otherwise
#include "cbase.h"
#include "ai_moveprobe.h"
#include "animation.h"
#include "gib.h"
#include "npcevent.h"
#include "player.h"
#include "soundent.h"
#include "ai_hull.h"
#include "te_effect_dispatch.h"
#include "gn_bandit.h"
#include "gn_monster.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

BEGIN_DATADESC( CGnMonster )
	DEFINE_KEYFIELD( m_trigger, FIELD_INTEGER, "gunman_trigger" ),
	DEFINE_KEYFIELD( m_prisoner, FIELD_BOOLEAN, "prisoner" ),		// SF_MONSTER_PRISONER, which is another flag in Source
	DEFINE_KEYFIELD( m_hitclip, FIELD_BOOLEAN, "hitclip" ),			// SF_MONSTER_HITMONSTERCLIP, likewise
	DEFINE_OUTPUT( m_onTrigger, "OnGunmanTrigger" ),
	DEFINE_FIELD( m_fades, FIELD_TIME ),
	DEFINE_FIELD( m_calm, FIELD_TIME ),
	DEFINE_FIELD( m_due, FIELD_TIME ),
	DEFINE_FIELD( m_started, FIELD_BOOLEAN ),
END_DATADESC()

void CGnMonster::Precache()
{
	const GnSpecies &species = g_gnSpecies[Species()];
	PrecacheModel( "models/humanskull.mdl" );
	PrecacheModel( "models/hgibs.mdl" );
	PrecacheSound( "common/bodysplat.wav" );
	if ( GN_GoreSprite( Species() ) )
		PrecacheModel( GN_GoreSprite( Species() ) );
	if ( GN_BurstSprite( Species() ) )
		PrecacheModel( GN_BurstSprite( Species() ) );
	if ( g_gnGibs[species.gibs].model )
		PrecacheModel( g_gnGibs[species.gibs].model );
	if ( g_gnGibs[species.moreGibs].model )
		PrecacheModel( g_gnGibs[species.moreGibs].model );
	if ( GN_BloodDecal( Species() ) )
		engine->PrecacheDecal( UTIL_VarArgs( "decals/gunman/%s", GN_BloodDecal( Species() ) ) );
	BaseClass::Precache();
}

void CGnMonster::Prepare( const char *model, Hull_t hull )
{
	SetBoneCacheFlags( BCF_NO_ANIMATION_SKIP );				// Source leaves unseen ones without a pose, and their muzzles nowhere
	SetModel( model );
	SetHullType( hull );
	SetHullSizeNormal();
	SetSolid( SOLID_BBOX );
	AddSolidFlags( FSOLID_NOT_STANDABLE );
	SetMoveType( MOVETYPE_STEP );
	TakeSpecies();
	m_NPCState = NPC_STATE_NONE;
}

// Whom it dislikes most, then the nearest
CBaseEntity *GN_BestInSight( CBaseEntity *who, float reach )
{
	CBaseEntity *best = NULL;
	int relation = GN_INDIFFERENT, nearest = 8192;
	const Vector here = who->GetAbsOrigin();
	CGnMonster *self = dynamic_cast<CGnMonster *>( who );
	CBaseEntity *all[128];
	const Vector size( reach, reach, reach );
	const int count = self && self->IsPrisoner() ? 0 : UTIL_EntitiesInBox( all, ARRAYSIZE( all ), here - size, here + size, FL_CLIENT | FL_NPC );
	for ( int i = 0; i < count; i++ )
	{
		CBaseEntity *other = all[i];
		CGnMonster *monster = dynamic_cast<CGnMonster *>( other );
		const int now = GN_Relation( who, other );
		if ( other == who || !other->IsAlive() || other->GetFlags() & FL_NOTARGET || ( monster && monster->IsPrisoner() ) || now < relation || now <= GN_INDIFFERENT
			|| ( self && !self->FInViewCone( other ) ) || !who->FVisible( other ) )
			continue;
		const int distance = ( other->GetAbsOrigin() - here ).Length();
		if ( now == relation && distance > nearest )
			continue;
		best = other;
		relation = now;
		nearest = distance;
	}
	return best;
}

void GN_SetController( CBaseAnimating *model, int number, float value )
{
	char name[16];
	Q_snprintf( name, sizeof( name ), "controller%d", number );
	const int parameter = model->LookupPoseParameter( name );
	float start, end;
	if ( parameter < 0 || !model->GetPoseParameterRange( parameter, start, end ) )
		return;
	if ( end < start )
		value = -value;
	if ( fabs( end - start ) >= 359 )							// it goes all the way round
		value -= (int)( value / 360 ) * 360;
	else
	{
		const float middle = ( start + end ) / 2;
		if ( value > middle + 180 )
			value -= 360;
		if ( value < middle - 180 )
			value += 360;
	}
	const int setting = clamp( (int)( 255 * ( value - start ) / ( end - start ) ), 0, 255 );
	model->SetPoseParameter( parameter, start + setting * ( end - start ) / 255 );
}

// FTriangulate: a way around what stands before him, from his ai_pathfinder. Source tries two spots a little to either side
bool GN_Triangulate( CAI_BaseNPC *npc, const Vector &start, const Vector &end, float blocked, const CBaseEntity *target, Vector *apex )
{
	const float size = clamp( npc->CollisionProp()->OBBSize().x, 24.0f, 48.0f );
	Vector way = end - start;
	VectorNormalize( way );
	const Vector aside = CrossProduct( way, Vector( 0, 0, 1 ) ) * size;
	CAI_MoveProbe *probe = npc->GetMoveProbe();
	for ( int i = 0; i < 8; i++ )
	{
		for ( int side = 1; side >= -1; side -= 2 )				// the right one first
		{
			const Vector at = start + way * ( blocked + size ) + aside * ( side * ( 3 + 2 * i ) );
			if ( !probe->MoveLimit( NAV_GROUND, start, at, MASK_NPCSOLID, target ) || !probe->MoveLimit( NAV_GROUND, at, end, MASK_NPCSOLID, target ) )
				continue;
			*apex = at;
			return true;
		}
	}
	return false;
}

Vector GN_ShootAt( CBaseEntity *enemy, const Vector &seen, const Vector &from )
{
	Vector dir = GN_BodyOf( enemy ) - from;
	if ( GN_TankOf( enemy ) )									// aim somewhere around him
		dir += Vector( random->RandomInt( -32, 32 ), random->RandomInt( -32, 32 ), random->RandomInt( 0, 64 ) );
	else
		dir += seen - enemy->GetAbsOrigin();
	VectorNormalize( dir );
	return dir;
}

void CGnMonster::TakeSpecies()
{
	if ( !Species() )
		return;
	SetBloodColor( g_gnSpecies[Species()].Blood() );
	m_flFieldOfView = g_gnSpecies[Species()].view;
}

// Source also takes whom it fears for an enemy. In the original nobody does (BestVisibleEnemy, monsters.cpp: above R_NO only).
bool CGnMonster::IsValidEnemy( CBaseEntity *enemy )
{
	return GN_Relation( this, enemy ) > GN_INDIFFERENT && BaseClass::IsValidEnemy( enemy );
}

// func_monsterclip only holds monsters that ask for it
void CGnMonster::Activate()
{
	BaseClass::Activate();
	if ( m_hitclip )
		return;
	for ( CBaseEntity *clip = NULL; ( clip = gEntList.FindEntityByClassname( clip, "func_monsterclip" ) ) != NULL; )
		PhysDisableEntityCollisions( this, clip );
}

float CGnMonster::GetHitgroupDamageMultiplier( int group, const CTakeDamageInfo & )	// CBaseMonster::TraceAttack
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

// A prisoner sees nobody, and nobody sees him (CBaseMonster::Look)
bool CGnMonster::QuerySeeEntity( CBaseEntity *entity, bool onlyHateOrFear )
{
	const CGnMonster *other = dynamic_cast<CGnMonster *>( entity );
	return !m_prisoner && !( other && other->m_prisoner ) && BaseClass::QuerySeeEntity( entity, onlyHateOrFear );
}

void CGnMonster::HandleAnimEvent( animevent_t *event )
{
	if ( event->event != SOUND_ )
		BaseClass::HandleAnimEvent( event );
	else if ( event->options[0] )
		GN_Sound( this, CHAN_BODY, event->options );
}

//-----------------------------------------------------------------------------
// FCheckAITrigger, monsters.cpp
//-----------------------------------------------------------------------------
void CGnMonster::CheckTrigger()
{
	bool fire = false;
	switch ( m_trigger )
	{
	case 1:													// AITRIGGER_SEEPLAYER_ANGRY_AT_PLAYER
		fire = GetEnemy() && GetEnemy()->IsPlayer() && HasCondition( COND_SEE_ENEMY );
		break;
	case 2:													// AITRIGGER_TAKEDAMAGE
		fire = HasCondition( COND_LIGHT_DAMAGE ) || HasCondition( COND_HEAVY_DAMAGE );
		break;
	case 3:													// AITRIGGER_HALFHEALTH
		fire = IsAlive() && m_iHealth <= m_iMaxHealth / 2.0f;
		break;
	case 4:													// AITRIGGER_DEATH
		fire = !IsAlive();
		break;
	case 7:													// AITRIGGER_HEARWORLD
		fire = HasCondition( COND_HEAR_WORLD );
		break;
	case 8:													// AITRIGGER_HEARPLAYER
		fire = HasCondition( COND_HEAR_PLAYER );
		break;
	case 9:													// AITRIGGER_HEARCOMBAT
		fire = HasCondition( COND_HEAR_COMBAT );
		break;
	case 10:												// AITRIGGER_SEEPLAYER_UNCONDITIONAL
		fire = HasCondition( COND_SEE_PLAYER );
		break;
	case 11:												// AITRIGGER_SEEPLAYER_NOT_IN_COMBAT
		fire = HasCondition( COND_SEE_PLAYER ) && m_NPCState != NPC_STATE_COMBAT && m_NPCState != NPC_STATE_PRONE && m_NPCState != NPC_STATE_SCRIPT;
		break;
	}
	if ( !fire )
		return;
	m_trigger = 0;
	m_onTrigger.FireOutput( this, this );
}

void CGnMonster::GatherConditions()
{
	// One with a name is meant for a script and begins with 5 seconds that only pain ends (StartMonster and slIdleTrigger, monsters.cpp and
	// defaultai.cpp): it sees whoever is there, but takes nobody for its enemy
	if ( !m_started )
	{
		m_started = true;
		if ( GetEntityName() != NULL_STRING )
			m_calm = gpGlobals->curtime + 5;
	}
	if ( GetState() == NPC_STATE_SCRIPT || HasCondition( COND_LIGHT_DAMAGE ) || HasCondition( COND_HEAVY_DAMAGE ) )
		m_calm = 0;
	BaseClass::GatherConditions();
	CheckTrigger();
	if ( IsCalm() )
		for ( int i = COND_HEAR_DANGER; i <= COND_HEAR_SPOOKY; i++ )
			ClearCondition( i );
}

static Activity AttackOf( int task )
{
	switch ( task )
	{
	case TASK_RANGE_ATTACK1:	return ACT_RANGE_ATTACK1;
	case TASK_RANGE_ATTACK2:	return ACT_RANGE_ATTACK2;
	case TASK_MELEE_ATTACK1:	return ACT_MELEE_ATTACK1;
	case TASK_MELEE_ATTACK2:	return ACT_MELEE_ATTACK2;
	case TASK_SPECIAL_ATTACK1:	return ACT_SPECIAL_ATTACK1;
	case TASK_SPECIAL_ATTACK2:	return ACT_SPECIAL_ATTACK2;
	case TASK_RELOAD:			return ACT_RELOAD;
	}
	return ACT_INVALID;
}

// An attack starts anew in the thought that finds the one before finished, not when the next task begins: schedule.cpp
void CGnMonster::StartTask( const Task_t *task )
{
	const Activity attack = AttackOf( task->iTask ), now = GetIdealActivity();
	if ( attack == ACT_INVALID )
	{
		const bool walks = now == ACT_WALK || now == ACT_RUN || now == GetNavigator()->GetMovementActivity();
		BaseClass::StartTask( task );
		if ( task->iTask == TASK_STOP_MOVING && !walks )		// only one that walks goes over to standing
			SetIdealActivity( now );
		return;
	}
	SetLastAttackTime( gpGlobals->curtime );
	SetIdealActivity( attack );
}

// Small turns leave the animation as it is
void CGnMonster::SetTurnActivity()
{
	const float turn = GetMotor()->DeltaIdealYaw();
	if ( turn <= -45 && SelectWeightedSequence( ACT_TURN_RIGHT ) != ACTIVITY_NOT_AVAILABLE )
		SetIdealActivity( ACT_TURN_RIGHT );
	else if ( turn > 45 && SelectWeightedSequence( ACT_TURN_LEFT ) != ACTIVITY_NOT_AVAILABLE )
		SetIdealActivity( ACT_TURN_LEFT );
}

void CGnMonster::RunTask( const Task_t *task )
{
	BaseClass::RunTask( task );
	if ( AttackOf( task->iTask ) != ACT_INVALID && TaskIsComplete() )
	{
		ResetActivity();
		if ( SequenceLoops() )									// Source does nothing for such a one. The original goes on from the same picture, from now
		{
			ResetSequenceInfo();
			m_flLastEventCheck = GetCycle();
			m_flAnimTime = gpGlobals->curtime;
		}
	}
	// the body of a spawner's monster goes away: SUB_StartFadeOut and SUB_FadeOut, combat.cpp
	if ( task->iTask != TASK_DIE || m_lifeState != LIFE_DEAD || m_fades )
		return;
	if ( !HasSpawnFlags( SF_NPC_FADE_CORPSE ) )
	{
		CSoundEnt::InsertSound( SOUND_CARCASS, GetAbsOrigin(), 384, 30 );	// body is gonna be around for a while, so have it stink for a bit
		return;
	}
	SetRenderMode( kRenderTransTexture );
	SetRenderColorA( 255 );
	AddSolidFlags( FSOLID_NOT_SOLID );
	m_fades = gpGlobals->curtime;
}

// How much of an animation the next 0.1 s are
float CGnMonster::Ahead( CStudioHdr *model, int sequence )
{
	return 0.1f * GetSequenceCycleRate( model, sequence ) * GetPlaybackRate();
}

// The original looks 0.1 s ahead for events, and for the end of an animation (GetLastVisibleCycle): animating.cpp
void CGnMonster::DispatchAnimEvents( CBaseAnimating *handler )
{
	CStudioHdr *model = GetModelPtr();
	if ( !model || !model->SequencesAvailable() )
		return;
	const float start = m_flLastEventCheck;
	float end = GetCycle() + Ahead( model, GetSequence() );
	if ( end >= 1 )
		end = SequenceLoops() ? end - 1 : 1.01f;
	m_flLastEventCheck = end;
	if ( start == end )
		return;
	animevent_t event;
	for ( int i = 0; ( i = GetAnimationEvent( model, GetSequence(), &event, start, end, i ) ) != 0 && GetModelPtr() == model; )
	{
		event.pSource = this;
		handler->HandleAnimEvent( &event );
	}
}

void CGnMonster::Think()
{
	if ( !m_fades )
	{
		// It thinks every 0.1 s sharp, and decides each time. Source counts from the tick it thinks in, which would make that 0.105,
		// lets those far away think half as often, and decides nothing before 0.1 s are over
		const float due = fabs( m_due - gpGlobals->curtime ) < TICK_INTERVAL ? m_due : gpGlobals->curtime, usual = gpGlobals->curtime + 0.1f;
		ForceDecisionThink();
		BaseClass::Think();
		if ( fabs( GetNextThink() - usual ) < TICK_INTERVAL || fabs( GetNextThink() - usual - 0.1f ) < TICK_INTERVAL )
			SetNextThink( m_due = due + 0.1f );
		return;
	}
	GN_Fade( this, m_fades );
}

bool GN_Fade( CBaseEntity *entity, float since )
{
	const int left = 255 - 7 * (int)( ( gpGlobals->curtime - since ) * 10 + 0.1f );	// 36 times, and 0.2 s after the last one it goes
	if ( left <= -14 )
	{
		UTIL_Remove( entity );
		return false;
	}
	entity->SetRenderColorA( MAX( left, 0 ) );
	entity->SetNextThink( gpGlobals->curtime + 0.1f );
	return true;
}

float GN_RandomHealth( const char *skill )
{
	const float health = GN_Skill( skill );
	return health + random->RandomFloat( 0, health ) * GN_Skill( "sk_percent_random_h" ) * 0.01f;
}

void CGnMonster::Event_Killed( const CTakeDamageInfo &info )
{
	BaseClass::Event_Killed( info );
	CheckTrigger();
}

//-----------------------------------------------------------------------------
// Blood and pieces: combat.cpp
//-----------------------------------------------------------------------------
void CGnMonster::Spray( const char *sprite, const Vector &at, const Vector &way, int count )	// TE_SPRITE_SPRAY
{
	if ( !sprite )
		return;
	GN_ShowSpray( at, way, sprite, count, 200, 1 );
}

void CGnMonster::TraceAttack( const CTakeDamageInfo &info, const Vector &dir, trace_t *tr, CDmgAccumulator *sum )
{
	CTakeDamageInfo scaled = info;
	if ( tr->hitgroup == 11 )								// a head too (CBaseBandit::TraceAttack), but Source only scales 1 to 7
		scaled.ScaleDamage( GetHitgroupDamageMultiplier( tr->hitgroup, info ) );
	BaseClass::TraceAttack( scaled, dir, tr, sum );
	const float damage = info.GetDamage() * GetHitgroupDamageMultiplier( tr->hitgroup, info );
	if ( m_takedamage != DAMAGE_NO && damage >= 1 )
		Spray( GN_GoreSprite( Species() ), tr->endpos, dir, MIN( damage / 2, 50 ) );
}

bool CGnMonster::ShouldGib( const CTakeDamageInfo &info )		// ShouldGibMonster
{
	return info.GetDamageType() & DMG_ALWAYSGIB || ( !( info.GetDamageType() & DMG_NEVERGIB ) && m_iHealth < -30 );
}

static void ShowBlood( const trace_t &tr, const char *name )		// UTIL_DecalTrace
{
	if ( tr.fraction == 1 || !tr.m_pEnt )
		return;
	CPVSFilter all( tr.endpos );
	te->Decal( all, 0, &tr.endpos, &tr.startpos, tr.m_pEnt->entindex(), 0, engine->PrecacheDecal( UTIL_VarArgs( "decals/gunman/%s", name ), true ) );
}

bool CGnMonster::CorpseGib( const CTakeDamageInfo & )			// GibMonster
{
	GibSound();
	const GnSpecies &species = g_gnSpecies[Species()];
	const GnKind kind = Kind();
	const bool human = kind == GN_HUMAN_MILITARY || kind == GN_PLAYER_ALLY || kind == GN_HUMAN_PASSIVE;	// HasHumanGibs
	Spray( GN_BurstSprite( Species() ), GetAbsOrigin(), Vector( 0, 0, 1 ), 25 );
	if ( Species() ? species.gibs == 1 : human )				// models/hgibs.mdl
		GN_ThrowHumanGibs( this );
	if ( Species() )
	{
		ThrowParts( g_gnGibs[species.gibs] );
		ThrowParts( g_gnGibs[species.moreGibs] );
	}
	if ( GN_BloodDecal( Species() ) )
	{
		trace_t tr;
		UTIL_TraceLine( GetAbsOrigin() + Vector( 0, 0, 16 ), GetAbsOrigin() - Vector( 0, 0, 1024 ), MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
		ShowBlood( tr, GN_BloodDecal( Species() ) );
	}
	return true;
}

void CGnMonster::ThrowParts( const GnGibs &gibs )
{
	for ( int i = 0; i < 3; i++ )								// sic: three of the four
		for ( int n = gibs.parts[i]; n > 0; n-- )
			ThrowGib( gibs.model, 1, i );
}

// CGib of the original. Source's own never goes away unless it is told to.
class CGnGib : public CGib
{
	DECLARE_CLASS( CGnGib, CGib );
public:
	virtual void Think()
	{
		const float time = gpGlobals->curtime;
		if ( m_fades )
			GN_Fade( this, m_fades );
		else if ( m_until && m_until < time )
		{
			SetRenderMode( kRenderTransTexture );				// SUB_StartFadeOut
			AddSolidFlags( FSOLID_NOT_SOLID );
			SetLocalAngularVelocity( vec3_angle );
			m_fades = time;
			SetNextThink( time + 0.1f );
		}
		else if ( m_smokes )									// GibSmokeThink: thins out as the gib's life runs down
		{
			SetNextThink( time + 0.1f );
			if ( !m_until )
				m_until = time + 25;
			if ( random->RandomInt( 0, 99 ) < 100 - ( m_until - time ) * 4 )
				return;
			const Vector at = GetAbsOrigin(), up( 0, 0, 1 );
			GN_ShowSpray( at, up, "sprites/smokepuff.vmt", 1, 200, 0.2f );
		}
		else if ( !m_until )									// WaitTillLand
		{
			SetNextThink( time + 0.5f );
			if ( !IsInWorld() )
				UTIL_Remove( this );
			else if ( GetAbsVelocity() == vec3_origin )
			{
				m_until = time + 25;
				if ( BloodColor() != DONT_BLEED )				// If you bleed, you stink!
					CSoundEnt::InsertSound( SOUND_MEAT, GetAbsOrigin(), 384, 25 );
			}
		}
		else
			SetNextThink( time + 0.5f );
	}
	int BloodColor() { return m_blood; }
	bool m_smokes;
	int m_blood;
private:
	float m_until, m_fades;
};
LINK_ENTITY_TO_CLASS( gn_gib, CGnGib );

CBaseEntity *GN_ThrowGib( CBaseCombatCharacter *from, const char *model, float speed, int body, bool smokes )
{
	CGnGib *gib = CREATE_ENTITY( CGnGib, "gn_gib" );
	gib->SetClassname( "gib" );
	gib->m_smokes = smokes;
	gib->m_blood = from->BloodColor();
	gib->Spawn( model );
	gib->m_nBody = body;
	gib->SetNextThink( gpGlobals->curtime + 0.1f );
	gib->SetBloodColor( from->BloodColor() );
	gib->SetAbsOrigin( from->EyePosition() + RandomVector( -4, 4 ) );
	Vector velocity( random->RandomFloat( -100, 100 ), random->RandomFloat( -100, 100 ), random->RandomFloat( 200, 300 ) );
	CBasePlayer *player = UTIL_GetLocalPlayer();
	if ( player && random->RandomInt( 0, 99 ) < 5 )				// 5% chance the gib will be thrown at player's face
	{
		velocity = player->EyePosition() - gib->GetAbsOrigin();
		VectorNormalize( velocity );
		velocity = velocity * 300 + Vector( 0, 0, 100 );
	}
	velocity *= speed * ( from->GetHealth() > -50 ? 1 : from->GetHealth() > -200 ? 2 : 4 );
	if ( velocity.Length() > 1500 )								// CGib::LimitVelocity
		velocity *= 1500 / velocity.Length();
	gib->SetAbsVelocity( velocity );
	gib->SetLocalAngularVelocity( QAngle( random->RandomFloat( 100, 200 ), random->RandomFloat( 100, 300 ), 0 ) );
	return gib;
}

void GN_ThrowHumanGibs( CBaseCombatCharacter *from )
{
	GN_ThrowGib( from, "models/hgibs.mdl", 1.6f, 0 );				// one head
	for ( int i = random->RandomInt( 2, 3 ); i < 12; i += 2 )
		GN_ThrowGib( from, "models/hgibs.mdl", random->RandomFloat( 1, 2 ), i );
}

CBaseEntity *CGnMonster::StrikeEnemy( float reach, float damage, int punch, int knock )
{
	CBaseEntity *enemy = GetEnemy();
	if ( !enemy || !FInViewCone( enemy ) )						// sic: without an enemy the original looks at whatever lies on the stack
		return NULL;
	const Vector size = enemy->CollisionProp()->OBBSize();
	Vector there = enemy->GetAbsOrigin();						// the original's players and monsters have their origin in the middle and at the feet
	if ( enemy->IsPlayer() )
		there.z += size.z / 2;
	if ( ( GetAbsOrigin() - there ).Length() - size.x / 2 > reach )
		return NULL;
	trace_t tr;
	UTIL_TraceLine( GetAbsOrigin() + Vector( 0, 0, 8 ), enemy->WorldSpaceCenter(), MASK_SHOT_HULL, this, COLLISION_GROUP_NONE, &tr );
	CBaseEntity *hit = tr.m_pEnt;
	if ( !hit || damage <= 0 || hit->m_takedamage == DAMAGE_NO )
		return hit;
	hit->TakeDamage( CTakeDamageInfo( this, this, damage, DMG_SLASH ) );
	if ( hit->IsNPC() || hit->IsPlayer() )
	{
		Vector forward, up;
		GetVectors( &forward, NULL, &up );
		hit->SetAbsVelocity( hit->GetAbsVelocity() + ( up - forward ) * knock );	// sic: towards the attacker
		Bleed( hit, damage );
	}
	CBasePlayer *player = ToBasePlayer( hit );
	if ( player )
	{
		player->m_Local.m_vecPunchAngle.SetZ( random->RandomInt( -punch, punch ) );
		player->m_Local.m_vecPunchAngle.SetX( random->RandomInt( -punch, punch ) );
	}
	return hit;
}

void CGnMonster::Bleed( CBaseEntity *victim, float damage )
{
	const Vector from = Core(), to = victim->WorldSpaceCenter();
	Vector way = to - from;
	VectorNormalize( way );
	trace_t tr;
	UTIL_TraceLine( from, to, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
	if ( victim->BloodColor() == DONT_BLEED )
		return;
	SpawnBlood( tr.endpos, way, victim->BloodColor(), damage );
	victim->TraceBleed( damage, way, &tr, DMG_SLASH );
}

bool CGnMonster::ThrowsHead( const CTakeDamageInfo &info, int group, int headless )	// CBaseBandit::GetDeathActivity
{
	if ( ( LastHitGroup() != HITGROUP_HEAD && LastHitGroup() != 11 ) || !( info.GetDamageType() & DMG_BULLET ) )
		return false;
	SetBodygroup( group, headless );
	ThrowGib( "models/humanskull.mdl", 3, 0 );
	ThrowGib( "models/hgibs.mdl", 1, 8 );
	return true;
}
