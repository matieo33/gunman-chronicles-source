// The player on native maps: HL2's, with the original's speed and damage.
#include "cbase.h"
#include "hl2_player.h"
#include "ai_basenpc.h"
#include "in_buttons.h"
#include "gunman/native/gn_native.h"
#include "gn_level.h"
#include "gn_weapon.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

class CGnPlayer : public CHL2_Player
{
	DECLARE_CLASS( CGnPlayer, CHL2_Player );
public:
	virtual void Precache()
	{
		BaseClass::Precache();
		UTIL_PrecacheOther( "weapon_gausspistol" );
		UTIL_PrecacheOther( "weapon_dml" );
		PrecacheSound( "items/gunpickup2.wav" );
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
		EquipSuit( false );										// CHalfLifeRules::PlayerSpawn
		// Only for the trial, whose map one normally reaches with weapons from earlier ones
		GiveNamedItem( "weapon_gausspistol" );
		CBasePlayer::GiveAmmo( 115, "uranium", true );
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
		m_nButtons = buttons;
		SetMaxSpeed( 320 );									// HL2 sets its own walking and running speeds
	}
	virtual void FlashlightTurnOn() {}							// HL2's; the original's is still to come
	virtual bool BumpWeapon( CBaseCombatWeapon *weapon )
	{
		if ( !BaseClass::BumpWeapon( weapon ) )
			return false;
		GN_Sound( this, CHAN_ITEM, "items/gunpickup2.wav" );	// weapons.cpp: CBasePlayerItem::DefaultTouch
		return true;
	}
	virtual int GiveAmmo( int count, int type, bool quiet )
	{
		const int given = BaseClass::GiveAmmo( count, type, quiet );
		if ( given > 0 )
			GN_ShowAmmoPickup( this, type, given );
		return given;
	}
	virtual void ItemPostFrame()
	{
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
		GN_UpdateHud( this );
		if ( m_DmgTake || m_DmgSave || m_bitsHUDDamage != m_bitsDamageType )	// before HL2's, which forgets them
			GN_ShowDamage( this, clamp( (int)m_DmgSave, 0, 255 ), clamp( (int)m_DmgTake, 0, 255 ),
				m_bitsDamageType & g_pGameRules->Damage_GetShowOnHud(), m_damageFrom );
		BaseClass::UpdateClientData();
	}
	virtual bool ClientCommand( const CCommand &args )			// client.cpp: what the original client DLL sends
	{
		CGnWeapon *weapon = dynamic_cast<CGnWeapon *>( GetActiveWeapon() );
		const char *name = !Q_stricmp( args[0], "use" ) ? args[1] : args[0];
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
			if ( next && next != GetActiveWeapon() && ( !weapon || weapon->CanHolster() ) )
				Weapon_Switch( next );
		}
		else
			return BaseClass::ClientCommand( args );
		return true;
	}
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		if ( info.GetInflictor() )
			m_damageFrom = info.GetInflictor()->WorldSpaceCenter();		// VecBModelOrigin
		return BaseClass::OnTakeDamage( info );
	}
	virtual int OnTakeDamage_Alive( const CTakeDamageInfo &info )
	{
		CTakeDamageInfo whole = info;
		whole.SetDamage( (int)info.GetDamage() );			// CBaseMonster::TakeDamage takes whole points, after the armour
		return BaseClass::OnTakeDamage_Alive( whole );
	}
private:
	Vector m_damageFrom;
};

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
	Msg( "GN %.3f at %.2f %.2f %.2f speed %.2f %.2f %.2f view %.2f ground %d flags %x health %d ammo %d\n", gpGlobals->curtime, VectorExpand( player->GetAbsOrigin() ),
			VectorExpand( player->GetAbsVelocity() ), player->GetViewOffset().z, player->GetGroundEntity() != NULL, player->GetFlags(), player->GetHealth(),
			player->GetAmmoCount( "uranium" ) );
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
