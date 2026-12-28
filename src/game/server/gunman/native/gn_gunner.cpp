// The gunner and its rockets, gunner.cpp of the original: monster_gunner (monster_rustgunr, monster_rustgnr) and monster_gunner_friendly, the one that the AI steers.
// Its mortar and gunner_rocket are left out, as nothing in the game makes them.
#include "cbase.h"
#include "ai_hull.h"
#include "gamerules.h"
#include "npcevent.h"
#include "player.h"
#include "Sprite.h"
#include "gn_bandit.h"
#include "gn_decore.h"
#include "gn_rust.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

//-----------------------------------------------------------------------------
// anime_rocket: CAnimeRocket, from the arms
//-----------------------------------------------------------------------------
class CGnArmRocket : public CGnHoming
{
	DECLARE_CLASS( CGnArmRocket, CGnHoming );
	DECLARE_DATADESC();
public:
	virtual GnKind Kind() { return GN_HUMAN_MILITARY; }
	virtual void Precache()
	{
		PrecacheModel( "models/rocket.mdl" );
		PrecacheModel( "sprites/flame.vmt" );
		PrecacheSound( "weapons/rocket1.wav" );
		for ( int i = 1; i <= 3; i++ )
			PrecacheSound( UTIL_VarArgs( "weapons/kaboom%d.wav", i ) );
		GN_PrecacheExplosion();
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Launch( "models/rocket.mdl", 2, GN_Skill( "sk_rustgunner_r_d" ), 15, 20 );
		GN_ShowOwnTrail( this, GN_PIC_FIREBEAM, 15, 5, Vector( 224, 224, 255 ), 255 );
		SetTouch( &CGnArmRocket::Hit );
		SetThink( &CGnArmRocket::Ignite );
		SetNextThink( gpGlobals->curtime + random->RandomFloat( 0.4f, 0.6f ) );
	}
	void Tumble()												// GibMonster: it falls and goes off
	{
		Vector way( random->RandomFloat( -1, 1 ), random->RandomFloat( -1, 1 ), random->RandomFloat( 0, 1 ) );
		VectorNormalize( way );
		QAngle angles;
		VectorAngles( way, angles );
		SetAbsAngles( angles );
		SetAbsVelocity( way * 300 );
		SetMoveType( MOVETYPE_FLYGRAVITY );
		SetDamage( 60 );
		SetTouch( NULL );
		SetThink( &CGnExplosive::Detonate );
		SetNextThink( gpGlobals->curtime + random->RandomFloat( 0, 2 ) );
	}
private:
	void Ignite()
	{
		m_flame = GN_AttachSprite( this, 0, "sprites/flame.vmt", 1, 0, kRenderTransAdd, kRenderFxNoDissipation );
		SetLocalAngularVelocity( QAngle( 0, 0, 200 ) );
		SetThink( &CGnArmRocket::Fly );
		SetNextThink( gpGlobals->curtime );
	}
	void Fly()													// AccelerateThink
	{
		SetNextThink( gpGlobals->curtime + 0.1f );
		GN_Sound( this, CHAN_VOICE, "weapons/rocket1.wav", 0.3f, 0.5f );
		if ( IsInWorld() )
			Steer( Target(), 20, false, 1000 );
		else
			UTIL_Remove( this );
	}
	void Hit( CBaseEntity *other )								// RocketTouch
	{
		if ( Burst( other, (int)( GetDamage() * 0.6f ) * 0.1f, 60, 0.3f ) )
			GN_Sound( this, CHAN_WEAPON, UTIL_VarArgs( "weapons/kaboom%d.wav", random->RandomInt( 1, 3 ) ) );
	}
};
LINK_ENTITY_TO_CLASS( anime_rocket, CGnArmRocket );
BEGIN_DATADESC( CGnArmRocket )
	DEFINE_THINKFUNC( Ignite ),
	DEFINE_THINKFUNC( Fly ),
	DEFINE_ENTITYFUNC( Hit ),
