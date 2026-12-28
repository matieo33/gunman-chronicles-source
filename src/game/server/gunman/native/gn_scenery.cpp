// Things of the maps that turn, spark, sound and stand about: bmodels.cpp, buttons.cpp, speakers.cpp, triggers.cpp, healthkit.cpp,
// sphereexplosion.cpp, ourano.cpp, genericmonster.cpp and scripted.cpp of the original
#include "cbase.h"
#include "ai_hull.h"
#include "player.h"
#include "te_effect_dispatch.h"
#include "gn_explosive.h"
#include "gn_monster.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

//-----------------------------------------------------------------------------
// func_rotating: CFuncRotating
//-----------------------------------------------------------------------------
class CGnRotating : public CBaseEntity
{
	DECLARE_CLASS( CGnRotating, CBaseEntity );
	DECLARE_DATADESC();
public:
	enum { INSTANT = 1, BACKWARDS = 2, Z_AXIS = 4, X_AXIS = 8, SPINS_UP = 16, HURT = 32, NOTSOLID = 64, SMALL = 128, MEDIUM = 256 };
	virtual void Precache()
	{
		if ( m_noise == NULL_STRING || !*STRING( m_noise ) )
			m_noise = AllocPooledString( m_sounds >= 1 && m_sounds <= 5 ? UTIL_VarArgs( "fans/fan%d.wav", m_sounds ) : "common/null.wav" );
		PrecacheSound( STRING( m_noise ) );
	}
	virtual void Spawn()
	{
		Precache();
		m_volume = m_volume == 0 ? 1 : clamp( m_volume / 10, 0.0f, 1.0f );
		m_friction = m_friction == 0 ? 1 : m_friction / 100;
		m_attenuation = HasSpawnFlags( SMALL ) ? 2 : HasSpawnFlags( MEDIUM ) ? 1.25f : 0.8f;	// ATTN_IDLE, ATTN_STATIC, ATTN_NORM
		m_axis = HasSpawnFlags( Z_AXIS ) ? QAngle( 0, 0, 1 ) : HasSpawnFlags( X_AXIS ) ? QAngle( 1, 0, 0 ) : QAngle( 0, 1, 0 );
		if ( HasSpawnFlags( BACKWARDS ) )
			m_axis = -m_axis;
		m_flSpeed = MAX( m_flSpeed, 0 );
		SetModel( STRING( GetModelName() ) );
		SetSolid( SOLID_BSP );
		if ( HasSpawnFlags( NOTSOLID ) )
			AddSolidFlags( FSOLID_NOT_SOLID );
		SetMoveType( MOVETYPE_PUSH );
		SetMoveDoneTime( 1e6f );
		if ( HasSpawnFlags( INSTANT ) )
		{
			SetThink( &CGnRotating::Toggle );
			SetNextThink( gpGlobals->curtime + 1.5f );
		}
	}
	virtual void OnRestore()
	{
		BaseClass::OnRestore();
		if ( Spins() )											// make sure we restart the sound
		{
			SetThink( &CGnRotating::SpinUp );
			SetNextThink( gpGlobals->curtime + 1.5f );
		}
	}
	virtual void Touch( CBaseEntity *other )					// HurtTouch
	{
		if ( !HasSpawnFlags( HURT ) || other->m_takedamage == DAMAGE_NO )
			return;
		const QAngle spin = GetLocalAngularVelocity();
		m_damage = Vector( spin.x, spin.y, spin.z ).Length() / 10;
		other->TakeDamage( CTakeDamageInfo( this, this, m_damage, DMG_CRUSH ) );
		Vector away = other->WorldSpaceCenter() - WorldSpaceCenter();
		VectorNormalize( away );
		other->SetAbsVelocity( away * m_damage );
	}
	virtual void Blocked( CBaseEntity *other ) { other->TakeDamage( CTakeDamageInfo( this, this, m_damage, DMG_CRUSH ) ); }
	void InputToggle( inputdata_t & ) { Toggle(); }
	void Toggle()												// RotatingUse
	{
		SetNextThink( gpGlobals->curtime + 0.1f );
		if ( Spins() )
			SetThink( &CGnRotating::SpinDown );
		else if ( HasSpawnFlags( SPINS_UP ) )
		{
			GN_Sound( this, CHAN_STATIC, STRING( m_noise ), 0.01f, m_attenuation, 30 );
			SetThink( &CGnRotating::SpinUp );
		}
		else
		{
			GN_Sound( this, CHAN_STATIC, STRING( m_noise ), m_volume, m_attenuation, 100 );
			SetLocalAngularVelocity( m_axis * m_flSpeed );
			SetThink( NULL );
		}
	}
	void SpinUp()
	{
		SetNextThink( gpGlobals->curtime + 0.1f );
		const float now = Along() + m_flSpeed * m_friction;
		SetLocalAngularVelocity( m_axis * MIN( now, m_flSpeed ) );
		if ( (int)now < (int)m_flSpeed )
			return Ramp();
		SetLocalAngularVelocity( m_axis * m_flSpeed );
		GN_Loop( this, STRING( m_noise ), m_volume, m_attenuation, 100 );
		SetThink( NULL );
	}
	void SpinDown()
	{
		SetNextThink( gpGlobals->curtime + 0.1f );
		const float now = Along() - m_flSpeed * m_friction;
		SetLocalAngularVelocity( m_axis * MAX( now, 0 ) );
		if ( now > 0 )
			return Ramp();
		GN_StopSound( this, CHAN_STATIC, STRING( m_noise ) );
		SetThink( NULL );
	}

private:
	bool Spins() { return GetLocalAngularVelocity() != vec3_angle; }
	float Along()
	{
		const QAngle spin = GetLocalAngularVelocity();
		return spin.x * m_axis.x + spin.y * m_axis.y + spin.z * m_axis.z;
	}
	void Ramp()													// RampPitchVol
	{
		const float part = m_flSpeed > 0 ? (int)Along() / (float)MAX( (int)m_flSpeed, 1 ) : 0;
		const int pitch = 30 + 70 * part;
		GN_Loop( this, STRING( m_noise ), m_volume * part, m_attenuation, pitch == 100 ? 99 : pitch );
	}
	QAngle m_axis;
	string_t m_noise;
	int m_sounds;
	float m_volume, m_friction, m_attenuation, m_damage;
};
LINK_ENTITY_TO_CLASS( gn_rotating, CGnRotating );
BEGIN_DATADESC( CGnRotating )
	DEFINE_KEYFIELD( m_noise, FIELD_SOUNDNAME, "message" ),
	DEFINE_KEYFIELD( m_sounds, FIELD_INTEGER, "sounds" ),
	DEFINE_KEYFIELD( m_volume, FIELD_FLOAT, "volume" ),
	DEFINE_KEYFIELD( m_friction, FIELD_FLOAT, "fanfriction" ),
	DEFINE_KEYFIELD( m_damage, FIELD_FLOAT, "dmg" ),
	DEFINE_FIELD( m_attenuation, FIELD_FLOAT ),
	DEFINE_FIELD( m_axis, FIELD_VECTOR ),
	DEFINE_FUNCTION( Toggle ),
	DEFINE_FUNCTION( SpinUp ),
	DEFINE_FUNCTION( SpinDown ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Toggle", InputToggle ),
END_DATADESC()

void GN_DoSpark( CBaseEntity *entity, const Vector &at )			// DoSpark, buttons.cpp: env_spark and the buttons that spark while they are off
{
	GN_Sparks( at );
	GN_Sound( entity, CHAN_VOICE, UTIL_VarArgs( "buttons/spark%d.wav", random->RandomInt( 1, 6 ) ), random->RandomFloat( 0.25f, 0.75f ) * 0.4f );
}

//-----------------------------------------------------------------------------
// env_spark: CEnvSpark
//-----------------------------------------------------------------------------
class CGnSpark : public CPointEntity
{
	DECLARE_CLASS( CGnSpark, CPointEntity );
	DECLARE_DATADESC();
public:
	enum { SWITCHED = 32, STARTS_ON = 64 };
	virtual void Spawn()
	{
		if ( m_delay <= 0 )
			m_delay = 1.5f;
		m_on = !HasSpawnFlags( SWITCHED ) || HasSpawnFlags( STARTS_ON );
		if ( m_on )
			Again( 1.5f );
	}
	void InputToggle( inputdata_t & )
	{
		if ( !HasSpawnFlags( SWITCHED ) )
			return;
		m_on = !m_on;
		if ( m_on )
			Again( m_delay );
		else
			SetThink( NULL );
	}
	void Spark()
	{
		Again( m_delay );
		GN_DoSpark( this, GetAbsOrigin() );
	}
private:
	void Again( float most )
	{
		SetThink( &CGnSpark::Spark );
		SetNextThink( gpGlobals->curtime + 0.1f + random->RandomFloat( 0, most ) );
	}
	float m_delay;
	bool m_on;
};
LINK_ENTITY_TO_CLASS( gn_spark, CGnSpark );
BEGIN_DATADESC( CGnSpark )
	DEFINE_KEYFIELD( m_delay, FIELD_FLOAT, "MaxDelay" ),
	DEFINE_FIELD( m_on, FIELD_BOOLEAN ),
	DEFINE_FUNCTION( Spark ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Toggle", InputToggle ),
END_DATADESC()

//-----------------------------------------------------------------------------
// targ_speaker: CTarg_Speaker. Sic: no key sets its volume
//-----------------------------------------------------------------------------
class CGnTargSpeaker : public CPointEntity
{
	DECLARE_CLASS( CGnTargSpeaker, CPointEntity );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		if ( m_sound != NULL_STRING )
			PrecacheSound( STRING( m_sound ) );
	}
	virtual void Spawn()
	{
		Precache();
		if ( m_sound == NULL_STRING )
			UTIL_Remove( this );
	}
	void InputSpeak( inputdata_t & ) { GN_Sound( this, CHAN_VOICE, STRING( m_sound ), 1, 0.8f, 100 + random->RandomInt( -3, 3 ) ); }
private:
	string_t m_sound;
};
LINK_ENTITY_TO_CLASS( targ_speaker, CGnTargSpeaker );
BEGIN_DATADESC( CGnTargSpeaker )
	DEFINE_KEYFIELD( m_sound, FIELD_SOUNDNAME, "tsnoise" ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Speak", InputSpeak ),
END_DATADESC()

//-----------------------------------------------------------------------------
// random_trigger: CRand_Trigger
//-----------------------------------------------------------------------------
class CGnRandomTrigger : public CPointEntity
{
	DECLARE_CLASS( CGnRandomTrigger, CPointEntity );
	DECLARE_DATADESC();
public:
	CGnRandomTrigger()
	{
		m_wait = m_least = 5;
		m_most = 10;
	}
	virtual void Spawn() { Again(); }
	void InputToggle( inputdata_t & ) { m_on = !m_on; }
	void Fire()
	{
		if ( !m_on )
		{
			SetNextThink( gpGlobals->curtime + 0.1f );
			return;
		}
		m_onTrigger.FireOutput( this, this );
		Again();
	}
private:
	void Again()
	{
		SetThink( &CGnRandomTrigger::Fire );
		SetNextThink( gpGlobals->curtime + m_wait + random->RandomFloat( m_least, m_most ) );
	}
	float m_wait, m_least, m_most;
	bool m_on;
	COutputEvent m_onTrigger;
};
LINK_ENTITY_TO_CLASS( random_trigger, CGnRandomTrigger );
BEGIN_DATADESC( CGnRandomTrigger )
	DEFINE_KEYFIELD( m_wait, FIELD_FLOAT, "wait" ),
	DEFINE_KEYFIELD( m_least, FIELD_FLOAT, "random_min" ),
	DEFINE_KEYFIELD( m_most, FIELD_FLOAT, "random_max" ),
	DEFINE_KEYFIELD( m_on, FIELD_BOOLEAN, "start_state" ),
	DEFINE_FUNCTION( Fire ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Toggle", InputToggle ),
	DEFINE_OUTPUT( m_onTrigger, "OnTrigger" ),
END_DATADESC()

//-----------------------------------------------------------------------------
// target_cdaudio: CTargetCDAudio
//-----------------------------------------------------------------------------
class CGnCdAudio : public CPointEntity
{
	DECLARE_CLASS( CGnCdAudio, CPointEntity );
	DECLARE_DATADESC();
public:
	virtual void Spawn()
	{
		if ( m_radius <= 0 )
			return;
		SetThink( &CGnCdAudio::Watch );
		SetNextThink( gpGlobals->curtime + 1 );
	}
	void Watch()
	{
		CBasePlayer *player = UTIL_GetLocalPlayer();
		SetNextThink( gpGlobals->curtime + 0.5f );
		if ( player && ( player->WorldSpaceCenter() - GetAbsOrigin() ).Length() <= m_radius )
			Play();
	}
	void InputPlay( inputdata_t & ) { Play(); }
private:
	void Play()
	{
		CBasePlayer *player = UTIL_GetLocalPlayer();
		if ( player && m_iHealth >= -1 && m_iHealth <= 30 )		// PlayCDTrack
			engine->ClientCommand( player->edict(), m_iHealth == -1 ? "cd pause\n" : "cd play %3d\n", (int)m_iHealth );
		UTIL_Remove( this );
	}
	float m_radius;
};
LINK_ENTITY_TO_CLASS( gn_cdaudio, CGnCdAudio );
BEGIN_DATADESC( CGnCdAudio )
	DEFINE_KEYFIELD( m_radius, FIELD_FLOAT, "radius" ),
	DEFINE_FUNCTION( Watch ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Play", InputPlay ),
END_DATADESC()

//-----------------------------------------------------------------------------
// func_healthcharger: CWallHealth. It fills up again in multiplayer only
//-----------------------------------------------------------------------------
class CGnHealthCharger : public CBaseEntity
{
	DECLARE_CLASS( CGnHealthCharger, CBaseEntity );
	DECLARE_DATADESC();
public:
	virtual int ObjectCaps() { return BaseClass::ObjectCaps() | FCAP_CONTINUOUS_USE; }
	virtual void Precache()
	{
		static const char *const sounds[] = { "medshot4", "medshotno1", "medcharge4", "mayancharger_deny", "mayancharger_loop", "mayancharger_start" };
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( UTIL_VarArgs( "items/%s.wav", sounds[i] ) );
	}
	virtual void Spawn()
	{
		Precache();
		SetModel( STRING( GetModelName() ) );
		SetSolid( SOLID_BSP );
		SetMoveType( MOVETYPE_PUSH );
		m_juice = GN_Skill( "sk_healthcharger" );
	}
	virtual void Use( CBaseEntity *activator, CBaseEntity *, USE_TYPE, float )
	{
		CBasePlayer *player = ToBasePlayer( activator );
		if ( !player )
			return;
		const bool mayan = Mayan();
		if ( m_juice <= 0 )
		{
			SetTextureFrameIndex( 1 );
			Off();
		}
		if ( m_juice <= 0 || !player->IsSuitEquipped() )
		{
			if ( m_soundTime <= gpGlobals->curtime )
			{
				m_soundTime = gpGlobals->curtime + 0.62f;
				GN_Sound( this, CHAN_ITEM, mayan ? "items/mayancharger_deny.wav" : "items/medshotno1.wav" );
			}
			return;
		}
		SetThink( &CGnHealthCharger::Off );
		SetNextThink( gpGlobals->curtime + 0.25f );
		if ( m_nextCharge >= gpGlobals->curtime )
			return;
		if ( !m_on )
		{
			m_on = 1;
			GN_Sound( this, CHAN_ITEM, mayan ? "items/mayancharger_start.wav" : "items/medshot4.wav" );
			m_soundTime = gpGlobals->curtime + 0.56f;
		}
		if ( m_on == 1 && m_soundTime <= gpGlobals->curtime )
		{
			m_on = 2;
			GN_Sound( this, CHAN_STATIC, Hum() );
		}
		if ( player->TakeHealth( 1, DMG_GENERIC ) )
			m_juice--;
		m_nextCharge = gpGlobals->curtime + 0.1f;
	}
	void Off()
	{
		if ( m_on > 1 )
			GN_StopSound( this, CHAN_STATIC, Hum() );
		m_on = 0;
		SetThink( NULL );
	}
private:
	static bool Mayan() { return Q_stristr( STRING( gpGlobals->mapname ), "mayan" ) != NULL; }
	static const char *Hum() { return Mayan() ? "items/mayancharger_loop.wav" : "items/medcharge4.wav"; }
	int m_juice, m_on;
	float m_soundTime, m_nextCharge;
};
LINK_ENTITY_TO_CLASS( gn_healthcharger, CGnHealthCharger );
BEGIN_DATADESC( CGnHealthCharger )
	DEFINE_FIELD( m_juice, FIELD_INTEGER ),
	DEFINE_FIELD( m_on, FIELD_INTEGER ),
	DEFINE_FIELD( m_soundTime, FIELD_TIME ),
	DEFINE_FIELD( m_nextCharge, FIELD_TIME ),
	DEFINE_FUNCTION( Off ),
END_DATADESC()

//-----------------------------------------------------------------------------
// sphere_explosion: CSphereExplosion
//-----------------------------------------------------------------------------
class CGnSphereExplosion : public CPointEntity
{
	DECLARE_CLASS( CGnSphereExplosion, CPointEntity );
	DECLARE_DATADESC();
public:
	void InputExplode( inputdata_t & )
	{
		GN_ShowSphere( GetAbsOrigin(), m_radius, m_step, m_light, m_fade, ( m_tracers ? GN_TRACERS : 0 ) | ( m_shockwave ? GN_SHOCKWAVE : 0 ) | ( m_implosion ? GN_IMPLODES : 0 ),
			m_shake, m_fadeTime, m_holdTime );
		UTIL_Remove( this );
	}
private:
	float m_radius, m_step, m_light, m_shake, m_fadeTime, m_holdTime;
	int m_fade, m_tracers, m_shockwave, m_implosion;
};
LINK_ENTITY_TO_CLASS( sphere_explosion, CGnSphereExplosion );
BEGIN_DATADESC( CGnSphereExplosion )
	DEFINE_KEYFIELD( m_radius, FIELD_FLOAT, "maxradius" ),
	DEFINE_KEYFIELD( m_step, FIELD_FLOAT, "radiusstep" ),
	DEFINE_KEYFIELD( m_light, FIELD_FLOAT, "trans" ),
	DEFINE_KEYFIELD( m_fade, FIELD_INTEGER, "transstep" ),
	DEFINE_KEYFIELD( m_tracers, FIELD_INTEGER, "numtracers" ),
	DEFINE_KEYFIELD( m_shockwave, FIELD_INTEGER, "shockwave" ),
	DEFINE_KEYFIELD( m_implosion, FIELD_INTEGER, "implosion" ),
	DEFINE_KEYFIELD( m_shake, FIELD_FLOAT, "shakeduration" ),
	DEFINE_KEYFIELD( m_fadeTime, FIELD_FLOAT, "fadetime" ),
	DEFINE_KEYFIELD( m_holdTime, FIELD_FLOAT, "fadeholdtime" ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Explode", InputExplode ),
END_DATADESC()

//-----------------------------------------------------------------------------
// decore_nest: CNest
//-----------------------------------------------------------------------------
class CGnNest : public CGnMonster
{
	DECLARE_CLASS( CGnNest, CGnMonster );
	DECLARE_DATADESC();
public:
	virtual int ObjectCaps() { return FCAP_ACROSS_TRANSITION | ( m_used ? 0 : FCAP_ONOFF_USE ); }
	virtual GnKind Kind() { return m_lifeState == LIFE_ALIVE ? GN_PLAYER_ALLY : GN_NONE; }
	virtual void Precache()
	{
		PrecacheModel( "models/ornest.mdl" );
		PrecacheSound( "ourano/eggs_crack1.wav" );
		PrecacheSound( "ourano/eggs_crack2.wav" );
		engine->PrecacheDecal( "decals/gunman/egg1" );
		engine->PrecacheDecal( "decals/gunman/egg2" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Prepare( "models/ornest.mdl", HULL_WIDE_SHORT );
		UTIL_SetSize( this, Vector( -32, -32, 0 ), Vector( 32, 32, 16 ) );
		SetMoveType( MOVETYPE_NONE );
		AddFlag( FL_NPC );
		m_takedamage = DAMAGE_YES;
		m_iHealth = m_iMaxHealth = 12;
		SetBloodColor( DONT_BLEED );
		UTIL_DropToFloor( this, MASK_SOLID );
		ResetSequence( 0 );
	}
	virtual void Think() {}
	virtual void Use( CBaseEntity *activator, CBaseEntity *, USE_TYPE, float )	// a player who uses it eats an egg
	{
		if ( m_used || !activator )
			return;
		activator->TakeHealth( random->RandomInt( 40, 60 ), DMG_GENERIC );
		CallForHelp( "monster_ourano", 512 );
		m_nBody = 1;
		m_iHealth = -1;
		m_used = true;
		Crack( random->RandomInt( 1, 2 ) );
	}
	virtual void Touch( CBaseEntity * ) { CallForHelp( "monster_ourano", 512 ); }
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		CallForHelp( "monster_ourano", 512 );
		m_iHealth -= info.GetDamage();
		if ( m_iHealth <= 0 && ( info.GetDamageType() & DMG_ALWAYSGIB || ( m_iHealth < -30 && !( info.GetDamageType() & DMG_NEVERGIB ) ) ) )
		{
			trace_t tr;											// GibMonster: no gibs, just egg splats on the floor
			UTIL_TraceLine( GetAbsOrigin() + Vector( 0, 0, 16 ), GetAbsOrigin() - Vector( 0, 0, 16 ), MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
			CBroadcastRecipientFilter all;
			for ( int i = 1; i <= 2 && tr.fraction < 1 && tr.m_pEnt; i++ )
				te->Decal( all, 0, &tr.endpos, &tr.startpos, tr.m_pEnt->entindex(), 0, engine->PrecacheDecal( UTIL_VarArgs( "decals/gunman/egg%d", i ) ) );
			Crack( 2 );
			UTIL_Remove( this );
			return 1;
		}
		const bool dies = m_iHealth < 0 && m_lifeState != LIFE_DEAD;
		if ( dies )
		{
			m_nBody = 1;
			m_lifeState = LIFE_DEAD;
		}
		Crack( dies ? 2 : 1 );
		return 1;
	}
private:
	void Crack( int which ) { GN_Sound( this, CHAN_BODY, UTIL_VarArgs( "ourano/eggs_crack%d.wav", which ) ); }
	bool m_used;
};
LINK_ENTITY_TO_CLASS( decore_nest, CGnNest );
BEGIN_DATADESC( CGnNest )
	DEFINE_FIELD( m_used, FIELD_BOOLEAN ),
END_DATADESC()

//-----------------------------------------------------------------------------
// monster_generic, CGenericMonster, and monster_furniture, CFurniture: models for the scripts to move
//-----------------------------------------------------------------------------
class CGnPuppet : public CGnMonster
{
	DECLARE_CLASS( CGnPuppet, CGnMonster );
public:
	enum { FLAG_NOTSOLID = 4, FLAG_POINT = 32 };
	virtual void Precache()
	{
		PrecacheModel( STRING( GetModelName() ) );
		BaseClass::Precache();
	}
	virtual float MaxYawSpeed() { return m_furniture ? 0 : 90; }
	virtual void Spawn()
	{
		Precache();
		m_furniture = FClassnameIs( this, "gn_furniture" );
		const bool point = !m_furniture && HasSpawnFlags( FLAG_POINT ), solid = !m_furniture && !point && !HasSpawnFlags( FLAG_NOTSOLID );
		RemoveSpawnFlags( ~3 );									// the others mean something else in Source
		Prepare( STRING( GetModelName() ), HULL_HUMAN );
		SetBloodColor( m_furniture ? DONT_BLEED : BLOOD_COLOR_RED );
		m_iHealth = m_furniture ? 80000 : 8;
		m_flFieldOfView = 0.5f;
		NPCInit();
		if ( m_furniture )
			SetMoveType( MOVETYPE_NONE );
		else if ( point )
			SetMoveType( MOVETYPE_FLY );
		if ( m_furniture || point )
			UTIL_SetSize( this, vec3_origin, vec3_origin );
		if ( !solid )
			AddSolidFlags( FSOLID_NOT_SOLID );
		if ( FClassnameIs( this, "monster_flashlight" ) )
			SetBodygroup( 2, 1 );
		m_takedamage = solid || m_furniture ? DAMAGE_YES : DAMAGE_NO;
	}
	virtual int GetSoundInterests() { return SOUND_NONE; }
private:
	bool m_furniture;
};
LINK_ENTITY_TO_CLASS( gn_generic, CGnPuppet );
LINK_ENTITY_TO_CLASS( gn_furniture, CGnPuppet );
LINK_ENTITY_TO_CLASS( monster_flashlight, CGnPuppet );				// CFlashlightMonster
