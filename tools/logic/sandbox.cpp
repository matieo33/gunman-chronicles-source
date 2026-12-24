// EXPERIMENT (branch experiment/hl2-sandbox): what src/game/server/gunman/goldsrc/gm_sandbox.cpp needs from inside the original
// code. Compiled into gunman_logic.dll after the original's files; nothing of the original game uses it.
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "player.h"

extern int gEvilImpulse101;

#define SANDBOX_EXPORT extern "C" __declspec( dllexport )

// Things outside of this delete themselves. HL2's maps are larger than the original's; see EDITS in build_logic.py.
SANDBOX_EXPORT float g_flSandboxWorld = 4096;
typedef void ( *SandboxHurt )( edict_t *target, float damage, int bits, const float *from );
SANDBOX_EXPORT SandboxHurt g_pfnSandboxHurt = NULL;

// Stands where something of HL2 is and passes on what hits it. pev->iuser1: 0 a thing, 1 an enemy, 2 a friend
class CSandboxTarget : public CBaseMonster
{
public:
	void Spawn( void )
	{
		pev->solid = SOLID_NOT;
		pev->movetype = MOVETYPE_NONE;
		pev->takedamage = DAMAGE_NO;
		pev->health = pev->max_health = 100000;
		pev->effects |= EF_NODRAW;
		pev->nextthink = 0;
		m_bloodColor = DONT_BLEED;
	}
	int Classify( void ) { return pev->iuser1 == 1 ? CLASS_ALIEN_TUBE : pev->iuser1 == 2 ? CLASS_PLAYER_ALLY : CLASS_NONE; }
	int BloodColor( void ) { return DONT_BLEED; }
	BOOL IsAlive( void ) { return TRUE; }
	void TraceAttack( entvars_t *pevAttacker, float flDamage, Vector vecDir, TraceResult *ptr, int bitsDamageType )
	{
		if ( pev->takedamage )
			AddMultiDamage( pevAttacker, this, flDamage, bitsDamageType );		// HL2 knows better where it was hit
	}
	int TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType )
	{
		if ( pev->takedamage && g_pfnSandboxHurt )
		{
			// HL2 tells pellets from bullets: DMG_BUCKSHOT, 1 << 29
			CBaseEntity *attacker = pevAttacker ? CBaseEntity::Instance( pevAttacker ) : NULL;
			CBasePlayerItem *gun = attacker && attacker->IsPlayer() ? ( (CBasePlayer *)attacker )->m_pActiveItem : NULL;
			if ( ( bitsDamageType & DMG_BULLET ) && gun && FClassnameIs( gun->pev, "weapon_shotgun" ) )
				bitsDamageType |= 1 << 29;
			g_pfnSandboxHurt( edict(), flDamage, bitsDamageType, pevInflictor ? (const float *)pevInflictor->origin : NULL );
		}
		return 1;
	}
	int TakeHealth( float, int ) { return 0; }
};
LINK_ENTITY_TO_CLASS( monster_sandbox, CSandboxTarget );

static CBasePlayer *PlayerOf( edict_t *ent )
{
	CBaseEntity *e = CBaseEntity::Instance( ent );
	return e && e->IsPlayer() ? (CBasePlayer *)e : NULL;
}

// Without cheats, and what he has no use for is gone at once
SANDBOX_EXPORT void SandboxGive( edict_t *ent, const char *item )
{
	CBasePlayer *player = PlayerOf( ent );
	if ( !player )
		return;
	gEvilImpulse101 = TRUE;
	player->GiveNamedItem( STRING( ALLOC_STRING( item ) ) );
	gEvilImpulse101 = FALSE;
}

// The original leaves the choice to the player and starts with empty hands. Here a gun is drawn when he has nothing or his fists
SANDBOX_EXPORT void SandboxDraw( edict_t *ent, const char *item )
{
	CBasePlayer *player = PlayerOf( ent );
	if ( player && ( !player->m_pActiveItem || FClassnameIs( player->m_pActiveItem->pev, "weapon_fists" ) ) )
		player->SelectItem( item );
}

// While HL2 has the hands: no crosshair, no ammunition, no choosing (player.cpp sends it on when it changes). 64 is ours,
// for the gauge and the ammunition symbol: EDITS in tools/client/build_client.py
SANDBOX_EXPORT void SandboxHands( edict_t *ent, int away )
{
	if ( CBasePlayer *player = PlayerOf( ent ) )
		player->m_iHideHUD = away ? player->m_iHideHUD | HIDEHUD_WEAPONS | 64 : player->m_iHideHUD & ~( HIDEHUD_WEAPONS | 64 );
}

// Gives up to count, returns how many he took. With count 0: how many he could take
SANDBOX_EXPORT int SandboxAmmo( edict_t *ent, const char *name, int count, int most )
{
	CBasePlayer *player = PlayerOf( ent );
	const int index = player ? CBasePlayer::GetAmmoIndex( name ) : -1;
	if ( index < 0 )
		return 0;
	const int room = max( most - player->AmmoInventory( index ), 0 );
	if ( count > 0 && room > 0 )
		player->GiveAmmo( min( count, room ), (char *)name, most );
	return count > 0 ? min( count, room ) : room;
}
