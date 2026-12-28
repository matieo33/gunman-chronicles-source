// The training rooms' holograms, the AI core with its plug, a lever with its door and the rust tank's laser: hologram.cpp, aicore.cpp,
// and parts of buttons.cpp, doors.cpp and func_tank.cpp of the original
#include "cbase.h"
#include "EnvLaser.h"
#include "func_tank.h"
#include "player.h"
#include "gn_decore.h"
#include "gn_weapon.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

const char *GN_ButtonSound( int sound );

//-----------------------------------------------------------------------------
// entity_digitgod: shows a number of three digits
//-----------------------------------------------------------------------------
class CGnDigits : public CPointEntity
{
	DECLARE_CLASS( CGnDigits, CPointEntity );
	DECLARE_DATADESC();
public:
	virtual void Precache() { PrecacheModel( "models/digits.mdl" ); }
	virtual void Spawn()
	{
		Precache();
		BaseClass::Spawn();
		Vector right;
		GetVectors( NULL, &right, NULL );
		for ( int i = 0; i < 3; i++ )
		{
			CBaseAnimating *digit = GN_ShowModelAt( this, "models/digits.mdl" );
			digit->SetAbsOrigin( GetAbsOrigin() + right * ( 16 - i * 16 ) );
			m_digit[i] = digit;
		}
		SetNumber( 0 );
	}
	void SetNumber( int number )
	{
		number = MIN( number, 999 );
		int rest = number;
		for ( int i = 2; i >= 0; i--, rest /= 10 )
			if ( CBaseAnimating *digit = dynamic_cast<CBaseAnimating *>( m_digit[i].Get() ) )
				digit->m_nSkin = rest % 10;
		if ( number >= 10 && number >= m_goal && !m_reached )	// sic: less than ten never counts
		{
			m_reached = true;
			m_onReached.FireOutput( this, this );
		}
	}
	int m_goal;
	bool m_reached;
private:
	EHANDLE m_digit[3];
	COutputEvent m_onReached;
};
LINK_ENTITY_TO_CLASS( entity_digitgod, CGnDigits );
BEGIN_DATADESC( CGnDigits )
	DEFINE_KEYFIELD( m_goal, FIELD_INTEGER, "maxdamage" ),
	DEFINE_FIELD( m_reached, FIELD_BOOLEAN ),
	DEFINE_ARRAY( m_digit, FIELD_EHANDLE, 3 ),
	DEFINE_OUTPUT( m_onReached, "OnReached" ),
END_DATADESC()

