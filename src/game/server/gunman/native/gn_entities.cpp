// Entities of the trial maps that Source has not got, or has in another way. Each follows the original's class of that name.
#include "cbase.h"
#include "items.h"
#include "triggers.h"
#include "func_tank.h"
#include "gib.h"
#include "soundent.h"
#include "te_effect_dispatch.h"
#include "engine/IEngineSound.h"
#include "gunman/native/gn_native.h"
#include "gn_tank.h"
#include "model_types.h"
#include "gn_monster.h"
#include "gn_level.h"
#include "gn_weapon.h"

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
int GM_InThisWay( int submodel, int rendermode );				// gm_proxy.cpp
class CGnRender : public CPointEntity
{
	DECLARE_CLASS( CGnRender, CPointEntity );
	DECLARE_DATADESC();
public:
	enum { MASK_FX = 1, MASK_AMOUNT = 2, MASK_MODE = 4, MASK_COLOR = 8 };
	// How a brush blends is in its materials, so the map has it a second time for each other way (GM_InThisWay). It keeps its name: the collision goes by that
	static void Dress( CBaseEntity *to )
	{
		const char *name = STRING( to->GetModelName() );
		const bool brush = *name == '*';
		if ( brush )
			to->SetModelIndex( modelinfo->GetModelIndex( UTIL_VarArgs( "*%d", GM_InThisWay( atoi( name + 1 ), to->GetRenderMode() ) ) ) );
		if ( to->GetRenderMode() == kRenderNormal || ( brush && to->GetRenderMode() == kRenderTransAlpha ) )
			to->SetRenderColorA( 255 );								// the original doesn't look at the amount then
	}
	virtual void Activate()										// also after loading, which goes by the name
	{
		BaseClass::Activate();
		for ( CBaseEntity *to = NULL; ( to = gEntList.FindEntityByName( to, m_target ) ) != NULL; )
			if ( *STRING( to->GetModelName() ) == '*' && to->GetRenderMode() != kRenderNone )
				Dress( to );
	}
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
			if ( !HasSpawnFlags( MASK_COLOR ) && modelinfo->GetModelType( to->GetModel() ) == mod_sprite )
			{														// the original draws nothing else with a colour, and black as white
				const color32 c = GetRenderColor();
				const bool none = !c.r && !c.g && !c.b;
				to->SetRenderColor( none ? 255 : c.r, none ? 255 : c.g, none ? 255 : c.b );
			}
			Dress( to );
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
		{													// "room_type", as gm_host.cpp does. SetPlayerDSP would lay the whole echo over every sound
			CSingleUserRecipientFilter filter( player );
			filter.MakeReliable();
			enginesound->SetRoomType( filter, s_roomType = m_type );
		}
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
		if ( m_sound == NULL_STRING )							// sic: two in mayan1 name their sound with a key that the game spells "niose"
		{
			UTIL_Remove( this );
			return;
		}
		Precache();
		SetThink( &CGnRandomSpeaker::Speak );
		SetNextThink( gpGlobals->curtime + m_wait + random->RandomFloat( 0, m_random ) );
	}
	void Speak()
	{
		GN_Sound( this, CHAN_VOICE, STRING( m_sound ), m_volume > 1 || m_volume < 0 ? 1 : m_volume, 0.8f, 100 + random->RandomInt( -3, 3 ) );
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
			GN_Sound( player, CHAN_STATIC, STRING( m_sentence ) );	// a sentence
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
		Q_strncpy( m_name, STRING( m_sprite ), sizeof( m_name ) );
		Q_SetExtension( m_name, ".vmt", sizeof( m_name ) );
		PrecacheModel( m_name );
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
		GN_ShowSpray( GetAbsOrigin(), dir, m_name, m_count, ( m_speed & 255 ) * 2, m_noise / 100.0f );
		Run( m_frequency / 10 );
	}
private:
	void Run( float time )
	{
		SetThink( m_on ? &CGnSpriteGod::Spew : NULL );
		SetNextThink( gpGlobals->curtime + time );
	}
	string_t m_sprite;
	char m_name[MAX_PATH];
	int m_noise, m_speed, m_on, m_count, m_frequency;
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
			CGib *gib = GN_MakeGib( "models/cactusgib.mdl", i % 3, BLOOD_COLOR_YELLOW, 25 );
			gib->SetAbsOrigin( GetAbsOrigin() + Vector( 0, 0, i ) );
			gib->SetModelScale( random->RandomFloat( 0.5f, 1.5f ) );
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
// decore_prickle: a small plant
//-----------------------------------------------------------------------------
class CGnPrickle : public CBaseAnimating
{
	DECLARE_CLASS( CGnPrickle, CBaseAnimating );
public:
	virtual void Precache() { PrecacheModel( "models/prickle.mdl" ); }
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/prickle.mdl" );
		SetSolid( SOLID_BBOX );
		SetMoveType( MOVETYPE_FLYGRAVITY );
		UTIL_SetSize( this, Vector( -8, -8, 0 ), Vector( 8, 8, 8 ) );
		m_nSkin = random->RandomInt( 0, 1 );
		m_takedamage = DAMAGE_YES;
		m_iHealth = 20;
		UTIL_DropToFloor( this, MASK_SOLID );
	}
	virtual int BloodColor() { return BLOOD_COLOR_YELLOW; }
};
LINK_ENTITY_TO_CLASS( decore_prickle, CGnPrickle );

