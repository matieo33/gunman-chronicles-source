// The map: traces, contents, the lists of linked entities, visibility. Comments name the original functions; numbers
// are addresses in the retail hw.dll.
#include "gm_internal.h"
#include "gunman/gm_pmhost.h"

const float g_origin[3] = { 0, 0, 0 };
int g_groupmask, g_groupop;

static CGmCollision s_map;
static const GmForeignWorld *s_foreign;				// the sandbox: the host has the walls
static bool s_foreignMonsters;						// for the trace that is being made
static int s_foreignIgnore;
void SetForeign( const GmForeignWorld *world ) { s_foreign = world; }
static std::vector<char> s_entities;
const CGmCollision &GM_Collision() { return s_map; }
const char *WorldEntities() { return &s_entities[0]; }

struct BspNode { int plane; short children[2], bounds[6]; unsigned short firstface, faces; };
struct BspLeaf { int contents, visofs; short bounds[6]; unsigned short firstmark, marks; unsigned char ambient[4]; };
struct BspFace { short plane, side; int firstedge; short edges, texinfo; unsigned char styles[4]; int light; };
struct BspTexinfo { float vecs[2][4]; int miptex, flags; };
struct BspModel { float mins[3], maxs[3], origin[3]; int head[4], visleafs, firstface, faces; };

static const GmPlane *s_planes;
static const BspNode *s_nodes;
static const BspLeaf *s_leaves;
static const BspFace *s_faces;
static const BspTexinfo *s_texinfo;
static const BspModel *s_models;
static const unsigned char *s_vis;
static const char *s_textures;
static int s_nodeCount, s_leafCount, s_faceCount, s_texinfoCount, s_modelCount, s_visSize, s_texturesSize;
static std::vector<int> s_nodeParent, s_leafParent, s_nodeMark, s_leafMark;
static int s_mark;
static std::vector<short> s_extents;					// per face: texture mins, then extents

struct AreaNode
{
	int axis;									// -1: a leaf
	float dist;
	AreaNode *children[2];
	link_t triggers, solids;
};
static AreaNode s_areas[32];
static int s_areaCount;

static void ClearLink( link_t *l ) { l->prev = l->next = l; }
static edict_t *EdictOf( link_t *l ) { return (edict_t *)( (char *)l - (size_t)&( (edict_t *)0 )->area ); }

static AreaNode *CreateAreaNode( int depth, const float *mins, const float *maxs )
{
	AreaNode *node = &s_areas[s_areaCount++];
	ClearLink( &node->triggers );
	ClearLink( &node->solids );
	if ( depth == 4 )
	{
		node->axis = -1;
		node->children[0] = node->children[1] = NULL;
		return node;
	}
	float mins1[3], maxs1[3], mins2[3], maxs2[3];
	node->axis = maxs[0] - mins[0] > maxs[1] - mins[1] ? 0 : 1;
	node->dist = 0.5f * ( maxs[node->axis] + mins[node->axis] );
	Copy( mins, mins1 );
	Copy( mins, mins2 );
	Copy( maxs, maxs1 );
	Copy( maxs, maxs2 );
	maxs1[node->axis] = mins2[node->axis] = node->dist;
	node->children[0] = CreateAreaNode( depth + 1, mins2, maxs2 );
	node->children[1] = CreateAreaNode( depth + 1, mins1, maxs1 );
	return node;
}

static void SetParents( int node, int parent )
{
	if ( node < 0 )
		s_leafParent[-1 - node] = parent;
	else
	{
		s_nodeParent[node] = parent;
		SetParents( s_nodes[node].children[0], node );
		SetParents( s_nodes[node].children[1], node );
	}
}

// CalcSurfaceExtents
static void FindExtents()
{
	int vertexBytes, edgeBytes, surfedgeBytes, i, k, n;
	const float *vertices = (const float *)s_map.Lump( 3, vertexBytes );
	const unsigned short *edges = (const unsigned short *)s_map.Lump( 12, edgeBytes );
	const int *surfedges = (const int *)s_map.Lump( 13, surfedgeBytes );
	s_extents.assign( s_faceCount * 4, 0 );
	for ( i = 0; i < s_faceCount; i++ )
	{
		const BspFace &face = s_faces[i];
		float low[2] = { 999999, 999999 }, high[2] = { -99999, -99999 };
		if ( face.texinfo < 0 || face.texinfo >= s_texinfoCount || face.firstedge < 0 || ( face.firstedge + face.edges ) * 4 > surfedgeBytes )
			continue;
		const BspTexinfo &tex = s_texinfo[face.texinfo];
		for ( n = 0; n < face.edges; n++ )
		{
			int e = surfedges[face.firstedge + n];
			if ( ( e < 0 ? -e : e ) * 4 + 4 > edgeBytes )
				continue;
			const float *v = vertices + 3 * ( e >= 0 ? edges[e * 2] : edges[-e * 2 + 1] );
			if ( (const char *)( v + 3 ) > (const char *)vertices + vertexBytes )
				continue;
			for ( k = 0; k < 2; k++ )
			{
				float value = v[0] * tex.vecs[k][0] + v[1] * tex.vecs[k][1] + v[2] * tex.vecs[k][2] + tex.vecs[k][3];
				if ( value < low[k] )
					low[k] = value;
				if ( value > high[k] )
					high[k] = value;
			}
		}
		for ( k = 0; k < 2; k++ )
		{
			int a = (int)floor( low[k] / 16 ), b = (int)ceil( high[k] / 16 );
			s_extents[i * 4 + k] = (short)( a * 16 );
			s_extents[i * 4 + 2 + k] = (short)( ( b - a ) * 16 );
		}
	}
}

