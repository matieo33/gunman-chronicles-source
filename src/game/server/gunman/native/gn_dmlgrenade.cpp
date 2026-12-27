// The DML's rockets as hand grenades and as mines: dmlgrenade.cpp of the original. "sic" marks what looks like a mistake and is what the original does.
#include "cbase.h"
#include "beam_shared.h"
#include "player.h"
#include "soundent.h"
#include "Sprite.h"
#include "te_effect_dispatch.h"
#include "gunman/native/gn_native.h"
#include "gn_level.h"
#include "gn_explosive.h"
#include "gn_weapon.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

enum { DETONATE = 1, PAYLOAD };									// the settings of the menu and their values
enum { DETONATE_IMPACT = 1, DETONATE_TIMED, DETONATE_TRIPPED };
enum { PAYLOAD_EXPLOSIVE = 1, PAYLOAD_CLUSTER };

//-----------------------------------------------------------------------------
// What the grenade and the mine have in common
//-----------------------------------------------------------------------------
class CGnDmlCharge : public CGnExplosive
{
	DECLARE_CLASS( CGnDmlCharge, CGnExplosive );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "models/grenadecore.mdl" );
		PrecacheModel( "sprites/part1.vmt" );
		PrecacheModel( "sprites/part2.vmt" );
		PrecacheSound( "weapons/dml_fragment.wav" );
		for ( int i = 1; i <= 3; i++ )
		{
			PrecacheSound( UTIL_VarArgs( "weapons/kabam%d.wav", i ) );
			PrecacheSound( UTIL_VarArgs( "weapons/grenade_hit%d.wav", i ) );
		}
		UTIL_PrecacheOther( "dml_cluster" );
		BaseClass::Precache();
	}
	void GoOff( const trace_t &tr );								// DmlGrenExplode, TripExplode
	int m_payload;

protected:
	virtual QAngle ClusterAngles() = 0;								// as GoldSrc keeps them, with the pitch the wrong way round
	void Scatter();
};
BEGIN_DATADESC( CGnDmlCharge )
	DEFINE_FIELD( m_payload, FIELD_INTEGER ),
END_DATADESC()

void CGnDmlCharge::GoOff( const trace_t &tr )
{
	if ( m_exploded )
		return;
	m_exploded = true;
	Stop();
	m_takedamage = DAMAGE_NO;
	AddSolidFlags( FSOLID_NOT_SOLID );
	AddEffects( EF_NODRAW );
	SetTouch( NULL );
	SetMoveType( MOVETYPE_NONE );
	SetThink( &CBaseEntity::SUB_Remove );
	SetNextThink( gpGlobals->curtime + 5 );							// the sound comes from it
	if ( m_payload == PAYLOAD_CLUSTER )
		return Scatter();

	if ( tr.fraction != 1 )											// Pull out of the wall a bit
		SetAbsOrigin( tr.endpos + tr.plane.normal * ( GetDamage() - 24 ) * 0.6f );
	const Vector at = GetAbsOrigin();
	GN_ShowBlast( GN_ROCKETEXPLOSION, at );
	CSprite *smoke = CSprite::SpriteCreate( "sprites/part2.vmt", at + Vector( 0, 0, 16 ), true );
	smoke->SetScale( 4 );
	smoke->AnimateAndDie( 10 );
	smoke->SetTransparency( kRenderTransAlpha, 255, 255, 255, 255, kRenderFxNoDissipation );
	CSoundEnt::InsertSound( SOUND_COMBAT, at, 1024, 3 );
	CBaseEntity *owner = GetOwnerEntity();
	SetOwnerEntity( NULL );											// can't traceline attack owner if this is set
	GN_RadiusDamage( CTakeDamageInfo( this, owner ? owner : this, GetDamage(), DMG_BLAST ), at, GetDamage() * 2.5f );
	GN_Sound( this, CHAN_WEAPON, UTIL_VarArgs( "weapons/kabam%d.wav", random->RandomInt( 1, 3 ) ) );
	SetAbsVelocity( vec3_origin );
	if ( UTIL_PointContents( at ) & MASK_WATER )
		return;
	QAngle angles;
	VectorAngles( tr.plane.normal, angles );
	for ( int i = random->RandomInt( 0, 3 ); i > 0; i-- )
		CBaseEntity::Create( "gn_spark_shower", at, angles, NULL );
}

