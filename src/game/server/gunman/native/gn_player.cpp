// The player on native maps: HL2's, with the original's speed and damage.
#include "cbase.h"
#include "hl2_player.h"
#include "ai_basenpc.h"
#include "gunman/native/gn_native.h"
#include "gn_level.h"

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
		PrecacheSound( "items/gunpickup2.wav" );
	}
	virtual void Spawn()
	{
		BaseClass::Spawn();
		SetMaxSpeed( 320 );
		SetDefaultFOV( 90 );
		// Only for the trial, whose map one normally reaches with weapons from earlier ones
		GiveNamedItem( "weapon_gausspistol" );
		CBasePlayer::GiveAmmo( 115, "uranium", true );
	}
	virtual void PreThink()
	{
		BaseClass::PreThink();
		SetMaxSpeed( 320 );									// HL2 sets its own walking and running speeds
	}
	virtual bool BumpWeapon( CBaseCombatWeapon *weapon )
	{
		if ( !BaseClass::BumpWeapon( weapon ) )
			return false;
		StopSound( "HL2Player.PickupWeapon" );
		GN_Sound( this, CHAN_ITEM, "items/gunpickup2.wav" );	// weapons.cpp: CBasePlayerItem::DefaultTouch
		return true;
	}
	virtual int OnTakeDamage_Alive( const CTakeDamageInfo &info )
	{
		CTakeDamageInfo whole = info;
		whole.SetDamage( (int)info.GetDamage() );			// CBaseMonster::TakeDamage takes whole points, after the armour
		return BaseClass::OnTakeDamage_Alive( whole );
	}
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

// The menu that changes the way a weapon fires is the original client's. The trial has a command in its place.
CON_COMMAND( gunman_firetype, "How the Gauss pistol fires on a native map: 1 single, 2 bolt, 3 rapid" )
{
	CBasePlayer *player = UTIL_GetCommandClient();
	CBaseCombatWeapon *weapon = player ? player->Weapon_OwnsThisType( "weapon_gausspistol" ) : NULL;
	if ( weapon && args.ArgC() == 2 )
		weapon->SetSubType( clamp( atoi( args[1] ), 1, 3 ) );
}

// For measuring: where the player is and how fast
CON_COMMAND( gunman_native_where, "Position, speed and health of the player" )
{
	CBasePlayer *player = UTIL_GetCommandClient();
	if ( player )
		Msg( "GN %.3f at %.2f %.2f %.2f speed %.2f %.2f %.2f view %.2f ground %d flags %x health %d ammo %d\n", gpGlobals->curtime, VectorExpand( player->GetAbsOrigin() ),
			VectorExpand( player->GetAbsVelocity() ), player->GetViewOffset().z, player->GetGroundEntity() != NULL, player->GetFlags(), player->GetHealth(),
			player->GetAmmoCount( "uranium" ) );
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
