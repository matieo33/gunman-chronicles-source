// The player on native maps: HL2's, with the original's speed and damage.
#include "cbase.h"
#include "hl2_player.h"
#include "ai_basenpc.h"
#include "in_buttons.h"
#include "usercmd.h"
#include "npcevent.h"
#include "bone_setup.h"
#include "vphysics_interface.h"
#include "gunman/native/gn_native.h"
#include "gn_level.h"
#include "gn_weapon.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

void (*g_gnPlay)( CBasePlayer *player, CUserCmd *command );
bool g_gnPlaying;

class CGnPlayer : public CHL2_Player
{
	DECLARE_CLASS( CGnPlayer, CHL2_Player );
public:
	virtual void Precache()
	{
		BaseClass::Precache();
		UTIL_PrecacheOther( "weapon_gausspistol" );
		static const char *const weapons[] = { "weapon_dml", "weapon_dmlGrenade", "weapon_fists", "weapon_shotgun", "weapon_minigun", "weapon_beamgun", "weapon_SPchemicalgun", "cust_2GaussPistolSniper", "cust_2MinigunCooled" };
		for ( int i = 0; i < ARRAYSIZE( weapons ); i++ )
			UTIL_PrecacheOther( weapons[i] );
		PrecacheSound( "items/gunpickup2.wav" );
		PrecacheSound( "items/9mmclip1.wav" );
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
		m_choosing = true;										// what one starts with is in the hand
		Weapon_Switch( Weapon_OwnsThisType( "weapon_gausspistol" ) );
		m_choosing = false;
		CBasePlayer::GiveAmmo( 115, "uranium", true );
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
			"weapon_minigun", "cust_2MinigunCooled", "weapon_dml", "weapon_dmlGrenade" };	// weapon_aicore is still to come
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
	virtual void FlashlightTurnOn() {}							// HL2's; the original's is still to come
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
		if ( info.GetInflictor() )
			m_damageFrom = info.GetInflictor()->WorldSpaceCenter();		// VecBModelOrigin
		const Vector speed = GetAbsVelocity();
		const int taken = BaseClass::OnTakeDamage( info );
		if ( GN_Native() && info.GetInflictor() && info.GetInflictor()->IsWorld() )
			SetAbsVelocity( speed );								// the world hurts, but does not push: FNullEnt( pevInflictor )
		return taken;
	}
	virtual int OnTakeDamage_Alive( const CTakeDamageInfo &info )
	{
		CTakeDamageInfo whole = info;
		whole.SetDamage( (int)info.GetDamage() );			// CBaseMonster::TakeDamage takes whole points, after the armour
		return BaseClass::OnTakeDamage_Alive( whole );
	}
private:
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
	Vector m_damageFrom;
	bool m_choosing;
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
