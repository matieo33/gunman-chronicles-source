// What the player's weapons have in common (weapons.cpp of the original), and the help in aiming (player.cpp).
#include "cbase.h"
#include "ai_basenpc.h"
#include "gamerules.h"
#include "in_buttons.h"
#include "player.h"
#include "gunman/gm_message.h"
#include "gn_level.h"
#include "gn_weapon.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

BEGIN_DATADESC( CGnWeapon )
	DEFINE_ARRAY( m_setting, FIELD_INTEGER, CGnWeapon::SETTINGS ),
	DEFINE_FIELD( m_body, FIELD_INTEGER ),
	DEFINE_FIELD( m_emptySound, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_begun, FIELD_BOOLEAN ),
END_DATADESC()

CGnWeapon::CGnWeapon()
{
	for ( int i = 0; i < SETTINGS; i++ )
		m_setting[i] = 1;
	m_body = 0;
	m_emptySound = true;
	m_begun = false;
}

void CGnWeapon::Spawn()
{
	BaseClass::Spawn();
	CollisionProp()->UseTriggerBounds( true, 2 );					// as CGnItem::Place; HL2 reaches 36 units further
	for ( int i = 0; i < ARRAYSIZE( g_gnItems ); i++ )
		if ( g_gnItems[i].customizes && !g_gnItems[i].IsFound() && FClassnameIs( this, g_gnItems[i].customizes ) )
			m_setting[g_gnItems[i].Option() - 1] = MAX( g_gnItems[i].standard, 1 );
}

// CBasePlayerItem: it falls as a point, so that it comes to lie in narrow shelves too, and blocks nobody
void CGnWeapon::FallInit()
{
	SetModel( GetWorldModel() );
	VPhysicsDestroyObject();
	SetMoveType( MOVETYPE_CUSTOM );								// MOVETYPE_TOSS
	SetSolid( SOLID_BBOX );
	AddSolidFlags( FSOLID_NOT_SOLID | FSOLID_TRIGGER );
	UTIL_SetSize( this, Vector( -24, -24, 0 ), Vector( 24, 24, 16 ) );	// SetObjectCollisionBox: within this he takes it
	SetPickupTouch();
	SetThink( &CBaseCombatWeapon::FallThink );
	SetNextThink( gpGlobals->curtime + 0.1f );
}

void CGnWeapon::PerformCustomPhysics( Vector *at, Vector *velocity, QAngle *angles, QAngle *spin ) { GN_Toss( this, false, m_ground, at, velocity, angles, spin ); }

void CGnWeapon::Activate()
{
	BaseClass::Activate();
	if ( !m_begun && !GetOwner() )
		GN_FirstSteps( this, false );
	m_begun = true;
}

void CGnWeapon::FallThink()
{
	SetNextThink( gpGlobals->curtime + 0.1f );
	if ( !( GetFlags() & FL_ONGROUND ) )
		return;
	if ( GetOwnerEntity() )
		GN_Sound( this, CHAN_VOICE, "items/weapondrop1.wav", 1, ATTN_NORM, random->RandomInt( 95, 124 ) );
	SetLocalAngles( QAngle( 0, GetLocalAngles().y, 0 ) );			// lie flat
	Materialize();
}

bool g_gnGiving;
void CGnWeapon::Equip( CBaseCombatCharacter *owner )				// AddToPlayer
{
	BaseClass::Equip( owner );
	CBasePlayer *player = ToBasePlayer( owner );
	if ( player && !( g_gnGiving && ( Id() == 7 || Id() == 17 || Id() == 30 ) ) )	// the others tell it even then
		GN_ShowWeaponPickup( player, Id() );
}

void CGnFound::Equip( CBaseCombatCharacter *owner )
{
	CBaseEntity *maker = GetOwnerEntity();
	BaseClass::Equip( owner );
	if ( maker && maker != owner )
		maker->DeathNotice( this );									// CCust2GaussPistolSniper::AddToPlayer
	AddEffects( EF_NODRAW );
}

