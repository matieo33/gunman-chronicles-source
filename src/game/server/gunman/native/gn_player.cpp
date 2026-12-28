// The player on native maps: HL2's, with the original's speed and damage.
#include "cbase.h"
#include "hl2_player.h"
#include "ai_basenpc.h"
#include "in_buttons.h"
#include "items.h"
#include "usercmd.h"
#include "npcevent.h"
#include "bone_setup.h"
#include "vphysics_interface.h"
#include "gunman/native/gn_native.h"
#include "gn_tank.h"
#include "gn_level.h"
#include "gn_monster.h"
#include "gn_weapon.h"
#include "gunman/gm_message.h"
#include "gamerules.h"
#include "soundent.h"
#include "recipientfilter.h"
#include "usermessages.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

void (*g_gnPlay)( CBasePlayer *player, CUserCmd *command );
bool g_gnPlaying;

class CGnPlayer : public CHL2_Player
{
	DECLARE_CLASS( CGnPlayer, CHL2_Player );
	DECLARE_DATADESC();
public:
	CGnPlayer() : m_lampOn( false ), m_lampBattery( 99 ), m_lampTime( 0 ), m_hide( 0 ), m_armorPart( 0 ) {}
	virtual void Precache()
	{
		BaseClass::Precache();
		UTIL_PrecacheOther( "weapon_gausspistol" );
		static const char *const weapons[] = { "weapon_dml", "weapon_dmlGrenade", "weapon_fists", "weapon_shotgun", "weapon_minigun", "weapon_beamgun", "weapon_SPchemicalgun", "weapon_aicore", "cust_2GaussPistolSniper", "cust_2MinigunCooled" };
		for ( int i = 0; i < ARRAYSIZE( weapons ); i++ )
			UTIL_PrecacheOther( weapons[i] );
		PrecacheSound( "items/gunpickup2.wav" );
		PrecacheSound( "common/wpn_select.wav" );
		PrecacheSound( "common/wpn_denyselect.wav" );
		PrecacheSound( "items/9mmclip1.wav" );
		PrecacheSound( "items/flashlight1.wav" );
		PrecacheSound( "common/bodysplat.wav" );
		PrecacheModel( "models/hgibs.mdl" );
		static const char *const own[] = { "pl_wade1", "pl_wade2", "pl_swim1", "pl_swim2", "pl_swim3", "pl_swim4", "drown1", "drown2", "drown3", "undrown1", "undrown2", "undrown3", "pl_pain5", "pl_pain6", "pl_pain7" };
		for ( int i = 0; i < ARRAYSIZE( own ); i++ )
			PrecacheSound( UTIL_VarArgs( "player/%s.wav", own[i] ) );
	}
	// Source's physics would push the player out of walls that the original lets the box reach into (see CGnMovement::Box). Nothing in
	// these maps needs it: boxes, doors and trains are not physics objects.
	virtual void VPhysicsShadowUpdate( IPhysicsObject *physics )
	{
		if ( !GN_Native() )
			BaseClass::VPhysicsShadowUpdate( physics );
	}
	virtual void Spawn()
	{
		BaseClass::Spawn();
		SetMaxSpeed( 320 );
		SetDefaultFOV( 90 );
		m_AirFinished = gpGlobals->curtime + 12;
		EquipSuit( false );										// CHalfLifeRules::PlayerSpawn
		// city2a is reached with the HUD hidden (a trigger of city1a switches it off) and shows it after a second. player_togglehud only
		// switches, so in the original a start of this map from the console loses the HUD instead. Here it begins as when one plays up to it.
		m_hide = gEntList.FindEntityByName( NULL, "turn_hud_on" ) ? HIDE_HEALTH | HIDE_WEAPONS : 0;
	}
	virtual void PlayerRunCommand( CUserCmd *command, IMoveHelper *helper )
	{
		if ( g_gnPlay )
			g_gnPlay( this, command );
		BaseClass::PlayerRunCommand( command, helper );
	}
	virtual void CheatImpulseCommands( int impulse )
	{
		static const char *const all[] = { "weapon_fists", "weapon_shotgun", "weapon_gausspistol", "cust_2GaussPistolSniper", "weapon_SPchemicalgun", "weapon_beamgun",
			"weapon_minigun", "cust_2MinigunCooled", "weapon_dml", "weapon_dmlGrenade", "weapon_aicore" };
		if ( !GN_Native() || impulse != 101 || !sv_cheats->GetBool() )
			return BaseClass::CheatImpulseCommands( impulse );
		g_gnGiving = true;
		for ( int i = 0; i < ARRAYSIZE( all ); i++ )
		{
			CBaseEntity *item = GiveNamedItem( all[i] );
			if ( item && !item->IsMarkedForDeletion() && !item->GetOwnerEntity() )
				UTIL_Remove( item );								// what he cannot take does not stay
		}
		g_gnGiving = false;
	}
	virtual CBaseEntity *GiveNamedItem( const char *name, int type = 0 )	// also what he has already: he takes its ammunition
	{
		if ( !GN_Native() || !Weapon_OwnsThisType( name, type ) )
			return BaseClass::GiveNamedItem( name, type );
		CBaseEntity *item = CreateEntityByName( name );
		if ( !item )
			return NULL;
		item->SetLocalOrigin( GetLocalOrigin() );
		item->AddSpawnFlags( SF_NORESPAWN );
		DispatchSpawn( item );
		if ( !item->IsMarkedForDeletion() )
			item->Touch( this );
		return item;
	}
	virtual void PreThink()
	{
		// The suit of the original has a voice and nothing else: no sprinting, no zoom, no walking key
		const int hl2 = IN_SPEED | IN_ZOOM | IN_WALK, buttons = m_nButtons;
		m_nButtons &= ~hl2;
		m_afButtonPressed &= ~hl2;
		m_afButtonReleased &= ~hl2;
		if ( IsZooming() )
			StopZooming();											// "toggle_zoom"
		// HL2's own HUD would come with the suit. The original's is not one of its elements.
		m_Local.m_iHideHUD |= HIDEHUD_HEALTH | HIDEHUD_WEAPONSELECTION | HIDEHUD_CROSSHAIR;
		BaseClass::PreThink();
		if ( m_tank )
			RemoveFlag( FL_DUCKING );							// which the key for the machine guns sets
		m_nButtons = buttons;
		SetMaxSpeed( 320 );									// HL2 sets its own walking and running speeds
	}
	// The pose decides where shots meet the player: CBasePlayer::SetAnimation. Nothing but the legs' own animation is left out, which the
	// original's server does not count either (hw.dll 1006E450: SV_HullForStudioModel).
	virtual void SetAnimation( PLAYER_ANIM anim )
	{
		if ( !GN_Native() )
		{
			BaseClass::SetAnimation( anim );
			return;
		}
		if ( GetFlags() & FL_FROZEN )
			anim = PLAYER_IDLE;
		const Activity now = GetActivity();
		Activity next = now;
		switch ( anim )
		{
		case PLAYER_JUMP:
			next = ACT_HOP;
			break;
		case PLAYER_SUPERJUMP:
			next = ACT_LEAP;
			break;
		case PLAYER_DIE:
			next = GetDeathActivity();
			break;
		case PLAYER_ATTACK1:
			if ( now != ACT_HOVER && now != ACT_SWIM && now != ACT_HOP && now != ACT_LEAP && now != ACT_DIESIMPLE )
				next = ACT_RANGE_ATTACK1;
			break;
		case PLAYER_IDLE:
		case PLAYER_WALK:
			if ( !( GetFlags() & FL_ONGROUND ) && ( now == ACT_HOP || now == ACT_LEAP ) )
				break;											// still jumping
			next = GetWaterLevel() <= 1 ? ACT_WALK : GetAbsVelocity().Length2D() == 0 ? ACT_HOVER : ACT_SWIM;
			break;
		default:
			break;
		}
		if ( next != ACT_RANGE_ATTACK1 && next != ACT_WALK )
		{
			if ( next == now )
				return;
			SetActivity( next );
			Pose( SelectWeightedSequence( next ), false );
			return;
		}
		if ( next == ACT_WALK && now == ACT_RANGE_ATTACK1 && !IsSequenceFinished() )
			return;
		SetActivity( next );
		const int sequence = LookupSequence( UTIL_VarArgs( "%s_%s_%s", GetFlags() & FL_DUCKING ? "crouch" : "ref", next == ACT_WALK ? "aim" : "shoot", m_szAnimExtension ) );
		Pose( sequence, next == ACT_RANGE_ATTACK1 && !SequenceLoops() );
	}
	// The original's origin is the middle of the player, and so is that of his model
	virtual bool TestHitboxes( const Ray_t &ray, unsigned int mask, trace_t &tr )
	{
		if ( !GN_Native() || !ray.m_IsRay )
			return BaseClass::TestHitboxes( ray, mask, tr );
		const bool bow = !Q_stricmp( m_szAnimExtension, "bow" );	// R_StudioPlayerBlend with the range of the model's sequences
		const float from = bow ? -45 : -50, to = bow ? 45 : 35;
		const float turn = (int)-AngleNormalize( EyeAngles().x );
		SetPoseParameter( "blend0", clamp( ( turn - from ) / ( to - from ), 0.0f, 1.0f ) );
		// What the sequence does not cover tilts all of him, by a third, about his middle
		const Vector middle = GetAbsOrigin() + Vector( 0, 0, GetFlags() & FL_DUCKING ? 18 : 36 );
		matrix3x4_t drawn, meant, back, there;
		AngleMatrix( GetAbsAngles(), GetAbsOrigin(), drawn );
		AngleMatrix( QAngle( ( clamp( turn, from, to ) - turn ) / 3, GetAbsAngles().y, 0 ), middle, meant );
		MatrixInvert( drawn, back );
		ConcatTransforms( meant, back, there );
		CStudioHdr *model = GetModelPtr();
		mstudiohitboxset_t *set = model ? model->pHitboxSet( m_nHitboxSet ) : NULL;
		if ( !set || !( mask & CONTENTS_HITBOX ) )
			return false;
		matrix3x4_t *bones[MAXSTUDIOBONES];
		GetBoneCache()->ReadCachedBonePointers( bones, model->numbones() );
		const Vector start = ray.m_Start + ray.m_StartOffset;
		bool met = false;
		tr.fraction = 1;
		tr.startsolid = tr.allsolid = false;
		for ( int i = 0; i < set->numhitboxes; i++ )			// R_StudioHull (1006DED0) and SV_HullForStudioModel
		{
			const mstudiobbox_t *box = set->pHitbox( i );
			matrix3x4_t bone;
			ConcatTransforms( there, *bones[box->bone], bone );
			Vector at, way;
			VectorITransform( start, bone, at );
			VectorIRotate( ray.m_Delta, bone, way );
			float in = 0, out = 1;
			int side = -1;
			for ( int k = 0; k < 3 && in <= out; k++ )
			{
				const float wider = 0.5f * ( fabsf( bone[0][k] ) + fabsf( bone[1][k] ) + fabsf( bone[2][k] ) );	// sv_clienttrace 1
				const float low = box->bbmin[k] - wider - at[k], high = box->bbmax[k] + wider - at[k];
				if ( way[k] == 0 )
				{
					if ( low > 0 || high < 0 )
						in = 2;
					continue;
				}
				const float near_ = ( way[k] > 0 ? low : high ) / way[k], far_ = ( way[k] > 0 ? high : low ) / way[k];
				if ( near_ > in )
				{
					in = near_;
					side = k;
				}
				out = MIN( out, far_ );
			}
			if ( in > out || ( met && in >= tr.fraction ) )
				continue;
			met = true;
			tr.fraction = in;
			tr.startsolid = side < 0;
			tr.allsolid = side < 0 && out >= 1;
			if ( side >= 0 )
				MatrixGetColumn( bone, side, tr.plane.normal );
			if ( side >= 0 && way[side] > 0 )
				tr.plane.normal = -tr.plane.normal;
			tr.hitgroup = box->group;
			tr.hitbox = i;
			const mstudiobone_t *of = model->pBone( box->bone );
			tr.contents = of->contents | CONTENTS_HITBOX;
			tr.physicsbone = of->physicsbone;
			tr.surface.name = "**studio**";
			tr.surface.flags = SURF_HITBOX;
			tr.surface.surfaceProps = physprops->GetSurfaceIndex( of->pszSurfaceProp() );
		}
		if ( met )
		{
			tr.startpos = start;
			tr.endpos = start + ray.m_Delta * tr.fraction;
			tr.plane.dist = DotProduct( tr.plane.normal, tr.endpos );
		}
		return true;										// also for a miss: false would make him a box
	}
	void Board( CBaseEntity *tank );
	void Leave( const Vector &feet );
	CBaseEntity *Tank() { return m_tank; }
	bool m_gas, m_gasShown;										// m_bGasTank, m_bClientGasTank
	virtual int FlashlightIsOn() { return m_lampOn; }
	virtual void FlashlightTurnOn() { SwitchLamp( true ); }
	virtual void FlashlightTurnOff() { SwitchLamp( false ); }
	virtual void PostThink()
	{
		BaseClass::PostThink();
		ShowLamp();
	}
	void ToggleHud() { m_hide = m_hide & HIDE_HEALTH ? m_hide & ~( HIDE_HEALTH | HIDE_WEAPONS ) : m_hide | HIDE_HEALTH | HIDE_WEAPONS; }	// CToggleHud
	virtual void WaterMove();
	virtual void CheckTimeBasedDamage();
	virtual void Event_Killed( const CTakeDamageInfo &info );
	virtual bool ShouldGib( const CTakeDamageInfo &info )
	{
		return ( GetHealth() < -40 && !( info.GetDamageType() & DMG_NEVERGIB ) ) || ( info.GetDamageType() & DMG_ALWAYSGIB );
	}
	virtual bool Event_Gibbed( const CTakeDamageInfo & )
	{
		AddSolidFlags( FSOLID_NOT_SOLID );
		GN_Sound( this, CHAN_WEAPON, "common/bodysplat.wav" );
		GN_ThrowHumanGibs( this );
		AddEffects( EF_NODRAW );
		return true;
	}
	virtual void Event_Dying( const CTakeDamageInfo & )
	{
		const int cry = random->RandomInt( 1, 5 );				// DeathSound: two of five are silent
		if ( cry <= 3 )
			GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "player/pl_pain%d.wav", cry + 4 ) );
		UTIL_EmitGroupnameSuit( edict(), "HEV_DEAD" );
		SetLocalAngles( QAngle( 0, GetLocalAngles().y, 0 ) );
	}
	virtual void PlayerDeathThink();
	virtual void PlayerUse();
	virtual CBaseEntity *FindUseEntity();
	virtual void DamageEffect( float, int ) {}					// HL2's colours, blood and sounds for what hits him
	virtual void OnDamagedByExplosion( const CTakeDamageInfo & ) {}	// and its ringing in the ears
	// The player chooses his weapon himself: AddPlayerItem has the switch commented out. SelectItem does not ask for ammunition.
	virtual bool Weapon_CanSwitchTo( CBaseCombatWeapon *weapon )
	{
		if ( !GN_Native() )
			return BaseClass::Weapon_CanSwitchTo( weapon );
		return m_choosing && !dynamic_cast<CGnFound *>( weapon ) && ( !GetActiveWeapon() || GetActiveWeapon()->CanHolster() );
	}
	virtual bool BumpWeapon( CBaseCombatWeapon *weapon )
	{
		const bool known = GN_Native() && Weapon_OwnsThisType( weapon->GetClassname(), weapon->GetSubType() );
		if ( !BaseClass::BumpWeapon( weapon ) )
			return false;
		if ( known )
		{
			GN_Sound( this, CHAN_ITEM, "items/9mmclip1.wav" );	// AddPrimaryAmmo
			return true;
		}
		GN_Sound( this, CHAN_ITEM, "items/gunpickup2.wav" );	// weapons.cpp: CBasePlayerItem::DefaultTouch
		return true;
	}
	virtual bool Weapon_EquipAmmoOnly( CBaseCombatWeapon *weapon )	// AddDuplicate: if he has room for one round, all of it is gone
	{
		if ( !BaseClass::Weapon_EquipAmmoOnly( weapon ) )
			return false;
		if ( GN_Native() )
		{
			weapon->m_iClip1 = weapon->UsesClipsForAmmo1() ? 0 : weapon->m_iClip1.Get();
			weapon->SetPrimaryAmmoCount( 0 );
		}
		return true;
	}
	virtual int GiveAmmo( int count, int type, bool quiet )
	{
		const int given = BaseClass::GiveAmmo( count, type, true );	// what gives it makes the sound
		if ( given > 0 )
			GN_ShowAmmoPickup( this, type, given );
		return given;
	}
	virtual void ItemPostFrame()
	{
		if ( m_tank )
			return;
		for ( int i = 0; i < WeaponCount(); i++ )
		{
			CGnWeapon *weapon = dynamic_cast<CGnWeapon *>( GetWeapon( i ) );
			if ( weapon )
				weapon->InventoryFrame();
		}
		BaseClass::ItemPostFrame();
	}
	virtual void UpdateClientData()
	{
		CBaseEntity *used = m_hUseEntity;
		if ( GN_UpdateHud( this, m_hide | ( used && FClassnameIs( used, "func_tank" ) ? HIDE_WEAPONS : 0 ) ) )	// CFuncTank::StartControl
			m_gasShown = false;
		if ( m_gas && !m_gasShown )
		{
			m_gasShown = true;
			GN_ShowTank( this, 3 );
		}
		if ( m_DmgTake || m_DmgSave || m_bitsHUDDamage != m_bitsDamageType )	// before HL2's, which forgets them
			GN_ShowDamage( this, clamp( (int)m_DmgSave, 0, 255 ), clamp( (int)m_DmgTake, 0, 255 ),
				m_bitsDamageType & g_pGameRules->Damage_GetShowOnHud(), m_damageFrom );
		BaseClass::UpdateClientData();
		if ( !m_lampTime || m_lampTime > gpGlobals->curtime )
			return;
		if ( !m_lampOn )										// the light costs nothing: that is commented out in the original
		{
			if ( m_lampBattery < 100 )
			{
				m_lampBattery++;
				m_lampTime = gpGlobals->curtime + 0.2f;
			}
			else
				m_lampTime = 0;
		}
		GN_ShowLampBattery( this, m_lampBattery );
	}
	virtual bool ClientCommand( const CCommand &args )			// client.cpp: what the original client DLL sends
	{
		CGnWeapon *weapon = dynamic_cast<CGnWeapon *>( GetActiveWeapon() );
		const char *name = !Q_stricmp( args[0], "use" ) ? args[1] : args[0];
		if ( g_gnPlay && !g_gnPlaying && ( !Q_strncmp( name, "cust", 4 ) || !Q_strncmp( name, "weapon_", 7 ) ) )
			return true;											// a test: the client is not to choose by itself what it has picked up
		if ( !Q_strncmp( name, "custupdate", 10 ) )
		{
			if ( weapon )
				GN_TellSettings( this, weapon );
		}
		else if ( !Q_strncmp( name, "cust_", 5 ) )				// CustomizeActiveItem
		{
			if ( weapon && name[5] )
				weapon->Customize( name[5] - '0', atoi( name + 6 ) );
		}
		else if ( !Q_strncmp( name, "weapon_", 7 ) )			// SelectItem
		{
			CBaseCombatWeapon *next = Weapon_OwnsThisType( name );
			m_choosing = true;
			if ( next && next != GetActiveWeapon() )
				Weapon_Switch( next );
			m_choosing = false;
		}
		else
			return BaseClass::ClientCommand( args );
		return true;
	}
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		if ( m_tank )
			return 0;
		if ( info.GetInflictor() )
			m_damageFrom = info.GetInflictor()->WorldSpaceCenter();		// VecBModelOrigin
		if ( GetFlags() & FL_GODMODE && IsAlive() )				// CBaseMonster::TakeDamage: it shows, and the armour is used up
		{
			float damage = info.GetDamage();
			m_armor = m_ArmorValue + m_armorPart;
			UseArmor( damage, info.GetDamageType() );
			m_ArmorValue = (int)m_armor;
			m_armorPart = m_armor - m_ArmorValue;
			m_DmgTake += (int)damage;
			m_bitsDamageType |= info.GetDamageType();
			m_bitsHUDDamage = -1;
			return 0;
		}
		// The armour of the original is worth twice HL2's and wears off in parts of a point. HL2 is not to see it: see OnTakeDamage_Alive.
		const float before = m_DmgTake;
		m_armor = m_ArmorValue + m_armorPart;
		m_ArmorValue = 0;
		m_taken = 0;
		const int taken = BaseClass::OnTakeDamage( info );
		m_ArmorValue = (int)m_armor;
		m_armorPart = m_armor - m_ArmorValue;
		if ( !taken )
			return 0;
		m_DmgTake = before + m_taken;
		if ( ( info.GetDamageType() & DMG_DROWN ) && IsAlive() && GetHealth() <= 75 && info.GetDamage() >= 5 )
			GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "player/drown%d.wav", random->RandomInt( 1, 3 ) ), 0.5f );
		return taken;
	}
	virtual int OnTakeDamage_Alive( const CTakeDamageInfo &info )
	{
		CTakeDamageInfo whole = info;
		float damage = info.GetDamage();
		UseArmor( damage, info.GetDamageType() );
		whole.SetDamage( m_taken = (int)damage );				// CBaseMonster::TakeDamage takes whole points, after the armour
		const Vector speed = GetAbsVelocity();
		const int taken = CBasePlayer::OnTakeDamage_Alive( whole );	// not HL2's own, which only adds sounds
		if ( info.GetInflictor() && info.GetInflictor()->IsWorld() )
			SetAbsVelocity( speed );								// the world hurts, but does not push: FNullEnt( pevInflictor )
		return taken;
	}