void CGnDmlCharge::Scatter()										// ShootClusters: four, up off the floor or away from the wall
{
	const Vector at = GetAbsOrigin();
	Vector dir, right;
	AngleVectors( ClusterAngles(), &dir, &right, NULL );
	trace_t tr;
	UTIL_TraceLine( at, at + dir * 128, MASK_SHOT, GetOwnerEntity() ? GetOwnerEntity() : this, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction < 1 && tr.m_pEnt && !( tr.m_pEnt->GetFlags() & FL_CONVEYOR ) )
	{
		QAngle angles;
		VectorAngles( tr.plane.normal, angles );
		angles.x = -angles.x;										// sic: off a ceiling they go up
		AngleVectors( angles, &dir, &right, NULL );
	}
	for ( int i = 0; i < 4; i++ )
	{
		const Vector velocity = dir * random->RandomInt( 50, 250 ) + right * random->RandomInt( -200, 200 );
		const Vector from = at + dir * random->RandomInt( 5, 20 ) + right * random->RandomInt( -15, 15 );
		CBaseEntity *cluster = CBaseEntity::Create( "dml_cluster", from, vec3_angle, GetOwnerEntity() );
		if ( cluster )
			cluster->SetAbsVelocity( velocity );
	}
	GN_Sound( this, CHAN_ITEM, "weapons/dml_fragment.wav" );
}

//-----------------------------------------------------------------------------
// DmlHandGrenade: CDmlHandGrenade, the thrown one
//-----------------------------------------------------------------------------
class CGnHandGrenade : public CGnDmlCharge
{
	DECLARE_CLASS( CGnHandGrenade, CGnDmlCharge );
	DECLARE_DATADESC();
public:
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/grenadecore.mdl" );
		SetSolid( SOLID_BBOX );
		SetMoveType( MOVETYPE_FLYGRAVITY, MOVECOLLIDE_FLY_CUSTOM );	// MOVETYPE_BOUNCE
		SetCollisionGroup( COLLISION_GROUP_PROJECTILE );
		UTIL_SetSize( this, vec3_origin, vec3_origin );
		SetGravity( 0.5f );
		m_slip = 0.8f;
		SetDamage( 100 );
		m_takedamage = DAMAGE_NO;
	}
	void Throw( const Vector &velocity, float time, int detonate, int payload )	// ShootTimed
	{
		QAngle angles;
		VectorAngles( velocity, angles );
		SetAbsAngles( angles );
		SetAbsVelocity( velocity );
		m_detonate = detonate;
		m_payload = payload;
		m_time = gpGlobals->curtime + time;
		if ( detonate != DETONATE_TIMED )
		{
			SetTouch( &CGnHandGrenade::Hit );
			return;
		}
		SetTouch( &CGnExplosive::Bounce );
		SetThink( &CGnHandGrenade::Tumble );
		SetNextThink( gpGlobals->curtime + ( time < 0.1f ? 0 : 0.1f ) );
		if ( time < 0.1f )
			SetAbsVelocity( vec3_origin );
	}
	void Hit( CBaseEntity *other )
	{
		if ( !other->IsSolidFlagSet( FSOLID_TRIGGER | FSOLID_VOLUME_CONTENTS ) || !other->IsSolidFlagSet( FSOLID_NOT_SOLID ) )
			Burst();
	}
	void Burst()
	{
		const Vector from = GetAbsOrigin() + Vector( 0, 0, 8 );
		trace_t tr;
		UTIL_TraceLine( from, from - Vector( 0, 0, 40 ), MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
		GoOff( tr );
	}
	void Tumble()
	{
		if ( !IsInWorld() )
		{
			UTIL_Remove( this );
			return;
		}
		StudioFrameAdvance();
		SetNextThink( gpGlobals->curtime + 0.1f );
		if ( m_time - 1 < gpGlobals->curtime )
			CSoundEnt::InsertSound( SOUND_DANGER, GetAbsOrigin() + GetAbsVelocity() * ( m_time - gpGlobals->curtime ), 400, 0.1f, this );
		if ( m_time <= gpGlobals->curtime )
			SetThink( &CGnHandGrenade::Burst );
		if ( GetWaterLevel() )
		{
			SetAbsVelocity( GetAbsVelocity() * 0.5f );
			SetPlaybackRate( 0.2f );
		}
	}

protected:
	virtual QAngle ClusterAngles()
	{
		if ( m_detonate != DETONATE_TIMED )
		{
			QAngle angles = GetAbsAngles();
			angles.x = -angles.x;
			Vector dir;
			AngleVectors( angles, &dir );
			trace_t tr;
			UTIL_TraceLine( GetAbsOrigin(), GetAbsOrigin() + dir * 128, MASK_SHOT, GetOwnerEntity(), COLLISION_GROUP_NONE, &tr );
			if ( tr.fraction == 1 || tr.plane.normal.z <= 0 )
				return angles;
		}
		return QAngle( random->RandomFloat( -90, -70 ), random->RandomFloat( -180, 180 ), 0 );
	}
private:
	int m_detonate;
};
LINK_ENTITY_TO_CLASS( DmlHandGrenade, CGnHandGrenade );
BEGIN_DATADESC( CGnHandGrenade )
	DEFINE_FIELD( m_detonate, FIELD_INTEGER ),
	DEFINE_ENTITYFUNC( Hit ),
	DEFINE_FUNCTION( Burst ),
	DEFINE_FUNCTION( Tumble ),