END_DATADESC()

//-----------------------------------------------------------------------------
// animebackpack_rocket: CBackpackAnimeRocket. It follows the enemy for a while, then flies to where he was last
//-----------------------------------------------------------------------------
class CGnBackRocket : public CGnHoming
{
	DECLARE_CLASS( CGnBackRocket, CGnHoming );
	DECLARE_DATADESC();
public:
	virtual GnKind Kind() { return GN_HUMAN_MILITARY; }
	virtual void Precache()
	{
		PrecacheModel( "models/dmlrocket.mdl" );
		PrecacheSound( "weapons/rocket1.wav" );
		for ( int i = 1; i <= 3; i++ )
			PrecacheSound( UTIL_VarArgs( "weapons/kaboom%d.wav", i ) );
		GN_PrecacheExplosion();
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Launch( "models/dmlrocket.mdl", 2, GN_Skill( "sk_rustgunner_mr_d" ), 15, 20 );
		GN_ShowOwnTrail( this, GN_PIC_FIREBEAM, 6, 4, Vector( 200, 80, 0 ), 255 );
		m_follows = gpGlobals->curtime + random->RandomFloat( 0.5f, 1.4f );
		SetTouch( &CGnBackRocket::Hit );
		SetThink( &CGnBackRocket::Ignite );
		SetNextThink( gpGlobals->curtime + 0.2f );
	}
private:
	void Ignite()
	{
		GN_Sound( this, CHAN_VOICE, "weapons/rocket1.wav", 0.3f, 0.5f );
		if ( m_enemy )
			m_place = Target();
		SetThink( &CGnBackRocket::Fly );
		Fly();
	}
	void Fly()													// AccelerateThink
	{
		SetNextThink( gpGlobals->curtime + 0.1f );
		if ( !IsInWorld() )
		{
			UTIL_Remove( this );
			return;
		}
		if ( m_enemy && m_follows > gpGlobals->curtime )
			m_place = Target();
		Steer( m_place, 25, false, 1200 );
	}
	void Hit( CBaseEntity *other )								// RocketTouch
	{
		if ( Burst( other, 0.8f, 40, 0.3f ) )
			GN_Sound( this, CHAN_WEAPON, UTIL_VarArgs( "weapons/kaboom%d.wav", random->RandomInt( 1, 3 ) ), 0.5f );
	}
	Vector m_place;												// m_vecEnemyLKP
	float m_follows;											// m_flHungryTime
};
LINK_ENTITY_TO_CLASS( animebackpack_rocket, CGnBackRocket );
BEGIN_DATADESC( CGnBackRocket )
	DEFINE_FIELD( m_place, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_follows, FIELD_TIME ),
	DEFINE_THINKFUNC( Ignite ),
	DEFINE_THINKFUNC( Fly ),
	DEFINE_ENTITYFUNC( Hit ),
END_DATADESC()