template<class T> static const T *Table( int lump, int &count )
{
	const T *data = (const T *)s_map.Lump( lump, count );
	count /= sizeof( T );
	return data;
}

bool WorldLoad( const void *bsp, int size )
{
	int count, i;
	WorldClear();
	if ( !s_map.Load( bsp, size ) )
		return false;
	const char *text = (const char *)s_map.Lump( 0, count );
	s_entities.assign( text, text + count );
	s_entities.push_back( 0 );
	s_planes = Table<GmPlane>( 1, count );
	s_nodes = Table<BspNode>( 5, s_nodeCount );
	s_leaves = Table<BspLeaf>( 10, s_leafCount );
	s_faces = Table<BspFace>( 7, s_faceCount );
	s_texinfo = Table<BspTexinfo>( 6, s_texinfoCount );
	s_models = Table<BspModel>( 14, s_modelCount );
	s_vis = Table<unsigned char>( 4, s_visSize );
	s_textures = Table<char>( 2, s_texturesSize );
	s_nodeParent.assign( s_nodeCount, -1 );
	s_leafParent.assign( s_leafCount, -1 );
	s_nodeMark.assign( s_nodeCount, 0 );
	s_leafMark.assign( s_leafCount, 0 );
	s_mark = 0;
	SetParents( 0, -1 );
	FindExtents();
	s_areaCount = 0;
	memset( s_areas, 0, sizeof( s_areas ) );
	float mins[3], maxs[3];
	for ( i = 0; i < 3; i++ )
	{
		mins[i] = s_models[0].mins[i] - 1;
		maxs[i] = s_models[0].maxs[i] + 1;
	}
	CreateAreaNode( 0, mins, maxs );
	return true;
}

void WorldClear()
{
	s_map.Clear();
	s_entities.assign( 1, 0 );
	s_areaCount = 0;
}

int BrushModelCount() { return s_map.ModelCount(); }
void ModelBounds( int submodel, float *mins, float *maxs ) { s_map.GetBounds( submodel, mins, maxs ); }

// The number of an entity's brush model, or -1
static int BrushModel( const edict_t *ent )
{
	if ( ent == g_edicts )
		return 0;
	if ( GM_ModelKind( ent->v.modelindex ) != GM_MODEL_BRUSH )
		return -1;
	const char *name = GM_ModelName( ent->v.modelindex );
	return name[0] == '*' ? atoi( name + 1 ) : 0;
}

//-----------------------------------------------------------------------------
// Hulls
//-----------------------------------------------------------------------------

// SV_HullForBsp
static void HullForBsp( const edict_t *ent, int model, const float *mins, const float *maxs, GmHull &hull, float *offset )
{
	float x = maxs[0] - mins[0], z = maxs[2] - mins[2];
	int number = x <= 8 ? 0 : x <= 36 ? ( z <= 36 ? 3 : 1 ) : 2;
	if ( !s_map.GetHull( model, number, hull ) )
		hull.first = hull.last = 0;						// reads as empty
	Copy( ent->v.origin, offset );
	if ( number )
	{
		for ( int i = 0; i < 3; i++ )
			offset[i] = hull.mins[i] - mins[i] + ent->v.origin[i];
	}
}

// SV_HullForEntity
static bool HullForEntity( const edict_t *ent, const float *mins, const float *maxs, GmBoxHull &box, GmHull &hull, float *offset )
{
	int model = ent->v.solid == SOLID_BSP ? BrushModel( ent ) : -1;
	if ( model >= 0 )
	{
		HullForBsp( ent, model, mins, maxs, hull, offset );
		return true;
	}
	float low[3], high[3];
	Sub( ent->v.mins, maxs, low );
	Sub( ent->v.maxs, mins, high );
	box.Set( low, high );
	hull = box.hull;
	Copy( ent->v.origin, offset );
	return false;
}

