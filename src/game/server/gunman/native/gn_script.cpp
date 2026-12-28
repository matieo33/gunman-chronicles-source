// When the original's scripts begin: CCineMonster and CCineAI, scripted.cpp. The rest of a scripted_sequence is Source's.
//   Being used the first time a script takes its monster, and plays at once, as soon as all of its name that walk have arrived. One that puts the
//   monster in its place (4), or that has an idle animation, waits to be used again.
#include "cbase.h"
#include "ai_basenpc.h"
#include "scripted.h"
#include "gunman/native/gn_native.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

enum { WALK = 1, RUN, PLACE = 4, FACE, WALK_FACEPLAYER, RUN_FACEPLAYER, FACEPLAYER };		// m_fMoveTo; the last three are the original's own
static const float NEVER = 1e6f;

// The converter marks every scripted_sequence with this, and no aiscripted_sequence
static bool IsCine( CBaseEntity *script ) { return script->HasSpawnFlags( SF_SCRIPT_OVERRIDESTATE ); }

void CAI_ScriptedSequence::GnSpawn()
{
	m_bWaitForBeginSequence = false;
	if ( m_iszPreIdle != NULL_STRING && GetEntityName() != NULL_STRING )
		m_startTime = gpGlobals->curtime + NEVER;
}

void CAI_ScriptedSequence::InputGunmanUse( inputdata_t &inputdata )		// Use
{
	if ( CBaseEntity *target = GetTarget() )
	{
		if ( target->MyNPCPointer() && target->MyNPCPointer()->m_scriptState != CAI_BaseNPC::SCRIPT_PLAYING )
			m_startTime = gpGlobals->curtime + 0.05f;
		return;
	}
	StartThink();
	// One that follows another takes over before the monster has thought of anything else. Then it may be in no state for a script yet
	m_gnFollows = !IsCine( this ) && dynamic_cast<CAI_ScriptedSequence *>( inputdata.pCaller );
	if ( !m_gnFollows && m_fMoveTo != WALK && m_fMoveTo != RUN )
	{
		SetNextThink( gpGlobals->curtime );
		return;
	}
	SetNextThink( TICK_NEVER_THINK );
	ScriptThink();
	m_gnFollows = false;
}

// CBaseMonster::CanPlaySequence: a script never waits in line for another one, it looks again every second. With m_bAbsoluteControl it ends the other
CanPlaySequence_t CAI_ScriptedSequence::GnCanPlay( CAI_BaseNPC *npc, int interrupt )
{
	if ( GN_Native() && m_gnControl )
	{
		if ( npc->m_hCine )
			npc->m_hCine->SequenceDone( npc );
		return CAN_PLAY_NOW;
	}
	if ( GN_Native() && ( npc->m_hCine || npc->GetState() == NPC_STATE_PRONE ) )
		return CANNOT_PLAY;
	return npc->CanPlaySequence( m_gnFollows || FCanOverrideState(), interrupt );
}

// PossessEntity, and DelayStart for all scripts of this name. The monster's own schedule for walking and running calls it with false
void CAI_ScriptedSequence::GnDelay( bool delay )
{
	CAI_BaseNPC *npc = GetTarget() ? GetTarget()->MyNPCPointer() : NULL;
	if ( delay && m_fMoveTo == PLACE )
		m_startTime = gpGlobals->curtime + NEVER;
	if ( delay && npc && ( m_fMoveTo == WALK_FACEPLAYER || m_fMoveTo == RUN_FACEPLAYER ) )
		npc->m_scriptState = m_fMoveTo == WALK_FACEPLAYER ? CAI_BaseNPC::SCRIPT_WALK_TO_MARK : CAI_BaseNPC::SCRIPT_RUN_TO_MARK;
	const bool walks = m_fMoveTo == WALK || m_fMoveTo == RUN;
	if ( GetEntityName() == NULL_STRING || !( delay ? walks && IsCine( this ) : walks || m_fMoveTo == WALK_FACEPLAYER || m_fMoveTo == RUN_FACEPLAYER ) )
		return;
	for ( CBaseEntity *entity = NULL; ( entity = gEntList.FindEntityByName( entity, GetEntityName() ) ) != NULL; )
	{
		CAI_ScriptedSequence *other = dynamic_cast<CAI_ScriptedSequence *>( entity );
		if ( !other || !IsCine( other ) )
			continue;
		other->m_iDelay += delay ? 1 : -1;
		if ( !delay && other->m_iDelay <= 0 )
			other->m_startTime = gpGlobals->curtime + 0.05f;
	}
}

bool CAI_ScriptedSequence::GnIsTime()
{
	if ( m_iDelay > 0 || gpGlobals->curtime < m_startTime )
		return false;
	m_startTime = gpGlobals->curtime;							// SynchronizeSequence makes up for what has passed since then
	return true;
}

int GN_ScriptMove( CAI_BaseNPC *npc ) { return npc->m_hCine ? npc->m_hCine->GnMoveTo() : 0; }

// CBaseMonster::SetActivity, monsters.cpp:1339: between two scripts one whose last animation was "prefix#name" plays "prefix#idle". The ships of
// city1a have it, and would show their first animation for a moment without it.
bool CAI_BaseNPC::GnScriptIdle()
{
	if ( !GN_Native() || m_NPCState != NPC_STATE_SCRIPT || m_Activity != ACT_RESET )
		return false;
	char name[128];
	Q_strncpy( name, GetSequenceName( GetSequence() ), sizeof( name ) - 4 );
	char *mark = strchr( name, '#' );
	if ( !mark )
		return false;
	Q_strcpy( mark + 1, "idle" );
	const int sequence = LookupSequence( name );
	if ( sequence == ACT_INVALID )
		return false;
	const Activity activity = GetSequenceActivity( sequence );
	m_Activity = m_IdealActivity = activity == ACT_INVALID ? ACT_RESET : activity;
	m_nIdealSequence = sequence;
	const float cycle = MIN( GetCycle(), 255 / 256.0f );		// the frame stays
	SetSequence( sequence );
	ResetSequenceInfo();
	SetCycle( cycle );
	m_flLastEventCheck = cycle;
	m_flAnimTime = gpGlobals->curtime;
	return true;
}
