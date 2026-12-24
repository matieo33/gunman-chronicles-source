// See shared/gunman/gm_link.h
#include "gm_internal.h"
#include "gunman/gm_link.h"

static bool s_flash[GM_MAX_EDICTS];

void RememberFlash( int index ) { s_flash[index] = true; }

static bool LinkRunning() { return sv.running && sv.joined; }

static void LinkTrace( const float *start, const float *end, int hull, int flags, int ignore, GmLinkTrace &out )
{
	static const float sizes[4][2][3] = { { { -16, -16, -36 }, { 16, 16, 36 } }, { { -16, -16, -18 }, { 16, 16, 18 } },
		{ { 0, 0, 0 }, { 0, 0, 0 } }, { { -32, -32, -32 }, { 32, 32, 32 } } };
	memset( &out, 0, sizeof( out ) );
	out.fraction = 1;
	out.entity = -1;
	Copy( end, out.endpos );
	if ( !sv.running )
		return;
	GmMath math;
	edict_t *const old = g_globals.trace_ent;					// the DLL's code reads it after its own traces
	const float *mins = sizes[hull & 3][0], *maxs = sizes[hull & 3][1];
	GmMoveTrace t;
	const int simple = g_globals.trace_flags;
	g_globals.trace_flags = flags & GM_TRACE_STUDIO_BOX ? 1 : 0;	// the client's own traces (10058279) don't know the server's flag
	if ( flags & GM_TRACE_WORLD_ONLY )
		ClipMoveToEntity( g_edicts, start, mins, maxs, end, t );
	else
		t = Move( start, mins, maxs, end, flags & GM_TRACE_NO_STUDIO ? 1 : 0, ignore > 0 && ignore < sv.count ? &g_edicts[ignore] : NULL,
			false, ( flags & GM_TRACE_NO_GLASS ) != 0 );
	g_globals.trace_ent = old;
	g_globals.trace_flags = simple;
	out.allsolid = t.allsolid != 0;
	out.startsolid = t.startsolid != 0;
	out.inopen = t.inopen != 0;
	out.inwater = t.inwater != 0;
	out.fraction = t.fraction;
	out.dist = t.dist;
	out.hitgroup = t.hitgroup;
	Copy( t.endpos, out.endpos );
	Copy( t.normal, out.normal );
	if ( t.fraction < 1 || t.startsolid )
		out.entity = flags & GM_TRACE_WORLD_ONLY ? 0 : IndexOf( t.ent );
}

static int LinkContents( const float *p )
{
	GmMath math;
	return sv.running ? PointContents( p ) : CONTENTS_EMPTY;
}

static const char *LinkTexture( int entity, const float *start, const float *end )
{
	GmMath math;
	if ( !sv.running || entity < 0 || entity >= sv.count || g_edicts[entity].free )
		return NULL;
	return TraceTexture( entity ? &g_edicts[entity] : NULL, start, end );
}

static bool LinkInSight( const float *eye, const float *mins, const float *maxs )
{
	GmMath math;
	return sv.running && BoxInSight( eye, mins, maxs );
}

static int LinkCount() { return sv.running ? sv.count : 0; }

static bool LinkEntity( int index, GmLinkEntity &out )
{
	if ( !sv.running || index < 0 || index >= sv.count || g_edicts[index].free )
		return false;
	const entvars_t &v = g_edicts[index].v;
	const char *model = Str( v.model );
	memset( &out, 0, sizeof( out ) );
	out.kind = index ? GM_ModelKind( v.modelindex ) : GM_MODEL_BRUSH;
	out.model = v.modelindex;
	out.submodel = model[0] == '*' ? atoi( model + 1 ) : 0;
	out.beam = ( v.flags & FL_CUSTOMENTITY ) != 0;
	Copy( v.origin, out.origin );
	Copy( v.angles, out.angles );
	Copy( v.velocity, out.velocity );
	Copy( v.mins, out.mins );
	Copy( v.maxs, out.maxs );
	out.rendermode = v.rendermode;
	out.renderamt = (int)v.renderamt;
	out.renderfx = v.renderfx;
	for ( int i = 0; i < 3; i++ )
		out.color[i] = (int)v.rendercolor[i] & 255;
	out.solid = v.solid;
	out.movetype = v.movetype;
	out.effects = v.effects;
	out.takedamage = (int)v.takedamage;
	out.playerclass = v.playerclass;
	out.flags = v.flags;
	out.sequence = v.sequence;
	out.skin = v.skin;
	out.body = v.body;
	out.aiment = IndexOf( v.aiment );
	out.owner = IndexOf( v.owner );
	out.frame = v.frame;
	out.scale = v.scale;
	out.framerate = v.framerate;
	out.animtime = v.animtime;
	return true;
}

static bool LinkTakeFlash( int index )
{
	if ( !sv.running || index < 1 || index >= sv.count )
		return false;
	const bool flash = s_flash[index];
	s_flash[index] = false;
	return flash && !g_edicts[index].free;
}

static GmSandboxMode s_sandboxMode;
void GM_SetSandboxMode( GmSandboxMode mode ) { s_sandboxMode = mode; }
static int LinkSandbox() { return s_sandboxMode; }

static int LinkModelKind( int model ) { return GM_ModelKind( model ); }

static const GmLink s_link = { GM_LINK_VERSION, LinkRunning, LinkTrace, LinkContents, LinkTexture, LinkInSight, LinkCount, LinkEntity, LinkTakeFlash,
	GM_ModelName, LinkModelKind, CvarFloat, LinkSandbox };

extern "C" __declspec( dllexport ) const GmLink *GM_GetLink( void ) { return &s_link; }