// SV_SingleClipMoveToEntity (10099750)
void ClipMoveToEntity( edict_t *ent, const float *start, const float *mins, const float *maxs, const float *end, GmMoveTrace &out )
{
	GmBoxHull box;
	GmHull hull;
	GmTrace trace;
	float offset[3], a[3], b[3], f[3], r[3], u[3];

	if ( s_foreign && ent == g_edicts )
	{
		GmForeignHit world;
		s_foreign->Trace( start, mins, maxs, end, s_foreignMonsters, s_foreignIgnore, world );
		memset( &out, 0, sizeof( out ) );
		out.fraction = world.fraction;
		out.startsolid = world.startsolid;
		out.allsolid = world.allsolid;
		out.inopen = !world.allsolid;
		out.dist = world.dist;
		Copy( world.normal, out.normal );
		Copy( world.endpos, out.endpos );
		if ( world.fraction < 1 || world.startsolid )
			out.ent = &g_edicts[world.entity];
		return;
	}

	static GmHitBoxes hit;
	const char *model = ent == g_edicts ? NULL : StudioFile( ent->v.modelindex );
	const bool bones = model && HitBoxes( model, ent, mins, maxs, hit );
	bool brush = bones ? ent->v.solid == SOLID_BSP : HullForEntity( ent, mins, maxs, box, hull, offset );
	if ( bones )
		Clear( offset );
	Sub( start, offset, a );
	Sub( end, offset, b );
	bool turned = brush && !IsZero( ent->v.angles );
	if ( turned )
	{
		AngleVectorsGM( ent->v.angles, f, r, u );
		float a2[3] = { Dot( a, f ), -Dot( a, r ), Dot( a, u ) };
		float b2[3] = { Dot( b, f ), -Dot( b, r ), Dot( b, u ) };
		Copy( a2, a );
		Copy( b2, b );
	}
	memset( &out, 0, sizeof( out ) );
	if ( !bones )
		GM_TraceHullServer( hull, a, b, trace );
	else
	{
		static int first;						// with no boxes at all: the group the last model left behind, as in the original
		int closest = 0;
		memset( &trace, 0, sizeof( trace ) );
		trace.allsolid = 1;						// and nothing is hit, but it counts as stuck
		trace.fraction = 1;
		for ( int i = 0; i < hit.count; i++ )
		{
			GmTrace t;
			hit.hull.planes = hit.planes[i];
			GM_TraceHullServer( hit.hull, a, b, t );
			if ( i && !t.allsolid && !t.startsolid && !( t.fraction < trace.fraction ) )
				continue;
			const int startsolid = trace.startsolid;
			trace = t;
			if ( startsolid )
				trace.startsolid = 1;
			closest = i;
		}
		if ( hit.count )
			first = hit.groups[0];
		if ( hit.count != 1 )					// a single box has no group
			out.hitgroup = hit.count ? hit.groups[closest] : first;
	}

	out.allsolid = trace.allsolid;
	out.startsolid = trace.startsolid;
	out.inopen = trace.inopen;
	out.inwater = trace.inwater;
	out.fraction = trace.fraction;
	out.dist = trace.dist;
	Copy( trace.normal, out.normal );
	Copy( end, out.endpos );
	if ( trace.fraction != 1 )
	{
		if ( turned )
		{
			for ( int i = 0; i < 3; i++ )
				out.normal[i] = f[i] * trace.normal[0] - r[i] * trace.normal[1] + u[i] * trace.normal[2];
		}
		for ( int i = 0; i < 3; i++ )
			out.endpos[i] = start[i] + trace.fraction * ( end[i] - start[i] );
	}
	if ( trace.fraction < 1 || trace.startsolid )
		out.ent = ent;
}

//-----------------------------------------------------------------------------
// Links
//-----------------------------------------------------------------------------
void UnlinkEdict( edict_t *ent )
{
	if ( !ent->area.prev )
		return;
	ent->area.next->prev = ent->area.prev;
	ent->area.prev->next = ent->area.next;
	ent->area.prev = ent->area.next = NULL;
}

static bool GroupsDiffer( const edict_t *a, const edict_t *b )
{
	if ( !a->v.groupinfo || !b->v.groupinfo )
		return false;
	return ( ( g_groupop == GROUP_OP_AND && !( a->v.groupinfo & b->v.groupinfo ) )
		|| ( g_groupop == GROUP_OP_NAND && ( a->v.groupinfo & b->v.groupinfo ) ) );
}

// SV_TouchLinks
static void TouchLinks( edict_t *ent, AreaNode *node )
{
	link_t *next;
	for ( link_t *l = node->triggers.next; l != &node->triggers; l = next )
	{
		if ( !l )
			break;							// removed by the entity touched before it; the original reads from address 0
		next = l->next;
		edict_t *touch = EdictOf( l );
		if ( touch == ent || touch->v.solid != SOLID_TRIGGER || GroupsDiffer( touch, ent ) )
			continue;
		int i;
		for ( i = 0; i < 3 && ent->v.absmin[i] <= touch->v.absmax[i] && ent->v.absmax[i] >= touch->v.absmin[i]; i++ )
			;
		if ( i < 3 )
			continue;
		int model = BrushModel( touch );
		if ( model >= 0 )					// the brush itself, not only the box around it
		{
			GmHull hull;
			float offset[3], p[3];
			HullForBsp( touch, model, ent->v.mins, ent->v.maxs, hull, offset );
			Sub( ent->v.origin, offset, p );
			if ( GM_HullContents( hull, hull.first, p ) != CONTENTS_SOLID )
				continue;
		}
		g_globals.time = (float)sv.time;
		sv.dll.pfnTouch( touch, ent );
	}
	if ( node->axis == -1 )
		return;
	if ( ent->v.absmax[node->axis] > node->dist )
		TouchLinks( ent, node->children[0] );
	if ( ent->v.absmin[node->axis] < node->dist )
		TouchLinks( ent, node->children[1] );
}