//-----------------------------------------------------------------------------
// monster_gunner: CGunner
//-----------------------------------------------------------------------------
class CGnGunner : public CGnRust
{
	DECLARE_CLASS( CGnGunner, CGnRust );
	DECLARE_DATADESC();
public:
	virtual GnKind Kind() { return GN_ROBOT_GUNNER; }
	virtual int Species() { return 14; }
	virtual void Precache()
	{
		static const char *const sounds[] = { "alert1", "alert2", "alert3", "dieforward", "dieforward2", "firegunright", "flinch", "idle", "idle2", "run_step", "run_step1",
			"run_step2", "swing" };
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( UTIL_VarArgs( "gunner/gunner_%s.wav", sounds[i] ) );
		PrecacheSound( "renesaur/ren_bite3.wav" );
		PrecacheSound( "weapons/kaboom1.wav" );
		PrecacheModel( "models/gunner.mdl" );
		PrecacheModel( "models/gunnergibs.mdl" );
		PrecacheModel( "sprites/gunr_eye.vmt" );
		UTIL_PrecacheOther( "anime_rocket" );
		UTIL_PrecacheOther( "animebackpack_rocket" );
		GN_PrecacheExplosion();
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Appear( "models/gunner.mdl", "sprites/gunr_eye.vmt", 1 );
	}
	virtual Vector EyeOffset( Activity ) { return Vector( 0, 0, 115 ); }
	virtual float MaxYawSpeed()
	{
		const Activity now = GetActivity();
		return now == ACT_RANGE_ATTACK1 || now == ACT_RANGE_ATTACK2 ? 50 : now == ACT_TURN_LEFT || now == ACT_TURN_RIGHT ? 180 : 120;
	}
	virtual float Rate() { return 1.5f; }
	virtual void Use( CBaseEntity *, CBaseEntity *, USE_TYPE, float ) { m_takedamage = m_takedamage != DAMAGE_NO ? DAMAGE_NO : DAMAGE_AIM; }	// ToggleTakedamage
	virtual void GatherConditions()								// IgnoreConditions
	{
		BaseClass::GatherConditions();
		if ( HasMemory( bits_MEMORY_FLINCHED ) )
		{
			ClearCondition( COND_LIGHT_DAMAGE );
			ClearCondition( COND_HEAVY_DAMAGE );
		}
	}
	virtual int MeleeAttack1Conditions( float dot, float distance ) { return distance <= 100 && dot >= 0.5f ? COND_CAN_MELEE_ATTACK1 : COND_NONE; }
	virtual int MeleeAttack2Conditions( float dot, float distance ) { return distance <= 100 && dot >= 0.5f ? COND_CAN_MELEE_ATTACK2 : COND_NONE; }
	virtual int RangeAttack1Conditions( float dot, float distance )
	{
		if ( distance <= m_near || dot <= 0.7f || m_nextShot > gpGlobals->curtime || !ChooseArm() )
			return COND_NONE;
		m_near = 500;
		m_nextShot = gpGlobals->curtime + random->RandomFloat( 3, 5 );
		return COND_CAN_RANGE_ATTACK1;
	}
	virtual int SelectSchedule()
	{
		if ( m_NPCState == NPC_STATE_COMBAT )
		{
			if ( HasCondition( COND_CAN_MELEE_ATTACK1 ) && HasCondition( COND_CAN_MELEE_ATTACK2 ) )
				return random->RandomInt( 0, 99 ) < 90 ? SCHED_MELEE_ATTACK1 : SCHED_MELEE_ATTACK2;
			if ( HasCondition( COND_LIGHT_DAMAGE ) && !HasCondition( COND_ENEMY_DEAD ) && !HasCondition( COND_NEW_ENEMY ) )
				return SCHED_SMALL_FLINCH;						// CBaseMonster::GetSchedule
		}
		return BaseClass::SelectSchedule();
	}
	virtual void StartTask( const Task_t *task )
	{
		if ( task->iTask == TASK_MELEE_ATTACK1 || task->iTask == TASK_MELEE_ATTACK2 )
			GN_Sound( this, CHAN_WEAPON, "gunner/gunner_swing.wav" );
		BaseClass::StartTask( task );
	}
	virtual void ResolveActivityToSequence( Activity activity, int &sequence, Activity &translated, Activity &weapon )	// SetActivity
	{
		if ( activity == ACT_RANGE_ATTACK1 )
		{
			translated = activity;
			weapon = ACT_INVALID;
			sequence = LookupSequence( m_arm == LEFT ? "firerocketsleft" : "firerocketright" );
			return;
		}
		if ( activity == ACT_RUN && (int)( GetEnemyLKP() - GetAbsOrigin() ).Length() > 700 && random->RandomInt( 0, 99 ) < 25 )
			activity = ACT_WALK;								// far from its enemy it walks a quarter of the time
		BaseClass::ResolveActivityToSequence( activity, sequence, translated, weapon );
	}
	virtual void RunAI();
	virtual void PrescheduleThink()
	{
		BaseClass::PrescheduleThink();
		if ( m_NPCState != NPC_STATE_COMBAT && !random->RandomInt( 0, 60 ) )
			IdleSound();
		Eye( HasCondition( COND_SEE_ENEMY ) );
	}
	virtual void HandleAnimEvent( animevent_t *event );
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		if ( info.GetInflictor() && info.GetInflictor()->GetOwnerEntity() == this )
			return 0;											// not hurt by its own rockets
		CTakeDamageInfo mine = info;
		mine.SetDamage( MIN( info.GetDamage(), 30 ) );
		if ( info.GetDamageType() & ( DMG_SHOCK | DMG_ENERGYBEAM ) )
			mine.ScaleDamage( 0.5f );
		mine.AddDamageType( DMG_ALWAYSGIB );
		return BaseClass::OnTakeDamage( mine );
	}
	virtual bool CorpseGib( const CTakeDamageInfo &info );
	virtual void Event_Killed( const CTakeDamageInfo &info )
	{
		if ( m_eye )
			UTIL_Remove( m_eye );
		BaseClass::Event_Killed( info );
	}
	virtual void UpdateOnRemove()
	{
		if ( m_eye )
			UTIL_Remove( m_eye );
		BaseClass::UpdateOnRemove();
	}
	virtual void PainSound( const CTakeDamageInfo & ) { GN_Sound( this, CHAN_VOICE, "gunner/gunner_flinch.wav", 1, 0.8f, m_pitch ); }
	virtual void AlertSound() { GN_Sound( this, CHAN_VOICE, UTIL_VarArgs( "gunner/gunner_alert%d.wav", random->RandomInt( 1, 3 ) ), 1, 0.8f, m_pitch ); }
	virtual void IdleSound() { Ambient( random->RandomInt( 0, 1 ) ? "gunner/gunner_idle.wav" : "gunner/gunner_idle2.wav", 0.8f ); }
	virtual void DeathSound( const CTakeDamageInfo & )
	{
		GN_Sound( this, CHAN_BODY, random->RandomInt( 0, 1 ) ? "gunner/gunner_dieforward.wav" : "gunner/gunner_dieforward2.wav", 1, 0.8f, m_pitch );
	}

