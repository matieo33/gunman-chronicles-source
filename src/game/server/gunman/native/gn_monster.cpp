// What all monsters of the original have in common: monsters.cpp, monsterstate.cpp and combat.cpp, as far as Source does it otherwise
#include "cbase.h"
#include "gib.h"
#include "npcevent.h"
#include "ai_hull.h"
#include "te_effect_dispatch.h"
#include "gn_monster.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

BEGIN_DATADESC( CGnMonster )
	DEFINE_KEYFIELD( m_trigger, FIELD_INTEGER, "gunman_trigger" ),
	DEFINE_KEYFIELD( m_prisoner, FIELD_BOOLEAN, "prisoner" ),		// SF_MONSTER_PRISONER, which is another flag in Source
	DEFINE_KEYFIELD( m_hitclip, FIELD_BOOLEAN, "hitclip" ),			// SF_MONSTER_HITMONSTERCLIP, likewise
	DEFINE_OUTPUT( m_onTrigger, "OnGunmanTrigger" ),
	DEFINE_FIELD( m_fades, FIELD_TIME ),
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
	SetModel( model );
	SetHullType( hull );
	SetHullSizeNormal();
	SetSolid( SOLID_BBOX );
	AddSolidFlags( FSOLID_NOT_STANDABLE );
	SetMoveType( MOVETYPE_STEP );
	TakeSpecies();
	m_NPCState = NPC_STATE_NONE;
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
	BaseClass::GatherConditions();
	CheckTrigger();
}

// The body of a spawner's monster goes away: SUB_StartFadeOut and SUB_FadeOut, combat.cpp
void CGnMonster::RunTask( const Task_t *task )
{
	BaseClass::RunTask( task );
	if ( task->iTask != TASK_DIE || m_lifeState != LIFE_DEAD || m_fades || !HasSpawnFlags( SF_NPC_FADE_CORPSE ) )
		return;
	SetRenderMode( kRenderTransTexture );
	SetRenderColorA( 255 );
	AddSolidFlags( FSOLID_NOT_SOLID );
	m_fades = gpGlobals->curtime;
}

void CGnMonster::Think()
{
	if ( !m_fades )
	{
		BaseClass::Think();
		return;
	}
	const int left = 255 - 7 * (int)( ( gpGlobals->curtime - m_fades ) * 10 + 0.1f );	// 36 times, and 0.2 s after the last one it goes
	if ( left <= -14 )
	{
		UTIL_Remove( this );
		return;
	}
	SetRenderColorA( MAX( left, 0 ) );
	SetNextThink( gpGlobals->curtime + 0.1f );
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
	CPVSFilter filter( at );
	te->SpriteSpray( filter, 0, &at, &way, modelinfo->GetModelIndex( sprite ), 100, 100, count );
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
	{
		ThrowGib( "models/hgibs.mdl", 1.6f, 0 );
		for ( int i = random->RandomInt( 2, 3 ); i < 12; i += 2 )
			ThrowGib( "models/hgibs.mdl", random->RandomFloat( 1, 2 ), i );
	}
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

void CGnMonster::ThrowGib( const char *model, float speed, int body )
{
	CGib *gib = CREATE_ENTITY( CGib, "gib" );
	gib->Spawn( model );
	gib->m_nBody = body;
	gib->SetBloodColor( BloodColor() );
	gib->SetAbsOrigin( EyePosition() + RandomVector( -4, 4 ) );
	Vector velocity( random->RandomFloat( -100, 100 ), random->RandomFloat( -100, 100 ), random->RandomFloat( 200, 300 ) );
	CBasePlayer *player = UTIL_GetLocalPlayer();
	if ( player && random->RandomInt( 0, 99 ) < 5 )				// 5% chance the gib will be thrown at player's face
	{
		velocity = player->EyePosition() - gib->GetAbsOrigin();
		VectorNormalize( velocity );
		velocity = velocity * 300 + Vector( 0, 0, 100 );
	}
	velocity *= speed * ( m_iHealth > -50 ? 1 : m_iHealth > -200 ? 2 : 4 );
	if ( velocity.Length() > 1500 )								// CGib::LimitVelocity
		velocity *= 1500 / velocity.Length();
	gib->SetAbsVelocity( velocity );
	gib->SetLocalAngularVelocity( QAngle( random->RandomFloat( 100, 200 ), random->RandomFloat( 100, 300 ), 0 ) );
}

void CGnMonster::Bleed( CBaseEntity *victim, float damage )
{
	const Vector from = WorldSpaceCenter(), to = victim->WorldSpaceCenter();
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