// SV_LinkEdict (10098EC0). The list of leaves is left out: only the original's network code uses it.
void LinkEdict( edict_t *ent, bool touch )
{
	static bool s_touching;
	if ( ent->area.prev )
		UnlinkEdict( ent );
	if ( ent == g_edicts || ent->free )
		return;
	sv.dll.pfnSetAbsBox( ent );
	if ( ent->v.solid == SOLID_NOT && ent->v.skin >= -1 )
		return;
	if ( ent->v.solid == SOLID_BSP && !*GM_ModelName( ent->v.modelindex ) )
	{
		Print( "Inserted %s with no model\n", Str( ent->v.classname ) );
		return;
	}
	AreaNode *node = s_areas;
	while ( node->axis != -1 )
	{
		if ( ent->v.absmin[node->axis] > node->dist )
			node = node->children[0];
		else if ( ent->v.absmax[node->axis] < node->dist )
			node = node->children[1];
		else
			break;
	}
	link_t *before = ent->v.solid == SOLID_TRIGGER ? &node->triggers : &node->solids;
	ent->area.next = before;
	ent->area.prev = before->prev;
	ent->area.prev->next = &ent->area;
	ent->area.next->prev = &ent->area;
	if ( touch && !s_touching )
	{
		s_touching = true;
		TouchLinks( ent, s_areas );
		s_touching = false;
	}
}

//-----------------------------------------------------------------------------
// Contents
//-----------------------------------------------------------------------------
static int LinkContents( AreaNode *node, const float *p )
{
	for ( link_t *l = node->solids.next; l != &node->solids; l = l->next )
	{
		edict_t *touch = EdictOf( l );
		if ( touch->v.solid != SOLID_NOT )
			continue;
		if ( touch->v.groupinfo && ( ( g_groupop == GROUP_OP_AND && !( touch->v.groupinfo & g_groupmask ) )
			|| ( g_groupop == GROUP_OP_NAND && ( touch->v.groupinfo & g_groupmask ) ) ) )
			continue;
		int model = BrushModel( touch ), i;
		if ( model < 0 )
			continue;
		for ( i = 0; i < 3 && p[i] <= touch->v.absmax[i] && p[i] >= touch->v.absmin[i]; i++ )
			;
		if ( i < 3 )
			continue;
		GmHull hull;
		float local[3];
		Sub( p, touch->v.origin, local );
		if ( s_map.GetHull( model, 0, hull ) && GM_HullContents( hull, hull.first, local ) != CONTENTS_EMPTY )
			return touch->v.skin;
	}
	if ( node->axis == -1 )
		return CONTENTS_EMPTY;
	if ( p[node->axis] > node->dist )
		return LinkContents( node->children[0], p );
	if ( p[node->axis] < node->dist )
		return LinkContents( node->children[1], p );
	return CONTENTS_EMPTY;
}

// SV_PointContents (10099270)
int PointContents( const float *p )
{
	GmHull hull;
	int contents = s_map.GetHull( 0, 0, hull ) ? GM_HullContents( hull, hull.first, p ) : CONTENTS_EMPTY;
	if ( contents <= CONTENTS_CURRENT_0 && contents >= CONTENTS_CURRENT_DOWN )
		contents = CONTENTS_WATER;
	if ( s_foreign )
		contents = s_foreign->Contents( p );
	if ( contents == CONTENTS_SOLID )
		return contents;
	int entity = LinkContents( s_areas, p );
	return entity != CONTENTS_EMPTY ? entity : contents;
}

//-----------------------------------------------------------------------------
// Moves
//-----------------------------------------------------------------------------
struct MoveClip
{
	float boxmins[3], boxmaxs[3], mins2[3], maxs2[3], end[3];
	const float *mins, *maxs, *start;
	GmMoveTrace trace;
	int type;
	bool ignoretrans, monsterclip;
	edict_t *pass;
};

static bool OutsideBox( const edict_t *ent, const MoveClip &clip )
{
	for ( int i = 0; i < 3; i++ )
	{
		if ( clip.boxmins[i] > ent->v.absmax[i] || clip.boxmaxs[i] < ent->v.absmin[i] )
			return true;
	}
	return false;
}

static void KeepNearest( MoveClip &clip, GmMoveTrace &trace, edict_t *touch )
{
	if ( trace.allsolid || trace.startsolid || trace.fraction < clip.trace.fraction )
	{
		trace.ent = touch;
		int startsolid = clip.trace.startsolid;
		clip.trace = trace;
		if ( startsolid )
			clip.trace.startsolid = 1;
	}
}