private:
	void UseArmor( float &damage, int type )
	{
		if ( !m_armor || type & ( DMG_FALL | DMG_DROWN ) )
			return;
		const float rest = damage * 0.2f, armor = ( damage - rest ) * 0.5f;		// ARMOR_RATIO, ARMOR_BONUS
		damage = armor > m_armor ? damage - m_armor * 2 : rest;
		m_armor = MAX( m_armor - armor, 0.0f );
	}
	void Pose( int sequence, bool again )
	{
		if ( sequence < 0 )
			sequence = 0;										// "look_idle"
		if ( GetSequence() == sequence && !again )
			return;
		SetSequence( sequence );
		SetCycle( 0 );
		ResetSequenceInfo();
	}
	enum { HIDE_WEAPONS = 1, HIDE_HEALTH = 8 };					// HIDEHUD_... of the original
	void SwitchLamp( bool on )
	{
		GN_Sound( this, CHAN_WEAPON, "items/flashlight1.wav" );
		m_lampOn = on;
		GN_ShowLampSwitch( this, on, m_lampBattery );
		m_lampTime = gpGlobals->curtime + ( on ? 1.2f : 0.2f );
	}
	void ShowLamp();
	void HurtByWorld( float damage, int type );
	EHANDLE m_tank;
	Vector m_damageFrom;
	bool m_choosing;
	float m_armor;											// all of it, while he is being hurt
	int m_taken;
	bool m_lampOn;
	int m_lampBattery;
	float m_lampTime;
	int m_hide;
	float m_armorPart;										// of a point, on top of m_ArmorValue
};
BEGIN_DATADESC( CGnPlayer )
	DEFINE_FIELD( m_tank, FIELD_EHANDLE ),
	DEFINE_FIELD( m_gas, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_lampOn, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_lampBattery, FIELD_INTEGER ),
	DEFINE_FIELD( m_lampTime, FIELD_TIME ),
	DEFINE_FIELD( m_hide, FIELD_INTEGER ),
	DEFINE_FIELD( m_armorPart, FIELD_FLOAT ),
