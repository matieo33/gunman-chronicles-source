// Whoever talks: talkmonster.cpp of the original. The sentences come from the maps ("sc_use", "gn_use" and so on).
#include "cbase.h"
#include "ai_motor.h"
#include "ai_navigator.h"
#include "npcevent.h"
#include "player.h"
#include "gn_talk.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

float g_gnTalkWait;

enum { SAID_DAMAGE_LIGHT = 1, SAID_DAMAGE_MEDIUM = 2, SAID_DAMAGE_HEAVY = 4, SAID_HELLO = 8, SAID_WOUND_LIGHT = 16, SAID_WOUND_HEAVY = 32, SAID_SMELLED = 128 };
enum { TALK_RANGE = 500, STARE_RANGE = 128, PREDISASTER = 256 };

BEGIN_DATADESC( CGnTalker )
	DEFINE_FIELD( m_pitch, FIELD_INTEGER ),
	DEFINE_FIELD( m_talksTo, FIELD_EHANDLE ),
	DEFINE_FIELD( m_provoked, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_suspicious, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_quiet, FIELD_TIME ),
	DEFINE_AUTO_ARRAY( m_groups, FIELD_STRING ),
	DEFINE_FIELD( m_said, FIELD_INTEGER ),
	DEFINE_FIELD( m_spoken, FIELD_INTEGER ),
	DEFINE_FIELD( m_talkUntil, FIELD_TIME ),
	DEFINE_FIELD( m_smelled, FIELD_TIME ),
END_DATADESC()

bool CGnTalker::KeyValue( const char *key, const char *value )
{
	static const char *const names[GROUPS] = { "answer", "question", "idle", "stare", "use", "unuse", "stop", "noshoot", "hello", "phello", "pidle", "pquestion",
		"plhurt1", "plhurt2", "plhurt3", "smell", "wound", "mortal", "kill", "attack" };
	if ( !Q_strnicmp( key, "sc_", 3 ) || !Q_strnicmp( key, "gn_", 3 ) )
	{
		for ( int i = 0; i < GROUPS; i++ )
		{
			if ( Q_stricmp( key + 3, names[i] ) )
				continue;
			m_groups[i == STARE ? IDLE : i] = AllocPooledString( value );	// sic: the stare key sets the idle group
			return true;
		}
	}
	else if ( FStrEq( key, "UseSentence" ) || FStrEq( key, "UnUseSentence" ) )
	{
		m_groups[*key == 'U' && key[1] == 's' ? USE_ : UNUSE] = AllocPooledString( value );
		return true;
	}
	return BaseClass::KeyValue( key, value );
}

void CGnTalker::Precache()
{
	g_gnTalkWait = 0;										// every new one resets it
	if ( !m_pitch )
		m_pitch = 100;
	BaseClass::Precache();
}

//-----------------------------------------------------------------------------
// Saying things
//-----------------------------------------------------------------------------
bool CGnTalker::Say( const char *sentence, float time, float attenuation )
{
	if ( !sentence || !*sentence )
		return false;
	Talk( time );
	g_gnTalkWait = gpGlobals->curtime + time + 2;
	const soundlevel_t level = ATTN_TO_SNDLVL( attenuation );
	if ( sentence[0] == '!' )
	{
		CPASAttenuationFilter filter( this, level );
		EmitSentenceByIndex( filter, entindex(), CHAN_VOICE, SENTENCEG_Lookup( sentence ), 1, level, 0, Pitch() );
	}
	else
		SENTENCEG_PlayRndSz( edict(), sentence, 1, level, 0, Pitch() );
	m_said |= SAID_HELLO;									// if you say anything, don't greet the player
	return true;
}
bool CGnTalker::Say( Group group, float time, float attenuation ) { return Say( STRING( m_groups[group] ), time, attenuation ); }

bool CGnTalker::OkToSpeak()
{
	return IsAlive() && gpGlobals->curtime > g_gnTalkWait && !HasSpawnFlags( SF_NPC_GAG ) && UTIL_FindClientInPVS( edict() )
		&& !( GetEnemy() && FVisible( GetEnemy() ) );
}

bool CGnTalker::IsFriend( CBaseEntity *entity )
{
	// The list of friends is one for all in the original. Scientists stand in it next to the unarmed gunman, but no map has both
	CGnTalker *talker = dynamic_cast<CGnTalker *>( entity );
	return talker && talker != this && talker->IsAlive() && !talker->ClassMatches( "monster_scientist" ) == !ClassMatches( "monster_scientist" );
}