//-----------------------------------------------------------------------------
// func_monsterclip: holds the monsters that ask for it and nothing else, see CGnMonster::Activate
//-----------------------------------------------------------------------------
class CGnMonsterClip : public CBaseEntity
{
	DECLARE_CLASS( CGnMonsterClip, CBaseEntity );
public:
	virtual void Spawn()
	{
		SetModel( STRING( GetModelName() ) );
		SetSolid( SOLID_BSP );
		AddSolidFlags( FSOLID_CUSTOMRAYTEST );				// shots and sight go through, see TestCollision
		SetMoveType( MOVETYPE_NONE );
		AddEffects( EF_NODRAW );
	}
	virtual int UpdateTransmitState() { return SetTransmitState( FL_EDICT_DONTSEND ); }
	virtual bool TestCollision( const Ray_t &, unsigned int, trace_t & ) { return false; }
	virtual bool ShouldCollide( int group, int mask ) const { return group == COLLISION_GROUP_NPC || group == COLLISION_GROUP_NPC_ACTOR || group == COLLISION_GROUP_NPC_SCRIPTED; }
};
LINK_ENTITY_TO_CLASS( func_monsterclip, CGnMonsterClip );

//-----------------------------------------------------------------------------
// ButtonSound, buttons.cpp
//-----------------------------------------------------------------------------
const char *GN_ButtonSound( int sound )
{
	static const char *const others[] = { "buttons/latchlocked1.wav", "buttons/latchunlocked1.wav", "buttons/lightswitch2.wav" };
	if ( sound == 0 )
		return "common/null.wav";
	if ( sound >= 12 && sound <= 14 )
		return others[sound - 12];
	if ( sound >= 21 && sound <= 25 )
		return STRING( AllocPooledString( UTIL_VarArgs( "buttons/lever%d.wav", sound - 20 ) ) );
	return STRING( AllocPooledString( UTIL_VarArgs( "buttons/button%d.wav", sound >= 1 && sound <= 11 ? sound : 9 ) ) );
}

//-----------------------------------------------------------------------------
// Things to pick up: CItem, items.cpp, and CBasePlayerAmmo, weapons.cpp. They lie where they fell and do not roll about.
//-----------------------------------------------------------------------------
class CGnItem : public CItem
{
	DECLARE_CLASS( CGnItem, CItem );
	DECLARE_DATADESC();
public:
	virtual bool ItemCanBeTouchedByPlayer( CBasePlayer * ) { return true; }		// even through glass
protected:
	void Place( const char *model, bool falls = false )
	{
		SetModel( model );
		SetMoveType( MOVETYPE_CUSTOM );							// MOVETYPE_TOSS
		SetSolid( SOLID_BBOX );
		AddSolidFlags( FSOLID_NOT_SOLID | FSOLID_TRIGGER );
		UTIL_SetSize( this, Vector( -16, -16, 0 ), Vector( 16, 16, 16 ) );
		CollisionProp()->UseTriggerBounds( true, 2 );				// SV_LinkEdict: one unit around him and one around it. See collisionproperty.cpp in build_game.ps1
		SetTouch( &CItem::ItemTouch );
		if ( !falls && !GN_DropToFloor( this, true ) )
		{
			Warning( "Item %s fell out of level at %f,%f,%f", GetClassname(), GetAbsOrigin().x, GetAbsOrigin().y, GetAbsOrigin().z );
			UTIL_Remove( this );
			return;
		}
		SetThink( &CGnItem::Glow );
		SetNextThink( gpGlobals->curtime );
	}
	virtual void PerformCustomPhysics( Vector *at, Vector *velocity, QAngle *angles, QAngle *spin ) { GN_Toss( this, true, m_ground, at, velocity, angles, spin ); }
	void Glow()													// GlowThink: a shell of light every few seconds
	{
		const bool on = m_nRenderFX != kRenderFxGlowShell;
		GN_Shell( this, on ? 30 : 0, 0, 100, 50 );
		SetNextThink( gpGlobals->curtime + ( on ? 2.2f : 5 ) );
	}
	virtual void Activate()
	{
		BaseClass::Activate();
		if ( !m_begun )
			GN_FirstSteps( this, true );
		m_begun = true;
	}
	bool m_begun;
	GnGround m_ground;
	bool Taken( CBasePlayer *player, const char *sound )
	{
		GN_Sound( player, CHAN_ITEM, sound );
		UTIL_Remove( this );
		return true;
	}
};

