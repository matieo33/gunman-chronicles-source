// Fists and knife: fists.cpp of the original.
#include "cbase.h"
#include "player.h"
#include "gn_level.h"
#include "gn_weapon.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

class CWeaponFists : public CGnWeapon
{
	DECLARE_CLASS( CWeaponFists, CGnWeapon );
	DECLARE_SERVERCLASS();
	DECLARE_DATADESC();
public:
	enum { IDLE, IDLEJUDO, IDLEKICKASS, RIGHTPUNCH, LEFTPUNCH, DOUBLEPUNCH, READY, HOLSTER, KNIFEDRAW, KNIFEHOLSTER, IDLEKNIFE, IDLEKNIFEINSPECT, KNIFEATTACK1, KNIFEATTACK2 };

	virtual int Id() const { return 1; }						// WEAPON_FISTS
	virtual void Spawn()
	{
		BaseClass::Spawn();
		m_body = 1;												// the knife
	}
	virtual void Precache()
	{
		BaseClass::Precache();
		GN_PrecacheBullets();
		static const char *const sounds[] = { "Hands_IdleKickAss_F0", "RightPunch", "RightPunch2", "RightPunch3", "KnifeAttack1", "KnifeAttack1b", "KnifeAttack2",
			"KnifeAttack2b", "KnifeDraw", "KnifeHolster", "cbar_miss1" };
		for ( int i = 0; i < ARRAYSIZE( sounds ); i++ )
			PrecacheSound( UTIL_VarArgs( "weapons/%s.wav", sounds[i] ) );
	}
	virtual bool Deploy()
	{
		m_nextIdle = gpGlobals->curtime + random->RandomFloat( 3, 5 );
		if ( !Raise( m_body ? KNIFEDRAW : READY ) )
			return false;
		if ( m_body )
			Sound( "KnifeDraw" );
		return true;
	}
	virtual void SecondaryAttack() {}
	virtual void PrimaryAttack()
	{
		if ( !Swing( true ) )
		{
			SetThink( &CWeaponFists::SwingAgain );
			SetNextThink( gpGlobals->curtime + 0.1f );
		}
		m_nextIdle = gpGlobals->curtime + random->RandomFloat( 8, 13 );
	}
	void SwingAgain()
	{
		if ( Player() )
			Swing( false );
	}
	virtual void WeaponIdle();
	virtual void Customize( int, int )							// there is one setting, and its value does not matter
	{
		if ( m_body )
			Sound( "KnifeHolster" );
		Anim( m_body ? KNIFEHOLSTER : HOLSTER );
		m_body = !m_body;
		m_drawAnim = gpGlobals->curtime + 1;
		m_nextIdle = gpGlobals->curtime + 3;
		m_flNextPrimaryAttack = gpGlobals->curtime + 0.5f;
	}

private:
	void Sound( const char *name ) { GN_Sound( Player(), CHAN_WEAPON, UTIL_VarArgs( "weapons/%s.wav", name ), 1, 0.8f, 94 + random->RandomInt( 0, 15 ) ); }
	bool Swing( bool first );
	int m_swing;
	float m_nextIdle, m_drawAnim;
};
GN_WEAPON( weapon_fists, CWeaponFists, DT_WeaponFists )
BEGIN_DATADESC( CWeaponFists )
	DEFINE_FIELD( m_swing, FIELD_INTEGER ),
	DEFINE_FIELD( m_nextIdle, FIELD_TIME ),
	DEFINE_FIELD( m_drawAnim, FIELD_TIME ),
	DEFINE_FUNCTION( SwingAgain ),
END_DATADESC()