END_DATADESC()

// Driving the tank: UseVehicle and EjectPlayer, vehicletank.cpp. He is where the original's middle of him would be, without any size
void CGnPlayer::Board( CBaseEntity *tank )
{
	const bool again = m_tank == tank;
	m_tank = tank;
	const Vector middle( 0, 0, 36 );
	UTIL_SetSize( this, middle, middle );
	AddEFlags( EFL_USE_PARTITION_WHEN_NOT_SOLID );				// monsters still see him
	AddSolidFlags( FSOLID_NOT_SOLID );
	SetMoveType( MOVETYPE_NOCLIP );
	m_takedamage = DAMAGE_NO;
	if ( again )
		return;
	SetViewOffset( GetViewOffset() + Vector( 0, 0, GetFlags() & FL_DUCKING ? 18 : 0 ) );
	RemoveFlag( FL_DUCKING );
	SetGroundEntity( NULL );
	SetAbsVelocity( vec3_origin );
	ClearUseEntity();
	AddEffects( EF_NODRAW );
	m_hide |= HIDE_WEAPONS | HIDE_HEALTH;
	CBaseCombatWeapon *weapon = GetActiveWeapon();
	if ( weapon )
	{
		weapon->Holster();
		Weapon_SetLast( weapon );
		SetActiveWeapon( NULL );
	}
}