// SV_ClipToLinks
static void ClipToLinks( AreaNode *node, MoveClip &clip )
{
	link_t *next;
	for ( link_t *l = node->solids.next; l != &node->solids; l = next )
	{
		next = l->next;
		edict_t *touch = EdictOf( l );
		if ( clip.pass && GroupsDiffer( touch, clip.pass ) )
			continue;
		if ( touch->v.solid == SOLID_NOT || touch == clip.pass )
			continue;
		if ( touch->v.solid == SOLID_TRIGGER )
		{
			Print( "Trigger in clipping list\n" );
			continue;
		}
		if ( sv.newdll.pfnShouldCollide && !sv.newdll.pfnShouldCollide( touch, clip.pass ) )
			return;											// as in the original: the rest is not looked at
		if ( touch->v.solid == SOLID_BSP )
		{
			if ( ( touch->v.flags & FL_MONSTERCLIP ) && !clip.monsterclip )
				continue;
		}
		else if ( clip.type == 1 && touch->v.movetype != MOVETYPE_PUSHSTEP )
			continue;
		if ( clip.ignoretrans && touch->v.rendermode != kRenderNormal && !( touch->v.flags & FL_WORLDBRUSH ) )
			continue;
		if ( OutsideBox( touch, clip ) )
			continue;
		if ( clip.pass && clip.pass->v.size[0] && !touch->v.size[0] )
			continue;
		if ( clip.trace.allsolid )
			return;
		if ( clip.pass && ( touch->v.owner == clip.pass || clip.pass->v.owner == touch ) )
			continue;
		GmMoveTrace trace;
		bool monster = ( touch->v.flags & FL_MONSTER ) != 0;
		ClipMoveToEntity( touch, clip.start, monster ? clip.mins2 : clip.mins, monster ? clip.maxs2 : clip.maxs, clip.end, trace );
		KeepNearest( clip, trace, touch );
	}
	if ( node->axis == -1 )
		return;
	if ( clip.boxmaxs[node->axis] > node->dist )
		ClipToLinks( node->children[0], clip );
	if ( clip.boxmins[node->axis] < node->dist )
		ClipToLinks( node->children[1], clip );
}

static void MoveBounds( MoveClip &clip )
{
	for ( int i = 0; i < 3; i++ )
	{
		bool forward = clip.end[i] > clip.start[i];
		clip.boxmins[i] = ( forward ? clip.start[i] : clip.end[i] ) + clip.mins2[i] - 1;
		clip.boxmaxs[i] = ( forward ? clip.end[i] : clip.start[i] ) + clip.maxs2[i] + 1;
	}
}

// SV_Move (1009A2B0)
GmMoveTrace Move( const float *start, const float *mins, const float *maxs, const float *end, int type, edict_t *pass,
	bool monsterclip, bool ignoretrans )
{
	MoveClip clip;
	s_foreignMonsters = type != 1;
	s_foreignIgnore = IndexOf( pass );
	ClipMoveToEntity( g_edicts, start, mins, maxs, end, clip.trace );
	s_foreignMonsters = false;
	s_foreignIgnore = 0;
	if ( clip.trace.fraction != 0 )
	{
		float fraction = clip.trace.fraction;
		Copy( clip.trace.endpos, clip.end );
		clip.trace.fraction = 1;
		clip.start = start;
		clip.mins = mins;
		clip.maxs = maxs;
		clip.type = type;
		clip.ignoretrans = ignoretrans;
		clip.monsterclip = monsterclip;
		clip.pass = pass;
		for ( int i = 0; i < 3; i++ )
		{
			clip.mins2[i] = type == 2 ? -15 : mins[i];
			clip.maxs2[i] = type == 2 ? 15 : maxs[i];
		}
		MoveBounds( clip );
		ClipToLinks( s_areas, clip );
		clip.trace.fraction *= fraction;
	}
	g_globals.trace_ent = clip.trace.ent;
	return clip.trace;
}

static void ClipToWorldBrushes( AreaNode *node, MoveClip &clip )
{
	for ( link_t *l = node->solids.next; l != &node->solids; l = l->next )
	{
		edict_t *touch = EdictOf( l );
		if ( touch->v.solid != SOLID_BSP || touch == clip.pass || !( touch->v.flags & FL_WORLDBRUSH ) || OutsideBox( touch, clip ) )
			continue;
		if ( clip.trace.allsolid )
			return;
		GmMoveTrace trace;
		ClipMoveToEntity( touch, clip.start, clip.mins, clip.maxs, clip.end, trace );
		KeepNearest( clip, trace, touch );
	}
	if ( node->axis == -1 )
		return;
	if ( clip.boxmaxs[node->axis] > node->dist )
		ClipToWorldBrushes( node->children[0], clip );
	if ( clip.boxmins[node->axis] < node->dist )
		ClipToWorldBrushes( node->children[1], clip );
}