protected:
	enum { RIGHT = 1, LEFT, BACK };								// the arms
	void Appear( const char *model, const char *eye, float scale );
	Vector Arm( int which );
	bool ChooseArm();											// one from which the enemy can be hit
	void Eye( bool on );
	virtual void Step();
	virtual void ShootBack();
	void LaunchBack( CBaseEntity *enemy );
	float m_nextShot;											// m_fNextRangeAttack

private:
	enum { SWIPE = 1, ROCKET_RIGHT = 6, ROCKET_RIGHT2, ROCKET_LEFT, ROCKET_LEFT2, KICK = 12, STEP = 1008 };	// events
	CGnArmRocket *Shoot( Vector from );
	CHandle<CSprite> m_eye;
	int m_arm, m_volley;										// m_iVollyCount: rockets left on its back
	float m_near, m_lastVolley;									// m_fMeleeDistance: no arm rockets nearer than this
};
LINK_ENTITY_TO_CLASS( monster_gunner, CGnGunner );
LINK_ENTITY_TO_CLASS( monster_rustgunr, CGnGunner );
LINK_ENTITY_TO_CLASS( monster_rustgnr, CGnGunner );
BEGIN_DATADESC( CGnGunner )
	DEFINE_FIELD( m_nextShot, FIELD_TIME ),
	DEFINE_FIELD( m_eye, FIELD_EHANDLE ),
	DEFINE_FIELD( m_arm, FIELD_INTEGER ),
	DEFINE_FIELD( m_volley, FIELD_INTEGER ),
	DEFINE_FIELD( m_near, FIELD_FLOAT ),
	DEFINE_FIELD( m_lastVolley, FIELD_TIME ),
END_DATADESC()