BEGIN_DATADESC( CGnItem )
	DEFINE_FIELD( m_begun, FIELD_BOOLEAN ),
	DEFINE_THINKFUNC( Glow ),
END_DATADESC()

class CGnHealthKit : public CGnItem
{
	DECLARE_CLASS( CGnHealthKit, CGnItem );
public:
	virtual void Precache()
	{
		PrecacheModel( "models/w_medkit.mdl" );
		PrecacheSound( "items/smallmedkit1.wav" );
	}
	virtual void Spawn()
	{
		Precache();
		Place( "models/w_medkit.mdl" );
	}
	virtual bool MyTouch( CBasePlayer *player )
	{
		if ( !player->TakeHealth( GN_Skill( "sk_healthkit" ), DMG_GENERIC ) )
			return false;
		GN_ShowItemPickup( player, "item_healthkit" );
		return Taken( player, "items/smallmedkit1.wav" );
	}
};
LINK_ENTITY_TO_CLASS( item_gunman_healthkit, CGnHealthKit );

class CGnArmor : public CGnItem
{
	DECLARE_CLASS( CGnArmor, CGnItem );
public:
	virtual void Precache()
	{
		PrecacheModel( "models/w_armor.mdl" );
		PrecacheSound( "items/gunpickup2.wav" );
	}
	virtual void Spawn()
	{
		Precache();
		Place( "models/w_armor.mdl" );
	}
	virtual bool MyTouch( CBasePlayer *player )
	{
		if ( player->ArmorValue() >= 100 )
			return false;
		player->IncrementArmorValue( GN_Skill( "sk_armorsuit" ), 100 );
		const int fifth = player->ArmorValue() / 5;
		player->SetSuitUpdate( UTIL_VarArgs( "!HEV_%1dP", MAX( fifth - 1, 0 ) ), false, SUIT_NEXT_IN_30SEC );
		GN_ShowItemPickup( player, "item_armor" );
		return Taken( player, "items/gunpickup2.wav" );
	}
};
LINK_ENTITY_TO_CLASS( item_armor, CGnArmor );

class CGnGasCan : public CGnItem									// the tank's
{
	DECLARE_CLASS( CGnGasCan, CGnItem );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "models/gastank.mdl" );
		PrecacheSound( "tank/gaspickup.wav" );
	}
	virtual void Spawn()
	{
		Precache();
		Place( "models/gastank.mdl" );
	}
	virtual bool MyTouch( CBasePlayer *player )
	{
		if ( !GN_TakeGas( player ) )
			return false;
		GN_ShowItemPickup( player, GetClassname() );
		return Taken( player, m_quiet ? "common/null.wav" : "tank/gaspickup.wav" );
	}
private:
	bool m_quiet;
};
BEGIN_DATADESC( CGnGasCan )
	DEFINE_KEYFIELD( m_quiet, FIELD_BOOLEAN, "nopickupsound" ),
END_DATADESC()
LINK_ENTITY_TO_CLASS( item_gastank, CGnGasCan );
LINK_ENTITY_TO_CLASS( item_gascan, CGnGasCan );

class CGnAmmo : public CGnItem									// CBasePlayerAmmo; which ammunition, how much and the model: gn_tables.cpp
{
	DECLARE_CLASS( CGnAmmo, CGnItem );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( GN_FindPickup( GetClassname() )->model );
		PrecacheSound( "items/9mmclip1.wav" );
	}
	virtual void Spawn()
	{
		Precache();
		Place( GN_FindPickup( GetClassname() )->model, true );
	}
	virtual bool MyTouch( CBasePlayer *player )
	{
		const GnPickup *what = GN_FindPickup( GetClassname() );
		if ( !Q_strnicmp( GetClassname(), "ammo_dml", 8 ) && !player->Weapon_OwnsThisType( "weapon_dmlGrenade" ) )
			player->GiveNamedItem( "weapon_dmlGrenade" );			// a rocket is a grenade as well
		if ( player->CBasePlayer::GiveAmmo( what->count, g_gnAmmo[what->ammo].name, true ) <= 0 )
			return false;
		if ( !m_quiet )
			GN_Sound( player, CHAN_ITEM, "items/9mmclip1.wav" );
		UTIL_Remove( this );
		return true;
	}