// SV_MoveNoEnts: the world and the brush entities that count as part of it
GmMoveTrace MoveNoEnts( const float *start, const float *mins, const float *maxs, const float *end, int type, edict_t *pass )
{
	MoveClip clip;
	ClipMoveToEntity( g_edicts, start, mins, maxs, end, clip.trace );
	if ( clip.trace.fraction != 0 )
	{
		float fraction = clip.trace.fraction;
		Copy( clip.trace.endpos, clip.end );
		clip.trace.fraction = 1;
		clip.start = start;
		clip.mins = mins;
		clip.maxs = maxs;
		clip.type = type;
		clip.pass = pass;
		Copy( mins, clip.mins2 );
		Copy( maxs, clip.maxs2 );
		MoveBounds( clip );
		ClipToWorldBrushes( s_areas, clip );
		clip.trace.fraction *= fraction;
		g_globals.trace_ent = clip.trace.ent;
	}
	return clip.trace;
}

void SetGlobalTrace( const GmMoveTrace &t )
{
	g_globals.trace_allsolid = (float)t.allsolid;
	g_globals.trace_startsolid = (float)t.startsolid;
	g_globals.trace_fraction = t.fraction;
	g_globals.trace_inwater = (float)t.inwater;
	g_globals.trace_inopen = (float)t.inopen;
	Copy( t.endpos, g_globals.trace_endpos );
	Copy( t.normal, g_globals.trace_plane_normal );
	g_globals.trace_plane_dist = t.dist;
	g_globals.trace_ent = t.ent ? t.ent : g_edicts;
	g_globals.trace_hitgroup = t.hitgroup;
}

edict_t *TestEntityPosition( edict_t *ent )
{
	GmMoveTrace trace = Move( ent->v.origin, ent->v.mins, ent->v.maxs, ent->v.origin, 0, ent, ( ent->v.flags & FL_MONSTERCLIP ) != 0 );
	if ( !trace.startsolid )
		return NULL;
	SetGlobalTrace( trace );
	return trace.ent;
}

//-----------------------------------------------------------------------------
// Visibility
//-----------------------------------------------------------------------------
static int PointInLeaf( const float *p )
{
	int node = 0;
	while ( node >= 0 )
	{
		const GmPlane &plane = s_planes[s_nodes[node].plane];
		node = s_nodes[node].children[Dot( p, plane.normal ) - plane.dist > 0 ? 0 : 1];
	}
	return -1 - node;
}

static void LeafPVS( int leaf, std::vector<unsigned char> &out )
{
	int row = ( s_models[0].visleafs + 7 ) >> 3;
	int from = leaf > 0 && leaf < s_leafCount ? s_leaves[leaf].visofs : -1;
	if ( from < 0 || from >= s_visSize )
	{
		out.assign( row, 0xff );				// no data: everything can be seen
		return;
	}
	out.clear();
	while ( (int)out.size() < row && from < s_visSize )
	{
		if ( s_vis[from] )
			out.push_back( s_vis[from++] );
		else
		{
			int zeros = from + 1 < s_visSize ? s_vis[from + 1] : row;
			out.insert( out.end(), zeros, 0 );
			from += 2;
		}
	}
	out.resize( row, 0 );
}

static void EyePosition( const edict_t *ent, float *p ) { Add( ent->v.origin, ent->v.view_ofs, p ); }

// PF_checkclient_I (1005A0F0): the player, when he is where the viewer could see him. Looks again every 0.1 seconds.
static double s_checkTime = -1;
static int s_checkClient;
static std::vector<unsigned char> s_checkPVS;

edict_t *CheckClientInPVS( edict_t *viewer )
{
	float eye[3];
	if ( sv.time - s_checkTime >= 0.1 || sv.time < s_checkTime )
	{
		s_checkClient = 1;						// with one player there is nobody else to take turns with
		EyePosition( &g_edicts[1], eye );
		LeafPVS( PointInLeaf( eye ), s_checkPVS );
		s_checkTime = sv.time;
	}
	edict_t *client = &g_edicts[s_checkClient];
	if ( client->free || !client->pvPrivateData )
		return g_edicts;
	EyePosition( viewer, eye );
	int leaf = PointInLeaf( eye ) - 1;
	if ( leaf < 0 || ( leaf >> 3 ) >= (int)s_checkPVS.size() || !( s_checkPVS[leaf >> 3] & ( 1 << ( leaf & 7 ) ) ) )
		return g_edicts;
	return client;
}