void CGnGunner::Appear( const char *model, const char *eye, float scale )
{
	Prepare( model, HULL_LARGE_CENTERED );
	m_iHealth = GN_Skill( "sk_rustgunner_h" );
	m_pitch = random->RandomInt( 75, 90 );
	m_lastVolley = m_nextShot = gpGlobals->curtime;
	m_volley = 4;
	m_eye = GN_AttachSprite( this, 1, eye, scale, 0, kRenderGlow, kRenderFxNoDissipation );
	if ( m_eye )
		m_eye->SetBrightness( 0 );
	CapabilitiesAdd( bits_CAP_MOVE_GROUND | bits_CAP_SQUAD | bits_CAP_INNATE_RANGE_ATTACK1 | bits_CAP_INNATE_MELEE_ATTACK1 | bits_CAP_INNATE_MELEE_ATTACK2 );
	NPCInit();
	UTIL_SetSize( this, Vector( -32, -32, 0 ), Vector( 32, 32, 150 ) );
	const Vector mins( -48, -48, 0 ), maxs( 48, 48, 150 );
	CollisionProp()->SetSurroundingBoundsType( USE_SPECIFIED_BOUNDS, &mins, &maxs );
	SetViewOffset( EyeOffset( ACT_IDLE ) );
	m_flDistTooFar = 4096;
}

void CGnGunner::Eye( bool on )									// EyeUpdate
{
	if ( !m_eye )
		return;
	const int light = (int)UTIL_Approach( on ? 200 : 0, m_eye->GetRenderColor().a, 26 );
	m_eye->SetBrightness( light );
	if ( light )
		m_eye->RemoveEffects( EF_NODRAW );
	else
		m_eye->AddEffects( EF_NODRAW );
}

Vector CGnGunner::Arm( int which )								// GetArmPosition
{
	Vector at;
	QAngle angles;
	if ( which != BACK )
	{
		GetAttachment( which + 2, at, angles );
		return at;
	}
	// sic: the model has no attachment 4. The engine reads on into the hit boxes behind the others, where the numbers mean bone 0 and this place on it
	matrix3x4_t bone;
	GetBoneTransform( LookupBone( "Bip01" ), bone );
	VectorTransform( Vector( -11.58f, -12.06f, -7.22f ), bone, at );
	return at + Vector( 0, 0, 96 );
}

bool CGnGunner::ChooseArm()
{
	bool clear[2];
	for ( int i = 0; i < 2; i++ )
	{
		const Vector from = Arm( RIGHT + i );
		trace_t tr;
		clear[i] = !( UTIL_PointContents( from ) & CONTENTS_SOLID );
		if ( !clear[i] )
			continue;
		UTIL_TraceLine( from, GN_BodyOf( GetEnemy() ), MASK_SOLID_BRUSHONLY & ~CONTENTS_WINDOW, this, COLLISION_GROUP_NONE, &tr );
		clear[i] = tr.fraction == 1 || tr.m_pEnt == GetEnemy();
	}
	if ( !clear[0] && !clear[1] )
		return false;
	m_arm = clear[0] && clear[1] ? random->RandomInt( RIGHT, LEFT ) : clear[0] ? RIGHT : LEFT;
	return true;
}

void CGnGunner::RunAI()
{
	m_near *= 0.995f;
	BaseClass::RunAI();
	const Activity now = GetActivity();
	if ( IsAlive() && !IsMarkedForDeletion() && GetEnemy() && ( now == ACT_RUN || now == ACT_WALK || now == ACT_IDLE ) && ( m_volley != 4 || gpGlobals->curtime - m_lastVolley > 4 ) )
	{
		m_lastVolley = gpGlobals->curtime;
		ShootBack();
	}
}