//-----------------------------------------------------------------------------
// hologram_beak: CHologram, a beak, a tube or a raptor to shoot at. hologram_damage: CHologramDamage, which wants one kind of damage
//-----------------------------------------------------------------------------
class CGnHologram : public CGnDecore
{
	DECLARE_CLASS( CGnHologram, CGnDecore );
	DECLARE_DATADESC();
public:
	enum { BEAK, TUBE, RAPTOR };
	enum { HIDDEN, WAITING, SHOWN, FADING, GONE };
	virtual void Precache()
	{
		PrecacheModel( "models/beak.mdl" );
		PrecacheModel( "models/tube.mdl" );
		PrecacheModel( "models/raptor.mdl" );
		PrecacheSound( "ambience/holowarpin.wav" );
		PrecacheSound( "ambience/holodisplay.wav" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		m_wants = FClassnameIs( this, "hologram_damage" );
		Stand( m_creature == BEAK ? "models/beak.mdl" : m_creature == TUBE ? "models/tube.mdl" : "models/raptor.mdl", Vector( -16, -16, 0 ), Vector( 16, 16, 40 ) );
		SetRenderMode( kRenderTransAdd );
		SetRenderColorA( 150 );
		m_nRenderFX = kRenderFxDistort;
		m_iHealth = 64;
		Hide();
		GN_PlaySequence( this, m_creature == BEAK ? "sleeping" : m_creature == TUBE ? "idle" : "idlenormal" );
		m_nextIdle = gpGlobals->curtime + random->RandomFloat( 5, 10 );
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float )
	{
		if ( m_state == HIDDEN || m_state == WAITING )
		{
			m_state = WAITING;
			SetNextThink( gpGlobals->curtime + 0.1f );
		}
		else
		{
			Hide();
			GN_Sound( this, CHAN_STATIC, "ambience/holodisplay.wav", 0.3f );
		}
	}
	virtual void Think()
	{
		const float time = gpGlobals->curtime;
		SetNextThink( time + 0.1f );
		switch ( m_state )
		{
		case WAITING:											// SpawnThink
			{
				CBaseEntity *in[2];
				const Vector side( 34, 34, 0 );
				if ( UTIL_EntitiesInBox( in, 2, GetAbsOrigin() - side, GetAbsOrigin() + side, FL_CLIENT | FL_NPC ) )
				{
					SetNextThink( time + 0.2f );
					return;
				}
				RemoveEffects( EF_NODRAW );
				RemoveSolidFlags( FSOLID_NOT_SOLID );
				m_takedamage = DAMAGE_AIM;
				m_state = SHOWN;
				GN_ShowImplosion( WorldSpaceCenter(), 50, 100, 1 );
			}
			return;
		case FADING:											// DieThink
			m_nRenderFX = kRenderFxNone;
			SetRenderColorA( MAX( GetRenderColor().a - 5, 0 ) );
			StudioFrameAdvance();
			if ( GetRenderColor().a )
				return;
			GN_ShowImplosion( WorldSpaceCenter(), 100, 100, 2 );
			m_state = GONE;
			SetNextThink( time + 2 );
			return;
		case GONE:												// RespawnHologram
			m_nRenderFX = kRenderFxDistort;
			SetRenderColorA( 150 );
			Idle();
			m_nextIdle = time + random->RandomFloat( 5, 10 );
			m_nextFlinch = m_dies = 0;
			m_count = 0;
			m_iHealth = 60;
			if ( Digits() )
				Digits()->SetNumber( 0 );
			m_nextSound = 0;
			m_state = SHOWN;
			return;
		}
		if ( m_nextSound < time )								// HologramThink. Sic: also while it is hidden
		{
			GN_Sound( this, CHAN_STATIC, "ambience/holodisplay.wav", 0.3f );
			m_nextSound = time + 2.63f;
		}
		StudioFrameAdvance();
		if ( m_dies && m_dies < time )
		{
			CGnDigits *digits = m_wants ? NULL : Digits();
			if ( digits && m_count < digits->m_goal && !digits->m_reached )
				m_onFail.FireOutput( this, this );
			GN_StopSound( this, CHAN_STATIC, "ambience/holodisplay.wav" );
			GN_PlaySequence( this, random->RandomInt( 0, 1 ) ? "diesimple" : m_creature == BEAK ? "dietwitch" : m_creature == TUBE ? "dieback" : "diefight" );
			SetCycle( 0 );
			m_state = FADING;
			return;
		}
		if ( IsSequenceFinished() && m_nextIdle < time )
		{
			Idle();
			m_nextIdle = time + random->RandomFloat( 3, 12 );
		}
		else if ( IsSequenceFinished() && !SequenceLoops() )
		{
			SetCycle( 0 );
			ResetSequenceInfo();
		}
	}
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		if ( m_takedamage == DAMAGE_NO )
			return 0;
		const float time = gpGlobals->curtime;
		if ( m_wants )
		{
			m_iHealth -= info.GetDamage();
			if ( m_iHealth <= 0 )								// it fades
			{
				m_iHealth = 1;
				m_dies = time;
				m_nextFlinch = time + 1;
			}
		}
		else if ( m_state != SHOWN )
			return 1;
		else if ( Digits() )
		{
			m_count += (int)info.GetDamage();
			Digits()->SetNumber( m_count );
			m_dies = time + 3;
		}
		if ( m_nextFlinch < time )
		{
			m_nextFlinch = time + 0.25f;
			GN_PlaySequence( this, m_creature == TUBE ? "flinch" : random->RandomInt( 0, 1 ) ? "smallflinch" : "bigflinch" );
			SetCycle( 0 );
			m_nextIdle = time;
		}
		if ( m_wants && m_nextTarget < time )
		{
			m_nextTarget = time + 3;
			( Kind_( info ) == ( m_kind == 3 ? 4 : m_kind ) ? m_onWin : m_onFail ).FireOutput( this, this );	// sic: 3 means 4
		}
		return 1;
	}
private:
	static int Kind_( const CTakeDamageInfo &info )
	{
		CBaseEntity *what = info.GetInflictor();
		const int bits = info.GetDamageType();
		if ( !what )
			return 4;
		return FClassnameIs( what, "gauss_charged" ) ? 2 : FClassnameIs( what, "gauss_bolt" ) ? 1 : bits & DMG_ENERGYBEAM ? 0 : bits & DMG_ACID ? 5 : bits & DMG_BURN ? 6 :
			bits & DMG_BLAST ? 7 : bits & DMG_RADIATION ? 8 : 4;
	}
	CGnDigits *Digits() { return dynamic_cast<CGnDigits *>( m_target == NULL_STRING ? NULL : gEntList.FindEntityByName( NULL, m_target ) ); }
	void Hide()
	{
		AddSolidFlags( FSOLID_NOT_SOLID );
		AddEffects( EF_NODRAW );
		m_takedamage = DAMAGE_NO;
		m_state = HIDDEN;
	}
	void Idle()													// PlayIdle
	{
		static const char *const beak[] = { "idlelookout", "walk", "run", "leap", "bite", "roarangry" }, *const tube[] = { "walk", "idle", "mourn", "shoot" },
			*const raptor[] = { "idlenormal", "idlechitter", "bitechunk", "chewchunk", "roarangry", "run" };
		GN_PlaySequence( this, m_creature == TUBE ? tube[random->RandomInt( 0, 3 )] : ( m_creature == BEAK ? beak : raptor )[random->RandomInt( 0, 5 )] );
		SetCycle( 0 );
	}
	int m_creature, m_kind, m_state, m_count;
	bool m_wants;
	float m_nextIdle, m_nextFlinch, m_nextSound, m_nextTarget, m_dies;
	COutputEvent m_onWin, m_onFail;
};
LINK_ENTITY_TO_CLASS( hologram_beak, CGnHologram );
LINK_ENTITY_TO_CLASS( hologram_damage, CGnHologram );
BEGIN_DATADESC( CGnHologram )
	DEFINE_KEYFIELD( m_creature, FIELD_INTEGER, "creaturetype" ),
	DEFINE_KEYFIELD( m_kind, FIELD_INTEGER, "damagetype" ),
	DEFINE_FIELD( m_state, FIELD_INTEGER ),
	DEFINE_FIELD( m_count, FIELD_INTEGER ),
	DEFINE_FIELD( m_wants, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_nextIdle, FIELD_TIME ),
	DEFINE_FIELD( m_nextFlinch, FIELD_TIME ),
	DEFINE_FIELD( m_nextSound, FIELD_TIME ),
	DEFINE_FIELD( m_nextTarget, FIELD_TIME ),
	DEFINE_FIELD( m_dies, FIELD_TIME ),
	DEFINE_OUTPUT( m_onWin, "OnWin" ),
	DEFINE_OUTPUT( m_onFail, "OnFail" ),