void CGnPlayer::Leave( const Vector &feet )
{
	m_tank = NULL;
	SetAbsOrigin( feet );
	UTIL_SetSize( this, VEC_HULL_MIN, VEC_HULL_MAX );
	RemoveEFlags( EFL_USE_PARTITION_WHEN_NOT_SOLID );
	RemoveSolidFlags( FSOLID_NOT_SOLID );
	SetMoveType( MOVETYPE_WALK );
	m_takedamage = DAMAGE_YES;
	SetViewOffset( VEC_VIEW );
	SnapEyeAngles( QAngle( 0, EyeAngles().y, 0 ) );
	m_Local.m_flFallVelocity = 0;
	SetAbsVelocity( vec3_origin );
	m_gasShown = false;
	RemoveEffects( EF_NODRAW );
	m_hide &= ~( HIDE_WEAPONS | HIDE_HEALTH );
	if ( Weapon_GetLast() )
	{
		m_choosing = true;
		Weapon_Switch( Weapon_GetLast() );
		m_choosing = false;
	}
}

void GN_BoardTank( CBasePlayer *player, CBaseEntity *tank )
{
	CGnPlayer *own = dynamic_cast<CGnPlayer *>( player );
	if ( own )
		own->Board( tank );
}

void GN_LeaveTank( CBasePlayer *player, const Vector &feet )
{
	CGnPlayer *own = dynamic_cast<CGnPlayer *>( player );
	if ( own )
		own->Leave( feet );
}

