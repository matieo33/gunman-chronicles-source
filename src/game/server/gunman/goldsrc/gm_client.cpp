// The player: joining, and SV_RunCmd (1008D430), which runs his thinking and movement for each command.
#include "gm_internal.h"
#include "gunman/gm_pmhost.h"

static double s_timebase;
static edict_t *s_groundTexture[600];			// entity numbers of the movement code -> edicts

static void PlayerSound( int channel, const char *sample, float volume, float attenuation, int pitch )
{
	GmSound s;
	memset( &s, 0, sizeof( s ) );
	s.entity = 1;
	s.channel = channel;
	s.sample = sample;
	Copy( g_edicts[1].v.origin, s.origin );
	s.volume = volume;
	s.attenuation = attenuation;
	s.pitch = pitch;
	sv.host->PlaySound( s );
}
static const char *PlayerTexture( int entity, const float start[3], const float end[3] )
{
	return TraceTexture( entity > 0 && entity < 600 ? s_groundTexture[entity] : NULL, start, end );
}
static int PlayerRandom( int low, int high ) { return RandomLong( low, high ); }

void GM_PlayerJoin( const char *name, float viewangles[3] )
{
	GmMath math;
	edict_t *ent = &g_edicts[1];
	if ( !sv.running )
		return;
	const bool restored = ent->pvPrivateData != NULL;
	char reject[128] = "";
	InfoSet( g_userinfo, "name", name && *name ? name : "Player" );
	sv.dll.pfnClientConnect( ent, name, "loopback", reject );
	if ( !restored )
	{
		memset( &ent->v, 0, sizeof( ent->v ) );
		ent->v.pContainingEntity = ent;
		ent->v.colormap = 1;
		ent->v.netname = AllocString( name && *name ? name : "Player" );
		g_globals.time = (float)sv.time;
	}
	sv.dll.pfnClientUserInfoChanged( ent, g_userinfo );
	if ( !restored )
		sv.dll.pfnClientPutInServer( ent );
	sv.joined = true;
	Copy( restored ? ent->v.v_angle : ent->v.angles, viewangles );
	viewangles[2] = 0;
	ent->v.fixangle = 0;
	FlushCommands();
}

bool GM_PlayerJoined() { return sv.running && sv.joined; }

void GM_PlayerConsole( const char *line )
{
	GmMath math;
	if ( GM_PlayerJoined() )
		RunConsoleLine( line );
}

bool GM_GetEntityInfo( int index, GmEntityInfo &out )
{
	const edict_t *ent = GM_Entity( index );
	if ( !ent || ent->free )
		return false;
	const entvars_t &v = ent->v;
	const char *model = GM_ModelName( v.modelindex );
	out.submodel = model[0] == '*' ? atoi( model + 1 ) : 0;
	out.kind = GM_ModelKind( v.modelindex );
	out.model = v.modelindex;
	out.beam = ( v.flags & FL_CUSTOMENTITY ) != 0;
	Copy( v.origin, out.origin );
	Copy( v.angles, out.angles );
	// A bandit's guns get angles that were never set (CBanditGrunt::Killed). hw.dll sends 16 bits of an angle (1001D2E0), and of a
	// huge number they are 0. Source refuses such an angle, and with it the place: the picture of the gun stayed in the air.
	for ( int i = 0; i < 3; i++ )
		if ( !( fabs( out.angles[i] ) < 360000 ) )
			out.angles[i] = ( (int)(__int64)( out.angles[i] * 65536.0 ) / 360 & 0xFFFF ) * ( 360.0f / 65536 );
	out.rendermode = v.rendermode;
	out.renderamt = (int)v.renderamt;
	out.renderfx = v.renderfx;
	for ( int i = 0; i < 3; i++ )
		out.color[i] = (int)v.rendercolor[i];
	out.pusher = v.movetype == MOVETYPE_PUSH;
	out.prompt = v.movetype == MOVETYPE_NONE || ( v.movetype >= MOVETYPE_WALK && v.movetype <= MOVETYPE_FLY );
	// What lies on a door or a lift moves with it, and the original draws both with the same delay (10007EB0). Ours has none.
	if ( ( v.movetype == MOVETYPE_TOSS || v.movetype == MOVETYPE_BOUNCE ) && ( v.flags & FL_ONGROUND ) && v.groundentity
		&& v.groundentity->v.movetype == MOVETYPE_PUSH )
		out.prompt = true;
	out.jumped = ( v.effects & EF_NOINTERP ) != 0;
	out.nodraw = ( v.effects & EF_NODRAW ) != 0;
	out.lightFromAbove = ( v.effects & EF_INVLIGHT ) != 0;
	// AddToFullPack in dlls/client.cpp asks the client with EFLAG_SLERP to show this one gliding too
	out.carried = v.animtime != 0 && v.velocity[0] == 0 && v.velocity[1] == 0 && v.velocity[2] == 0;
	out.step = v.movetype == MOVETYPE_STEP || out.carried;
	out.blocksGlow = v.solid == SOLID_BSP && v.rendermode == 0;
	out.dead = index != 1 && ( v.deadflag == DEAD_DYING || v.deadflag == DEAD_DEAD );
	out.solid = v.solid == SOLID_BSP;
	out.sequence = v.sequence;
	out.body = v.body;
	out.skin = v.skin;
	for ( int i = 0; i < 4; i++ )
		out.controller[i] = v.controller[i];
	for ( int i = 0; i < 2; i++ )
		out.blending[i] = v.blending[i];
	out.frame = v.frame;
	out.framerate = v.framerate;
	out.scale = v.scale;
	Copy( v.mins, out.mins );
	Copy( v.maxs, out.maxs );
	out.animtime = v.animtime;
	out.age = (float)( sv.time - v.animtime );
	out.follow = v.movetype == MOVETYPE_FOLLOW && v.aiment ? IndexOf( v.aiment ) : 0;
	return true;
}

