// Entity movement, after sv_phys.c and sv_move.c. Numbers are addresses in the retail hw.dll.
#include "gm_internal.h"

static float Gravity() { static const char name[] = "sv_gravity"; return CvarFloat( name ); }
static bool Freed( const edict_t *ent ) { return ent->free != 0; }

// 10089B20
void CheckVelocity( edict_t *ent )
{
	float limit = CvarFloat( "sv_maxvelocity" );
	for ( int i = 0; i < 3; i++ )
	{
		if ( ent->v.velocity[i] != ent->v.velocity[i] )
		{
			Print( "Got a NaN velocity on %s\n", Str( ent->v.classname ) );
			ent->v.velocity[i] = 0;
		}
		if ( ent->v.origin[i] != ent->v.origin[i] )
		{
			Print( "Got a NaN origin on %s\n", Str( ent->v.classname ) );
			ent->v.origin[i] = 0;
		}
		if ( ent->v.velocity[i] > limit )
			ent->v.velocity[i] = limit;
		else if ( ent->v.velocity[i] < -limit )
			ent->v.velocity[i] = -limit;
	}
}

// False when the entity is gone
bool RunThink( edict_t *ent, double time, double frametime )
{
	if ( !( ent->v.flags & FL_KILLME ) )
	{
		float think = ent->v.nextthink;
		if ( think <= 0 || think > time + frametime )
			return true;
		if ( think < time )
			think = (float)time;			// never let time go backwards
		ent->v.nextthink = 0;
		g_globals.time = think;
		sv.dll.pfnThink( ent );
	}
	if ( ent->v.flags & FL_KILLME )
		FreeEdict( ent );
	return !Freed( ent );
}

void Impact( edict_t *a, edict_t *b, const GmMoveTrace &trace )
{
	g_globals.time = (float)sv.time;
	if ( ( a->v.flags | b->v.flags ) & FL_KILLME )
		return;
	if ( a->v.groupinfo && b->v.groupinfo && ( ( g_groupop == GROUP_OP_AND && !( a->v.groupinfo & b->v.groupinfo ) )
		|| ( g_groupop == GROUP_OP_NAND && ( a->v.groupinfo & b->v.groupinfo ) ) ) )
		return;
	if ( a->v.solid != SOLID_NOT )
	{
		SetGlobalTrace( trace );
		sv.dll.pfnTouch( a, b );
	}
	if ( b->v.solid != SOLID_NOT )
	{
		SetGlobalTrace( trace );
		sv.dll.pfnTouch( b, a );
	}
}

static int ClipVelocity( const float *in, const float *normal, float *out, float overbounce )
{
	int blocked = normal[2] > 0 ? 1 : 0;
	if ( normal[2] == 0 )
		blocked |= 2;
	float backoff = Dot( in, normal ) * overbounce;
	for ( int i = 0; i < 3; i++ )
	{
		out[i] = in[i] - normal[i] * backoff;
		if ( out[i] > -0.1 && out[i] < 0.1 )
			out[i] = 0;
	}
	return blocked;
}

static void AddGravity( edict_t *ent, float frametime )
{
	float scale = ent->v.gravity ? ent->v.gravity : 1;
	ent->v.velocity[2] -= scale * Gravity() * frametime;
	ent->v.velocity[2] += ent->v.basevelocity[2] * frametime;
	ent->v.basevelocity[2] = 0;
	CheckVelocity( ent );
}

static bool Clips( const edict_t *ent ) { return ( ent->v.flags & FL_MONSTERCLIP ) != 0; }

static GmMoveTrace PushEntity( edict_t *ent, const float *push )
{
	float end[3];
	Add( ent->v.origin, push, end );
	int type = ent->v.movetype == MOVETYPE_FLYMISSILE ? 2 : ent->v.solid == SOLID_TRIGGER || ent->v.solid == SOLID_NOT ? 1 : 0;
	GmMoveTrace trace = Move( ent->v.origin, ent->v.mins, ent->v.maxs, end, type, ent, Clips( ent ) );
	if ( trace.fraction != 0 )
		Copy( trace.endpos, ent->v.origin );
	LinkEdict( ent, true );
	if ( trace.ent )
		Impact( ent, trace.ent, trace );
	return trace;
}

//-----------------------------------------------------------------------------
// Doors, trains, platforms: things that push others
//-----------------------------------------------------------------------------
struct Moved { edict_t *ent; float origin[3]; };
static Moved s_moved[GM_MAX_EDICTS];

static bool CanBePushed( edict_t *check, edict_t *pusher, const float *mins, const float *maxs )
{
	if ( check->free || check->v.movetype == MOVETYPE_PUSH || check->v.movetype == MOVETYPE_NONE
		|| check->v.movetype == MOVETYPE_FOLLOW || check->v.movetype == MOVETYPE_NOCLIP )
		return false;
	if ( ( check->v.flags & FL_ONGROUND ) && check->v.groundentity == pusher )
		return true;
	for ( int i = 0; i < 3; i++ )
	{
		if ( check->v.absmin[i] >= maxs[i] || check->v.absmax[i] <= mins[i] )
			return false;
	}
	return TestEntityPosition( check ) != NULL;
}