CBaseEntity *GN_TankOf( CBaseEntity *entity )
{
	CGnPlayer *own = entity && entity->IsPlayer() ? dynamic_cast<CGnPlayer *>( entity ) : NULL;
	return own ? own->Tank() : NULL;
}

bool GN_TakeGas( CBasePlayer *player )							// CItemGasCan
{
	CGnPlayer *own = dynamic_cast<CGnPlayer *>( player );
	if ( !own || own->m_gas )
		return false;
	own->m_gas = own->m_gasShown = true;
	GN_ShowTank( player, 3 );
	return true;
}

bool GN_UseGas( CBasePlayer *player )
{
	CGnPlayer *own = dynamic_cast<CGnPlayer *>( player );
	if ( !own || !own->m_gas )
		return false;
	own->m_gas = own->m_gasShown = false;
	return true;
}

// What the key for using reaches: whatever is within 64 units of his middle and lies best in his view, walls or not. player.cpp: CBasePlayer::PlayerUse
CBaseEntity *CGnPlayer::FindUseEntity()
{
	if ( !GN_Native() )
		return BaseClass::FindUseEntity();
	const Vector middle = GetAbsOrigin() + Vector( 0, 0, GetFlags() & FL_DUCKING ? 18 : 36 ), eyes = EyePosition();
	Vector forward;
	AngleVectors( pl.v_angle, &forward );
	CBaseEntity *best = NULL;
	float most = 0.7f;											// VIEW_FIELD_NARROW
	for ( CBaseEntity *entity = NULL; ( entity = gEntList.FindEntityInSphere( entity, middle, 64 ) ) != NULL; )
	{
		if ( !( entity->ObjectCaps() & ( FCAP_IMPULSE_USE | FCAP_CONTINUOUS_USE | FCAP_ONOFF_USE ) ) || entity->MyCombatWeaponPointer() || dynamic_cast<CItem *>( entity ) )
			continue;											// Source's things to pick up can be used, the original's cannot
		const Vector half = entity->CollisionProp()->OBBSize() * 0.5f;
		Vector way = entity->WorldSpaceCenter() - eyes;
		for ( int i = 0; i < 3; i++ )							// UTIL_ClampVectorToBox
			way[i] = way[i] > half[i] ? way[i] - half[i] : way[i] < -half[i] ? way[i] + half[i] : 0;
		VectorNormalize( way );
		const float dot = DotProduct( way, forward );
		if ( dot > most )
		{
			best = entity;
			most = dot;
		}
	}
	return best;
}