bool CGnWeapon::Raise( int sequence )
{
	CBasePlayer *player = Player();
	if ( !player )
		return false;												// GiveAmmo comes before the owner in Weapon_Equip
	if ( !DefaultDeploy( (char *)GetViewModel(), (char *)GetWorldModel(), ACT_INVALID, (char *)GetAnimPrefix() ) )
		return false;
	GN_ResetAutoaim( player );										// SelectItem
	Anim( sequence );
	player->SetNextAttack( gpGlobals->curtime + 0.5f );
	m_flNextPrimaryAttack = m_flNextSecondaryAttack = gpGlobals->curtime;
	m_flTimeWeaponIdle = gpGlobals->curtime + 1;
	return true;
}

void CGnWeapon::Anim( int sequence )
{
	CBasePlayer *player = Player();
	CBaseViewModel *model = player ? player->GetViewModel() : NULL;
	if ( model )
		model->m_nBody = m_body;
	SendViewModelAnim( sequence );
}

void CGnWeapon::PutAway( float time )
{
	if ( Player() )
		Player()->SetNextAttack( gpGlobals->curtime + time );
}

void CGnWeapon::Empty()
{
	if ( m_emptySound )
		GN_Sound( Player(), CHAN_WEAPON, "weapons/357_cock1.wav", 0.8f );
	m_emptySound = false;
}

bool CGnWeapon::StartReload( int sequence, float time )
{
	CBasePlayer *player = Player();
	if ( MIN( GetMaxClip1() - m_iClip1, player->GetAmmoCount( m_iPrimaryAmmoType ) ) <= 0 )
		return false;
	player->SetNextAttack( gpGlobals->curtime + time );
	Anim( sequence );
	m_bInReload = true;
	m_flTimeWeaponIdle = gpGlobals->curtime + 3;
	return true;
}

void CGnWeapon::ItemPostFrame()									// CBasePlayerWeapon::ItemPostFrame
{
	CBasePlayer *player = Player();
	if ( !player )
		return;
	if ( m_bInReload )												// the player's next attack is over, or this would not be called
	{
		const int count = MIN( GetMaxClip1() - m_iClip1, player->GetAmmoCount( m_iPrimaryAmmoType ) );
		m_iClip1 += count;
		player->RemoveAmmo( count, m_iPrimaryAmmoType );
		m_bInReload = false;
	}
	const float now = gpGlobals->curtime;
	if ( player->m_nButtons & IN_ATTACK2 && m_flNextSecondaryAttack <= now )
	{
		SecondaryAttack();
		player->m_nButtons &= ~IN_ATTACK2;
	}
	else if ( player->m_nButtons & IN_ATTACK && m_flNextPrimaryAttack <= now )
		PrimaryAttack();
	else if ( player->m_nButtons & IN_RELOAD && UsesClipsForAmmo1() && !m_bInReload )
		Reload();
	else if ( !( player->m_nButtons & ( IN_ATTACK | IN_ATTACK2 ) ) )
	{
		if ( m_iClip1 == 0 && player->GetAmmoCount( m_iPrimaryAmmoType ) > 0 && m_flNextPrimaryAttack < now )
			Reload();
		else
			WeaponIdle();
	}
}

//-----------------------------------------------------------------------------
// The help in aiming
//-----------------------------------------------------------------------------
static QAngle s_aim;												// m_vecAutoAim
static float s_lastx, s_lasty;										// what the client was told
bool g_gnOnTarget;													// m_fOnTarget: the sight is on something that lives

static bool AcrossWater( CBasePlayer *player, CBaseEntity *entity )
{
	return player->GetWaterLevel() != 3 ? entity->GetWaterLevel() == 3 : entity->GetWaterLevel() == 0;
}

static QAngle Clamped( const QAngle &angles )
{
	return QAngle( clamp( AngleNormalize( angles.x ), -25.0f, 25.0f ), clamp( AngleNormalize( angles.y ), -12.0f, 12.0f ), angles.z );
}

static void TellAim( CBasePlayer *player )							// PF_crosshairangle_I
{
	if ( s_aim.x == s_lastx && s_aim.y == s_lasty )
		return;
	s_lastx = s_aim.x;
	s_lasty = s_aim.y;
	const signed char data[] = { (signed char)( -s_aim.x * 5 ), (signed char)( s_aim.y * 5 ) };
	const GmMessage message = { 1, 47, "", NULL, 0, (const unsigned char *)data, sizeof( data ), true };	// SVC_CROSSHAIRANGLE
	GM_SendMessage( player, message );
}