// Corpses and such give way by losing their size.
static bool Squash( edict_t *check )
{
	if ( check->v.mins[0] == check->v.maxs[0] )
		return true;
	if ( check->v.solid != SOLID_NOT && check->v.solid != SOLID_TRIGGER )
		return false;
	check->v.mins[0] = check->v.mins[1] = 0;
	check->v.maxs[0] = check->v.maxs[1] = 0;
	check->v.maxs[2] = check->v.mins[2];
	return true;
}

// SV_PushMove
static void PushMove( edict_t *pusher, float movetime )
{
	float move[3], mins[3], maxs[3], pushorigin[3];
	if ( IsZero( pusher->v.velocity ) )
	{
		pusher->v.ltime += movetime;
		return;
	}
	for ( int i = 0; i < 3; i++ )
	{
		move[i] = pusher->v.velocity[i] * movetime;
		mins[i] = pusher->v.absmin[i] + move[i];
		maxs[i] = pusher->v.absmax[i] + move[i];
	}
	Copy( pusher->v.origin, pushorigin );
	Add( pusher->v.origin, move, pusher->v.origin );
	pusher->v.ltime += movetime;
	LinkEdict( pusher, false );
	if ( pusher->v.solid == SOLID_NOT )
		return;

	int count = 0;
	for ( int e = 1; e < sv.count; e++ )
	{
		edict_t *check = &g_edicts[e];
		if ( !CanBePushed( check, pusher, mins, maxs ) )
			continue;
		if ( check->v.movetype != MOVETYPE_WALK )
			check->v.flags &= ~FL_ONGROUND;
		float before[3];
		Copy( check->v.origin, before );
		s_moved[count].ent = check;
		Copy( before, s_moved[count++].origin );

		pusher->v.solid = SOLID_NOT;
		PushEntity( check, move );
		pusher->v.solid = SOLID_BSP;
		if ( !TestEntityPosition( check ) || Squash( check ) )
			continue;

		// it is stuck: put everything back
		Copy( before, check->v.origin );
		LinkEdict( check, true );
		Copy( pushorigin, pusher->v.origin );
		LinkEdict( pusher, false );
		pusher->v.ltime -= movetime;
		sv.dll.pfnBlocked( pusher, check );
		for ( int i = 0; i < count; i++ )
		{
			Copy( s_moved[i].origin, s_moved[i].ent->v.origin );
			LinkEdict( s_moved[i].ent, false );
		}
		return;
	}
}

// SV_PushRotate. False when blocked.
static bool PushRotate( edict_t *pusher, float movetime )
{
	float amove[3], pushangles[3], f0[3], r0[3], u0[3], f1[3], r1[3], u1[3];
	if ( IsZero( pusher->v.avelocity ) )
	{
		pusher->v.ltime += movetime;
		return true;
	}
	Scaled( pusher->v.avelocity, movetime, amove );
	AngleVectorsGM( pusher->v.angles, f0, r0, u0 );
	Copy( pusher->v.angles, pushangles );
	Add( pusher->v.angles, amove, pusher->v.angles );
	AngleVectorsGM( pusher->v.angles, f1, r1, u1 );
	pusher->v.ltime += movetime;
	LinkEdict( pusher, false );
	if ( pusher->v.solid == SOLID_NOT )
		return true;

	int count = 0;
	for ( int e = 1; e < sv.count; e++ )
	{
		edict_t *check = &g_edicts[e];
		if ( !CanBePushed( check, pusher, pusher->v.absmin, pusher->v.absmax ) )
			continue;
		if ( check->v.movetype != MOVETYPE_WALK )
			check->v.flags &= ~FL_ONGROUND;
		float before[3], start[3], org[3], local[3], move[3];
		Copy( check->v.origin, before );
		s_moved[count].ent = check;
		Copy( before, s_moved[count++].origin );

		for ( int i = 0; i < 3; i++ )
			start[i] = check->v.movetype == MOVETYPE_PUSHSTEP ? ( check->v.absmin[i] + check->v.absmax[i] ) * 0.5f : check->v.origin[i];
		Sub( start, pusher->v.origin, org );
		local[0] = Dot( org, f0 );
		local[1] = -Dot( org, r0 );
		local[2] = Dot( org, u0 );
		for ( int i = 0; i < 3; i++ )
			move[i] = f1[i] * local[0] - r1[i] * local[1] + u1[i] * local[2] - org[i];

		pusher->v.solid = SOLID_NOT;
		PushEntity( check, move );
		pusher->v.solid = SOLID_BSP;
		const bool turns = check->v.movetype != MOVETYPE_PUSHSTEP, client = ( check->v.flags & FL_CLIENT ) != 0;
		if ( turns )
		{
			if ( client )
			{
				check->v.fixangle = 2;				// turn the player's view along
				check->v.avelocity[1] += amove[1];
			}
			else
				check->v.angles[1] += amove[1];
		}
		if ( !TestEntityPosition( check ) || Squash( check ) )
			continue;

		Copy( before, check->v.origin );
		LinkEdict( check, true );
		Copy( pushangles, pusher->v.angles );
		LinkEdict( pusher, false );
		pusher->v.ltime -= movetime;
		sv.dll.pfnBlocked( pusher, check );
		for ( int i = 0; i < count; i++ )
		{
			edict_t *ent = s_moved[i].ent;
			Copy( s_moved[i].origin, ent->v.origin );
			if ( ent->v.flags & FL_CLIENT )
				ent->v.avelocity[1] = 0;
			else if ( ent->v.movetype != MOVETYPE_PUSHSTEP )
				ent->v.angles[1] -= amove[1];
			LinkEdict( ent, false );
		}
		return false;
	}
	return true;
}