void CGnPlayer::PlayerUse()
{
	const bool pressed = ( m_afButtonPressed & IN_USE ) != 0, released = ( m_afButtonReleased & IN_USE ) != 0;
	CBaseEntity *ground = GetGroundEntity();
	if ( !GN_Native() || ( pressed && ( m_afPhysicsFlags & PFLAG_DIROVERRIDE || ( ground && ground->ObjectCaps() & FCAP_DIRECTIONAL_USE ) ) ) )
		return BaseClass::PlayerUse();							// trains that one drives
	if ( !( m_nButtons & IN_USE ) && !pressed && !released )
		return;
	if ( pressed && ClearUseEntity() )							// lets go of the gun
		return;
	CBaseEntity *entity = FindUseEntity();
	if ( pressed )
		GN_Sound( this, CHAN_ITEM, entity ? "common/wpn_select.wav" : "common/wpn_denyselect.wav", 0.4f );
	if ( !entity )
		return;
	const int caps = entity->ObjectCaps();
	const bool on = ( m_nButtons & IN_USE && caps & FCAP_CONTINUOUS_USE ) || ( pressed && caps & ( FCAP_IMPULSE_USE | FCAP_ONOFF_USE ) );
	if ( !on && !( released && caps & FCAP_ONOFF_USE ) )
		return;
	if ( on && caps & FCAP_CONTINUOUS_USE )
		m_afPhysicsFlags |= PFLAG_USING;
	variant_t nothing;
	entity->AcceptInput( "Use", this, this, nothing, USE_TOGGLE );
	m_Local.m_nOldButtons |= IN_USE;							// as HL2 does
	m_afButtonPressed &= ~IN_USE;
}

void GN_ToggleHud( CBasePlayer *player )
{
	CGnPlayer *own = dynamic_cast<CGnPlayer *>( player );
	if ( own )
		own->ToggleHud();
}