CGnArmRocket *CGnGunner::Shoot( Vector from )					// ShootRocket
{
	GN_Sound( this, CHAN_WEAPON, "gunner/gunner_firegunright.wav", 0.7f );
	Vector right, up;
	GetVectors( NULL, &right, &up );
	switch ( random->RandomInt( 0, 4 ) )						// one time in five, from the spot itself
	{
	case 0: from += right * 10; break;
	case 1: from -= right * 10; break;
	case 2: from += up * 10; break;
	case 3: from -= up * 10; break;
	}
	GN_Smoke( from, 2, 12 );
	CGnArmRocket *rocket = dynamic_cast<CGnArmRocket *>( CBaseEntity::Create( "anime_rocket", from, GetAbsAngles(), this ) );
	if ( rocket )
		rocket->Aim( GetEnemy() );
	return rocket;
}

void CGnGunner::ShootBack()										// ShootBackpackRocket
{
	GN_Sound( this, CHAN_WEAPON, "gunner/gunner_firegunright.wav", 0.7f );
	GN_Sound( this, CHAN_WEAPON, "weapons/kaboom1.wav", 0.7f );
	LaunchBack( GetEnemy() );
}

void CGnGunner::LaunchBack( CBaseEntity *enemy )				// the four of a volley start out to either side
{
	static const struct { float side, up, right; } starts[] = { { 30, 50, 150 }, { -15, 80, -75 }, { -30, 50, -150 }, { 0, 100, 0 } };
	if ( --m_volley <= 0 )
		m_volley = 4;
	Vector forward, right, up;
	GetVectors( &forward, &right, &up );
	const Vector from = Arm( BACK ) + right * starts[m_volley - 1].side;
	GN_Smoke( from, 1, 16 );
	CGnBackRocket *rocket = dynamic_cast<CGnBackRocket *>( CBaseEntity::Create( "animebackpack_rocket", from, GetAbsAngles(), this ) );
	if ( !rocket )
		return;
	rocket->Aim( enemy );
	rocket->SetAbsVelocity( rocket->GetAbsVelocity() + up * starts[m_volley - 1].up + right * starts[m_volley - 1].right - forward * 200 );
	QAngle angles;
	VectorAngles( rocket->GetAbsVelocity(), angles );
	rocket->SetAbsAngles( angles );
}

void CGnGunner::Step()											// StepSound
{
	static const char *const steps[] = { "", "1", "2" };
	Ambient( UTIL_VarArgs( "gunner/gunner_run_step%s.wav", steps[random->RandomInt( 0, 2 )] ), 0.8f );
	UTIL_ScreenShake( GetAbsOrigin(), 25, 150, 0.75f, 2000, SHAKE_START );
}

void CGnGunner::HandleAnimEvent( animevent_t *event )
{
	switch ( event->event )
	{
	case ROCKET_RIGHT:
	case ROCKET_RIGHT2:
		Shoot( Arm( RIGHT ) );
		break;
	case ROCKET_LEFT:
	case ROCKET_LEFT2:
		Shoot( Arm( LEFT ) );
		break;
	case STEP:
		Step();
		break;
	case SWIPE:
	case KICK:
		{
			const bool kick = event->event == KICK;
			const float damage = kick ? 30 : 100;
			CBaseEntity *hit = StrikeEnemy( kick ? 200 : 150, damage, 0, 0 );
			if ( !hit )
				break;
			Vector forward, right, up;
			GetVectors( &forward, &right, &up );
			hit->SetAbsVelocity( hit->GetAbsVelocity() + ( kick ? forward * 400 : right * -300 ) + up * 300 );
			CBasePlayer *player = ToBasePlayer( hit );
			if ( player )
			{
				player->m_Local.m_vecPunchAngle.SetZ( -15 );
				if ( !kick )
					player->m_Local.m_vecPunchAngle.SetX( -45 );
				GN_Sound( player, CHAN_VOICE, "renesaur/ren_bite3.wav", 1, 2, kick ? 140 : 130 );
			}
			if ( player || hit->IsNPC() )
				Bleed( hit, damage );
		}
		break;
	default:
		BaseClass::HandleAnimEvent( event );
	}
}