static void PhysicsPusher( edict_t *ent )
{
	float think = ent->v.nextthink, old = ent->v.ltime, movetime = (float)sv.frametime;
	if ( old + sv.frametime > think )
	{
		movetime = think - old;
		if ( movetime < 0 )
			movetime = 0;
	}
	if ( movetime )
	{
		if ( !IsZero( ent->v.avelocity ) )
		{
			if ( !IsZero( ent->v.velocity ) )
			{
				if ( PushRotate( ent, movetime ) )
				{
					float turned = ent->v.ltime;
					ent->v.ltime = old;				// both moves take place in the same time
					PushMove( ent, movetime );
					if ( ent->v.ltime < turned )
						ent->v.ltime = turned;
				}
			}
			else
				PushRotate( ent, movetime );
		}
		else
			PushMove( ent, movetime );
	}
	if ( think > old && ( ( ent->v.flags & FL_ALWAYSTHINK ) || think <= ent->v.ltime ) )
	{
		ent->v.nextthink = 0;
		g_globals.time = (float)sv.time;
		sv.dll.pfnThink( ent );
	}
}

//-----------------------------------------------------------------------------
// Water
//-----------------------------------------------------------------------------
static void WaterLevel( edict_t *ent, float *point )
{
	const bool flat = ent->v.absmin[2] == ent->v.absmax[2];
	ent->v.waterlevel = 1;
	if ( flat )
		ent->v.waterlevel = 3;
	else
	{
		g_groupmask = ent->v.groupinfo;
		point[2] = ( ent->v.absmin[2] + ent->v.absmax[2] ) * 0.5f;
		int contents = PointContents( point );
		if ( contents <= CONTENTS_WATER && contents > CONTENTS_TRANSLUCENT )
		{
			ent->v.waterlevel = 2;
			Add( point, ent->v.view_ofs, point );
			contents = PointContents( point );
			if ( contents <= CONTENTS_WATER && contents > CONTENTS_TRANSLUCENT )
				ent->v.waterlevel = 3;
		}
	}
}

static void FeetPoint( const edict_t *ent, float *point )
{
	point[0] = ( ent->v.absmin[0] + ent->v.absmax[0] ) * 0.5f;
	point[1] = ( ent->v.absmin[1] + ent->v.absmax[1] ) * 0.5f;
	point[2] = ent->v.absmin[2] + 1;
}