void GM_DescribeEntity( int index, char *out, int size )
{
	const edict_t *ent = GM_Entity( index );
	out[0] = out[size - 1] = 0;
	if ( ent && !ent->free )
		_snprintf( out, size - 1, "%s \"%s\" -> \"%s\"", Str( ent->v.classname ), Str( ent->v.targetname ), Str( ent->v.target ) );
}

void GM_GetPlayerInfo( GmPlayerInfo &out )
{
	const entvars_t &v = g_edicts[1].v;
	Copy( v.origin, out.origin );
	Copy( v.velocity, out.velocity );
	Copy( v.punchangle, out.punchangle );
	out.viewheight = v.view_ofs[2];
	out.health = v.health;
	out.ducked = ( v.flags & FL_DUCKING ) != 0;
	out.ground = v.flags & FL_ONGROUND ? IndexOf( v.groundentity ) : -1;
}

void GM_SetCheat( GmCheat cheat, bool on )
{
	entvars_t &v = g_edicts[1].v;
	if ( !GM_PlayerJoined() )
		return;
	if ( cheat == GM_CHEAT_NOCLIP )
		v.movetype = on ? MOVETYPE_NOCLIP : MOVETYPE_WALK;
	else
	{
		const int flag = cheat == GM_CHEAT_GOD ? FL_GODMODE : FL_NOTARGET;
		v.flags = on ? v.flags | flag : v.flags & ~flag;
	}
}

bool GM_GetCheat( GmCheat cheat )
{
	const entvars_t &v = g_edicts[1].v;
	if ( !GM_PlayerJoined() )
		return false;
	return cheat == GM_CHEAT_NOCLIP ? v.movetype == MOVETYPE_NOCLIP : ( v.flags & ( cheat == GM_CHEAT_GOD ? FL_GODMODE : FL_NOTARGET ) ) != 0;
}

void GM_MovePlayer( const float *origin )
{
	if ( !GM_PlayerJoined() )
		return;
	Copy( origin, g_edicts[1].v.origin );
	Clear( g_edicts[1].v.velocity );
	LinkEdict( &g_edicts[1], false );
}

int GM_FireTargets( const char *targetname )
{
	GmMath math;
	int fired = 0;
	g_globals.time = (float)GM_LevelTime();
	for ( int i = 2; i < GM_EntityCount(); i++ )
	{
		edict_t *e = GM_Entity( i );
		if ( e->free || !e->pvPrivateData || strcmp( GM_String( e->v.targetname ), targetname ) )
			continue;
		sv.dll.pfnUse( e, &g_edicts[1] );
		fired++;
	}
	return fired;
}

void GM_PlayerKill()
{
	GmMath math;
	if ( GM_PlayerJoined() && g_edicts[1].v.health > 0 )
		sv.dll.pfnClientKill( &g_edicts[1] );
}