template<class T> void CGnTalker::ForFriends( T what )
{
	CAI_BaseNPC **npcs = g_AI_Manager.AccessAIs();
	for ( int i = 0; i < g_AI_Manager.NumAIs(); i++ )
	{
		if ( !IsFriend( npcs[i] ) )
			continue;
		Vector top = npcs[i]->GetAbsOrigin();
		top.z = npcs[i]->CollisionProp()->OBBMaxs().z + top.z;
		trace_t tr;
		UTIL_TraceLine( GetAbsOrigin(), top, MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
		if ( tr.fraction == 1 )
			what( static_cast<CGnTalker *>( npcs[i] ) );
	}
}

static float TopDistance( CBaseEntity *from, CBaseEntity *to )
{
	const Vector a = from->GetAbsOrigin() + Vector( 0, 0, from->CollisionProp()->OBBMaxs().z ), b = to->GetAbsOrigin() + Vector( 0, 0, to->CollisionProp()->OBBMaxs().z );
	trace_t tr;
	UTIL_TraceLine( a, b, MASK_SOLID_BRUSHONLY, from, COLLISION_GROUP_NONE, &tr );
	return tr.fraction == 1 ? ( a - b ).Length() : FLT_MAX;
}

CGnTalker *CGnTalker::NearestFriend()
{
	CGnTalker *best = NULL;
	float nearest = TALK_RANGE;
	CAI_BaseNPC **npcs = g_AI_Manager.AccessAIs();
	for ( int i = 0; i < g_AI_Manager.NumAIs(); i++ )
	{
		if ( !IsFriend( npcs[i] ) || npcs[i]->GetState() == NPC_STATE_SCRIPT )
			continue;
		const float distance = TopDistance( this, npcs[i] );
		if ( distance >= nearest )
			continue;
		nearest = distance;
		best = static_cast<CGnTalker *>( npcs[i] );
	}
	return best;
}

CBasePlayer *CGnTalker::PlayerNearby()
{
	CBasePlayer *player = UTIL_GetLocalPlayer();
	return player && player->IsAlive() && TopDistance( this, player ) < TALK_RANGE ? player : NULL;
}

bool CGnTalker::SayHello()
{
	if ( !OkToSpeak() || m_said & SAID_HELLO )
		return false;
	CBasePlayer *player = PlayerNearby();
	if ( !player || !FInViewCone( player ) || !FVisible( player ) )
		return false;
	m_talksTo = player;
	Say( HasSpawnFlags( PREDISASTER ) ? PHELLO : HELLO, random->RandomFloat( 3, 3.5f ) );
	m_said |= SAID_HELLO;
	return true;
}

void CGnTalker::SaySomething()
{
	if ( !OkToSpeak() )
		return;
	const bool before = HasSpawnFlags( PREDISASTER );
	const float time = before ? random->RandomFloat( 4.8f, 5.2f ) : random->RandomFloat( 2.8f, 3.2f );
	// Nobody follows the player here, so nobody remarks on his wounds
	CGnTalker *other = NearestFriend();
	if ( other && !other->IsMoving() && random->RandomInt( 0, 99 ) < 75 )
	{
		Say( before ? PQUESTION : QUESTION, time );
		m_talksTo = other;
		if ( !other->m_hCine )								// SetAnswerQuestion
			other->SetSchedule( SCHED_GNT_RESPONSE );
		other->m_talksTo = this;
		other->m_talkUntil = m_talkUntil;
		m_spoken++;
		return;
	}
	CBasePlayer *player = random->RandomInt( 0, 1 ) ? PlayerNearby() : NULL;
	if ( player )
	{
		m_talksTo = player;
		Say( before ? PIDLE : IDLE, time );
		m_spoken++;
		return;
	}
	Talk( 0 );
	g_gnTalkWait = 0;
}

void CGnTalker::TrySmellTalk()
{
	if ( !OkToSpeak() )
		return;
	if ( gpGlobals->curtime > m_smelled )
		m_said &= ~SAID_SMELLED;
	if ( m_said & SAID_SMELLED || !HasCondition( COND_SMELL ) )
		return;
	Say( SMELL, random->RandomFloat( 2.8f, 3.2f ) );
	m_smelled = gpGlobals->curtime + 60;
	m_said |= SAID_SMELLED;
}

int CGnTalker::PlayScriptedSentence( const char *sentence, float time, float volume, soundlevel_t level, bool concurrent, CBaseEntity *listener )
{
	if ( !concurrent )
		ForFriends( []( CGnTalker *other ) { other->ShutUp(); } );
	ClearCondition( COND_GNT_PUSH );
	const int index = BaseClass::PlayScriptedSentence( sentence, 0, volume, level, concurrent, listener );
	const float length = time > 0 ? time : index >= 0 ? engine->SentenceLength( index ) : 0;
	m_quiet = gpGlobals->curtime + length;
	Talk( length );
	g_gnTalkWait = gpGlobals->curtime + length + 2;
	m_said |= SAID_HELLO;
	m_talksTo = listener;
	return index;
}

void CGnTalker::HandleAnimEvent( animevent_t *event )
{
	enum { SENTENCE = 1005, SENTENCE_SOMETIMES = 1009 };	// SCRIPT_EVENT_SENTENCE, SCRIPT_EVENT_SENTENCE_RND1
	if ( event->event != SENTENCE && event->event != SENTENCE_SOMETIMES )
	{
		BaseClass::HandleAnimEvent( event );
		return;
	}
	if ( event->event == SENTENCE_SOMETIMES && random->RandomInt( 0, 99 ) < 75 )
		return;
	ForFriends( []( CGnTalker *other ) { other->ShutUp(); } );
	Say( event->options, random->RandomFloat( 2.8f, 3.4f ), 2 );
}

//-----------------------------------------------------------------------------
// The player
//-----------------------------------------------------------------------------
void CGnTalker::Touch( CBaseEntity *other )
{
	BaseClass::Touch( other );
	if ( !other->IsPlayer() || m_provoked || IsTalking() )
		return;
	const Vector speed = other->GetAbsVelocity();
	if ( fabs( speed.x ) + fabs( speed.y ) <= 50 )
		return;
	SetCondition( COND_GNT_PUSH );							// he wants to get past
	GetMotor()->SetIdealYawToTarget( other->GetAbsOrigin() );
}

int CGnTalker::OnTakeDamage_Alive( const CTakeDamageInfo &info )
{
	if ( IsAlive() && info.GetAttacker() && info.GetAttacker()->IsPlayer() )
	{
		CGnTalker *other = NearestFriend();
		if ( other )
			other->SetSchedule( SCHED_GNT_STOP_SHOOTING );
	}
	return BaseClass::OnTakeDamage_Alive( info );
}

void CGnTalker::Event_Killed( const CTakeDamageInfo &info )
{
	if ( info.GetAttacker() && info.GetAttacker()->IsPlayer() )
		ForFriends( []( CGnTalker *other ) { other->m_provoked = true; } );
	if ( IsTalking() )										// StopTalking
		ShutUp();
	BaseClass::Event_Killed( info );
}

//-----------------------------------------------------------------------------
// Schedules and tasks
//-----------------------------------------------------------------------------
void CGnTalker::PrescheduleThink()
{
	BaseClass::PrescheduleThink();
	if ( !HasCondition( COND_SEE_PLAYER ) )
		SetCondition( COND_GNT_UNSEEN );
}

// None of the models has ACT_SIGNAL3, their talking animation
void CGnTalker::ResolveActivityToSequence( Activity activity, int &sequence, Activity &translated, Activity &weapon )
{
	BaseClass::ResolveActivityToSequence( activity == ACT_SIGNAL3 && !HaveSequenceForActivity( ACT_SIGNAL3 ) ? ACT_IDLE : activity, sequence, translated, weapon );
	translated = activity;
}

int CGnTalker::TranslateSchedule( int schedule )
{
	if ( schedule == SCHED_IDLE_STAND )
	{
		if ( !( m_said & SAID_HELLO ) )
			return SCHED_GNT_HELLO;
		if ( !( m_said & SAID_WOUND_LIGHT ) && m_iHealth <= m_iMaxHealth * 0.75f )
		{
			Say( WOUND, random->RandomFloat( 2.8f, 3.2f ) );
			m_said |= SAID_WOUND_LIGHT;
			return StandingIdle();
		}
		if ( !( m_said & SAID_WOUND_HEAVY ) && m_iHealth <= m_iMaxHealth * 0.5f )
		{
			Say( MORTAL, random->RandomFloat( 2.8f, 3.2f ) );
			m_said |= SAID_WOUND_HEAVY;
			return StandingIdle();
		}
		if ( OkToSpeak() && !random->RandomInt( 0, m_spoken * 2 ) )
			return SCHED_GNT_SPEAK;
		CBasePlayer *player = UTIL_GetLocalPlayer();
		if ( !IsTalking() && HasCondition( COND_SEE_PLAYER ) && player )
		{
			Vector forward;
			AngleVectors( QAngle( 0, player->EyeAngles().y, 0 ), &forward );
			Vector2D way = ( GetAbsOrigin() - player->GetAbsOrigin() ).AsVector2D();
			const float distance = way.NormalizeInPlace();
			return distance < STARE_RANGE && DotProduct2D( way, forward.AsVector2D() ) >= m_flFieldOfView ? SCHED_GNT_WATCH_STARE : SCHED_GNT_WATCH;
		}
		return IsTalking() ? SCHED_GNT_EYECONTACT : StandingIdle();
	}
	return BaseClass::TranslateSchedule( schedule );
}

void CGnTalker::TurnHead( const Vector &to )
{
	if ( TurnsHead() )
		GN_SetController( this, 0, to == GetAbsOrigin() ? AngleNormalize( -GetAbsAngles().y ) : AngleNormalize( UTIL_VecToYaw( to - GetAbsOrigin() ) - GetAbsAngles().y ) );	// sic: to himself is to the east
}

void CGnTalker::StartTask( const Task_t *task )
{
	switch ( task->iTask )
	{
	case TASK_GNT_SPEAK:
		SaySomething();
		TaskComplete();
		break;
	case TASK_GNT_RESPOND:
		Say( ANSWER, random->RandomFloat( 2.8f, 3.2f ) );
		TaskComplete();
		break;
	case TASK_GNT_HELLO:
		SayHello();
		TaskComplete();
		break;
	case TASK_GNT_STARE:
		if ( OkToSpeak() )									// no key sets this group: he only looks
			m_talksTo = PlayerNearby();
		TaskComplete();
		break;
	case TASK_GNT_FACE_PLAYER:
	case TASK_GNT_LOOK_AT_CLIENT:
	case TASK_GNT_CLIENT_STARE:
		SetWait( task->flTaskData );
		break;
	case TASK_GNT_EYECONTACT:
	case TASK_GNT_WALK_PATH_FOR_UNITS:
		if ( task->iTask == TASK_GNT_WALK_PATH_FOR_UNITS )
			GetNavigator()->SetMovementActivity( ACT_WALK );
		break;
	case TASK_GNT_IDEALYAW:
		if ( m_talksTo )
		{
			const float yaw = AngleNormalize( UTIL_VecToYaw( m_talksTo->GetAbsOrigin() - GetAbsOrigin() ) - GetAbsAngles().y );
			GetMotor()->SetIdealYaw( ( yaw < 0 ? MIN( yaw + 45, 0 ) : MAX( yaw - 45, 0 ) ) + GetAbsAngles().y );
		}
		TaskComplete();
		break;
	case TASK_GNT_HEADRESET:
		m_talksTo = NULL;
		TaskComplete();
		break;
	case TASK_GNT_STOP_SHOOTING:
		Say( NOSHOOT, random->RandomFloat( 2.8f, 3.2f ), 0.8f );
		TaskComplete();
		break;
	case TASK_GNT_MOVE_AWAY_PATH:
		{
			Vector move;
			AngleVectors( QAngle( 0, GetMotor()->GetIdealYaw() + 180, 0 ), &move );
			AI_NavGoal_t goal( GetAbsOrigin() + move * task->flTaskData, ACT_WALK );
			Vector cover;
			if ( GetNavigator()->SetGoal( goal, AIN_CLEAR_TARGET ) )
				TaskComplete();
			else if ( FindCoverPos( this, &cover ) && GetNavigator()->SetGoal( AI_NavGoal_t( cover, ACT_WALK ), AIN_CLEAR_TARGET ) )
				TaskComplete();
			else
				TaskFail( FAIL_NO_ROUTE );
		}
		break;
	case TASK_PLAY_SCRIPT:
		m_talksTo = NULL;
		BaseClass::StartTask( task );
		break;
	default:
		BaseClass::StartTask( task );
	}
}

void CGnTalker::RunTask( const Task_t *task )
{
	CBasePlayer *player = UTIL_GetLocalPlayer();
	switch ( task->iTask )
	{
	case TASK_GNT_CLIENT_STARE:
	case TASK_GNT_LOOK_AT_CLIENT:
		if ( m_NPCState != NPC_STATE_IDLE || IsMoving() || IsTalking() || !player )
		{
			TaskFail( "moving or talking" );
			return;
		}
		TurnHead( player->GetAbsOrigin() );
		if ( task->iTask == TASK_GNT_CLIENT_STARE )
		{
			Vector forward;
			AngleVectors( QAngle( 0, player->EyeAngles().y, 0 ), &forward );
			Vector2D way = ( GetAbsOrigin() - player->GetAbsOrigin() ).AsVector2D();
			if ( way.NormalizeInPlace() > STARE_RANGE || DotProduct2D( way, forward.AsVector2D() ) < m_flFieldOfView )
				TaskFail( "the player looks elsewhere" );
		}
		if ( IsWaitFinished() )
			TaskComplete();
		break;
	case TASK_GNT_FACE_PLAYER:
		if ( !player )
		{
			TaskFail( FAIL_NO_PLAYER );
			return;
		}
		GetMotor()->SetIdealYawToTargetAndUpdate( player->GetAbsOrigin(), AI_KEEP_YAW_SPEED );
		TurnHead( player->GetAbsOrigin() );
		if ( IsWaitFinished() && GetMotor()->DeltaIdealYaw() < 10 )	// sic: not to the other side
			TaskComplete();
		break;
	case TASK_GNT_EYECONTACT:
		if ( !IsMoving() && IsTalking() && m_talksTo )
			TurnHead( m_talksTo->GetAbsOrigin() );
		else
			TaskComplete();
		break;
	case TASK_GNT_WALK_PATH_FOR_UNITS:
		if ( ( m_vecLastPosition - GetAbsOrigin() ).Length2D() > task->flTaskData || !GetNavigator()->IsGoalActive() )
		{
			TaskComplete();
			GetNavigator()->ClearGoal();
		}
		break;
	case TASK_WAIT_FOR_MOVEMENT:
		if ( IsTalking() && m_talksTo )
			TurnHead( m_talksTo->GetAbsOrigin() );
		else
		{
			TurnHead( GetAbsOrigin() );
			SayHello();										// he may greet the player on the way
		}
		BaseClass::RunTask( task );
		if ( TaskIsComplete() )
			TurnHead( GetAbsOrigin() );
		break;
	default:
		if ( IsTalking() && m_talksTo )
			TurnHead( m_talksTo->GetAbsOrigin() );
		else
			GN_SetController( this, 0, 0 );
		BaseClass::RunTask( task );
	}
}

//-----------------------------------------------------------------------------
AI_BEGIN_CUSTOM_NPC( gn_talker, CGnTalker )
	DECLARE_TASK( TASK_GNT_RESPOND )
	DECLARE_TASK( TASK_GNT_SPEAK )
	DECLARE_TASK( TASK_GNT_HELLO )
	DECLARE_TASK( TASK_GNT_HEADRESET )
	DECLARE_TASK( TASK_GNT_STOP_SHOOTING )
	DECLARE_TASK( TASK_GNT_STARE )
	DECLARE_TASK( TASK_GNT_LOOK_AT_CLIENT )
	DECLARE_TASK( TASK_GNT_CLIENT_STARE )
	DECLARE_TASK( TASK_GNT_EYECONTACT )
	DECLARE_TASK( TASK_GNT_IDEALYAW )
	DECLARE_TASK( TASK_GNT_MOVE_AWAY_PATH )
	DECLARE_TASK( TASK_GNT_WALK_PATH_FOR_UNITS )
	DECLARE_TASK( TASK_GNT_FACE_PLAYER )
	DECLARE_CONDITION( COND_GNT_PUSH )
	DECLARE_CONDITION( COND_GNT_UNSEEN )

#define GNT_HURT \
		"		COND_NEW_ENEMY" \
		"		COND_LIGHT_DAMAGE" \
		"		COND_HEAVY_DAMAGE"
#define GNT_NOISES \
		"		COND_HEAR_COMBAT" \
		"		COND_HEAR_BULLET_IMPACT" \
		"		COND_HEAR_DANGER" \
		"		COND_SMELL"
#define GNT_TURN_AND_TALK \
		"		TASK_GNT_IDEALYAW				0" \
		"		TASK_FACE_IDEAL					0" \
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_SIGNAL3" \
		"		TASK_GNT_EYECONTACT				0"

	DEFINE_SCHEDULE( SCHED_GNT_RESPONSE,
		"	Tasks"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"		TASK_WAIT						0.5"
		"		TASK_GNT_EYECONTACT				0"
		"		TASK_GNT_RESPOND				0"
		GNT_TURN_AND_TALK
		"	Interrupts"
		GNT_HURT )
	DEFINE_SCHEDULE( SCHED_GNT_SPEAK,
		"	Tasks"
		"		TASK_GNT_SPEAK					0"
		GNT_TURN_AND_TALK
		"		TASK_WAIT_RANDOM				0.5"
		"	Interrupts"
		"		COND_GNT_PUSH"
		GNT_HURT )
	DEFINE_SCHEDULE( SCHED_GNT_SPEAK_WAIT,
		"	Tasks"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_SIGNAL3"
		"		TASK_GNT_SPEAK					0"
		"		TASK_GNT_EYECONTACT				0"
		"		TASK_WAIT						2"
		"	Interrupts"
		"		COND_GNT_PUSH"
		GNT_HURT )
#define GNT_TRY_HELLO \
		"		TASK_GNT_HELLO					0" \
		"		TASK_GNT_EYECONTACT				0" \
		"		TASK_WAIT						0.5"
	DEFINE_SCHEDULE( SCHED_GNT_HELLO,
		"	Tasks"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_SIGNAL3"
		GNT_TRY_HELLO
		GNT_TRY_HELLO
		GNT_TRY_HELLO
		GNT_TRY_HELLO
		"	Interrupts"
		"		COND_GNT_PUSH"
		"		COND_HEAR_COMBAT"
		"		COND_HEAR_BULLET_IMPACT"
		"		COND_PROVOKED"
		GNT_HURT )
	DEFINE_SCHEDULE( SCHED_GNT_STOP_SHOOTING,
		"	Tasks"
		"		TASK_GNT_STOP_SHOOTING			0"
		"	Interrupts"
		GNT_HURT )
	DEFINE_SCHEDULE( SCHED_GNT_MOVE_AWAY,
		"	Tasks"
		"		TASK_SET_FAIL_SCHEDULE			SCHEDULE:SCHED_GNT_MOVE_AWAY_FAIL"
		"		TASK_STORE_LASTPOSITION			0"
		"		TASK_GNT_MOVE_AWAY_PATH			100"
		"		TASK_GNT_WALK_PATH_FOR_UNITS	100"
		"		TASK_STOP_MOVING				0"
		"		TASK_GNT_FACE_PLAYER			0.5"
		"	Interrupts" )
	DEFINE_SCHEDULE( SCHED_GNT_MOVE_AWAY_FAIL,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_GNT_FACE_PLAYER			0.5"
		"	Interrupts" )
#define GNT_WATCHES \
		"	Interrupts" \
		"		COND_GNT_PUSH" \
		"		COND_GNT_UNSEEN" \
		"		COND_PROVOKED" \
		GNT_NOISES \
		GNT_HURT
	DEFINE_SCHEDULE( SCHED_GNT_WATCH,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"		TASK_GNT_LOOK_AT_CLIENT			6"
		GNT_WATCHES )
	DEFINE_SCHEDULE( SCHED_GNT_WATCH_STARE,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"		TASK_GNT_CLIENT_STARE			6"
		"		TASK_GNT_STARE					0"
		GNT_TURN_AND_TALK
		GNT_WATCHES )
	DEFINE_SCHEDULE( SCHED_GNT_EYECONTACT,
		"	Tasks"
		GNT_TURN_AND_TALK
		"	Interrupts"
		"		COND_GNT_PUSH"
		GNT_HURT )
	DEFINE_SCHEDULE( SCHED_GNT_STAND,
		"	Tasks"
		"		TASK_STOP_MOVING				0"
		"		TASK_SET_ACTIVITY				ACTIVITY:ACT_IDLE"
		"		TASK_WAIT						2"
		"		TASK_GNT_HEADRESET				0"
		"	Interrupts"
		"		COND_GNT_PUSH"
		"		COND_PROVOKED"
		GNT_NOISES
		GNT_HURT )
AI_END_CUSTOM_NPC()
