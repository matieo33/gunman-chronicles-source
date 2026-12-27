#include "gm_hull.h"
#include <string.h>

struct GmModel
{
	float mins[3], maxs[3], origin[3];
	int head[4], visleafs, firstface, faces;
};

struct GmNode
{
	int plane;
	short children[2], bounds[6];
	unsigned short firstface, faces;
};

struct GmLeaf
{
	int contents, visofs;
	short bounds[6];
	unsigned short firstmark, marks;
	unsigned char ambient[4];
};

static const float s_hullSize[4][3] = { { 0, 0, 0 }, { 16, 16, 36 }, { 32, 32, 32 }, { 16, 16, 18 } };

void CGmCollision::Clear()
{
	delete[] m_data;
	delete[] m_hull0;
	m_data = 0;
	m_size = 0;
	m_hull0 = 0;
	m_modelCount = 0;
}

const void *CGmCollision::Lump( int number, int &size ) const
{
	const int *dir = (const int *)( m_data + 4 ) + number * 2;
	size = m_data ? dir[1] : 0;
	return m_data ? m_data + dir[0] : 0;
}

const void *GM_FindMap( const void *file, int size, int &mapSize, const char *name )
{
	struct GameLump
	{
		char id[4];					// "LHMG": the number 'GMHL'
		unsigned short flags, version;
		int offset, length;
	};
	const char *data = (const char *)file;
	mapSize = size;
	if ( size >= 124 && *(const int *)data == 30 )
		return data;
	if ( size < 1036 || memcmp( data, "VBSP", 4 ) )
		return 0;
	const int *lump = (const int *)( data + 8 + 35 * 16 );		// LUMP_GAME_LUMP: offset, length
	if ( lump[0] < 0 || lump[1] < 4 || lump[0] > size - lump[1] )
		return 0;
	const int count = *(const int *)( data + lump[0] );
	const GameLump *entry = (const GameLump *)( data + lump[0] + 4 );
	for ( int i = 0; i < count && ( i + 1 ) * (int)sizeof( GameLump ) + 4 <= lump[1]; i++, entry++ )
	{
		if ( !memcmp( entry->id, name, 4 ) && entry->offset > 0 && entry->length > 0 && entry->offset <= size - entry->length )
		{
			mapSize = entry->length;
			return data + entry->offset;
		}
	}
	return 0;
}

bool CGmCollision::Load( const void *bsp, int size )
{
	enum { LUMPS = 15, HEADER = 4 + LUMPS * 8 };
	static const int number[5] = { 1, 5, 9, 10, 14 };		// planes, nodes, clipnodes, leaves, models
	static const int unit[5] = { sizeof( GmPlane ), sizeof( GmNode ), sizeof( GmClipNode ), sizeof( GmLeaf ), sizeof( GmModel ) };
	const void *data[5];
	int i, k, count[5];

	Clear();
	if ( size < HEADER || *(const int *)bsp != 30 )
		return false;
	const int *dir = (const int *)bsp + 1;
	for ( i = 0; i < LUMPS; i++ )
	{
		if ( dir[i * 2] < 0 || dir[i * 2 + 1] < 0 || dir[i * 2] > size - dir[i * 2 + 1] )
			return false;
	}
	m_data = new char[size];
	m_size = size;
	memcpy( m_data, bsp, size );
	for ( i = 0; i < 5; i++ )
	{
		data[i] = Lump( number[i], count[i] );
		if ( count[i] % unit[i] )
		{
			Clear();
			return false;
		}
		count[i] /= unit[i];
	}
	m_planes = (const GmPlane *)data[0];
	const GmNode *nodes = (const GmNode *)data[1];
	m_clipnodes = (const GmClipNode *)data[2];
	const GmLeaf *leaves = (const GmLeaf *)data[3];
	m_models = (const GmModel *)data[4];
	m_nodeCount = count[1];
	m_clipCount = count[2];

	bool good = true;
	for ( i = 0; i < m_clipCount; i++ )
		good = good && m_clipnodes[i].plane >= 0 && m_clipnodes[i].plane < count[0]
			&& m_clipnodes[i].children[0] < m_clipCount && m_clipnodes[i].children[1] < m_clipCount;

	// Hull 0 is the tree of the visible map. The engine turns it into the same form as the others.
	m_hull0 = new GmClipNode[m_nodeCount];
	for ( i = 0; i < m_nodeCount; i++ )
	{
		m_hull0[i].plane = nodes[i].plane;
		good = good && nodes[i].plane >= 0 && nodes[i].plane < count[0];
		for ( k = 0; k < 2; k++ )
		{
			int child = nodes[i].children[k];
			if ( child < 0 && -1 - child < count[3] )
				child = leaves[-1 - child].contents;
			else
				good = good && child >= 0 && child < m_nodeCount;
			m_hull0[i].children[k] = (short)child;
		}
	}
	if ( !good )
	{
		Clear();
		return false;
	}
	m_modelCount = count[4];
	return m_modelCount > 0;
}

bool CGmCollision::GetHull( int model, int hull, GmHull &out ) const
{
	if ( model < 0 || model >= m_modelCount )
		return false;
	out.nodes = hull ? m_clipnodes : m_hull0;
	out.planes = m_planes;
	out.first = m_models[model].head[hull];
	out.last = ( hull ? m_clipCount : m_nodeCount ) - 1;
	for ( int i = 0; i < 3; i++ )
	{
		out.maxs[i] = s_hullSize[hull][i];
		out.mins[i] = -out.maxs[i];
	}
	return out.first <= out.last;
}