// SV_CheckWater (10088F90)
static bool CheckWater( edict_t *ent )
{
	static const float currents[6][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
	float point[3];
	FeetPoint( ent, point );
	ent->v.waterlevel = 0;
	ent->v.watertype = CONTENTS_EMPTY;
	g_groupmask = ent->v.groupinfo;
	int contents = PointContents( point );
	if ( contents > CONTENTS_WATER || contents <= CONTENTS_TRANSLUCENT )
		return false;
	ent->v.watertype = contents;
	WaterLevel( ent, point );
	if ( contents <= CONTENTS_CURRENT_0 && contents >= CONTENTS_CURRENT_DOWN )
		AddScaled( ent->v.basevelocity, ent->v.waterlevel * 50.0f, currents[CONTENTS_CURRENT_0 - contents], ent->v.basevelocity );
	return ent->v.waterlevel > 1;
}

static void WaterSound( edict_t *ent, const char *sample, int channel )
{
	GmSound s;
	memset( &s, 0, sizeof( s ) );
	s.entity = IndexOf( ent );
	s.channel = channel;
	s.sample = sample;
	for ( int i = 0; i < 3; i++ )
		s.origin[i] = ent->v.origin[i] + ( ent->v.mins[i] + ent->v.maxs[i] ) * 0.5f;
	s.volume = 1;
	s.attenuation = channel ? 0.8f : 1;
	s.pitch = PITCH_NORM;
	sv.host->PlaySound( s );
}

// SV_CheckWaterTransition
static void CheckWaterTransition( edict_t *ent )
{
	float point[3];
	FeetPoint( ent, point );
	g_groupmask = ent->v.groupinfo;
	int contents = PointContents( point );
	if ( !ent->v.watertype )
	{
		ent->v.watertype = contents;			// just spawned here
		ent->v.waterlevel = 1;
		return;
	}
	if ( contents <= CONTENTS_WATER && contents > CONTENTS_TRANSLUCENT )
	{
		if ( ent->v.watertype == CONTENTS_EMPTY )
		{
			WaterSound( ent, "player/pl_wade1.wav", 0 );
			ent->v.velocity[2] *= 0.5f;
		}
		ent->v.watertype = contents;
		WaterLevel( ent, point );
	}
	else
	{
		if ( ent->v.watertype != CONTENTS_EMPTY )
			WaterSound( ent, "player/pl_wade2.wav", 0 );
		ent->v.watertype = CONTENTS_EMPTY;
		ent->v.waterlevel = 0;
	}
}

static float WaterLine( const float *center, float out, float in )		// 1008A720
{
	float offset = ( out - in ) * 0.5f + in;
	for ( int i = 0; i < 5; i++ )
	{
		float p[3] = { center[0], center[1], center[2] + offset };
		if ( PointContents( p ) == CONTENTS_WATER )
			in = offset;
		else
			out = offset;
		offset = ( out - in ) * 0.5f + in;
	}
	return offset;
}

// SV_Submerged (1008A7C0): how many units of the entity are under water
static float Submerged( edict_t *ent )
{
	float center[3];
	for ( int i = 0; i < 3; i++ )
		center[i] = ( ent->v.absmin[i] + ent->v.absmax[i] ) * 0.5f;
	const float bottom = ent->v.absmin[2] - center[2];
	switch ( ent->v.waterlevel )
	{
	case 1:
		return WaterLine( center, 0, bottom ) - bottom;
	case 3:
		{
			float top[3] = { center[0], center[1], ent->v.absmax[2] };
			g_groupmask = ent->v.groupinfo;
			if ( PointContents( top ) == CONTENTS_WATER )
				return ent->v.maxs[2] - ent->v.mins[2];
		}
		// fall through
	case 2:
		return WaterLine( center, ent->v.absmax[2] - center[2], 0 ) - bottom;
	}
	return 0;
}

// SV_WaterMove (1008B010): drowning, burning, wading
static void WaterMove( edict_t *ent )
{
	static const char *const wade[4] = { "player/pl_wade1.wav", "player/pl_wade2.wav", "player/pl_wade3.wav", "player/pl_wade4.wav" };
	entvars_t &v = ent->v;
	if ( v.movetype == MOVETYPE_NOCLIP )
	{
		v.air_finished = (float)( sv.time + 12 );
		return;
	}
	if ( v.health < 0 )
		return;
	const float drown = v.deadflag == DEAD_NO ? 3.0f : 1.0f;
	const int flags = v.flags, level = v.waterlevel, type = v.watertype;
	if ( !( flags & ( FL_IMMUNE_WATER | FL_GODMODE ) ) )
	{
		if ( ( flags & FL_SWIM ) ? level < drown : level >= drown )
		{
			if ( v.air_finished < sv.time && v.pain_finished < sv.time )
			{
				v.dmg += 2;
				if ( v.dmg > 15 )
					v.dmg = 10;
				v.pain_finished = (float)( sv.time + 1 );
			}
		}
		else
		{
			v.air_finished = (float)( sv.time + 12 );
			v.dmg = 2;
		}
	}
	if ( !level )
	{
		if ( flags & FL_INWATER )
		{
			WaterSound( ent, wade[RandomLong( 0, 3 )], 4 );
			v.flags &= ~FL_INWATER;
		}
		v.air_finished = (float)( sv.time + 12 );
		return;
	}
	if ( type == CONTENTS_LAVA )
	{
		if ( !( flags & ( FL_IMMUNE_LAVA | FL_GODMODE ) ) && v.dmgtime < sv.time )
			v.dmgtime = (float)( sv.time + ( v.radsuit_finished < sv.time ? 0.2 : 1.0 ) );
	}
	else if ( type == CONTENTS_SLIME )
	{
		if ( !( flags & ( FL_IMMUNE_SLIME | FL_GODMODE ) ) && v.dmgtime < sv.time && v.radsuit_finished < sv.time )
			v.dmgtime = (float)( sv.time + 1 );
	}
	if ( !( flags & FL_INWATER ) )
	{
		if ( type == CONTENTS_WATER )
			WaterSound( ent, wade[RandomLong( 0, 3 )], 4 );
		v.flags |= FL_INWATER;
		v.dmgtime = 0;
	}
	if ( !( flags & FL_WATERJUMP ) )
		AddScaled( v.velocity, (float)( level * -0.8 * sv.frametime ), v.velocity, v.velocity );
}

//-----------------------------------------------------------------------------
// Free movement
//-----------------------------------------------------------------------------

// SV_FlyMove
static int FlyMove( edict_t *ent, float time )
{
	float planes[5][3], primal[3], original[3], clipped[3], end[3], left = time;
	int count = 0, blocked = 0, i, k;
	const bool clips = Clips( ent );
	Copy( ent->v.velocity, original );
	Copy( ent->v.velocity, primal );
	for ( int bump = 0; bump < 4 && !IsZero( ent->v.velocity ); bump++ )
	{
		AddScaled( ent->v.origin, left, ent->v.velocity, end );
		GmMoveTrace trace = Move( ent->v.origin, ent->v.mins, ent->v.maxs, end, 0, ent, clips );
		if ( trace.allsolid )
		{
			Clear( ent->v.velocity );
			return 4;
		}
		if ( trace.fraction > 0 )
		{
			Copy( trace.endpos, ent->v.origin );
			Copy( ent->v.velocity, original );
			count = 0;
		}
		if ( trace.fraction == 1 )
			break;
		if ( !trace.ent )
			break;
		if ( trace.normal[2] > 0.7 )
		{
			blocked |= 1;
			if ( trace.ent->v.solid == SOLID_BSP || trace.ent->v.solid == SOLID_SLIDEBOX || trace.ent->v.movetype == MOVETYPE_PUSHSTEP
				|| ( ent->v.flags & FL_CLIENT ) )
			{
				ent->v.flags |= FL_ONGROUND;
				ent->v.groundentity = trace.ent;
			}
		}
		if ( !trace.normal[2] )
			blocked |= 2;
		Impact( ent, trace.ent, trace );
		if ( ent->free )
			break;
		left -= left * trace.fraction;
		if ( count >= 5 )
		{
			Clear( ent->v.velocity );
			break;
		}
		Copy( trace.normal, planes[count++] );

		if ( ent->v.movetype == MOVETYPE_WALK && ( !( ent->v.flags & FL_ONGROUND ) || ent->v.friction != 1 ) )
		{
			for ( i = 0; i < count; i++ )
			{
				ClipVelocity( original, planes[i], clipped,
					planes[i][2] > 0.7 ? 1 : ( 1 - ent->v.friction ) * CvarFloat( "sv_bounce" ) + 1 );
				Copy( clipped, original );
			}
			Copy( clipped, ent->v.velocity );
			Copy( clipped, original );
		}
		else
		{
			for ( i = 0; i < count; i++ )
			{
				ClipVelocity( original, planes[i], clipped, 1 );
				for ( k = 0; k < count && ( k == i || Dot( clipped, planes[k] ) >= 0 ); k++ )
					;
				if ( k == count )
					break;
			}
			if ( i != count )
				Copy( clipped, ent->v.velocity );
			else
			{
				if ( count != 2 )
					return blocked;
				float along[3] = { planes[0][1] * planes[1][2] - planes[0][2] * planes[1][1],
					planes[0][2] * planes[1][0] - planes[0][0] * planes[1][2], planes[0][0] * planes[1][1] - planes[0][1] * planes[1][0] };
				Scaled( along, Dot( along, ent->v.velocity ), ent->v.velocity );
			}
			if ( Dot( ent->v.velocity, primal ) <= 0 )
			{
				Clear( ent->v.velocity );
				return blocked;
			}
		}
	}
	return blocked;
}

static void AddBaseVelocity( edict_t *ent ) { Add( ent->v.velocity, ent->v.basevelocity, ent->v.velocity ); }
static void TakeBaseVelocity( edict_t *ent ) { Sub( ent->v.velocity, ent->v.basevelocity, ent->v.velocity ); }

// SV_Physics_Toss
static void PhysicsToss( edict_t *ent )
{
	const float ft = (float)sv.frametime;
	float move[3];
	CheckWater( ent );
	if ( !RunThink( ent, sv.time, sv.frametime ) )
		return;
	if ( ent->v.velocity[2] > 0 || !ent->v.groundentity || ( ent->v.groundentity->v.flags & ( FL_MONSTER | FL_CLIENT ) ) )
		ent->v.flags &= ~FL_ONGROUND;
	if ( ( ent->v.flags & FL_ONGROUND ) && IsZero( ent->v.velocity ) )
	{
		Clear( ent->v.avelocity );
		if ( IsZero( ent->v.basevelocity ) )
			return;
	}
	CheckVelocity( ent );
	const int type = ent->v.movetype;
	if ( type != MOVETYPE_FLY && type != MOVETYPE_BOUNCEMISSILE && type != MOVETYPE_FLYMISSILE )
		AddGravity( ent, ft );
	AddScaled( ent->v.angles, ft, ent->v.avelocity, ent->v.angles );
	AddBaseVelocity( ent );
	CheckVelocity( ent );
	Scaled( ent->v.velocity, ft, move );
	TakeBaseVelocity( ent );
	GmMoveTrace trace = PushEntity( ent, move );
	CheckVelocity( ent );
	if ( trace.allsolid )
	{
		Clear( ent->v.velocity );
		Clear( ent->v.avelocity );
		return;
	}
	if ( trace.fraction == 1 )
	{
		CheckWaterTransition( ent );
		return;
	}
	if ( ent->free )
		return;
	float backoff = ent->v.movetype == MOVETYPE_BOUNCE ? 2 - ent->v.friction : ent->v.movetype == MOVETYPE_BOUNCEMISSILE ? 2.0f : 1.0f;
	ClipVelocity( ent->v.velocity, trace.normal, ent->v.velocity, backoff );
	if ( trace.normal[2] > 0.7 )
	{
		Add( ent->v.velocity, ent->v.basevelocity, move );
		float speed = Dot( move, move );
		if ( move[2] < Gravity() * ft )
		{
			ent->v.flags |= FL_ONGROUND;			// going up too slowly to leave the ground
			ent->v.groundentity = trace.ent;
			ent->v.velocity[2] = 0;
		}
		if ( speed < 900 || ( ent->v.movetype != MOVETYPE_BOUNCE && ent->v.movetype != MOVETYPE_BOUNCEMISSILE ) )
		{
			ent->v.flags |= FL_ONGROUND;
			ent->v.groundentity = trace.ent;
			Clear( ent->v.velocity );
			Clear( ent->v.avelocity );
		}
		else
		{
			float left = (float)( ( 1.0 - trace.fraction ) * ft * 0.9 );
			for ( int i = 0; i < 3; i++ )
				move[i] = ent->v.velocity[i] * left + ent->v.basevelocity[i] * left;
			PushEntity( ent, move );
			if ( ent->free )
				return;
		}
	}
	CheckWaterTransition( ent );
}

// SV_Physics_Step: monsters and boxes
static void PhysicsStep( edict_t *ent )
{
	const float ft = (float)sv.frametime;
	entvars_t &v = ent->v;
	WaterMove( ent );
	CheckVelocity( ent );
	const bool wasonground = ( v.flags & FL_ONGROUND ) != 0;
	const bool inwater = CheckWater( ent );
	if ( ( v.flags & FL_FLOAT ) && v.waterlevel > 0 )
	{
		float lift = Submerged( ent ) * v.skin * ft;
		AddGravity( ent, ft );
		v.velocity[2] += lift;
	}
	if ( !wasonground && !( v.flags & FL_FLY ) && !( ( v.flags & FL_SWIM ) && v.waterlevel > 0 ) && !inwater )
		AddGravity( ent, ft );

	if ( !IsZero( v.velocity ) || !IsZero( v.basevelocity ) )
	{
		v.flags &= ~FL_ONGROUND;
		if ( wasonground && ( v.health > 0 || CheckBottom( ent ) ) )
		{
			float speed = (float)sqrt( v.velocity[0] * v.velocity[0] + v.velocity[1] * v.velocity[1] );
			if ( speed )
			{
				float friction = CvarFloat( "sv_friction" ) * v.friction, stop = CvarFloat( "sv_stopspeed" );
				v.friction = 1;
				float control = speed < stop ? stop : speed;
				float slower = speed - ft * control * friction;
				if ( slower < 0 )
					slower = 0;
				slower /= speed;
				v.velocity[0] *= slower;
				v.velocity[1] *= slower;
			}
		}
		AddBaseVelocity( ent );
		CheckVelocity( ent );
		FlyMove( ent, ft );
		CheckVelocity( ent );
		TakeBaseVelocity( ent );
		CheckVelocity( ent );
		float mins[3], maxs[3], p[3];
		Add( v.origin, v.mins, mins );
		Add( v.origin, v.maxs, maxs );
		p[2] = mins[2] - 1;
		for ( int x = 0; x <= 1; x++ )
		{
			for ( int y = 0; y <= 1; y++ )
			{
				p[0] = x ? maxs[0] : mins[0];
				p[1] = y ? maxs[1] : mins[1];
				g_groupmask = v.groupinfo;
				if ( PointContents( p ) == CONTENTS_SOLID )
				{
					v.flags |= FL_ONGROUND;
					break;
				}
			}
		}
		LinkEdict( ent, true );
	}
	else if ( g_globals.force_retouch != 0 )
	{
		GmMoveTrace trace = Move( v.origin, v.mins, v.maxs, v.origin, 0, ent, Clips( ent ) );
		if ( ( trace.fraction < 1 || trace.startsolid ) && trace.ent )
			Impact( ent, trace.ent, trace );
	}
	if ( !RunThink( ent, sv.time, sv.frametime ) )
		return;
	CheckWaterTransition( ent );
}

static void PhysicsFollow( edict_t *ent )
{
	if ( !RunThink( ent, sv.time, sv.frametime ) )
		return;
	if ( !ent->v.aiment )
	{
		Print( "%s movetype FOLLOW with NULL aiment\n", Str( ent->v.classname ) );
		ent->v.movetype = MOVETYPE_NONE;
		return;
	}
	Add( ent->v.aiment->v.origin, ent->v.v_angle, ent->v.origin );
	Copy( ent->v.aiment->v.angles, ent->v.angles );
	LinkEdict( ent, true );
}

static void PhysicsNoclip( edict_t *ent )
{
	if ( !RunThink( ent, sv.time, sv.frametime ) )
		return;
	AddScaled( ent->v.angles, (float)sv.frametime, ent->v.avelocity, ent->v.angles );
	AddScaled( ent->v.origin, (float)sv.frametime, ent->v.velocity, ent->v.origin );
	LinkEdict( ent, false );
}

// Standing on a conveyor belt, and leaving it with its speed
void CheckMovingGround( edict_t *ent, float frametime )
{
	entvars_t &v = ent->v;
	if ( ( v.flags & FL_ONGROUND ) && v.groundentity && ( v.groundentity->v.flags & FL_CONVEYOR ) )
	{
		const entvars_t &ground = v.groundentity->v;
		if ( v.flags & FL_BASEVELOCITY )
			AddScaled( v.basevelocity, ground.speed, ground.movedir, v.basevelocity );
		else
			Scaled( ground.movedir, ground.speed, v.basevelocity );
		v.flags |= FL_BASEVELOCITY;
	}
	if ( !( v.flags & FL_BASEVELOCITY ) )
	{
		AddScaled( v.velocity, 1.0f + frametime * 0.5f, v.basevelocity, v.velocity );
		Clear( v.basevelocity );
	}
	v.flags &= ~FL_BASEVELOCITY;
}

// SV_Physics
void Physics()
{
	g_globals.time = (float)sv.time;
	sv.dll.pfnStartFrame();
	for ( int i = 0; i < sv.count; i++ )
	{
		edict_t *ent = &g_edicts[i];
		if ( ent->free )
			continue;
		if ( g_globals.force_retouch != 0 )
			LinkEdict( ent, true );
		if ( i == 1 )
			continue;								// the player moves by commands
		CheckMovingGround( ent, (float)sv.frametime );
		switch ( ent->v.movetype )
		{
		case MOVETYPE_PUSH: PhysicsPusher( ent ); break;
		case MOVETYPE_NONE: RunThink( ent, sv.time, sv.frametime ); break;
		case MOVETYPE_FOLLOW: PhysicsFollow( ent ); break;
		case MOVETYPE_NOCLIP: PhysicsNoclip( ent ); break;
		case MOVETYPE_STEP:
		case MOVETYPE_PUSHSTEP: PhysicsStep( ent ); break;
		case MOVETYPE_TOSS:
		case MOVETYPE_BOUNCE:
		case MOVETYPE_BOUNCEMISSILE:
		case MOVETYPE_FLY:
		case MOVETYPE_FLYMISSILE: PhysicsToss( ent ); break;
		default: Print( "SV_Physics: %s bad movetype %d\n", Str( ent->v.classname ), ent->v.movetype );
		}
		if ( ent->v.flags & FL_KILLME )
			FreeEdict( ent );
	}
	if ( g_globals.force_retouch != 0 )
		g_globals.force_retouch -= 1;
}

//-----------------------------------------------------------------------------
// Walking monsters (sv_move.c)
//-----------------------------------------------------------------------------
bool CheckBottom( edict_t *ent )
{
	float mins[3], maxs[3], start[3], stop[3];
	int x, y;
	Add( ent->v.origin, ent->v.mins, mins );
	Add( ent->v.origin, ent->v.maxs, maxs );
	start[2] = mins[2] - 1;
	bool all = true;
	for ( x = 0; x <= 1 && all; x++ )
	{
		for ( y = 0; y <= 1 && all; y++ )
		{
			start[0] = x ? maxs[0] : mins[0];
			start[1] = y ? maxs[1] : mins[1];
			g_groupmask = ent->v.groupinfo;
			all = PointContents( start ) == CONTENTS_SOLID;
		}
	}
	if ( all )
		return true;

	const float step = CvarFloat( "sv_stepsize" );
	const bool clips = Clips( ent );
	start[2] = mins[2] + step;
	start[0] = stop[0] = ( mins[0] + maxs[0] ) * 0.5f;
	start[1] = stop[1] = ( mins[1] + maxs[1] ) * 0.5f;
	stop[2] = start[2] - 2 * step;
	GmMoveTrace trace = Move( start, g_origin, g_origin, stop, 1, ent, clips );
	if ( trace.fraction == 1 )
		return false;
	const float mid = trace.endpos[2];
	for ( x = 0; x <= 1; x++ )
	{
		for ( y = 0; y <= 1; y++ )
		{
			start[0] = stop[0] = x ? maxs[0] : mins[0];
			start[1] = stop[1] = y ? maxs[1] : mins[1];
			trace = Move( start, g_origin, g_origin, stop, 1, ent, clips );
			if ( trace.fraction == 1 || mid - trace.endpos[2] > step )
				return false;
		}
	}
	return true;
}

// SV_movestep (100881A0) and SV_movetest (10087F30, only the world counts)
static bool MoveStep( edict_t *ent, const float *move, bool relink, bool worldonly = false )
{
	entvars_t &v = ent->v;
	float old[3], target[3], end[3];
	const bool clips = Clips( ent );
	Copy( v.origin, old );
	Add( v.origin, move, target );

	if ( !worldonly && ( v.flags & ( FL_SWIM | FL_FLY ) ) )
	{
		for ( int i = 0; i < 2; i++ )
		{
			Add( v.origin, move, target );
			edict_t *enemy = v.enemy;
			if ( !i && enemy )
			{
				float dz = v.origin[2] - enemy->v.origin[2];
				if ( dz > 40 )
					target[2] -= 8;
				if ( dz < 30 )
					target[2] += 8;
			}
			GmMoveTrace trace = Move( v.origin, v.mins, v.maxs, target, 0, ent, clips );
			if ( trace.fraction == 1 )
			{
				g_groupmask = v.groupinfo;
				if ( ( v.flags & FL_SWIM ) && PointContents( trace.endpos ) == CONTENTS_EMPTY )
					return false;					// it would leave the water
				Copy( trace.endpos, v.origin );
				if ( relink )
					LinkEdict( ent, true );
				return true;
			}
			if ( !enemy )
				break;
		}
		return false;
	}

	const float step = CvarFloat( "sv_stepsize" );
	target[2] += step;
	Copy( target, end );
	end[2] -= step * 2;
	GmMoveTrace trace = worldonly ? MoveNoEnts( target, v.mins, v.maxs, end, 0, ent ) : Move( target, v.mins, v.maxs, end, 0, ent, clips );
	if ( trace.allsolid )
		return false;
	if ( trace.startsolid )
	{
		target[2] -= step;
		trace = worldonly ? MoveNoEnts( target, v.mins, v.maxs, end, 0, ent ) : Move( target, v.mins, v.maxs, end, 0, ent, clips );
		if ( trace.allsolid || trace.startsolid )
			return false;
	}
	if ( trace.fraction == 1 )
	{
		if ( !( v.flags & FL_PARTIALGROUND ) )
			return false;							// walked off an edge
		Add( v.origin, move, v.origin );
		if ( relink )
			LinkEdict( ent, true );
		v.flags &= ~FL_ONGROUND;
		return true;
	}
	Copy( trace.endpos, v.origin );
	if ( !CheckBottom( ent ) )
	{
		if ( v.flags & FL_PARTIALGROUND )
		{
			if ( relink )
				LinkEdict( ent, true );
			return true;
		}
		Copy( old, v.origin );
		return false;
	}
	v.flags &= ~FL_PARTIALGROUND;
	v.groundentity = trace.ent;
	if ( relink )
		LinkEdict( ent, true );
	return true;
}

int WalkMove( edict_t *ent, float yaw, float dist, int mode )
{
	if ( !( ent->v.flags & ( FL_FLY | FL_SWIM | FL_ONGROUND ) ) )
		return 0;
	const double angle = yaw * 3.14159265358979323846 * 2 / 360;
	float move[3] = { (float)( cos( (double)(float)angle ) * dist ), (float)( sin( (double)(float)angle ) * dist ), 0 };
	return mode == WALKMOVE_WORLDONLY ? MoveStep( ent, move, true, true ) : MoveStep( ent, move, mode != WALKMOVE_CHECKONLY );
}

// SV_StepDirection
static bool StepDirection( edict_t *ent, float yaw, float dist )
{
	const float angle = (float)( yaw * 3.14159265358979323846 * 2 / 360 );
	float move[3] = { (float)( cos( (double)angle ) * dist ), (float)( sin( (double)angle ) * dist ), 0 };
	if ( MoveStep( ent, move, false ) )
	{
		LinkEdict( ent, true );
		return true;
	}
	LinkEdict( ent, true );
	return false;
}

// SV_NewChaseDir (10088A40)
static void NewChaseDir( edict_t *ent, const float *goal, float dist )
{
	const float none = -1;
	float d1, d2, tdir;
	const float olddir = AngleMod( (float)( (int)( ent->v.ideal_yaw / 45.0 ) * 45 ) );
	const float turnaround = AngleMod( olddir - 180 );
	const float dx = goal[0] - ent->v.origin[0], dy = goal[1] - ent->v.origin[1];
	d1 = dx > 10 ? 0 : dx < -10 ? 180 : none;
	d2 = dy < -10 ? 270 : dy > 10 ? 90 : none;
	if ( d1 != none && d2 != none )
	{
		tdir = d1 == 0 ? ( d2 == 90 ? 45.0f : 315.0f ) : ( d2 == 90 ? 135.0f : 215.0f );
		if ( tdir != turnaround && StepDirection( ent, tdir, dist ) )
			return;
	}
	if ( RandomLong( 0, 1 ) || abs( (int)dy ) > abs( (int)dx ) )
	{
		tdir = d1;
		d1 = d2;
		d2 = tdir;
	}
	if ( d1 != none && d1 != turnaround && StepDirection( ent, d1, dist ) )
		return;
	if ( d2 != none && d2 != turnaround && StepDirection( ent, d2, dist ) )
		return;
	if ( olddir != none && StepDirection( ent, olddir, dist ) )
		return;
	if ( RandomLong( 0, 1 ) )
	{
		for ( tdir = 0; tdir <= 315; tdir += 45 )
		{
			if ( tdir != turnaround && StepDirection( ent, tdir, dist ) )
				return;
		}
	}
	else
	{
		for ( tdir = 315; tdir >= 0; tdir -= 45 )
		{
			if ( tdir != turnaround && StepDirection( ent, tdir, dist ) )
				return;
		}
	}
	if ( turnaround != none && StepDirection( ent, turnaround, dist ) )
		return;
	ent->v.ideal_yaw = olddir;						// can't move
	if ( !CheckBottom( ent ) )
		ent->v.flags |= FL_PARTIALGROUND;
}

// SV_MoveToOrigin (10088D50)
void MoveToOrigin( edict_t *ent, const float *goal, float dist, int type )
{
	float target[3];
	Copy( goal, target );
	if ( !( ent->v.flags & ( FL_FLY | FL_SWIM | FL_ONGROUND ) ) )
		return;
	if ( type == MOVE_NORMAL )
	{
		if ( !StepDirection( ent, ent->v.ideal_yaw, dist ) )
			NewChaseDir( ent, target, dist );
		return;
	}
	float move[3];
	Sub( target, ent->v.origin, move );
	if ( !( ent->v.flags & ( FL_FLY | FL_SWIM ) ) )
		move[2] = 0;
	Normalize( move );
	Scaled( move, dist, move );
	MoveStep( ent, move, false );
	LinkEdict( ent, true );
}

int DropToFloor( edict_t *ent )
{
	float end[3];
	Copy( ent->v.origin, end );
	end[2] -= 256;
	GmMoveTrace trace = Move( ent->v.origin, ent->v.mins, ent->v.maxs, end, 0, ent, Clips( ent ) );
	if ( trace.allsolid )
		return -1;
	if ( trace.fraction == 1 )
		return 0;
	Copy( trace.endpos, ent->v.origin );
	LinkEdict( ent, false );
	ent->v.flags |= FL_ONGROUND;
	ent->v.groundentity = trace.ent;
	return 1;
}

// SV_Trace_Toss (1008B9B0): where a thrown entity will land
GmMoveTrace TraceToss( edict_t *ent, edict_t *ignore )
{
	edict_t copy = *ent;
	const float ft = 0.05f;
	GmMoveTrace trace;
	for ( int i = 0; ; i++ )
	{
		float move[3], end[3];
		CheckVelocity( &copy );
		AddGravity( &copy, ft );
		AddScaled( copy.v.angles, ft, copy.v.avelocity, copy.v.angles );
		Scaled( copy.v.velocity, ft, move );
		Add( copy.v.origin, move, end );
		trace = Move( copy.v.origin, copy.v.mins, copy.v.maxs, end, 0, &copy, Clips( ent ) );
		Copy( trace.endpos, copy.v.origin );
		if ( ( trace.ent && trace.ent != ignore ) || i > 10000 )
			return trace;
	}
}