// The light of the lamp: gm_hudstate.cpp has the same for the hosted game (the original client's 10009E96)
void CGnPlayer::ShowLamp()
{
	static bool s_shown;
	const bool on = m_lampOn && !m_tank;						// the engine skips who isn't drawn before it gives him his light: hw.dll 10009956
	if ( !on && !s_shown )
		return;
	s_shown = on;
	trace_t tr;
	Vector forward;
	AngleVectors( pl.v_angle, &forward );
	UTIL_TraceLine( EyePosition(), EyePosition() + forward * 2000, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
	const float distance = tr.fraction * 2000, weaker = distance < 500 ? 1 : 500 / distance;
	const Vector at = tr.m_pEnt && tr.m_pEnt->IsNPC() ? tr.m_pEnt->GetAbsOrigin() : tr.endpos;
	CSingleUserRecipientFilter filter( this );					// not reliable: the next one comes in the next tick
	UserMessageBegin( filter, "Gunman" );
		WRITE_BYTE( GM_MESSAGE_LAMP );
		WRITE_STRING( "" );
		WRITE_BYTE( on ? (int)( weaker * weaker * 255 ) : 0 );
		WRITE_FLOAT( 80 );
		for ( int i = 0; i < 3; i++ )
			WRITE_FLOAT( at[i] );
	MessageEnd();
}

// Drowning, bubbles, lava and slime: CBasePlayer::WaterMove, player.cpp
void CGnPlayer::WaterMove()
{
	const float time = gpGlobals->curtime;
	const int level = GetWaterLevel();
	enum { AIRTIME = 12 };
	if ( GetMoveType() == MOVETYPE_NOCLIP || GetHealth() < 0 )
		return;
	if ( level != 3 )
	{
		if ( m_AirFinished < time )
			GN_Sound( this, CHAN_VOICE, "player/pl_wade1.wav" );
		else if ( m_AirFinished < time + 9 )
			GN_Sound( this, CHAN_VOICE, "player/pl_wade2.wav" );
		m_AirFinished = time + AIRTIME;
		m_nDrownDmgRate = 2;
		if ( m_idrowndmg > m_idrownrestored )
		{
			m_bitsDamageType |= DMG_DROWNRECOVER;
			m_bitsDamageType &= ~DMG_DROWN;
			m_rgbTimeBasedDamage[itbd_DrownRecover] = 0;
		}
	}
	else
	{
		m_bitsDamageType &= ~DMG_DROWNRECOVER;
		m_rgbTimeBasedDamage[itbd_DrownRecover] = 0;
		if ( m_AirFinished >= time )
			m_bitsDamageType &= ~DMG_DROWN;
		else if ( m_PainFinished < time )
		{
			m_nDrownDmgRate = MIN( m_nDrownDmgRate + 1, 5 );
			HurtByWorld( m_nDrownDmgRate, DMG_DROWN );
			m_PainFinished = time + 1;
			m_idrowndmg += m_nDrownDmgRate;
		}
	}
	if ( !level )
	{
		RemoveFlag( FL_INWATER );
		return;
	}
	if ( !random->RandomInt( 0, 31 ) && random->RandomInt( 0, AIRTIME - 1 ) >= (int)( m_AirFinished - time ) )
		GN_Sound( this, CHAN_BODY, UTIL_VarArgs( "player/pl_swim%d.wav", random->RandomInt( 1, 4 ) ), 0.8f );
	const int liquid = GN_Contents( GetAbsOrigin() + Vector( 0, 0, 1 ) );	// pev->watertype, PM_CheckWater
	if ( liquid == GN_LAVA )
		HurtByWorld( 10 * level, DMG_BURN );
	else if ( liquid == GN_SLIME )
		HurtByWorld( 4 * level, DMG_ACID );
	AddFlag( FL_INWATER );
	if ( !( GetFlags() & FL_WATERJUMP ) )
		SetAbsVelocity( GetAbsVelocity() - 0.8f * level * gpGlobals->frametime * GetAbsVelocity() );
}

void CGnPlayer::HurtByWorld( float damage, int type )
{
	CBaseEntity *world = GetContainingEntity( INDEXENT( 0 ) );
	TakeDamage( CTakeDamageInfo( world, world, damage, type ) );
}

void CGnPlayer::CheckTimeBasedDamage()
{
	static const unsigned char durations[] = { 2, 2, 5, 2, 4, 2, 2, 2 };	// DMG_PARALYZE and the seven bits after it, in steps of 2 seconds
	enum { ALL = 0xFF * DMG_PARALYZE, RECOVER = 4, POISON = 2 };
	if ( !( m_bitsDamageType & ALL ) || gpGlobals->curtime - m_tbdPrev < 2 )
		return;
	m_tbdPrev = gpGlobals->curtime;
	for ( int i = 0; i < ARRAYSIZE( durations ); i++ )
	{
		if ( !( m_bitsDamageType & ( DMG_PARALYZE << i ) ) )
			continue;
		if ( i == POISON )
			TakeDamage( CTakeDamageInfo( this, this, 2, DMG_GENERIC ) );
		else if ( i == RECOVER && m_idrowndmg > m_idrownrestored )
		{
			const int back = MIN( m_idrowndmg - m_idrownrestored, 10 );
			TakeHealth( back, DMG_GENERIC );
			m_idrownrestored += back;
			GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "player/undrown%d.wav", random->RandomInt( 1, 3 ) ), clamp( 1.1f - (float)m_idrownrestored / m_idrowndmg, 0.0f, 1.0f ) );
		}
		if ( !m_rgbTimeBasedDamage[i] )
			m_rgbTimeBasedDamage[i] = durations[i];
		else if ( !--m_rgbTimeBasedDamage[i] )
			m_bitsDamageType &= ~( DMG_PARALYZE << i );
	}
}

// Nothing falls out of his hands and he does not become a ragdoll: CBasePlayer::Killed
void CGnPlayer::Event_Killed( const CTakeDamageInfo &info )
{
	g_pGameRules->PlayerKilled( this, info );
	ClearUseEntity();
	CSound *sound = CSoundEnt::SoundPointerForIndex( CSoundEnt::ClientSoundIndex( edict() ) );
	if ( sound )
		sound->Reset();
	SetAnimation( PLAYER_DIE );
	m_lifeState = LIFE_DYING;
	pl.deadflag = true;
	SetMoveType( MOVETYPE_FLYGRAVITY );
	Vector speed = GetAbsVelocity();
	SetGroundEntity( NULL );
	if ( speed.z < 10 )
		speed.z += random->RandomFloat( 0, 300 );
	SetAbsVelocity( speed );
	SetSuitUpdate( NULL, false, 0 );
	SetFOV( this, 0 );
	m_flDeathTime = gpGlobals->curtime;
	GN_ShowDeath( this );
}