END_DATADESC()

//-----------------------------------------------------------------------------
// monster_tripmine: CTripmineGrenade
//-----------------------------------------------------------------------------
class CGnTripmine : public CGnDmlCharge
{
	DECLARE_CLASS( CGnTripmine, CGnDmlCharge );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		PrecacheModel( "native/dustyred.vmt" );
		PrecacheSound( "weapons/mine_deploy.wav" );
		PrecacheSound( "weapons/mine_activate.wav" );
		PrecacheSound( "weapons/mine_charge.wav" );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		SetModel( "models/grenadecore.mdl" );
		SetSolid( SOLID_BBOX );
		AddSolidFlags( FSOLID_NOT_SOLID );
		SetMoveType( MOVETYPE_FLY );
		UTIL_SetSize( this, Vector( -8, -8, -8 ), Vector( 8, 8, 8 ) );
		m_powerUp = gpGlobals->curtime + ( HasSpawnFlags( 1 ) ? 1 : 2.5f );
		SetThink( &CGnTripmine::PowerUp );
		SetNextThink( gpGlobals->curtime + 0.2f );
		m_takedamage = DAMAGE_YES;
		m_iHealth = 1;												// don't let die normally
		SetDamage( 75 * 1.5f );									// gSkillData.plrDmgDmlGrenade
		m_realOwner = GetOwnerEntity();
		if ( m_realOwner )
		{
			GN_Sound( this, CHAN_VOICE, "weapons/mine_deploy.wav" );
			GN_Sound( this, CHAN_BODY, "weapons/mine_charge.wav", 0.2f );
		}
		GetVectors( &m_dir, NULL, NULL );
		m_end = GetAbsOrigin() + m_dir * 2048;
		SetTouch( &CGnTripmine::Walk );
	}
	virtual void Stop()
	{
		if ( m_beam )
			UTIL_Remove( m_beam );
		m_beam = NULL;
	}
	void Walk( CBaseEntity *other )									// TripmineTouch: a player who walks into it passes for a moment
	{
		if ( !other->IsPlayer() )
			return;
		AddSolidFlags( FSOLID_NOT_SOLID );
		m_solidAgain = gpGlobals->curtime + 0.5f;
	}
	void PowerUp();
	void Watch();
	void Die()
	{
		trace_t tr;
		UTIL_TraceLine( GetAbsOrigin() + m_dir * 8, GetAbsOrigin() - m_dir * 64, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
		GoOff( tr );
	}
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		if ( gpGlobals->curtime < m_powerUp && info.GetDamage() < m_iHealth && m_takedamage != DAMAGE_NO )
		{
			GiveUp();
			return 0;
		}
		return BaseClass::OnTakeDamage( info );
	}
	virtual void Event_Killed( const CTakeDamageInfo &info )
	{
		m_takedamage = DAMAGE_NO;
		if ( info.GetAttacker() && info.GetAttacker()->IsPlayer() )
			SetOwnerEntity( info.GetAttacker() );
		SetThink( &CGnTripmine::Die );
		SetNextThink( gpGlobals->curtime + random->RandomFloat( 0.1f, 0.3f ) );
		GN_StopSound( this, CHAN_BODY );
	}

