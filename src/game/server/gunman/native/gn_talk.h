// Whoever talks: CTalkMonster, talkmonster.cpp of the original
#ifndef GN_TALK_H
#define GN_TALK_H

#include "gn_monster.h"

extern float g_gnTalkWait;									// CTalkMonster::g_talkWaitTime: until when everybody else keeps quiet

class CGnTalker : public CGnMonster
{
	DECLARE_CLASS( CGnTalker, CGnMonster );
	DECLARE_DATADESC();
protected:
	DEFINE_CUSTOM_AI;
public:
	virtual bool KeyValue( const char *key, const char *value );
	virtual void Precache();								// TalkInit
	virtual int Relation( CBaseEntity *target ) { return m_provoked && target && target->IsPlayer() ? GN_HATE : BaseClass::Relation( target ); }
	virtual int ObjectCaps() { return BaseClass::ObjectCaps() | FCAP_IMPULSE_USE; }
	virtual void Touch( CBaseEntity *other );
	virtual int TranslateSchedule( int schedule );
	virtual void StartTask( const Task_t *task );
	virtual void RunTask( const Task_t *task );
	virtual void PrescheduleThink();
	virtual void HandleAnimEvent( animevent_t *event );
	virtual int OnTakeDamage_Alive( const CTakeDamageInfo &info );
	virtual void Event_Killed( const CTakeDamageInfo &info );
	virtual bool CanPlaySentence( bool anyState ) { return anyState ? BaseClass::CanPlaySentence( anyState ) : OkToSpeak(); }
	virtual int PlayScriptedSentence( const char *sentence, float delay, float volume, soundlevel_t level, bool concurrent, CBaseEntity *listener );
	virtual void ResolveActivityToSequence( Activity activity, int &sequence, Activity &translated, Activity &weapon );

protected:
	enum Group { ANSWER, QUESTION, IDLE, STARE, USE_, UNUSE, STOP, NOSHOOT, HELLO, PHELLO, PIDLE, PQUESTION, PLHURT1, PLHURT2, PLHURT3, SMELL, WOUND, MORTAL, KILL, ATTACK, GROUPS };
	virtual int StandingIdle() { return SCHED_IDLE_STAND; }	// what stands in for slIdleStand
	virtual bool TurnsHead() { return true; }				// bits_CAP_TURN_HEAD
	bool Say( Group group, float time, float attenuation = 2 );	// PlaySentence
	bool Say( const char *sentence, float time, float attenuation );
	void Talk( float time ) { m_talkUntil = gpGlobals->curtime + ( time <= 0 ? 3 : time ); }
	void ShutUp() { GN_Sound( this, CHAN_VOICE, "common/null.wav", 1, 2 ); }	// SentenceStop
	bool IsTalking() const { return m_talkUntil > gpGlobals->curtime; }
	bool OkToSpeak();										// FOkToSpeak
	bool SayHello();										// FIdleHello
	void SaySomething();									// FIdleSpeak
	void TrySmellTalk();
	void TurnHead( const Vector &to );						// IdleHeadTurn
	int Pitch() { return m_pitch + random->RandomInt( 0, 3 ); }
	CGnTalker *NearestFriend();
	CBasePlayer *PlayerNearby();							// FindNearestFriend( TRUE )
	bool IsFriend( CBaseEntity *entity );
	template<class T> void ForFriends( T what );			// EnumFriends: those in a straight line from its feet

	int m_pitch;
	EHANDLE m_talksTo;										// m_hTalkTarget
	bool m_provoked, m_suspicious;							// bits_MEMORY_...
	float m_quiet;											// m_useTime: until when a script's sentence lasts

private:
	string_t m_groups[GROUPS];
	int m_said;												// m_bitsSaid
	int m_spoken;											// m_nSpeak
	float m_talkUntil, m_smelled;
};

enum
{
	SCHED_GNT_RESPONSE = LAST_SHARED_SCHEDULE,
	SCHED_GNT_SPEAK,
	SCHED_GNT_SPEAK_WAIT,
	SCHED_GNT_HELLO,
	SCHED_GNT_STOP_SHOOTING,
	SCHED_GNT_MOVE_AWAY,
	SCHED_GNT_MOVE_AWAY_FAIL,
	SCHED_GNT_WATCH,
	SCHED_GNT_WATCH_STARE,
	SCHED_GNT_EYECONTACT,
	SCHED_GNT_STAND,										// slIdleSciStand, slIdleGnStand
	LAST_GNT_SCHEDULE
};
enum
{
	TASK_GNT_RESPOND = LAST_SHARED_TASK,
	TASK_GNT_SPEAK,
	TASK_GNT_HELLO,
	TASK_GNT_HEADRESET,
	TASK_GNT_STOP_SHOOTING,
	TASK_GNT_STARE,
	TASK_GNT_LOOK_AT_CLIENT,
	TASK_GNT_CLIENT_STARE,
	TASK_GNT_EYECONTACT,
	TASK_GNT_IDEALYAW,
	TASK_GNT_MOVE_AWAY_PATH,
	TASK_GNT_WALK_PATH_FOR_UNITS,
	TASK_GNT_FACE_PLAYER,
	LAST_GNT_TASK
};
enum
{
	COND_GNT_PUSH = LAST_SHARED_CONDITION,
	COND_GNT_UNSEEN,
	LAST_GNT_CONDITION
};

#endif