static bool TouchesMarkedLeaf( int node, const float *mins, const float *maxs )
{
	if ( node < 0 )
	{
		int leaf = -1 - node;
		return s_leafMark[leaf] == s_mark && s_leaves[leaf].contents != CONTENTS_SOLID;
	}
	if ( s_nodeMark[node] != s_mark )
		return false;
	const GmPlane &plane = s_planes[s_nodes[node].plane];
	float low = 0, high = 0;
	for ( int i = 0; i < 3; i++ )
	{
		low += plane.normal[i] * ( plane.normal[i] < 0 ? maxs[i] : mins[i] );
		high += plane.normal[i] * ( plane.normal[i] < 0 ? mins[i] : maxs[i] );
	}
	return ( high >= plane.dist && TouchesMarkedLeaf( s_nodes[node].children[0], mins, maxs ) )
		|| ( low < plane.dist && TouchesMarkedLeaf( s_nodes[node].children[1], mins, maxs ) );
}

static bool LeafIn( const std::vector<unsigned char> &pvs, int leaf )
{
	leaf--;
	return leaf >= 0 && ( leaf >> 3 ) < (int)pvs.size() && ( pvs[leaf >> 3] & ( 1 << ( leaf & 7 ) ) );
}

// SV_Multicast: who gets a message that is only for those near a place
bool InSight( const float *from, const float *to )
{
	std::vector<unsigned char> pvs;
	LeafPVS( PointInLeaf( from ), pvs );
	return LeafIn( pvs, PointInLeaf( to ) );
}

// The original has a table of what can be heard: what is seen from any place that is seen from here. Seeing goes both ways,
// so it is enough that both see one place.
bool InEarshot( const float *from, const float *to )
{
	std::vector<unsigned char> a, b;
	LeafPVS( PointInLeaf( from ), a );
	LeafPVS( PointInLeaf( to ), b );
	for ( size_t i = 0; i < a.size() && i < b.size(); i++ )
		if ( a[i] & b[i] )
			return true;
	return false;
}

static void MarkSight( const float *eye )
{
	std::vector<unsigned char> pvs;
	LeafPVS( PointInLeaf( eye ), pvs );
	s_mark++;
	for ( int i = 0; i < s_models[0].visleafs && i + 1 < s_leafCount; i++ )
	{
		if ( !( pvs[i >> 3] & ( 1 << ( i & 7 ) ) ) )
			continue;
		s_leafMark[i + 1] = s_mark;
		for ( int n = s_leafParent[i + 1]; n >= 0 && s_nodeMark[n] != s_mark; n = s_nodeParent[n] )
			s_nodeMark[n] = s_mark;
	}
}

// 1005A210
bool BoxInSight( const float *eye, const float *mins, const float *maxs )
{
	static int mark = -1, leaf;						// many are asked about from the same place
	const int now = PointInLeaf( eye );
	if ( mark != s_mark || leaf != now )
	{
		MarkSight( eye );
		mark = s_mark;
		leaf = now;
	}
	return TouchesMarkedLeaf( 0, mins, maxs );
}

// PVSFindEntities (1005A340): every entity in sight of this one, as a list through "chain"
edict_t *EntitiesInPVS( edict_t *viewer )
{
	float eye[3];
	EyePosition( viewer, eye );
	MarkSight( eye );
	edict_t *chain = g_edicts;
	for ( int i = 1; i < sv.count; i++ )
	{
		edict_t *ent = &g_edicts[i];
		if ( ent->free )
			continue;
		const edict_t *place = ent->v.movetype == MOVETYPE_FOLLOW && ent->v.aiment ? ent->v.aiment : ent;
		if ( TouchesMarkedLeaf( 0, place->v.absmin, place->v.absmax ) )
		{
			ent->v.chain = chain;
			chain = ent;
		}
	}
	return chain;
}

//-----------------------------------------------------------------------------
// Textures
//-----------------------------------------------------------------------------
static int SurfaceAtPoint( int node, const float *start, const float *end )		// 10059910
{
	if ( node < 0 )
		return -1;
	const BspNode &n = s_nodes[node];
	const GmPlane &plane = s_planes[n.plane];
	float front = Dot( start, plane.normal ) - plane.dist, back = Dot( end, plane.normal ) - plane.dist;
	int side = front < 0;
	if ( ( back < 0 ) == side )
		return SurfaceAtPoint( n.children[side], start, end );
	float frac = front / ( front - back ), mid[3];
	for ( int i = 0; i < 3; i++ )
		mid[i] = ( end[i] - start[i] ) * frac + start[i];
	int found = SurfaceAtPoint( n.children[side], start, mid );
	if ( found >= 0 )
		return found;
	for ( int i = n.firstface; i < n.firstface + n.faces && i < s_faceCount; i++ )
	{
		if ( s_faces[i].texinfo < 0 || s_faces[i].texinfo >= s_texinfoCount )
			continue;
		const BspTexinfo &tex = s_texinfo[s_faces[i].texinfo];
		int s = (int)( Dot( mid, tex.vecs[0] ) + tex.vecs[0][3] ) - s_extents[i * 4];
		int t = (int)( Dot( mid, tex.vecs[1] ) + tex.vecs[1][3] ) - s_extents[i * 4 + 1];
		if ( s >= 0 && t >= 0 && s <= s_extents[i * 4 + 2] && t <= s_extents[i * 4 + 3] )
			return i;
	}
	return SurfaceAtPoint( n.children[!side], mid, end );
}