protected:
	virtual QAngle ClusterAngles()
	{
		if ( !m_dir.x && !m_dir.y && m_dir.z > 0 )					// on the floor
			return QAngle( random->RandomFloat( -90, -70 ), random->RandomFloat( -90, 90 ), 0 );
		QAngle angles = GetAbsAngles();
		angles.x = -angles.x;
		return angles;
	}
private:
	void GiveUp()
	{
		Stop();
		SetThink( &CBaseEntity::SUB_Remove );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	void MakeBeam();
	bool HolderMoved() const { return m_place != m_holder->GetAbsOrigin() || m_turn != m_holder->GetAbsAngles(); }

	float m_powerUp, m_length, m_solidAgain;
	Vector m_dir, m_end, m_from, m_place;
	QAngle m_turn;
	EHANDLE m_holder, m_realOwner;									// m_hOwner is what it sticks to
	CHandle<CBeam> m_beam;
};
LINK_ENTITY_TO_CLASS( monster_tripmine, CGnTripmine );
BEGIN_DATADESC( CGnTripmine )
	DEFINE_FIELD( m_powerUp, FIELD_TIME ),
	DEFINE_FIELD( m_length, FIELD_FLOAT ),
	DEFINE_FIELD( m_solidAgain, FIELD_TIME ),
	DEFINE_FIELD( m_dir, FIELD_VECTOR ),
	DEFINE_FIELD( m_end, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_from, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_place, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_turn, FIELD_VECTOR ),
	DEFINE_FIELD( m_holder, FIELD_EHANDLE ),
	DEFINE_FIELD( m_realOwner, FIELD_EHANDLE ),
	DEFINE_ENTITYFUNC( Walk ),
	DEFINE_FUNCTION( PowerUp ),
	DEFINE_FUNCTION( Watch ),
	DEFINE_FUNCTION( Die ),
END_DATADESC()