void CGnPlayer::PlayerDeathThink()								// from PreThink alone, once for each command
{
	if ( GetFlags() & FL_ONGROUND )
	{
		Vector speed = GetAbsVelocity();
		const float length = VectorNormalize( speed ) - 20;
		SetAbsVelocity( length <= 0 ? vec3_origin : speed * length );
	}
	if ( HasWeapons() )											// PackDeadPlayerItems
	{
		if ( GetActiveWeapon() )
			GetActiveWeapon()->Holster();
		RemoveAllItems( false );
		GN_ShowNoWeapon( this );
	}
	if ( GetModelIndex() && !IsSequenceFinished() && m_lifeState == LIFE_DYING )
	{
		StudioFrameAdvance();
		if ( ++m_iRespawnFrames < 120 )
			return;
	}
	if ( m_lifeState == LIFE_DYING )
	{
		m_lifeState = LIFE_DEAD;
		m_flDeathAnimTime = gpGlobals->curtime;
	}
	StopAnimation();
	const int score = 1 << 15;									// IN_SCORE of the original, which its client presses for the dead
	const bool pressed = ( m_nButtons & ~( IN_SCORE | score ) ) != 0;
	if ( m_lifeState == LIFE_DEAD )
	{
		if ( !pressed )											// wait for all buttons released
			m_lifeState = LIFE_RESPAWNABLE;
		return;
	}
	if ( !pressed )
		return;
	extern void respawn( CBaseEntity *player, bool corpse );
	m_nButtons = 0;
	m_iRespawnFrames = 0;
	respawn( this, false );										// loads the last saved game
}

// "player" is one class on native maps and another on all others
static CEntityFactory<CHL2_Player> s_factory( "gn_player_hl2" );
static CEntityFactory<CGnPlayer> s_native( "gn_player" );
class CGnPlayerFactory : public IEntityFactory
{
public:
	CGnPlayerFactory() { EntityFactoryDictionary()->InstallFactory( this, "player" ); }
	virtual IServerNetworkable *Create( const char *name )
	{
		return GN_Native() ? s_native.Create( name ) : s_factory.Create( name );
	}
	virtual void Destroy( IServerNetworkable *entity )
	{
		if ( entity )
			entity->Release();
	}
	virtual size_t GetEntitySize() { return MAX( sizeof( CGnPlayer ), sizeof( CHL2_Player ) ); }
};
static CGnPlayerFactory s_player;

// For measuring: where the player is and how fast
CON_COMMAND( gunman_native_where, "Position, speed and health of the player" )
{
	CBasePlayer *player = UTIL_GetCommandClient();
	if ( !player )
		return;
	Msg( "GN %.3f at %.2f %.2f %.2f speed %.2f %.2f %.2f view %.2f ground %d flags %x health %d ammo %d water %d armor %d\n", gpGlobals->curtime, VectorExpand( player->GetAbsOrigin() ),
			VectorExpand( player->GetAbsVelocity() ), player->GetViewOffset().z, player->GetGroundEntity() != NULL, player->GetFlags(), player->GetHealth(),
			player->GetAmmoCount( "uranium" ), player->GetWaterLevel(), player->ArmorValue() );
	const bool ducked = ( player->GetFlags() & FL_DUCKING ) != 0;
	const Vector at = player->GetAbsOrigin(), maxs = ducked ? VEC_DUCK_HULL_MAX : VEC_HULL_MAX;
	trace_t tr;
	Ray_t ray;
	ray.Init( at, at, VEC_HULL_MIN, maxs );
	GN_TraceWorld( at, at, ducked, tr );
	if ( tr.startsolid )
		Msg( "GN stuck in the world\n" );
	CBaseEntity *near_[64];
	const int count = UTIL_EntitiesInBox( near_, ARRAYSIZE( near_ ), at + VEC_HULL_MIN, at + maxs, 0 );
	for ( int i = 0; i < count; i++ )
	{
		if ( near_[i] == player || !near_[i]->IsSolid() )
			continue;
		enginetrace->ClipRayToEntity( ray, MASK_PLAYERSOLID, near_[i], &tr );
		if ( tr.startsolid )
			Msg( "GN stuck in %s '%s'\n", near_[i]->GetClassname(), STRING( near_[i]->GetEntityName() ) );
	}
}

CON_COMMAND( gunman_native_who, "What entities of a class (* at its end for any that begin so) are doing" )
{
	if ( args.ArgC() < 2 )
		return;
	for ( CBaseEntity *it = NULL; ( it = gEntList.FindEntityByClassname( it, args[1] ) ) != NULL; )
	{
		CAI_BaseNPC *npc = it->MyNPCPointer();
		CBaseAnimating *model = it->GetBaseAnimating();
		Msg( "WHO %d %s '%s' at %.0f %.0f %.0f speed %.0f health %d", it->entindex(), it->GetClassname(), STRING( it->GetEntityName() ), VectorExpand( it->GetSolid() == SOLID_BSP ? it->WorldSpaceCenter() : it->GetAbsOrigin() ), it->GetAbsVelocity().Length(), it->GetHealth() );
		if ( model && model->GetModelPtr() )
			Msg( " plays %s", model->GetSequenceName( model->GetSequence() ) );
		if ( npc )
			Msg( " state %d schedule %s enemy %s", npc->GetState(), npc->GetCurSchedule() ? npc->GetCurSchedule()->GetName() : "none", npc->GetEnemy() ? npc->GetEnemy()->GetClassname() : "none" );
		Msg( "\n" );
	}
}