// PF_TraceTexture
const char *TraceTexture( edict_t *ent, const float *start, const float *end )
{
	static char name[17];
	float a[3], b[3];
	if ( s_foreign && ( !ent || ent == g_edicts ) )
		return s_foreign->Texture( start, end );
	int model = ent ? BrushModel( ent ) : 0;
	if ( model < 0 || model >= s_modelCount )
		return NULL;
	Copy( start, a );
	Copy( end, b );
	if ( ent )
	{
		Sub( start, ent->v.origin, a );
		Sub( end, ent->v.origin, b );
		if ( !IsZero( ent->v.angles ) )
		{
			float f[3], r[3], u[3];
			AngleVectorsGM( ent->v.angles, f, r, u );
			float a2[3] = { Dot( a, f ), -Dot( a, r ), Dot( a, u ) }, b2[3] = { Dot( b, f ), -Dot( b, r ), Dot( b, u ) };
			Copy( a2, a );
			Copy( b2, b );
		}
	}
	int face = SurfaceAtPoint( s_models[model].head[0], a, b );
	if ( face < 0 || s_texturesSize < 4 )
		return NULL;
	int tex = s_texinfo[s_faces[face].texinfo].miptex;
	if ( tex < 0 || tex >= *(const int *)s_textures || tex * 4 + 8 > s_texturesSize )
		return NULL;
	int offset = ( (const int *)s_textures )[1 + tex];
	if ( offset < 0 || offset + 16 > s_texturesSize )
		return NULL;
	memcpy( name, s_textures + offset, 16 );
	return name;
}

//-----------------------------------------------------------------------------
// SV_AddLinksToPM (1008CE10): what the player movement can bump into
//-----------------------------------------------------------------------------
struct Gather
{
	edict_t *player;
	float mins[3], maxs[3];
	GmEntity *ents, *ladders;
	int count, max, ladderCount, maxLadders;
};

static void Describe( edict_t *ent, GmEntity &out )
{
	memset( &out, 0, sizeof( out ) );
	out.tag = ent;
	out.model = ent->v.solid == SOLID_BSP || ent->v.solid == SOLID_NOT ? BrushModel( ent ) : -1;
	out.contents = ent->v.solid == SOLID_NOT ? ent->v.skin : 0;
	out.rendermode = ent->v.rendermode;
	Copy( ent->v.origin, out.origin );
	Copy( ent->v.angles, out.angles );
	Copy( ent->v.mins, out.mins );
	Copy( ent->v.maxs, out.maxs );
}

static void GatherLinks( AreaNode *node, Gather &g )
{
	for ( link_t *l = node->solids.next; l != &node->solids; l = l->next )
	{
		edict_t *ent = EdictOf( l );
		const entvars_t &v = ent->v;
		if ( GroupsDiffer( ent, g.player ) || v.owner == g.player || ent == g.player )
			continue;
		if ( v.solid != SOLID_BSP && v.solid != SOLID_BBOX && v.solid != SOLID_SLIDEBOX && v.solid != SOLID_NOT )
			continue;
		if ( v.solid == SOLID_NOT && ( !v.skin || !v.modelindex ) )
			continue;
		if ( ( v.flags & FL_MONSTERCLIP ) && v.solid == SOLID_BSP )
			continue;
		if ( ( v.flags & FL_CLIENT ) && v.health <= 0 )
			continue;
		if ( ( v.mins[2] == 0 && v.maxs[2] == 1 ) || Length( v.size ) == 0 )
			continue;
		int i;
		for ( i = 0; i < 3 && v.absmin[i] <= g.maxs[i] && v.absmax[i] >= g.mins[i]; i++ )
			;
		if ( i < 3 )
			continue;
		if ( v.solid == SOLID_NOT && v.skin == CONTENTS_LADDER )
		{
			if ( g.ladderCount < g.maxLadders )
				Describe( ent, g.ladders[g.ladderCount++] );
		}
		else if ( g.count < g.max )
			Describe( ent, g.ents[g.count++] );
	}
	if ( node->axis == -1 )
		return;
	if ( g.maxs[node->axis] > node->dist )
		GatherLinks( node->children[0], g );
	if ( g.mins[node->axis] < node->dist )
		GatherLinks( node->children[1], g );
}

int GatherSolids( edict_t *player, GmEntity *ents, int max, GmEntity *ladders, int maxLadders, int &ladderCount )
{
	Gather g;
	g.player = player;
	g.ents = ents;
	g.ladders = ladders;
	g.max = max;
	g.maxLadders = maxLadders;
	g.ladderCount = 0;
	g.count = 1;
	Describe( g_edicts, ents[0] );
	for ( int i = 0; i < 3; i++ )
	{
		g.mins[i] = player->v.origin[i] - 256;
		g.maxs[i] = player->v.origin[i] + 256;
	}
	GatherLinks( s_areas, g );
	ladderCount = g.ladderCount;
	return g.count;
}