END_DATADESC()

//-----------------------------------------------------------------------------
// button_aiwallplug: CAiWallPlug
//-----------------------------------------------------------------------------
static bool s_corePlugged;										// g_fAiCorePlugged: the player gets his core back

class CGnCoreTemp : public CBaseAnimating						// entity_aicoreTemp: what the plug spits out
{
	DECLARE_CLASS( CGnCoreTemp, CBaseAnimating );
public:
	virtual void Precache() { PrecacheModel( "models/w_aicore.mdl" ); }
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/w_aicore.mdl" );
		SetSolid( SOLID_BBOX );
		SetMoveType( MOVETYPE_FLYGRAVITY, MOVECOLLIDE_FLY_BOUNCE );
		UTIL_SetSize( this, vec3_origin, vec3_origin );
		ResetSequenceInfo();
	}
	virtual void Touch( CBaseEntity *other )
	{
		if ( other != GetOwnerEntity() )
			UTIL_Remove( this );
	}
};
LINK_ENTITY_TO_CLASS( entity_aicoreTemp, CGnCoreTemp );

class CGnWallPlug : public CGnDecore
{
	DECLARE_CLASS( CGnWallPlug, CGnDecore );
	DECLARE_DATADESC();
public:
	enum { AT_ONCE = 256 };
	enum { NOW_OFF, USED, NOW_ON };
	virtual void Precache()
	{
		PrecacheModel( "models/aiwallplug.mdl" );
		PrecacheSound( "mainframe/aiplug_activate_gs.wav" );
		PrecacheSound( "mainframe/aiplug_deactivate_gs.wav" );
		UTIL_PrecacheOther( "entity_aicoreTemp" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Stand( "models/aiwallplug.mdl" );
		m_takedamage = DAMAGE_NO;
		m_nBody = 1;
		SetNextThink( TICK_NEVER_THINK );
	}
	int PlugIn( CBasePlayer *player )
	{
		if ( m_used )
			return USED;
		m_used = 1;
		m_player = player;
		m_nBody = 0;
		SetNextThink( gpGlobals->curtime + 0.1f );
		if ( HasSpawnFlags( AT_ONCE ) )
		{
			GN_Sound( this, CHAN_VOICE, "mainframe/aiplug_activate_gs.wav" );
			GN_PlaySequence( this, "active" );
			SetCycle( 0 );
			m_onPlugged.FireOutput( player, this );
			return NOW_ON;
		}
		GN_PlaySequence( this, "deactivating" );
		SetCycle( 0 );
		GN_Sound( this, CHAN_VOICE, "mainframe/aiplug_deactivate_gs.wav" );
		player->SetAbsVelocity( vec3_origin );
		player->AddFlag( FL_FROZEN );
		return NOW_OFF;
	}
	virtual void Think()										// AiWallPlugThink
	{
		BaseClass::Think();
		if ( m_used != 1 || !IsSequenceFinished() )
			return;
		m_used = 2;
		CBaseEntity *player = m_player;
		m_onPlugged.FireOutput( player, this );
		GN_PlaySequence( this, "inactive" );
		m_nBody = m_nSkin = 1;
		Vector forward;
		GetVectors( &forward, NULL, NULL );
		CBaseEntity *core = CBaseEntity::Create( "entity_aicoreTemp", GetAbsOrigin(), GetAbsAngles(), this );
		core->SetAbsVelocity( forward * 75 );
		if ( player )
			player->RemoveFlag( FL_FROZEN );
		s_corePlugged = true;
	}
private:
	int m_used;
	EHANDLE m_player;
	COutputEvent m_onPlugged;
};
LINK_ENTITY_TO_CLASS( button_aiwallplug, CGnWallPlug );
BEGIN_DATADESC( CGnWallPlug )
	DEFINE_FIELD( m_used, FIELD_INTEGER ),
	DEFINE_FIELD( m_player, FIELD_EHANDLE ),
	DEFINE_OUTPUT( m_onPlugged, "OnPlugged" ),
END_DATADESC()

//-----------------------------------------------------------------------------
// weapon_aicore: CAicore
//-----------------------------------------------------------------------------
class CWeaponAiCore : public CGnWeapon
{
	DECLARE_CLASS( CWeaponAiCore, CGnWeapon );
	DECLARE_SERVERCLASS();
	DECLARE_DATADESC();
public:
	enum { IDLE, PLUGIN, DRAW };
	virtual int Id() const { return 7; }							// WEAPON_AICORE
	virtual void Precache()
	{
		BaseClass::Precache();
		PrecacheSound( "buttons/button7.wav" );
	}
	virtual void Customize( int, int ) {}
	virtual bool Deploy() { return Raise( DRAW ); }
	virtual bool Holster( CBaseCombatWeapon *next )
	{
		m_plug = 0;
		return BaseClass::Holster( next );
	}
	virtual void SecondaryAttack() {}
	virtual void PrimaryAttack()
	{
		if ( Try() )
			return;
		if ( m_nextAnim < gpGlobals->curtime )
		{
			Anim( PLUGIN );
			m_nextAnim = gpGlobals->curtime + 1;
			m_plug = gpGlobals->curtime + 0.6f;
		}
		m_flNextPrimaryAttack = gpGlobals->curtime;
		m_flTimeWeaponIdle = gpGlobals->curtime + 4;
	}
	virtual void WeaponIdle()
	{
		if ( s_corePlugged )
		{
			s_corePlugged = false;
			SetWeaponVisible( true );
			Deploy();
			m_flTimeWeaponIdle = gpGlobals->curtime + 2;
			return;
		}
		if ( Try() || m_flTimeWeaponIdle > gpGlobals->curtime )
			return;
		m_flTimeWeaponIdle = gpGlobals->curtime + 3.2f;
		Anim( IDLE );
	}
private:
	bool Try()													// is there a plug in front of him, when the hand is out?
	{
		if ( !m_plug || m_plug >= gpGlobals->curtime )
			return false;
		m_plug = 0;
		CBasePlayer *player = Player();
		Vector forward;
		AngleVectors( player->EyeAngles(), &forward );
		const Vector from = player->Weapon_ShootPosition(), end = from + forward * 32;
		trace_t tr;
		UTIL_TraceLine( from, end, MASK_SHOT, player, COLLISION_GROUP_NONE, &tr );
		if ( tr.fraction == 1 )
			UTIL_TraceHull( from, end, Vector( -16, -16, -18 ), Vector( 16, 16, 18 ), MASK_SHOT_HULL, player, COLLISION_GROUP_NONE, &tr );	// head_hull
		CGnWallPlug *plug = dynamic_cast<CGnWallPlug *>( tr.m_pEnt );
		if ( !plug )
			return false;
		m_flNextPrimaryAttack = gpGlobals->curtime + 0.1f;
		m_flTimeWeaponIdle = gpGlobals->curtime + 8;
		switch ( plug->PlugIn( player ) )
		{
		case CGnWallPlug::USED:
			GN_Sound( this, CHAN_WEAPON, "buttons/button7.wav" );
			break;
		case CGnWallPlug::NOW_OFF:								// RetireWeapon: the hand is empty
			SetWeaponVisible( false );
			break;
		case CGnWallPlug::NOW_ON:								// it stays in the plug
			SetWeaponVisible( false );
			player->Weapon_Detach( this );
			UTIL_Remove( this );
			break;
		}
		return true;
	}
	float m_plug, m_nextAnim;									// m_flRetireWeapon, m_flNextAttackAnim
};
GN_WEAPON( weapon_aicore, CWeaponAiCore, DT_WeaponAiCore )
BEGIN_DATADESC( CWeaponAiCore )
	DEFINE_FIELD( m_plug, FIELD_TIME ),
	DEFINE_FIELD( m_nextAnim, FIELD_TIME ),
END_DATADESC()

//-----------------------------------------------------------------------------
// momentary_rot_button: CMomentaryRotButton, and momentary_door: CMomentaryDoor. Source has the names for something else.
//-----------------------------------------------------------------------------
class CGnLever : public CBaseEntity
{
	DECLARE_CLASS( CGnLever, CBaseEntity );
	DECLARE_DATADESC();
public:
	enum { DOOR = 1, RETURNS = 16, Z_AXIS = 64, X_AXIS = 128 };
	virtual int ObjectCaps() { return ( BaseClass::ObjectCaps() & ~FCAP_ACROSS_TRANSITION ) | ( HasSpawnFlags( DOOR ) ? 0 : FCAP_CONTINUOUS_USE | FCAP_USE_IN_RADIUS ); }
	virtual void Spawn()
	{
		m_axis = HasSpawnFlags( Z_AXIS ) ? 2 : HasSpawnFlags( X_AXIS ) ? 0 : 1;
		if ( !m_flSpeed )
			m_flSpeed = 100;
		m_start = GetLocalAngles();
		m_direction = -1;										// the first use turns it round
		if ( m_distance < 0 )
		{
			m_start[m_axis] += m_distance;
			m_distance = -m_distance;
			m_direction = 1;
		}
		SetModel( STRING( GetModelName() ) );
		SetSolid( SOLID_BSP );
		if ( !HasSpawnFlags( DOOR ) )
			AddSolidFlags( FSOLID_NOT_SOLID );
		SetMoveType( MOVETYPE_PUSH );
		SetMoveDoneTime( 1e6f );
		PrecacheSound( GN_ButtonSound( m_sounds ) );
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float )
	{
		const float value = Value();
		const bool fresh = !m_used;
		if ( fresh )
			m_direction = -m_direction;
		m_used = true;
		SetThink( &CGnLever::Off );
		SetNextThink( gpGlobals->curtime + 0.2f );
		if ( ( m_direction > 0 && value >= 1 ) || ( m_direction < 0 && value <= 0 ) )
			Stop( m_direction > 0 ? m_distance : 0 );
		else
		{
			if ( fresh )
				GN_Sound( this, CHAN_VOICE, GN_ButtonSound( m_sounds ) );
			Turn( m_direction * m_flSpeed );
		}
		Tell( value );
	}
	void Off()
	{
		Turn( 0 );
		m_used = false;
		if ( !HasSpawnFlags( RETURNS ) || m_returnSpeed <= 0 )
			return;
		SetThink( &CGnLever::Return );
		SetNextThink( gpGlobals->curtime + 0.1f );
		m_direction = -1;
	}
	void Return()
	{
		const float value = Value();
		if ( value <= 0 )
			return Stop( 0 );
		Turn( -m_returnSpeed );
		SetNextThink( gpGlobals->curtime + 0.1f );
		Tell( value );
	}
private:
	float Value() { return AngleDiff( GetLocalAngles()[m_axis], m_start[m_axis] ) / m_distance; }
	void Turn( float speed )
	{
		QAngle turn( 0, 0, 0 );
		turn[m_axis] = speed;
		SetLocalAngularVelocity( turn );
	}
	void Stop( float at )
	{
		Turn( 0 );
		QAngle angles = m_start;
		angles[m_axis] += at;
		SetLocalAngles( angles );
	}
	void Tell( float value )									// UpdateTarget
	{
		CBaseEntity *target = NULL;
		while ( m_target != NULL_STRING && ( target = gEntList.FindEntityByName( target, m_target ) ) != NULL )
			target->Use( this, this, USE_SET, value );
	}
	int m_axis, m_direction, m_sounds;
	float m_distance, m_returnSpeed;
	QAngle m_start;
	bool m_used;
};
LINK_ENTITY_TO_CLASS( gn_lever, CGnLever );
BEGIN_DATADESC( CGnLever )
	DEFINE_FIELD( m_axis, FIELD_INTEGER ),
	DEFINE_FIELD( m_direction, FIELD_INTEGER ),
	DEFINE_KEYFIELD( m_sounds, FIELD_INTEGER, "sounds" ),
	DEFINE_KEYFIELD( m_distance, FIELD_FLOAT, "distance" ),
	DEFINE_KEYFIELD( m_returnSpeed, FIELD_FLOAT, "returnspeed" ),
	DEFINE_FIELD( m_start, FIELD_VECTOR ),
	DEFINE_FIELD( m_used, FIELD_BOOLEAN ),
	DEFINE_FUNCTION( Off ),
	DEFINE_FUNCTION( Return ),
END_DATADESC()

class CGnLeverDoor : public CBaseToggle
{
	DECLARE_CLASS( CGnLeverDoor, CBaseToggle );
	DECLARE_DATADESC();
public:
	virtual int ObjectCaps() { return BaseClass::ObjectCaps() & ~FCAP_ACROSS_TRANSITION; }
	virtual void Spawn()
	{
		Vector way;
		AngleVectors( GetLocalAngles(), &way );					// SetMovedir
		SetLocalAngles( vec3_angle );
		SetModel( STRING( GetModelName() ) );
		SetSolid( SOLID_BSP );
		SetMoveType( MOVETYPE_PUSH );
		const Vector size = CollisionProp()->OBBSize() - Vector( 2, 2, 2 );
		m_vecPosition1 = GetLocalOrigin();
		m_vecPosition2 = m_vecPosition1 + way * ( fabs( way.x * size.x ) + fabs( way.y * size.y ) + fabs( way.z * size.z ) - m_flLip );
	}
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE type, float value )
	{
		if ( type != USE_SET )
			return;
		const Vector to = m_vecPosition1 + ( m_vecPosition2 - m_vecPosition1 ) * MIN( value, 1 );
		const float speed = ( to - GetLocalOrigin() ).Length() * 10;
		if ( speed )
			LinearMove( to, speed );
	}
};
LINK_ENTITY_TO_CLASS( gn_leverdoor, CGnLeverDoor );
BEGIN_DATADESC( CGnLeverDoor )
	DEFINE_KEYFIELD( m_flLip, FIELD_FLOAT, "lip" ),
