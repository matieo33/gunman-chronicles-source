#include "cbase.h"
#include "filesystem.h"
#include "utlbuffer.h"
#include "igamemovement.h"
#include "gm_movetest.h"
#include "gunman/gm_pmhost.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

// Input lines: "start x y z" (centre of the player), then "ticks buttons forward side up pitch yaw".
struct GmTestStep
{
	bool start;
	int ticks, buttons;
	float v[5];
};
static CUtlVector<GmTestStep> s_steps;
static int s_step, s_tick;
static bool s_recording;
static FileHandle_t s_log;
static double s_seconds;

static void Stop()
{
	if ( s_log )
	{
		filesystem->Close( s_log );
		s_log = NULL;
		Msg( "gm_movetest: done\n" );
	}
	s_steps.Purge();
	s_step = s_tick = 0;
	s_recording = false;
}

CON_COMMAND_F( gm_movetest, "Play a movement test file and log the result to gm_movetest_out.txt", FCVAR_CHEAT )
{
	CUtlBuffer text( 0, 0, CUtlBuffer::TEXT_BUFFER );
	Stop();
	if ( args.ArgC() != 2 || !filesystem->ReadFile( args[1], "MOD", text ) )
	{
		Msg( "gm_movetest <file>\n" );
		return;
	}
	char line[256];
	while ( text.IsValid() )
	{
		text.GetLine( line, sizeof( line ) );
		GmTestStep s;
		V_memset( &s, 0, sizeof( s ) );
		if ( sscanf( line, "start %f %f %f", &s.v[0], &s.v[1], &s.v[2] ) == 3 )
			s.start = true;
		else if ( sscanf( line, "%d %d %f %f %f %f %f", &s.ticks, &s.buttons, &s.v[0], &s.v[1], &s.v[2], &s.v[3], &s.v[4] ) != 7 )
			continue;
		s_steps.AddToTail( s );
	}
	s_seconds = Plat_FloatTime();
	s_log = filesystem->Open( "gm_movetest_out.txt", "w", "MOD" );
}

bool GM_MoveTestInput( CBasePlayer *player, CMoveData *move )
{
	s_recording = false;
	if ( !s_log )
		return false;
	bool started = false;
	while ( s_step < s_steps.Count() && s_steps[s_step].start )
	{
		const float *v = s_steps[s_step++].v;
		player->RemoveFlag( FL_DUCKING );
		player->SetGroundEntity( NULL );
		player->SetViewOffset( Vector( 0, 0, 64 ) );
		player->SetBaseVelocity( vec3_origin );
		player->SetMoveType( MOVETYPE_WALK );
		player->SetHealth( 100000 );				// falls must not end the test
		player->SetGravity( 0 );
		player->SetWaterLevel( 0 );
		player->m_Local.m_bDucking = player->m_Local.m_bDucked = false;
		player->m_Local.m_flDucktime = 0;
		player->m_Local.m_flFallVelocity = 0;
		player->m_Local.m_vecPunchAngle = vec3_angle;
		move->SetAbsOrigin( Vector( v[0], v[1], v[2] - 36 ) );
		move->m_vecVelocity.Init();
		move->m_nOldButtons = 0;
		started = true;
	}
	if ( s_step >= s_steps.Count() )
	{
		Stop();
		return false;
	}
	const GmTestStep &s = s_steps[s_step];
	move->m_nButtons = s.buttons;
	move->m_flForwardMove = s.v[0];
	move->m_flSideMove = s.v[1];
	move->m_flUpMove = s.v[2];
	move->m_vecViewAngles.Init( s.v[3], s.v[4], 0 );
	if ( ++s_tick >= s.ticks )
	{
		s_tick = 0;
		s_step++;
	}
	s_recording = true;
	s_seconds += 0.015;
	return started;
}

double GM_MoveTestSeconds() { return s_recording ? s_seconds : 0; }

void GM_MoveTestRecord( const GmPlayer &p )
{
	if ( s_recording && s_log )
		filesystem->FPrintf( s_log, "%.9g %.9g %.9g %.9g %.9g %.9g %d %d %d %.9g %.9g\n", p.origin[0], p.origin[1], p.origin[2],
			p.velocity[0], p.velocity[1], p.velocity[2], p.ground >= 0, p.flags & GM_FL_DUCKING ? 1 : 0, p.movetype,
			p.viewheight, p.punchangle[2] );
}
