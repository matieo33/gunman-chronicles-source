// Entities of the trial map that Source has not got, or has in another way. Each follows the original's class of that name.
#include "cbase.h"
#include "items.h"
#include "triggers.h"
#include "func_tank.h"
#include "gib.h"
#include "soundent.h"
#include "te_effect_dispatch.h"
#include "engine/IEngineSound.h"
#include "gunman/native/gn_native.h"
#include "gn_level.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

//-----------------------------------------------------------------------------
// func_pendulum: CPendulum, bmodels.cpp
//-----------------------------------------------------------------------------
class CGnPendulum : public CBaseEntity
{
	DECLARE_CLASS( CGnPendulum, CBaseEntity );
	DECLARE_DATADESC();
public:
	enum { START_ON = 1, PASSABLE = 8, ROLL = 64, PITCH_ = 128 };

	virtual void Spawn()
	{
		m_way = HasSpawnFlags( ROLL ) ? QAngle( 0, 0, 1 ) : HasSpawnFlags( PITCH_ ) ? QAngle( 1, 0, 0 ) : QAngle( 0, 1, 0 );
		SetSolid( HasSpawnFlags( PASSABLE ) ? SOLID_NONE : SOLID_VPHYSICS );
		if ( HasSpawnFlags( PASSABLE ) )
			AddSolidFlags( FSOLID_NOT_SOLID );
		SetMoveType( MOVETYPE_PUSH );
		SetModel( STRING( GetModelName() ) );
		if ( !m_distance )
			return;
		if ( !m_speed )
			m_speed = 100;
		m_acceleration = m_speed * m_speed / ( 2 * fabs( m_distance ) );
		m_max = m_speed;
		m_center = GetLocalAngles() + m_way * ( m_distance * 0.5f );
		m_speed = 0;
		CreateVPhysics();
		if ( HasSpawnFlags( START_ON ) )
		{
			SetThink( &CGnPendulum::Start );
			SetNextThink( gpGlobals->curtime + 0.1f );
		}
	}
	virtual bool CreateVPhysics()
	{
		VPhysicsInitShadow( false, false );
		return true;
	}
	void Start() { Toggle(); }
	void Toggle()											// PendulumUse
	{
		if ( m_speed )
		{
			m_speed = 0;
			SetLocalAngularVelocity( vec3_angle );
			SetThink( NULL );
			return;
		}
		m_last = gpGlobals->curtime;
		SetThink( &CGnPendulum::Swing );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	void Swing()
	{
		const QAngle from = GetLocalAngles() - m_center;
		const float delta = from.x * m_way.x + from.y * m_way.y + from.z * m_way.z;
		const float time = gpGlobals->curtime - m_last;
		m_last = gpGlobals->curtime;
		m_speed += delta > 0 ? -m_acceleration * time : m_acceleration * time;
		m_speed = clamp( m_speed, -m_max, m_max );
		SetLocalAngularVelocity( m_way * m_speed );
		SetNextThink( gpGlobals->curtime + 0.1f );
		SetMoveDoneTime( 1e6f );							// or the engine stops a pusher
		if ( m_damp )
		{
			m_max -= m_damp * m_max * time;
			if ( m_max < 30 )
			{
				SetLocalAngles( m_center );
				m_speed = 0;
				SetLocalAngularVelocity( vec3_angle );
				SetThink( NULL );
			}
		}
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float ) { Toggle(); }
	void InputToggle( inputdata_t & ) { Toggle(); }

private:
	QAngle m_way, m_center;
	float m_distance, m_speed, m_acceleration, m_max, m_damp, m_last;
};
LINK_ENTITY_TO_CLASS( func_pendulum, CGnPendulum );
BEGIN_DATADESC( CGnPendulum )
	DEFINE_FIELD( m_way, FIELD_VECTOR ),
	DEFINE_FIELD( m_center, FIELD_VECTOR ),
	DEFINE_KEYFIELD( m_distance, FIELD_FLOAT, "distance" ),
	DEFINE_KEYFIELD( m_speed, FIELD_FLOAT, "speed" ),
	DEFINE_KEYFIELD( m_damp, FIELD_FLOAT, "damp" ),
	DEFINE_FIELD( m_acceleration, FIELD_FLOAT ),
	DEFINE_FIELD( m_max, FIELD_FLOAT ),
	DEFINE_FIELD( m_last, FIELD_TIME ),
	DEFINE_FUNCTION( Start ),
	DEFINE_FUNCTION( Swing ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Toggle", InputToggle ),
END_DATADESC()

//-----------------------------------------------------------------------------
// env_render: CRenderFxManager, effects.cpp
//-----------------------------------------------------------------------------
class CGnRender : public CPointEntity
{
	DECLARE_CLASS( CGnRender, CPointEntity );
	DECLARE_DATADESC();
public:
	enum { MASK_FX = 1, MASK_AMOUNT = 2, MASK_MODE = 4, MASK_COLOR = 8 };
	void InputTrigger( inputdata_t &data )
	{
		for ( CBaseEntity *to = NULL; ( to = gEntList.FindEntityByName( to, m_target ) ) != NULL; )
		{
			if ( !HasSpawnFlags( MASK_FX ) )
				to->m_nRenderFX = m_nRenderFX;
			if ( !HasSpawnFlags( MASK_AMOUNT ) )
				to->SetRenderColorA( GetRenderColor().a );
			if ( !HasSpawnFlags( MASK_MODE ) )
				to->SetRenderMode( GetRenderMode() );
			if ( !HasSpawnFlags( MASK_COLOR ) && to->GetSolid() != SOLID_VPHYSICS && to->GetSolid() != SOLID_BSP )
				to->SetRenderColor( GetRenderColor().r, GetRenderColor().g, GetRenderColor().b );	// the original draws brushes without colour
		}
	}
};
LINK_ENTITY_TO_CLASS( env_render, CGnRender );
BEGIN_DATADESC( CGnRender )
	DEFINE_INPUTFUNC( FIELD_VOID, "Trigger", InputTrigger ),
END_DATADESC()

//-----------------------------------------------------------------------------
// env_sound: CEnvSound, sound.cpp. The nearest one that the player sees gives the sound of the room until another takes over.
//-----------------------------------------------------------------------------
static EHANDLE s_room;
static int s_roomType;
class CGnRoom : public CPointEntity
{
	DECLARE_CLASS( CGnRoom, CPointEntity );
	DECLARE_DATADESC();
public:
	virtual void Spawn()
	{
		s_roomType = -1;
		SetThink( &CGnRoom::Check );
		SetNextThink( gpGlobals->curtime + random->RandomFloat( 0, 0.5f ) );
	}
	void Check()
	{
		SetNextThink( gpGlobals->curtime + 0.75f );
		CBasePlayer *player = UTIL_GetLocalPlayer();
		if ( !player )
			return;
		const float range = Range( player );
		CGnRoom *last = dynamic_cast<CGnRoom *>( s_room.Get() );
		if ( !range )
		{
			if ( last == this )
				s_room = NULL;								// keeps the sound, but anyone may change it
			return;
		}
		if ( last && last != this )
		{
			const float other = last->Range( player );
			if ( other && other <= range )
				return;
		}
		s_room = this;
		if ( s_roomType != m_type )
			enginesound->SetPlayerDSP( CSingleUserRecipientFilter( player ), s_roomType = m_type, false );
		SetNextThink( gpGlobals->curtime + 0.25f );
	}

private:
	float Range( CBasePlayer *player )						// 0: out of it, or not seen
	{
		const Vector to = player->EyePosition();
		const float range = ( to - GetAbsOrigin() ).Length();
		if ( range > m_radius )
			return 0;
		trace_t tr;
		UTIL_TraceLine( GetAbsOrigin(), to, MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
		return tr.fraction == 1 ? MAX( range, 0.01f ) : 0;
	}
	float m_radius;
	int m_type;
};
LINK_ENTITY_TO_CLASS( env_sound, CGnRoom );
BEGIN_DATADESC( CGnRoom )
	DEFINE_KEYFIELD( m_radius, FIELD_FLOAT, "radius" ),
	DEFINE_KEYFIELD( m_type, FIELD_INTEGER, "roomtype" ),
	DEFINE_FUNCTION( Check ),
END_DATADESC()

//-----------------------------------------------------------------------------
// random_speaker and player_speaker
//-----------------------------------------------------------------------------
class CGnRandomSpeaker : public CPointEntity
{
	DECLARE_CLASS( CGnRandomSpeaker, CPointEntity );
	DECLARE_DATADESC();
public:
	virtual void Precache() { PrecacheSound( STRING( m_sound ) ); }
	virtual void Spawn()
	{
		Precache();
		SetThink( &CGnRandomSpeaker::Speak );
		SetNextThink( gpGlobals->curtime + m_wait + random->RandomFloat( 0, m_random ) );
	}
	void Speak()
	{
		GN_Sound( this, CHAN_VOICE, STRING( m_sound ), clamp( m_volume, 0.0f, 1.0f ), 0.8f, 100 + random->RandomInt( -3, 3 ) );
		SetNextThink( gpGlobals->curtime + m_wait + random->RandomFloat( 0, m_random ) );
	}
private:
	string_t m_sound;
	float m_wait, m_random, m_volume;
};
LINK_ENTITY_TO_CLASS( random_speaker, CGnRandomSpeaker );
BEGIN_DATADESC( CGnRandomSpeaker )
	DEFINE_KEYFIELD( m_sound, FIELD_SOUNDNAME, "rsnoise" ),
	DEFINE_KEYFIELD( m_wait, FIELD_FLOAT, "wait" ),
	DEFINE_KEYFIELD( m_random, FIELD_FLOAT, "random" ),
	DEFINE_KEYFIELD( m_volume, FIELD_FLOAT, "volume" ),
	DEFINE_FUNCTION( Speak ),
END_DATADESC()

class CGnPlayerSpeaker : public CPointEntity
{
	DECLARE_CLASS( CGnPlayerSpeaker, CPointEntity );
	DECLARE_DATADESC();
public:
	void InputSpeak( inputdata_t & )
	{
		CBasePlayer *player = UTIL_GetLocalPlayer();
		if ( player )
			UTIL_EmitSoundSuit( player->edict(), STRING( m_sentence ) );
	}
private:
	string_t m_sentence;
};
LINK_ENTITY_TO_CLASS( player_speaker, CGnPlayerSpeaker );
BEGIN_DATADESC( CGnPlayerSpeaker )
	DEFINE_KEYFIELD( m_sentence, FIELD_STRING, "sentencegroup" ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Speak", InputSpeak ),
END_DATADESC()

//-----------------------------------------------------------------------------
// entity_spritegod: CSpriteGod, spritegod.cpp
//-----------------------------------------------------------------------------
class CGnSpriteGod : public CPointEntity
{
	DECLARE_CLASS( CGnSpriteGod, CPointEntity );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		char name[MAX_PATH];
		Q_strncpy( name, STRING( m_sprite ), sizeof( name ) );
		Q_SetExtension( name, ".vmt", sizeof( name ) );
		m_model = PrecacheModel( name );
	}
	virtual void Spawn()
	{
		Precache();
		Run( 0.1f );
	}
	virtual bool KeyValue( const char *key, const char *value )
	{
		if ( FStrEq( key, "spritex" ) )						// sic: "spritez" is never read, z takes x
			m_dir.x = m_dir.z = atof( value );
		else if ( FStrEq( key, "spritey" ) )
			m_dir.y = atof( value );
		else
			return BaseClass::KeyValue( key, value );
		return true;
	}
	void InputToggle( inputdata_t & )
	{
		m_on = !m_on;
		Run( m_frequency / 10 );							// sic: integer division
	}
	void Spew()
	{
		if ( !m_on )
			return;
		Vector dir = m_dir - GetAbsOrigin();
		VectorNormalize( dir );
		CPVSFilter filter( GetAbsOrigin() );
		te->SpriteSpray( filter, 0, &GetAbsOrigin(), &dir, m_model, m_speed, m_noise, m_count );
		Run( m_frequency / 10 );
	}
private:
	void Run( float time )
	{
		SetThink( m_on ? &CGnSpriteGod::Spew : NULL );
		SetNextThink( gpGlobals->curtime + time );
	}
	string_t m_sprite;
	int m_model, m_noise, m_speed, m_on, m_count, m_frequency;
	Vector m_dir;
};
LINK_ENTITY_TO_CLASS( entity_spritegod, CGnSpriteGod );
BEGIN_DATADESC( CGnSpriteGod )
	DEFINE_KEYFIELD( m_sprite, FIELD_STRING, "spritename" ),
	DEFINE_KEYFIELD( m_noise, FIELD_INTEGER, "spritenoise" ),
	DEFINE_KEYFIELD( m_speed, FIELD_INTEGER, "spritespeed" ),
	DEFINE_KEYFIELD( m_on, FIELD_INTEGER, "spritestartstate" ),
	DEFINE_KEYFIELD( m_count, FIELD_INTEGER, "spritecount" ),
	DEFINE_KEYFIELD( m_frequency, FIELD_INTEGER, "spritefreq" ),
	DEFINE_FIELD( m_dir, FIELD_VECTOR ),
	DEFINE_FUNCTION( Spew ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Toggle", InputToggle ),
END_DATADESC()

//-----------------------------------------------------------------------------
// gunman_cycler: a model with chosen parts
//-----------------------------------------------------------------------------
class CGnCycler : public CBaseAnimating
{
	DECLARE_CLASS( CGnCycler, CBaseAnimating );
	DECLARE_DATADESC();
public:
	virtual void Precache() { PrecacheModel( STRING( GetModelName() ) ); }
	virtual void Spawn()
	{
		Precache();
		SetModel( STRING( GetModelName() ) );
		SetSolid( SOLID_BBOX );
		SetMoveType( MOVETYPE_NONE );
		UTIL_SetSize( this, Vector( -16, -16, 0 ), Vector( 16, 16, 72 ) );
		for ( int i = 0; i < 3; i++ )
			if ( m_part[i] > 0 )
				SetBodygroup( i + 1, m_part[i] - 1 );
		ResetSequence( 0 );
		SetPlaybackRate( 1 );
		UseClientSideAnimation();
	}
private:
	int m_part[3];
};
LINK_ENTITY_TO_CLASS( gunman_cycler, CGnCycler );
BEGIN_DATADESC( CGnCycler )
	DEFINE_KEYFIELD( m_part[0], FIELD_INTEGER, "cyc_submodel1" ),
	DEFINE_KEYFIELD( m_part[1], FIELD_INTEGER, "cyc_submodel2" ),
	DEFINE_KEYFIELD( m_part[2], FIELD_INTEGER, "cyc_submodel3" ),
END_DATADESC()

//-----------------------------------------------------------------------------
// decore_cactus
//-----------------------------------------------------------------------------
class CGnCactus : public CBaseAnimating
{
	DECLARE_CLASS( CGnCactus, CBaseAnimating );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "models/cactus.mdl" );
		PrecacheModel( "models/cactusgib.mdl" );
	}
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/cactus.mdl" );
		SetSolid( SOLID_BBOX );
		SetMoveType( MOVETYPE_FLYGRAVITY );
		UTIL_SetSize( this, Vector( -16, -16, 0 ), Vector( 16, 16, 64 ) );
		m_takedamage = DAMAGE_YES;
		m_iHealth = 20;										// DecoreInit
		UTIL_DropToFloor( this, MASK_SOLID );
	}
	virtual int BloodColor() { return BLOOD_COLOR_YELLOW; }
	virtual void Touch( CBaseEntity *other )
	{
		if ( !other->IsPlayer() || gpGlobals->curtime < m_next )
			return;
		m_next = gpGlobals->curtime + 1;
		other->TakeDamage( CTakeDamageInfo( this, this, 1, DMG_SLASH ) );
	}
	virtual void Event_Killed( const CTakeDamageInfo &info )
	{
		for ( int i = 1; i < 16; i += 2 )
		{
			CGib *gib = CREATE_ENTITY( CGib, "gib" );
			gib->Spawn( "models/cactusgib.mdl", 25 );
			gib->SetAbsOrigin( GetAbsOrigin() + Vector( 0, 0, i ) );
			gib->SetModelScale( random->RandomFloat( 0.5f, 1.5f ) );
			gib->m_nBody = i % 3;
			gib->SetBloodColor( BLOOD_COLOR_YELLOW );
			gib->SetAbsVelocity( Vector( random->RandomFloat( -200, 200 ), random->RandomFloat( -200, 200 ), random->RandomFloat( 100, 300 ) ) );
			gib->SetLocalAngularVelocity( QAngle( random->RandomFloat( 100, 200 ), random->RandomFloat( 100, 300 ), 0 ) );
		}
		UTIL_Remove( this );
	}
private:
	float m_next;
};
LINK_ENTITY_TO_CLASS( decore_cactus, CGnCactus );
BEGIN_DATADESC( CGnCactus )
	DEFINE_FIELD( m_next, FIELD_TIME ),
END_DATADESC()

//-----------------------------------------------------------------------------
// func_tankcontrols: the box that one stands in to use a gun. Source's guns ask for such a box by name ("control_volume").
//-----------------------------------------------------------------------------
class CGnTankControls : public CBaseTrigger
{
	DECLARE_CLASS( CGnTankControls, CBaseTrigger );
public:
	virtual void Spawn()
	{
		BaseClass::Spawn();
		InitTrigger();
		AddSpawnFlags( SF_TRIGGER_ALLOW_CLIENTS );
	}
	virtual int ObjectCaps() { return BaseClass::ObjectCaps() | FCAP_IMPULSE_USE | FCAP_USE_IN_RADIUS; }
	virtual void Use( CBaseEntity *activator, CBaseEntity *caller, USE_TYPE type, float value )
	{
		CBaseEntity *tank = gEntList.FindEntityByName( NULL, m_target );
		if ( tank )
			tank->Use( activator, caller, type, value );
	}
};
LINK_ENTITY_TO_CLASS( func_tankcontrols, CGnTankControls );

//-----------------------------------------------------------------------------
// item_healthkit: CHealthKit, healthkit.cpp, and CItem, items.cpp: it lies where it fell and does not roll about
//-----------------------------------------------------------------------------
class CGnHealthKit : public CItem
{
	DECLARE_CLASS( CGnHealthKit, CItem );
public:
	virtual void Precache()
	{
		PrecacheModel( "models/w_medkit.mdl" );
		PrecacheSound( "items/smallmedkit1.wav" );
	}
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/w_medkit.mdl" );
		SetMoveType( MOVETYPE_FLYGRAVITY );
		SetSolid( SOLID_BBOX );
		AddSolidFlags( FSOLID_NOT_SOLID | FSOLID_TRIGGER );
		UTIL_SetSize( this, Vector( -16, -16, 0 ), Vector( 16, 16, 16 ) );
		SetTouch( &CItem::ItemTouch );
		UTIL_DropToFloor( this, MASK_SOLID );
	}
	virtual bool MyTouch( CBasePlayer *player )
	{
		if ( !player->TakeHealth( GN_Skill( "sk_healthkit" ), DMG_GENERIC ) )
			return false;
		GN_Sound( player, CHAN_ITEM, "items/smallmedkit1.wav" );
		UTIL_Remove( this );
		return true;
	}
};
LINK_ENTITY_TO_CLASS( item_gunman_healthkit, CGnHealthKit );