END_DATADESC()

//-----------------------------------------------------------------------------
// func_tanklaserrust: CFuncRustTankLaser, the rust tank's laser beams. Sic: a slip in the original's Fire sets the clock back, so that it fires in every
// frame and not once a second. The converter gives it that rate.
//-----------------------------------------------------------------------------
class CGnRustLaser : public CFuncTank
{
	DECLARE_CLASS( CGnRustLaser, CFuncTank );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "native/xbeam1.vmt" );
		PrecacheModel( "sprites/rustbeam_end.vmt" );
		PrecacheSound( "rustbot/rustbot_turret_begin.wav" );
		PrecacheSound( "rustbot/rustbot_turret_end.wav" );
		PrecacheSound( "rustbot/rustbot_turret_loop.wav" );
		BaseClass::Precache();
	}
	virtual void FuncTankPreThink()
	{
		if ( gpGlobals->curtime - m_lastFire > 0.2f )
			End();
	}
	virtual void OnStopControlled() { End(); }
	virtual void UpdateOnRemove()
	{
		End();
		BaseClass::UpdateOnRemove();
	}
	virtual void Fire( int, const Vector &barrel, const Vector &forward, CBaseEntity *attacker, bool )
	{
		const float time = gpGlobals->curtime;
		if ( time - m_lastFire > 3 )
		{
			GN_Sound( this, CHAN_WEAPON, "rustbot/rustbot_turret_begin.wav" );
			m_nextSound = time + 1.63f;
		}
		if ( m_nextSound <= time )
		{
			m_nextSound = time + 0.39f;
			GN_Sound( this, CHAN_WEAPON, "rustbot/rustbot_turret_loop.wav" );
		}
		m_lastFire = time;
		trace_t tr;
		UTIL_TraceLine( barrel, barrel + forward * 4096, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );	// gTankSpread[0]
		for ( int i = 0; i < 2; i++ )
		{
			if ( !m_beam[i] )
			{
				CBeam *beam = CBeam::BeamCreate( "native/xbeam1.vmt", 2 );
				beam->PointsInit( barrel, tr.endpos );
				beam->SetColor( 80, 120, 255 );
				beam->SetBrightness( 255 );
				beam->SetNoise( 0.1f );
				beam->SetScrollRate( 5 );
				if ( !i )
					beam->SetBeamFlags( FBEAM_SINENOISE );
				beam->AddSpawnFlags( SF_BEAM_TEMPORARY );
				m_beam[i] = beam;
			}
			CBeam *beam = (CBeam *)m_beam[i].Get();
			beam->SetAbsStartPos( barrel );
			beam->SetAbsEndPos( tr.endpos );
		}
		if ( !m_end )
		{
			CSprite *end = CSprite::SpriteCreate( "sprites/rustbeam_end.vmt", tr.endpos, false );
			end->SetTransparency( kRenderGlow, 255, 255, 255, 255, kRenderFxNoDissipation );
			end->SetScale( 1 );
			end->AddSpawnFlags( SF_SPRITE_TEMPORARY );
			m_end = end;
		}
		CSprite *end = (CSprite *)m_end.Get();
		end->SetAbsOrigin( tr.endpos );
		end->m_flFrame += 8 * gpGlobals->frametime;
		if ( end->m_flFrame > end->Frames() )
			end->m_flFrame = 0;
		CBaseEntity *hit = tr.m_pEnt;							// BeamDamage: 40 for the second that is said to have passed
		if ( hit && hit->m_takedamage != DAMAGE_NO )
		{
			ClearMultiDamage();
			hit->DispatchTraceAttack( CTakeDamageInfo( this, attacker ? attacker : this, 40, DMG_ENERGYBEAM ), forward, &tr );
			ApplyMultiDamage();
		}
	}
private:
	void End()
	{
		if ( !m_end )
			return;
		( (CSprite *)m_end.Get() )->Expand( 10, 500 );
		m_end = NULL;
		GN_Sound( this, CHAN_WEAPON, "rustbot/rustbot_turret_end.wav" );
		m_lastFire = m_nextSound = 0;
		for ( int i = 0; i < 2; i++ )
			if ( m_beam[i] )
				UTIL_Remove( m_beam[i] );
	}
	EHANDLE m_beam[2], m_end;
	float m_lastFire, m_nextSound;
};
LINK_ENTITY_TO_CLASS( gn_rustlaser, CGnRustLaser );
BEGIN_DATADESC( CGnRustLaser )
	DEFINE_ARRAY( m_beam, FIELD_EHANDLE, 2 ),
	DEFINE_FIELD( m_end, FIELD_EHANDLE ),
	DEFINE_FIELD( m_lastFire, FIELD_TIME ),
	DEFINE_FIELD( m_nextSound, FIELD_TIME ),
END_DATADESC()