bool CGnGunner::CorpseGib( const CTakeDamageInfo &info )		// GibMonster: the arms may fire one last time, four rockets tumble out, and it blows apart
{
	const Vector here = GetAbsOrigin(), back = Arm( BACK );
	for ( int arm = RIGHT; arm <= LEFT; arm++ )
		if ( random->RandomInt( 0, 99 ) < 40 )
			Shoot( Arm( arm ) );
	Vector right, up;
	GetVectors( NULL, &right, &up );
	for ( int i = 0; i < 4; i++ )
	{
		CGnArmRocket *rocket = Shoot( here + Vector( random->RandomFloat( -32, 32 ), random->RandomFloat( -32, 32 ), random->RandomFloat( 10, 60 ) ) );
		if ( !rocket )
			continue;
		rocket->Tumble();
		rocket->GetVectors( NULL, &right, &up );				// sic: the parts lie by the last rocket's axes
	}
	static const struct { float speed; int body; float side, up; } parts[] = { { 4, 1, 20, 50 }, { 4, 1, -20, 50 }, { 4, 2, -20, 0 }, { 4, 2, 20, 0 } };
	CBaseEntity *gib = ThrowGib( "models/gunnergibs.mdl", 3, 0, true );
	if ( gib )
		gib->SetAbsOrigin( here + Vector( 0, 0, 50 ) );
	for ( int i = 0; i < ARRAYSIZE( parts ); i++ )
	{
		gib = ThrowGib( "models/gunnergibs.mdl", parts[i].speed, parts[i].body, true );
		if ( gib )
			gib->SetAbsOrigin( here + right * parts[i].side + up * parts[i].up );
	}
	GN_ShowSphere( back, 400, 8, 255, 15, GN_TRACERS | GN_SHOCKWAVE, 2.5f, 1, 0.1f );
	GN_ShowSphere( back, 100, 2, 220, 10, GN_TRACERS );
	GN_ShowFireball( here, UTIL_VarArgs( "sprites/explosion%d.vmt", random->RandomInt( 1, 4 ) ), 4, 15 );
	GN_ShowFireball( back, UTIL_VarArgs( "sprites/explosion%d.vmt", random->RandomInt( 1, 4 ) ), 6, 15 );
	return BaseClass::CorpseGib( info );
}