void CGnTripmine::PowerUp()
{
	SetNextThink( gpGlobals->curtime + 0.1f );
	if ( !m_holder )
	{
		CBaseEntity *before = GetOwnerEntity();
		SetOwnerEntity( NULL );
		trace_t tr;
		UTIL_TraceLine( GetAbsOrigin() + m_dir * 8, GetAbsOrigin() - m_dir * 32, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
		if ( tr.startsolid || ( before && tr.m_pEnt == before ) )	// he still stands in the way
		{
			SetOwnerEntity( before );
			m_powerUp += 0.1f;
			return;
		}
		if ( tr.fraction == 1 || !tr.m_pEnt )
		{
			GN_StopSound( this, CHAN_VOICE );
			GN_StopSound( this, CHAN_BODY );
			return GiveUp();
		}
		m_holder = tr.m_pEnt;
		m_place = m_holder->GetAbsOrigin();
		m_turn = m_holder->GetAbsAngles();
	}
	else if ( HolderMoved() )										// the original then asks for a weapon_tripmine, which Gunman has not got
	{
		GN_StopSound( this, CHAN_VOICE );
		GN_StopSound( this, CHAN_BODY );
		return GiveUp();
	}
	if ( gpGlobals->curtime <= m_powerUp )
		return;
	RemoveSolidFlags( FSOLID_NOT_SOLID );
	MakeBeam();
	GN_Sound( this, CHAN_VOICE, "weapons/mine_activate.wav", 0.5f, 0.8f, 75 );
}

void CGnTripmine::MakeBeam()
{
	QAngle angles = GetAbsAngles();
	angles.x = -angles.x;
	Vector right, up;
	AngleVectors( angles, NULL, &right, &up );
	m_from = GetAbsOrigin() - right * 2 + up * 2;
	trace_t tr;
	UTIL_TraceLine( m_from, m_end, MASK_SOLID, this, COLLISION_GROUP_NONE, &tr );
	m_length = tr.fraction;
	CBeam *beam = CBeam::BeamCreate( "native/dustyred.vmt", 2 );	// 10 tenths of a unit to either side
	beam->PointEntInit( m_from + m_dir * 2048 * m_length, this );
	beam->SetColor( 255, 0, 0 );
	beam->SetScrollRate( 15 );										// 150 tenths
	beam->SetBrightness( 255 );
	beam->AddSpawnFlags( SF_BEAM_TEMPORARY );
	m_beam = beam;
	SetThink( &CGnTripmine::Watch );
	SetNextThink( gpGlobals->curtime + 0.1f );
}

void CGnTripmine::Watch()											// BeamBreakThink
{
	RemoveSolidFlags( FSOLID_NOT_SOLID );
	if ( m_solidAgain < gpGlobals->curtime )
		SetTouch( NULL );
	trace_t tr;
	UTIL_TraceLine( m_from, m_end, MASK_SOLID, this, COLLISION_GROUP_NONE, &tr );
	if ( !m_beam )													// after loading a game
	{
		MakeBeam();
		if ( tr.m_pEnt )
			m_holder = tr.m_pEnt;									// sic: what the beam meets, not what it sticks to
	}
	SetNextThink( gpGlobals->curtime + 0.1f );
	if ( fabs( m_length - tr.fraction ) <= 0.001f && m_holder && !HolderMoved() )
		return;
	SetOwnerEntity( m_realOwner );
	Event_Killed( CTakeDamageInfo( this, m_realOwner ? m_realOwner.Get() : this, 0, DMG_GENERIC ) );
}

//-----------------------------------------------------------------------------
// weapon_dmlGrenade: CDmlGrenade
//-----------------------------------------------------------------------------
class CWeaponDmlGrenade : public CGnWeapon
{
	DECLARE_CLASS( CWeaponDmlGrenade, CGnWeapon );
	DECLARE_SERVERCLASS();
	DECLARE_DATADESC();
public:
	enum { IDLE, IDLE2, IDLEFIDGET, TAKEOUT, ARMING, THROW, TRIPMINE, DRAW };

	virtual int Id() const { return 13; }							// WEAPON_DMLGRENADE
	virtual void Precache()
	{
		BaseClass::Precache();
		PrecacheModel( "models/shelltip.mdl" );
		PrecacheModel( "models/shellengine.mdl" );
		for ( int i = 1; i <= 3; i++ )
			PrecacheSound( UTIL_VarArgs( "weapons/sshell%d.wav", i ) );
		UTIL_PrecacheOther( "DmlHandGrenade" );
		UTIL_PrecacheOther( "monster_tripmine" );
	}
	virtual void Spawn()
	{
		BaseClass::Spawn();
		m_setting[DETONATE - 1] = DETONATE_TIMED;
		m_setting[PAYLOAD - 1] = PAYLOAD_EXPLOSIVE;
		m_body = 1;
		m_takeOutFirst = true;
	}
	virtual bool Deploy()
	{
		if ( !m_startThrow )
			m_released = -1;
		if ( !m_takeOutFirst )
			return Raise( DRAW );
		m_flNextPrimaryAttack = gpGlobals->curtime + 1.43f;
		m_takeOut = gpGlobals->curtime - 0.1f;
		const bool raised = Raise( DRAW );
		m_flTimeWeaponIdle = gpGlobals->curtime - 0.1f;
		WeaponIdle();
		m_takeOutFirst = false;
		return raised;
	}
	virtual bool CanHolster() { return !m_startThrow; }				// not while it is primed
	virtual bool Holster( CBaseCombatWeapon *next )
	{
		if ( m_shell[0] || m_shell[1] )
			m_takeOutFirst = true;
		if ( m_startThrow )
			m_takeOutFirst = false;
		m_shell[0] = m_shell[1] = m_startThrow = 0;
		const bool done = BaseClass::Holster( next );
		PutAway( 0.5f );
		return done;
	}
	virtual void Customize( int option, int value )
	{
		const int before = Setting( DETONATE );
		m_flTimeWeaponIdle = gpGlobals->curtime + 1.4f;
		if ( option == DETONATE || option == PAYLOAD )
			m_setting[option - 1] = value;
		if ( !m_startThrow && !m_released && before == DETONATE_TRIPPED && Setting( DETONATE ) != DETONATE_TRIPPED )
			m_released = -1;
		m_takeOut = 0;
	}
	virtual void SecondaryAttack() {}
	virtual void PrimaryAttack()
	{
		if ( m_takeOut || m_shell[0] || m_shell[1] )
			return WeaponIdle();
		if ( Setting( DETONATE ) == DETONATE_TRIPPED )
			return PlaceTripmine();
		if ( m_startThrow || Ammo() <= 0 )
			return;
		m_startThrow = gpGlobals->curtime;
		m_released = 0;
		Anim( ARMING );
		m_idleThrow = gpGlobals->curtime + 0.5f;
		m_takeOutFirst = true;
	}
	virtual void WeaponIdle();

private:
	int Ammo() { return Player()->GetAmmoCount( m_iPrimaryAmmoType ); }
	void Retire()													// RetireWeapon: the hand is empty
	{
		SetWeaponVisible( false );
		m_retired = true;
	}
	void TakeOutAgain()
	{
		m_flNextPrimaryAttack = m_takeOut = gpGlobals->curtime;
		Deploy();
		m_retired = false;
		m_released = -1;
	}
	void Throw();
	void DropShell( int which );
	void PlaceTripmine();

	bool m_retired, m_takeOutFirst;
	float m_placed, m_shell[2], m_takeOut, m_released, m_startThrow, m_idleThrow;	// m_flReleaseThrow: -1 not, 0 the button is held
};
GN_WEAPON( weapon_dmlGrenade, CWeaponDmlGrenade, DT_WeaponDmlGrenade )
BEGIN_DATADESC( CWeaponDmlGrenade )
	DEFINE_FIELD( m_retired, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_takeOutFirst, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_placed, FIELD_TIME ),
	DEFINE_AUTO_ARRAY( m_shell, FIELD_TIME ),
	DEFINE_FIELD( m_takeOut, FIELD_TIME ),
	DEFINE_FIELD( m_released, FIELD_TIME ),
	DEFINE_FIELD( m_startThrow, FIELD_TIME ),
	DEFINE_FIELD( m_idleThrow, FIELD_TIME ),
END_DATADESC()

void CWeaponDmlGrenade::WeaponIdle()
{
	const float now = gpGlobals->curtime;
	if ( m_placed )
	{
		if ( now - m_placed > 1 )
		{
			PlaceTripmine();
			m_placed = 0;
		}
		return;
	}
	if ( m_takeOut && now >= m_takeOut && Ammo() )					// a new one: the shells of the rocket fall off
	{
		m_takeOutFirst = false;
		m_body = 1;
		m_flTimeWeaponIdle = now + 3.35f;
		m_flNextPrimaryAttack = now;
		Anim( TAKEOUT );
		m_takeOut = 0;
		m_shell[0] = now + 0.733f;
		m_shell[1] = now + 1.43f;
		return;
	}
	if ( !m_released )
		m_released = now;
	if ( Setting( DETONATE ) == DETONATE_TRIPPED )
		m_released = m_startThrow = 0;
	if ( m_idleThrow && m_idleThrow > now )
		return;
	if ( m_startThrow )
		return Throw();
	if ( m_released > 0 )											// we've finished the throw, restart
	{
		if ( !Ammo() )
			return Retire();
		if ( m_retired )
			return TakeOutAgain();
		m_flNextPrimaryAttack = m_takeOut = now;
		m_flTimeWeaponIdle = now + random->RandomFloat( 10, 15 );
		m_released = -1;
		return;
	}
	for ( int i = 0; i < 2; i++ )
		if ( m_shell[i] && now > m_shell[i] )
			return DropShell( i );
	m_body = 0;
	if ( Ammo() && m_retired )
	{
		m_takeOutFirst = true;
		return TakeOutAgain();
	}
	if ( m_flTimeWeaponIdle > now || !Ammo() )
		return;
	const bool idle = random->RandomFloat( 0, 1 ) <= 0.75f;
	m_flTimeWeaponIdle = now + ( idle ? random->RandomFloat( 10, 15 ) : 2.5f );
	Anim( idle ? IDLE : IDLEFIDGET );
}

void CWeaponDmlGrenade::Throw()
{
	CBasePlayer *player = Player();
	const float now = gpGlobals->curtime;
	QAngle aim = player->EyeAngles() + player->m_Local.m_vecPunchAngle;
	aim.x = -10 + aim.x * ( aim.x < 0 ? 80 : 100 ) / 90;
	Vector forward;
	AngleVectors( aim, &forward );
	const Vector from = player->Weapon_ShootPosition() + forward * 16;
	CGnHandGrenade *grenade = static_cast<CGnHandGrenade *>( CBaseEntity::Create( "DmlHandGrenade", from, vec3_angle, player ) );
	if ( grenade )
		grenade->Throw( forward * MIN( ( 120 - aim.x ) * 4, 600.0f ) + player->GetAbsVelocity(), MAX( m_startThrow - now + 3.5f, 0 ),
			Setting( DETONATE ), Setting( PAYLOAD ) );				// 3.5 seconds after it was primed
	m_body = 1;
	Anim( THROW );
	player->SetAnimation( PLAYER_ATTACK1 );
	m_startThrow = 0;
	m_flNextPrimaryAttack = now;
	m_takeOut = now + 100;
	m_idleThrow = now + 0.3f;
	player->RemoveAmmo( 1, m_iPrimaryAmmoType );
	if ( !Ammo() )
		m_idleThrow = m_flNextSecondaryAttack = m_flNextPrimaryAttack = now + 0.5f;
}

void CWeaponDmlGrenade::DropShell( int which )
{
	CBasePlayer *player = Player();
	Vector forward, right, up;
	AngleVectors( player->EyeAngles() + player->m_Local.m_vecPunchAngle, &forward, &right, &up );
	CEffectData data;
	data.m_nColor = GN_BRASS;
	data.m_nHitBox = which;
	data.m_vOrigin = player->Weapon_ShootPosition() + forward * 20 + ( which ? up * -13 - right * 4 : up * -8 + right * 9 );
	data.m_vStart = player->GetAbsVelocity() + forward * 25 + ( which ? right * random->RandomFloat( -70, -50 ) + up * random->RandomFloat( 25, 50 ) :
		right * random->RandomFloat( 50, 70 ) + up * random->RandomFloat( 50, 75 ) );
	CDisablePredictionFiltering all;
	DispatchEffect( "GnGauss", data );
	m_shell[which] = 0;
}

void CWeaponDmlGrenade::PlaceTripmine()
{
	const float now = gpGlobals->curtime;
	if ( Ammo() <= 0 )
		return Retire();
	m_body = 0;
	if ( !m_placed )
	{
		m_placed = now;
		Anim( TRIPMINE );
		return;
	}
	if ( now - m_placed < 1 )
		return;
	m_placed = 0;
	CBasePlayer *player = Player();
	Vector forward;
	AngleVectors( player->EyeAngles() + player->m_Local.m_vecPunchAngle, &forward );
	const Vector from = player->Weapon_ShootPosition();
	trace_t tr;
	UTIL_TraceLine( from, from + forward * 128, MASK_SHOT, player, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction == 1 || !tr.m_pEnt || !tr.m_pEnt->IsWorld() )
	{
		m_flNextPrimaryAttack = now + 1.4f;
		m_flTimeWeaponIdle = now + random->RandomFloat( 1, 5 );
		return;
	}
	QAngle angles;
	VectorAngles( tr.plane.normal, angles );
	CGnTripmine *mine = static_cast<CGnTripmine *>( CBaseEntity::Create( "monster_tripmine", tr.endpos + tr.plane.normal * 8, angles, player ) );
	if ( mine )
		mine->m_payload = Setting( PAYLOAD );
	player->RemoveAmmo( 1, m_iPrimaryAmmoType );
	player->SetAnimation( PLAYER_ATTACK1 );
	m_takeOutFirst = true;
	if ( !Ammo() )
	{
		m_flTimeWeaponIdle = now + 1.4f;
		m_takeOut = now + 0.1f;
		return Retire();
	}
	m_body = 1;
	Anim( DRAW );
	m_flTimeWeaponIdle = m_flNextPrimaryAttack = m_takeOut = now;
}
