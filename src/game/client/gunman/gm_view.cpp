// First-person view: head bob and stair smoothing from the original client's view.cpp (V_CalcNormalRefdef).
#include "cbase.h"
#include "gm_view.h"
#include "gm_hud.h"
#include "gunman/native/gn_native.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

// The client only shows where the original game has moved the player. HL2's movement code must not guess ahead of it.
extern bool g_bForceCLPredictOff;
static struct CGmNoPrediction { CGmNoPrediction() { g_bForceCLPredictOff = true; } } s_noPrediction;

static float s_bob;
float GN_Bob() { return s_bob; }								// for the weapon of the native trial

static float CalcBob( C_BasePlayer *player )
{
	static double bobtime;
	static float bob, lasttime;
	// Defined with HL2's weapons, with the original's values. Not outside a function: there they are looked up before they exist.
	static ConVarRef cl_bob( "cl_bob" ), cl_bobcycle( "cl_bobcycle" ), cl_bobup( "cl_bobup" );

	if ( !player->GetGroundEntity() || gpGlobals->curtime == lasttime )
		return bob;			// keeps its last value in the air
	lasttime = gpGlobals->curtime;

	const float length = cl_bobcycle.GetFloat(), up = cl_bobup.GetFloat();
	bobtime += gpGlobals->frametime;
	float cycle = bobtime - (int)( bobtime / length ) * length;
	cycle /= length;
	if ( cycle < up )
		cycle = M_PI * cycle / up;
	else
		cycle = M_PI + M_PI * ( cycle - up ) / ( 1.0 - up );

	Vector velocity = player->GetAbsVelocity();
	bob = velocity.Length2D() * cl_bob.GetFloat();
	bob = bob * 0.3 + bob * 0.7 * sin( cycle );
	bob = clamp( bob, -7.0f, 4.0f );
	return bob;
}

// V_CalcNormalRefdef: the eyes keep away from the surface of the water, further where it has waves
bool GN_InPool( const Vector &at, float *wave );
static float WaterOffset( C_BasePlayer *player, const Vector &eye )
{
	const int level = player->GetWaterLevel();
	if ( level < 2 )
		return 0;
	float wave = 0;
	GN_InPool( player->WorldSpaceCenter(), &wave );
	const int distance = (int)( 4 + wave * 16 );
	const int way = level == 2 ? 1 : -1;							// above the water, or below it
	Vector point = eye - Vector( 0, 0, way * distance );
	for ( int i = 0; i < distance; i++ )
	{
		const bool wet = ( enginetrace->GetPointContents( point ) & ( CONTENTS_WATER | CONTENTS_SLIME ) ) || GN_InPool( point, NULL );
		if ( wet == ( way < 0 ) )
			break;
		point.z += way;
	}
	return point.z + way * distance - eye.z;
}

void GM_CalcView( C_BasePlayer *player, Vector &eye )
{
	if ( GM_ClientView( player, eye, NULL ) )			// the original client DLL does all of this itself
		return;
	static float oldz, lasttime;

	eye.z += s_bob = CalcBob( player );
	const float water = GN_Native() ? WaterOffset( player, eye ) : 0;

	// Steps up are smoothed at 150 units a second, steps down not at all. The original works with the centre of the
	// player, which also moves when crouching.
	float z = player->GetAbsOrigin().z + ( player->GetFlags() & FL_DUCKING ? 18 : 36 );
	if ( player->GetGroundEntity() && player->GetGroundEntity()->GetMoveType() != MOVETYPE_PUSH && z - oldz > 0 )
	{
		float steptime = MAX( gpGlobals->curtime - lasttime, 0.0f );
		oldz = MIN( oldz + steptime * 150, z );
		if ( z - oldz > 18 )
			oldz = z - 18;
		eye.z += oldz - z;
	}
	else
		oldz = z;
	lasttime = gpGlobals->curtime;
	eye.z += water;
}

// The leaning, the kick of the player's own shots (V_PunchAxis, which only the original client knows) and that of the server
bool GM_CalcViewAngles( C_BasePlayer *player, QAngle &angles )
{
	Vector eye;
	if ( GM_ClientView( player, eye, &angles ) )
		return true;
	extern float GN_Kick();
	if ( !GN_Native() )
		return false;
	angles.x += GN_Kick();
	if ( player->GetHealth() > 0 )
		return false;
	angles.z = 80;											// V_CalcViewRoll: he is dead
	angles += player->m_Local.m_vecPunchAngle;
	return true;
}