void CGmCollision::GetBounds( int model, float mins[3], float maxs[3] ) const
{
	for ( int i = 0; i < 3; i++ )
	{
		mins[i] = model >= 0 && model < m_modelCount ? m_models[model].mins[i] - 1 : 0;	// the engine adds 1 unit when it loads the map (1002A743)
		maxs[i] = model >= 0 && model < m_modelCount ? m_models[model].maxs[i] + 1 : 0;
	}
}

void GmBoxHull::Set( const float mins[3], const float maxs[3] )
{
	memset( planes, 0, sizeof( planes ) );
	for ( int i = 0; i < 6; i++ )
	{
		int side = i & 1;
		nodes[i].plane = i;
		nodes[i].children[side] = GM_EMPTY;
		nodes[i].children[side ^ 1] = (short)( i != 5 ? i + 1 : GM_SOLID );
		planes[i].type = (unsigned char)( i >> 1 );
		planes[i].normal[i >> 1] = 1;
		planes[i].dist = side ? mins[i >> 1] : maxs[i >> 1];
	}
	hull.nodes = nodes;
	hull.planes = planes;
	hull.first = 0;
	hull.last = 5;
	memset( hull.mins, 0, sizeof( hull.mins ) );
	memset( hull.maxs, 0, sizeof( hull.maxs ) );
}

static inline float PlaneDist( const GmPlane &plane, const float p[3] )
{
	if ( plane.type < 3 )
		return p[plane.type] - plane.dist;
	return p[2] * plane.normal[2] + p[1] * plane.normal[1] + p[0] * plane.normal[0] - plane.dist;
}

int GM_HullContents( const GmHull &hull, int node, const float p[3] )
{
	if ( hull.first >= hull.last )
		return GM_EMPTY;
	while ( node >= 0 )
	{
		const GmClipNode &n = hull.nodes[node];
		node = n.children[PlaneDist( hull.planes[n.plane], p ) < 0];
	}
	return node;
}

// PM_RecursiveHullCheck, checked against the machine code in the retail hw.dll (10058B70). SV_RecursiveHullCheck
// is the same but for the length of the steps back.
static bool Check( const GmHull &hull, int num, float f1, float f2, const float p1[3], const float p2[3], GmTrace &trace, double back )
{
	if ( num < 0 )
	{
		if ( num == GM_SOLID )
			trace.startsolid = 1;
		else
		{
			trace.allsolid = 0;
			if ( num == GM_EMPTY )
				trace.inopen = 1;
			else if ( num != GM_TRANSLUCENT )
				trace.inwater = 1;
		}
		return true;
	}
	if ( hull.first >= hull.last )
	{
		trace.allsolid = 0;
		trace.inopen = 1;
		return true;
	}

	const GmClipNode &node = hull.nodes[num];
	const GmPlane &plane = hull.planes[node.plane];
	float t1 = PlaneDist( plane, p1 ), t2 = PlaneDist( plane, p2 );
	if ( t1 >= 0 && t2 >= 0 )
		return Check( hull, node.children[0], f1, f2, p1, p2, trace, back );
	if ( t1 < 0 && t2 < 0 )
		return Check( hull, node.children[1], f1, f2, p1, p2, trace, back );

	float frac = (float)( ( t1 < 0 ? t1 + 0.03125 : t1 - 0.03125 ) / ( t1 - t2 ) );
	if ( frac < 0 )
		frac = 0;
	else if ( frac > 1 )
		frac = 1;

	int i, side = t1 < 0;
	float range = f2 - f1, midf = range * frac + f1, mid[3];
	for ( i = 0; i < 3; i++ )
		mid[i] = ( p2[i] - p1[i] ) * frac + p1[i];

	if ( !Check( hull, node.children[side], f1, midf, p1, mid, trace, back ) )
		return false;
	if ( GM_HullContents( hull, node.children[side ^ 1], mid ) != GM_SOLID )
		return Check( hull, node.children[side ^ 1], midf, f2, mid, p2, trace, back );
	if ( trace.allsolid )
		return false;

	for ( i = 0; i < 3; i++ )
		trace.normal[i] = side ? 0 - plane.normal[i] : plane.normal[i];
	trace.dist = side ? -plane.dist : plane.dist;

	while ( GM_HullContents( hull, hull.first, mid ) == GM_SOLID )
	{
		frac = (float)( frac - back );
		if ( frac < 0 )
			break;
		midf = range * frac + f1;
		for ( i = 0; i < 3; i++ )
			mid[i] = ( p2[i] - p1[i] ) * frac + p1[i];
	}
	trace.fraction = midf;
	memcpy( trace.endpos, mid, sizeof( mid ) );
	return false;
}

void GM_TraceHull( const GmHull &hull, const float start[3], const float end[3], GmTrace &trace )
{
	memset( &trace, 0, sizeof( trace ) );
	trace.fraction = 1;
	trace.allsolid = 1;
	memcpy( trace.endpos, end, sizeof( trace.endpos ) );
	Check( hull, hull.first, 0, 1, start, end, trace, 0.05 );
	if ( trace.allsolid )
		trace.startsolid = 1;
	if ( trace.startsolid )
		trace.fraction = 0;
	if ( trace.fraction != 1 )
	{
		for ( int i = 0; i < 3; i++ )
			trace.endpos[i] = ( end[i] - start[i] ) * trace.fraction + start[i];
	}
}

void GM_TraceHullServer( const GmHull &hull, const float start[3], const float end[3], GmTrace &trace )
{
	memset( &trace, 0, sizeof( trace ) );
	trace.fraction = 1;
	trace.allsolid = 1;
	memcpy( trace.endpos, end, sizeof( trace.endpos ) );
	Check( hull, hull.first, 0, 1, start, end, trace, 0.1 );
}