static QAngle Deflection( CBasePlayer *player, float delta, GnFound &found )	// AutoaimDeflection
{
	const Vector from = player->Weapon_ShootPosition();
	const QAngle view = player->EyeAngles() + player->m_Local.m_vecPunchAngle;
	Vector forward, right, up;
	AngleVectors( view + s_aim, &forward, &right, &up );
	g_gnOnTarget = false;
	found = GN_FOUND_NOTHING;

	trace_t tr;
	UTIL_TraceLine( from, from + forward * 8192, MASK_SHOT, player, COLLISION_GROUP_NONE, &tr );
	if ( tr.m_pEnt && tr.m_pEnt->m_takedamage != DAMAGE_NO && !AcrossWater( player, tr.m_pEnt ) )
	{
		g_gnOnTarget = tr.m_pEnt->IsNPC();							// DAMAGE_AIM
		found = GN_FOUND_AHEAD;
		return s_aim;
	}

	float best = delta;
	Vector dir;
	CAI_BaseNPC **npcs = g_AI_Manager.AccessAIs();
	for ( int i = 0; i < g_AI_Manager.NumAIs(); i++ )
	{
		CAI_BaseNPC *npc = npcs[i];
		if ( npc->m_takedamage == DAMAGE_NO || !npc->IsAlive() || npc->GetHealth() <= 0 || AcrossWater( player, npc ) )
			continue;
		const Vector center = npc->WorldSpaceCenter();
		Vector to = center - from;
		const float distance = VectorNormalize( to );
		if ( DotProduct( to, forward ) < 0 )
			continue;
		const float off = ( fabs( DotProduct( to, right ) ) + fabs( DotProduct( to, up ) ) * 0.5f ) * ( 1 + 0.2f * distance / 8192 );
		if ( off > best )
			continue;
		UTIL_TraceLine( from, center, MASK_SHOT, player, COLLISION_GROUP_NONE, &tr );
		if ( ( tr.fraction != 1 && tr.m_pEnt != npc ) || GN_Relation( player, npc ) < 0 )
			continue;
		best = off;
		dir = to;
		found = GN_FOUND_NEAR;
	}
	if ( !found )
		return vec3_angle;
	g_gnOnTarget = true;
	QAngle angles;
	VectorAngles( dir, angles );
	return angles - view;
}

void GN_ForgetAutoaim() { s_aim.Init(); }

void GN_ResetAutoaim( CBasePlayer *player )							// CBasePlayer::ResetAutoaim
{
	g_gnOnTarget = false;
	if ( s_aim.x == 0 && s_aim.y == 0 )
		return;
	s_aim.Init();
	const unsigned char data[2] = { 0, 0 };
	const GmMessage message = { 1, 47, "", NULL, 0, data, sizeof( data ), true };
	GM_SendMessage( player, message );
}

QAngle GN_Autoaim( CBasePlayer *player, float delta )
{
	static ConVarRef sv_aim( "sv_aim" );
	const QAngle view = player->EyeAngles() + player->m_Local.m_vecPunchAngle;
	if ( g_pGameRules->IsSkillLevel( SKILL_HARD ) )
		return view;
	s_aim.Init();
	if ( sv_aim.IsValid() && !sv_aim.GetFloat() )
	{
		g_gnOnTarget = false;
		return view;
	}
	GnFound found;
	const QAngle angles = Clamped( Deflection( player, delta, found ) );
	s_aim = angles * ( g_pGameRules->IsSkillLevel( SKILL_EASY ) ? 0.33f : 0.9f );
	TellAim( player );
	return view + s_aim;
}

Vector GN_StickyAutoaim( CBasePlayer *player, float delta, GnFound &found )
{
	const QAngle angles = Clamped( Deflection( player, delta, found ) );
	s_aim = s_aim * 0.67f + angles * 0.33f;
	TellAim( player );
	Vector forward;
	AngleVectors( player->EyeAngles() + player->m_Local.m_vecPunchAngle + s_aim, &forward );
	return forward;
}