private:
	bool m_quiet;
};
BEGIN_DATADESC( CGnAmmo )
	DEFINE_KEYFIELD( m_quiet, FIELD_BOOLEAN, "nopickupsound" ),
END_DATADESC()
LINK_ENTITY_TO_CLASS( ammo_buckshot, CGnAmmo );
LINK_ENTITY_TO_CLASS( ammo_chemical, CGnAmmo );
LINK_ENTITY_TO_CLASS( ammo_beamgunclip, CGnAmmo );
LINK_ENTITY_TO_CLASS( ammo_minigunClip, CGnAmmo );
LINK_ENTITY_TO_CLASS( ammo_dmlsingle, CGnAmmo );
LINK_ENTITY_TO_CLASS( ammo_dmlclip, CGnAmmo );
LINK_ENTITY_TO_CLASS( ammo_gaussclip, CGnAmmo );

//-----------------------------------------------------------------------------
// player_giveitems: what its spawnflags say (CGiveItems, player.cpp)
//-----------------------------------------------------------------------------
class CGnGiveItems : public CPointEntity
{
	DECLARE_CLASS( CGnGiveItems, CPointEntity );
public:
	virtual void Use( CBaseEntity *activator, CBaseEntity *, USE_TYPE, float )
	{
		static const char *const items[] = { "weapon_fists", "weapon_gausspistol", "cust_2GaussPistolSniper", "weapon_shotgun", "weapon_minigun",
			"cust_2MinigunCooled", "weapon_beamgun", "weapon_dml", "weapon_SPchemicalgun", "weapon_aicore", "item_armor", "item_gunman_healthkit",
			"item_gunman_healthkit", "item_gunman_healthkit", "item_gunman_healthkit" };
		CBasePlayer *player = activator && activator->IsPlayer() ? ToBasePlayer( activator ) : UTIL_GetLocalPlayer();
		if ( !player )
			return;
		g_gnGiving = true;
		for ( int i = 0; i < ARRAYSIZE( items ); i++ )
		{
			if ( !HasSpawnFlags( 1 << i ) )
				continue;
			if ( !EntityFactoryDictionary()->FindFactory( items[i] ) )
				DevWarning( "player_giveitems: %s is not native yet\n", items[i] );
			else if ( !player->Weapon_OwnsThisType( items[i] ) )
			{
				CBaseEntity *item = player->GiveNamedItem( items[i] );
				if ( item && !item->IsMarkedForDeletion() && !item->GetOwnerEntity() )
					UTIL_Remove( item );								// what he cannot take does not stay
			}
		}
		g_gnGiving = false;
	}
};
LINK_ENTITY_TO_CLASS( player_giveitems, CGnGiveItems );

//-----------------------------------------------------------------------------
// player_loadsaved: CRevertSaved, player.cpp. Source's own also holds the player and takes him for dead, and has lost its message.
//-----------------------------------------------------------------------------
class CGnLoadSaved : public CPointEntity
{
	DECLARE_CLASS( CGnLoadSaved, CPointEntity );
	DECLARE_DATADESC();
public:
	void InputReload( inputdata_t & )
	{
		UTIL_ScreenFadeAll( GetRenderColor(), m_duration, m_hold, FFADE_OUT | FFADE_PURGE );	// the original knows one fade at a time
		SetThink( &CGnLoadSaved::MessageThink );
		SetNextThink( gpGlobals->curtime + m_messageTime );
	}
	void MessageThink()
	{
		if ( m_message != NULL_STRING )
			GN_ShowText( STRING( m_message ) );
		if ( m_loadTime <= m_messageTime )
		{
			LoadThink();
			return;
		}
		SetThink( &CGnLoadSaved::LoadThink );
		SetNextThink( gpGlobals->curtime + m_loadTime - m_messageTime );
	}
	void LoadThink() { engine->ServerCommand( "reload\n" ); }

private:
	string_t m_message;
	float m_duration, m_hold, m_messageTime, m_loadTime;
};
LINK_ENTITY_TO_CLASS( gn_loadsaved, CGnLoadSaved );
BEGIN_DATADESC( CGnLoadSaved )
	DEFINE_KEYFIELD( m_message, FIELD_STRING, "message" ),
	DEFINE_KEYFIELD( m_duration, FIELD_FLOAT, "duration" ),
	DEFINE_KEYFIELD( m_hold, FIELD_FLOAT, "holdtime" ),
	DEFINE_KEYFIELD( m_messageTime, FIELD_FLOAT, "messagetime" ),
	DEFINE_KEYFIELD( m_loadTime, FIELD_FLOAT, "loadtime" ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Reload", InputReload ),
	DEFINE_FUNCTION( MessageThink ),
	DEFINE_FUNCTION( LoadThink ),
END_DATADESC()