//-----------------------------------------------------------------------------
// monster_gunner_friendly: CFriendlyGunner. The AI fights the end boss with it, says how the boss fares, and next to nothing hurts it
//-----------------------------------------------------------------------------
class CGnFriendlyGunner : public CGnGunner
{
	DECLARE_CLASS( CGnFriendlyGunner, CGnGunner );
	DECLARE_DATADESC();
public:
	virtual GnKind Kind() { return GN_PLAYER_ALLY; }
	virtual void Precache()
	{
		PrecacheModel( "models/aigunner.mdl" );
		PrecacheModel( "sprites/cameye.vmt" );
		for ( int i = 7; i <= 9; i++ )
			PrecacheSound( UTIL_VarArgs( "mainframe/end_%d.wav", i ) );
		for ( int i = 1; i <= 5; i++ )
			PrecacheSound( UTIL_VarArgs( "mainframe/mainend%d.wav", i ) );
		BaseClass::Precache();
	}
	virtual void Spawn()
	{
		Precache();
		Appear( "models/aigunner.mdl", "sprites/cameye.vmt", 0.2f );
		const int skill = g_pGameRules->GetSkillLevel();
		m_iHealth = m_iMaxHealth = skill == SKILL_MEDIUM ? 50 : skill == SKILL_HARD ? 35 : 75;
		m_flFieldOfView = VIEW_FIELD_FULL;
		m_takedamage = DAMAGE_YES;
		m_pain = m_distracted = gpGlobals->curtime;
		m_report = 7;
	}
	virtual int Relation( CBaseEntity *other )					// the aliens don't matter, unless one hurt it lately
	{
		const GnKind kind = GN_KindOf( other );
		if ( m_distracted < gpGlobals->curtime && ( kind == GN_ALIEN_BEAK || kind == GN_ALIEN_TUBE || kind == GN_ALIEN_CRITTER ) )
			return GN_INDIFFERENT;
		return BaseClass::Relation( other );
	}
	virtual int RangeAttack1Conditions( float, float distance )
	{
		if ( m_nextShot > gpGlobals->curtime || ( GetEnemy() && FClassnameIs( GetEnemy(), "monster_beak" ) && distance < 256 ) || !ChooseArm() )
			return COND_NONE;
		m_nextShot = gpGlobals->curtime + 2;
		return COND_CAN_RANGE_ATTACK1;
	}
	virtual void PrescheduleThink()
	{
		CGnRust::PrescheduleThink();
		CBasePlayer *player = UTIL_GetLocalPlayer();
		Vector forward, way = player ? player->GetAbsOrigin() - GetAbsOrigin() : vec3_origin;
		GetVectors( &forward, NULL, NULL );
		Eye( DotProduct( way, forward ) > 0 );
		Report();
	}
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		CBaseEntity *attacker = info.GetAttacker();
		if ( attacker && ( attacker->IsPlayer() || FClassnameIs( attacker, "monster_endboss" ) ) )
			return 0;
		PainSound( info );
		if ( random->RandomInt( 0, 99 ) < 25 )
			m_distracted = gpGlobals->curtime + random->RandomInt( 7, 15 );
		CTakeDamageInfo mine = info;
		mine.SetDamage( 1 );
		return BaseClass::OnTakeDamage( mine );
	}
	virtual void Event_Killed( const CTakeDamageInfo &info )
	{
		m_onDeath.FireOutput( this, this );
		BaseClass::Event_Killed( info );
	}
	virtual void PainSound( const CTakeDamageInfo & )
	{
		if ( m_pain > gpGlobals->curtime )
			return;
		Ambient( UTIL_VarArgs( "mainframe/mainend%d.wav", random->RandomInt( 1, 5 ) ), 0.8f );
		m_pain = gpGlobals->curtime + 3;
	}
	virtual void AlertSound() {}
	virtual void IdleSound() {}
protected:
	virtual void Step() {}
	virtual void ShootBack()									// at the end boss while it lives
	{
		GN_Sound( this, CHAN_WEAPON, "weapons/kaboom1.wav", 0.6f );
		CBaseEntity *boss = gEntList.FindEntityByClassname( NULL, "monster_endboss" );
		LaunchBack( !boss ? GetEnemy() : boss->IsAlive() ? boss : NULL );
	}
private:
	void Report()												// EndbossStatus
	{
		static const struct { int below, next; const char *file; } reports[] = { { 7, 5, "9" }, { 5, 2, "7" }, { 2, 10, "8" } };
		CBaseEntity *boss = gEntList.FindEntityByClassname( NULL, "monster_endboss" );
		for ( int i = 0; boss && boss->IsAlive() && i < ARRAYSIZE( reports ); i++ )
			if ( m_report == reports[i].below && boss->GetHealth() < boss->GetMaxHealth() * m_report * 0.1f )
			{
				Ambient( UTIL_VarArgs( "mainframe/end_%s.wav", reports[i].file ), 0 );
				m_report = reports[i].next;
				return;
			}
	}
	float m_pain, m_distracted;									// fights the aliens until then
	int m_report;												// the next one, by the boss's health in tenths
	COutputEvent m_onDeath;										// its target
};
LINK_ENTITY_TO_CLASS( monster_gunner_friendly, CGnFriendlyGunner );
BEGIN_DATADESC( CGnFriendlyGunner )
	DEFINE_FIELD( m_pain, FIELD_TIME ),
	DEFINE_FIELD( m_distracted, FIELD_TIME ),
	DEFINE_FIELD( m_report, FIELD_INTEGER ),
	DEFINE_OUTPUT( m_onDeath, "OnGunnerDeath" ),
END_DATADESC()