static void FindHullIntersection( const Vector &from, trace_t &tr, CBaseEntity *ignore )
{
	const Vector end = from + ( tr.endpos - from ) * 2;
	trace_t test;
	UTIL_TraceLine( from, end, MASK_SHOT, ignore, COLLISION_GROUP_NONE, &test );
	if ( test.fraction < 1 )
	{
		tr = test;
		return;
	}
	float best = 1e6f;
	for ( int i = 0; i < 8; i++ )
	{
		const Vector corner( i & 4 ? 16 : -16, i & 2 ? 16 : -16, i & 1 ? 18 : -18 );	// VEC_DUCK_HULL_MIN and MAX of the original
		UTIL_TraceLine( from, end + corner, MASK_SHOT, ignore, COLLISION_GROUP_NONE, &test );
		const float distance = ( test.endpos - from ).Length();
		if ( test.fraction < 1 && distance < best )
		{
			tr = test;
			best = distance;
		}
	}
}

bool CWeaponFists::Swing( bool first )
{
	CBasePlayer *player = Player();
	const bool knife = m_body != 0;
	Vector forward;
	AngleVectors( player->EyeAngles(), &forward );
	const Vector from = player->Weapon_ShootPosition();
	const Vector end = from + forward * 32;
	trace_t tr;
	UTIL_TraceLine( from, end, MASK_SHOT, player, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction == 1 )
	{
		UTIL_TraceHull( from, end, Vector( -16, -16, -18 ), Vector( 16, 16, 18 ), MASK_SHOT_HULL, player, COLLISION_GROUP_NONE, &tr );	// head_hull
		if ( tr.fraction < 1 && ( !tr.m_pEnt || tr.m_pEnt->IsBSPModel() ) )
			FindHullIntersection( from, tr, player );
	}
	const bool hits = tr.fraction < 1;
	if ( !hits && !first )
		return false;
	const bool second = ( m_swing++ & 1 ) != 0;
	Anim( knife ? ( second ? KNIFEATTACK2 : KNIFEATTACK1 ) : second ? LEFTPUNCH : RIGHTPUNCH );
	player->SetAnimation( PLAYER_ATTACK1 );
	if ( !hits )
	{
		m_flNextPrimaryAttack = gpGlobals->curtime + ( !knife ? 0.4f : second ? 0.5f : 0.65f );
		Sound( !knife ? "cbar_miss1" : second ? "KnifeAttack1b" : "KnifeAttack1" );
		return false;
	}
	m_flNextPrimaryAttack = gpGlobals->curtime + ( !knife ? 0.2f : second ? 0.45f : 0.5f );
	static const char *const punches[] = { "RightPunch", "RightPunch2", "RightPunch3" };
	Sound( !knife ? punches[random->RandomInt( 0, 2 )] : second ? "KnifeAttack2b" : "KnifeAttack2" );

	CBaseEntity *hit = tr.m_pEnt;
	if ( hit && hit->m_takedamage != DAMAGE_NO )
	{
		// sic: the first swing should do the full damage, but the time of the next one has been set by now, so every swing does half
		CTakeDamageInfo info( player, player, (int)GN_Skill( knife ? "sk_knife1_d" : "sk_onehandpunch_d" ) / 2, DMG_CLUB );
		CalculateMeleeDamageForce( &info, forward, tr.endpos );
		ClearMultiDamage();
		hit->DispatchTraceAttack( info, forward, &tr );
		ApplyMultiDamage();
	}
	GN_TextureSound( tr );
	return true;
}

void CWeaponFists::WeaponIdle()
{
	m_emptySound = true;
	if ( m_drawAnim && m_drawAnim < gpGlobals->curtime )
	{
		m_drawAnim = 0;
		Anim( m_body ? KNIFEDRAW : READY );
	}
	if ( m_nextIdle > gpGlobals->curtime )
		return;
	int anim = m_body ? IDLEKNIFE + random->RandomInt( 0, 1 ) : random->RandomInt( IDLE, IDLEKICKASS );
	if ( anim == IDLEKICKASS )
		GN_Sound( Player(), CHAN_WEAPON, "weapons/Hands_IdleKickAss_F0.wav", random->RandomFloat( 0.95f, 1 ), 0.8f, 93 + random->RandomInt( 0, 15 ) );
	Anim( anim );
	m_nextIdle = gpGlobals->curtime + random->RandomFloat( 8, 13 );
}