GmPlayerView GM_TakePlayerView()
{
	GmPlayerView view;
	entvars_t &v = g_edicts[1].v;
	memset( &view, 0, sizeof( view ) );
	view.viewentity = sv.viewentity;
	if ( v.fixangle )
	{
		view.fixangle = v.fixangle;
		if ( v.fixangle == 2 )
		{
			view.angles[1] = v.avelocity[1];
			v.avelocity[1] = 0;
		}
		else
			Copy( v.angles, view.angles );
		v.fixangle = 0;
	}
	return view;
}

static void RunCommand( const GmCommand &cmd )
{
	if ( cmd.msec > 50 )							// long frames in two halves
	{
		GmCommand half = cmd;
		half.msec = cmd.msec / 2;
		RunCommand( half );
		half.impulse = 0;
		RunCommand( half );
		return;
	}
	edict_t *ent = &g_edicts[1];
	entvars_t &v = ent->v;
	usercmd_t user;
	memset( &user, 0, sizeof( user ) );
	user.msec = (byte)cmd.msec;
	Copy( cmd.viewangles, user.viewangles );
	user.forwardmove = cmd.forwardmove;
	user.sidemove = cmd.sidemove;
	user.upmove = cmd.upmove;
	user.buttons = (unsigned short)cmd.buttons;
	user.impulse = (byte)cmd.impulse;

	sv.dll.pfnCmdStart( ent, &user, 0 );
	const float frametime = (float)( cmd.msec * 0.001 );
	s_timebase += frametime;
	g_globals.frametime = frametime;
	if ( cmd.impulse )
		v.impulse = cmd.impulse;
	Clear( v.clbasevelocity );
	v.button = cmd.buttons;
	CheckMovingGround( ent, frametime );
	if ( !v.fixangle )
		Copy( cmd.viewangles, v.v_angle );
	g_globals.time = (float)s_timebase;
	sv.dll.pfnPlayerPreThink( ent );
	RunThink( ent, s_timebase, frametime );
	if ( Length( v.basevelocity ) > 0 )
		Copy( v.basevelocity, v.clbasevelocity );

	static GmPlayer pm;
	memset( &pm, 0, sizeof( pm ) );
	pm.time = (float)( s_timebase * 1000 );
	Copy( v.v_angle, pm.viewangles );
	pm.forwardmove = cmd.forwardmove;
	pm.sidemove = cmd.sidemove;
	pm.upmove = cmd.upmove;
	pm.msec = cmd.msec;
	pm.buttons = cmd.buttons;
	pm.dead = v.health <= 0;
	pm.deadflag = v.deadflag;
	pm.maxspeed = v.maxspeed;
	pm.physinfo = g_physinfo;
	Copy( v.origin, pm.origin );
	Copy( v.velocity, pm.velocity );
	Copy( v.basevelocity, pm.basevelocity );
	Copy( v.movedir, pm.movedir );
	Copy( v.punchangle, pm.punchangle );
	pm.viewheight = v.view_ofs[2];
	pm.ducktime = (float)v.flDuckTime;
	pm.fallvelocity = v.flFallVelocity;
	pm.swimtime = (float)v.flSwimTime;
	pm.gravity = v.gravity;
	pm.friction = v.friction;
	pm.waterjumptime = v.teleport_time;
	pm.induck = v.bInDuck;
	pm.steptime = v.flTimeStepSound;
	pm.stepleft = v.iStepLeft;
	pm.flags = v.flags;
	pm.oldbuttons = v.oldbuttons;
	pm.movetype = v.movetype;
	pm.waterlevel = v.waterlevel;

	GmMoveVars vars;
	vars.gravity = CvarFloat( "sv_gravity" );
	vars.stopspeed = CvarFloat( "sv_stopspeed" );
	vars.maxspeed = CvarFloat( "sv_maxspeed" );
	vars.accelerate = CvarFloat( "sv_accelerate" );
	vars.airaccelerate = CvarFloat( "sv_airaccelerate" );
	vars.wateraccelerate = CvarFloat( "sv_wateraccelerate" );
	vars.friction = CvarFloat( "sv_friction" );
	vars.edgefriction = CvarFloat( "edgefriction" );
	vars.waterfriction = CvarFloat( "sv_waterfriction" );
	vars.bounce = CvarFloat( "sv_bounce" );
	vars.stepsize = CvarFloat( "sv_stepsize" );
	vars.maxvelocity = CvarFloat( "sv_maxvelocity" );
	vars.rollangle = CvarFloat( "sv_rollangle" );
	vars.rollspeed = CvarFloat( "sv_rollspeed" );

	static GmEntity ents[600], ladders[64];
	int ladderCount, count = GatherSolids( ent, ents, 600, ladders, 64, ladderCount );
	for ( int i = 0; i < count; i++ )
		s_groundTexture[i] = (edict_t *)ents[i].tag;
	const GmHost host = { PlayerSound, PlayerTexture, PlayerRandom, sv.host->LoadFile, sv.host->FreeFile, sv.host->Print, sv.host->Seconds };
	GM_SetMovementCode( (GmMoveInit)sv.dll.pfnPM_Init, (GmMoveRun)sv.dll.pfnPM_Move );
	GM_RunMovement( host, GM_Collision(), vars, ents, count, ladders, ladderCount, pm, true );

	v.deadflag = pm.deadflag;
	v.teleport_time = pm.waterjumptime;
	v.waterlevel = pm.waterlevel;
	v.watertype = pm.watertype;
	v.flags = pm.flags;
	v.friction = pm.friction;
	v.movetype = pm.movetype;
	v.iStepLeft = pm.stepleft;
	v.view_ofs[2] = pm.viewheight;
	Copy( pm.movedir, v.movedir );
	Copy( pm.punchangle, v.punchangle );
	if ( pm.ground >= 0 && pm.ground < count )
	{
		v.flags |= FL_ONGROUND;
		v.groundentity = (edict_t *)ents[pm.ground].tag;
	}
	else
		v.flags &= ~FL_ONGROUND;
	Copy( pm.origin, v.origin );
	Copy( pm.velocity, v.velocity );
	Copy( pm.basevelocity, v.basevelocity );
	if ( !v.fixangle )
	{
		Copy( pm.angles, v.v_angle );
		Copy( pm.angles, v.angles );
		v.angles[0] = -pm.angles[0] / 3;
	}
	v.bInDuck = pm.induck;
	v.flDuckTime = (int)pm.ducktime;
	v.flTimeStepSound = pm.steptime;
	v.flFallVelocity = pm.fallvelocity;
	v.flSwimTime = (int)pm.swimtime;
	v.oldbuttons = cmd.buttons;

	const float half = GM_HalfHeight( v.flags );
	const float mins[3] = { -16, -16, -half }, maxs[3] = { 16, 16, half };
	SetSize( ent, mins, maxs );
	if ( v.solid != SOLID_NOT )
	{
		LinkEdict( ent, true );
		float velocity[3];
		Copy( v.velocity, velocity );
		for ( int i = 0; i < pm.touches; i++ )
		{
			if ( pm.touch[i].ent < 0 || pm.touch[i].ent >= count )
				continue;
			GmMoveTrace trace;
			memset( &trace, 0, sizeof( trace ) );
			trace.ent = (edict_t *)ents[pm.touch[i].ent].tag;
			trace.fraction = pm.touch[i].fraction;
			Copy( pm.touch[i].endpos, trace.endpos );
			Copy( pm.touch[i].normal, trace.normal );
			trace.dist = pm.touch[i].dist;
			Copy( pm.touch[i].velocity, v.velocity );
			if ( !trace.ent->free )
				Impact( trace.ent, ent, trace );
		}
		Copy( velocity, v.velocity );
	}
	g_globals.time = (float)s_timebase;
	g_globals.frametime = frametime;
	sv.dll.pfnPlayerPostThink( ent );
	sv.dll.pfnCmdEnd( ent );
}

void GM_PlayerCommand( const GmCommand &cmd )
{
	GmMath math;
	if ( !GM_PlayerJoined() )
		return;
	// The command ends where the coming server frame ends
	s_timebase = sv.time;
	const edict_t *ent = &g_edicts[1];
	if ( ent->v.flags & FL_FROZEN )
	{
		// SV_ExecuteClientMessage (1008F478): no time passes for him. He hangs in the air when the floor goes, and so
		// leaves cinematic4 only after its last camera has let him go.
		GmCommand still;
		memset( &still, 0, sizeof( still ) );
		Copy( ent->v.v_angle, still.viewangles );
		RunCommand( still );
		return;
	}
	RunCommand( cmd );
}

bool GM_TakeDarkStart()
{
	const bool dark = CvarFloat( "v_dark" ) != 0;
	CvarSet( "v_dark", "0" );
	return dark;
}
