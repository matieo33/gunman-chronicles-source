// Numbers in comments are addresses in the retail hw.dll.
#include "gm_light.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

struct BspNode { int plane; short children[2], bounds[6]; unsigned short firstface, faces; };
struct BspLeaf { int contents, visofs; short bounds[6]; unsigned short firstmark, marks; unsigned char ambient[4]; };
struct BspFace { short plane, side; int firstedge; short edges, texinfo; unsigned char styles[4]; int light; };
struct BspTexinfo { float vecs[2][4]; int miptex, flags; };

enum { KIND_NORMAL, KIND_SKIPPED, KIND_SKY, KIND_BAD };

void CGmLight::Clear()
{
	m_map.Clear();
	m_nodeCount = m_faceCount = m_lightSize = m_modelCount = m_leafCount = m_markCount = m_visSize = 0;
	m_range = 4096;
	m_skyName[0] = 0;
}

// The value of a key of the first entity, the world. Empty when it has none
static void WorldKey( const char *text, int size, const char *key, char *value, int valueSize )
{
	const char *end = text + size, *part[2] = { 0, 0 };
	int length[2] = { 0, 0 }, n = 0;
	value[0] = 0;
	while ( text < end && *text && *text != '}' )
	{
		if ( *text++ != '"' )
			continue;
		part[n] = text;
		while ( text < end && *text && *text != '"' )
			text++;
		length[n] = (int)( text - part[n] );
		if ( text < end )
			text++;
		if ( n && length[0] == (int)strlen( key ) && !strncmp( part[0], key, length[0] ) )
		{
			const int most = length[1] < valueSize ? length[1] : valueSize - 1;
			memcpy( value, part[1], most );
			value[most] = 0;
		}
		n ^= 1;
	}
}

static bool StartsWith( const char *name, const char *start )
{
	for ( ; *start; name++, start++ )
	{
		if ( ( *name >= 'A' && *name <= 'Z' ? *name + 32 : *name ) != *start )
			return false;
	}
	return true;
}

bool CGmLight::Load( const void *bsp, int size )
{
	int count, vertexCount, edgeCount, surfedgeCount, texinfoCount, textureSize, lightSize, i, k, n;
	Clear();
	if ( !m_map.Load( bsp, size ) )
		return false;
	m_planes = (const GmPlane *)m_map.Lump( 1, count );
	m_nodes = (const BspNode *)m_map.Lump( 5, m_nodeCount );
	m_faces = (const BspFace *)m_map.Lump( 7, m_faceCount );
	m_texinfo = (const BspTexinfo *)m_map.Lump( 6, texinfoCount );
	m_light = (const unsigned char *)m_map.Lump( 8, lightSize );
	const float *vertices = (const float *)m_map.Lump( 3, vertexCount );
	const unsigned short *edges = (const unsigned short *)m_map.Lump( 12, edgeCount );
	const int *surfedges = (const int *)m_map.Lump( 13, surfedgeCount );
	const char *textures = (const char *)m_map.Lump( 2, textureSize );
	const int textureCount = textureSize >= 4 ? *(const int *)textures : 0;
	m_nodeCount /= sizeof( BspNode );
	m_faceCount /= sizeof( BspFace );
	texinfoCount /= sizeof( BspTexinfo );
	vertexCount /= 12;
	edgeCount /= 4;
	surfedgeCount /= 4;
	if ( m_faceCount > MAX_FACES )
		m_faceCount = MAX_FACES;

	for ( i = 0; i < m_faceCount; i++ )
	{
		const BspFace &face = m_faces[i];
		m_kind[i] = KIND_BAD;
		if ( face.texinfo < 0 || face.texinfo >= texinfoCount || face.firstedge < 0 || face.edges < 3
			|| face.firstedge > surfedgeCount - face.edges )
			continue;
		const BspTexinfo &tex = m_texinfo[face.texinfo];

		// CalcSurfaceExtents (1002AA40)
		float low[2] = { 999999, 999999 }, high[2] = { -99999, -99999 };
		bool good = true;
		for ( n = 0; n < face.edges && good; n++ )
		{
			const int e = surfedges[face.firstedge + n], edge = e < 0 ? -e : e;
			good = edge < edgeCount && edges[edge * 2 + ( e < 0 )] < vertexCount;
			if ( !good )
				break;
			const float *v = vertices + 3 * edges[edge * 2 + ( e < 0 )];
			for ( k = 0; k < 2; k++ )
			{
				const float value = v[0] * tex.vecs[k][0] + v[1] * tex.vecs[k][1] + v[2] * tex.vecs[k][2] + tex.vecs[k][3];
				low[k] = value < low[k] ? value : low[k];
				high[k] = value > high[k] ? value : high[k];
			}
		}
		if ( !good )
			continue;
		int luxels = 1, maps = 0;
		for ( k = 0; k < 2; k++ )
		{
			const int a = (int)floor( low[k] / 16 ), b = (int)ceil( high[k] / 16 );
			m_extents[i][k] = (short)( a * 16 );
			m_extents[i][2 + k] = (short)( ( b - a ) * 16 );
			luxels *= b - a + 1;
		}
		while ( maps < 4 && face.styles[maps] != 255 )
			maps++;

		// Mod_LoadFaces (1002AC59)
		const char *name = "";
		if ( tex.miptex >= 0 && tex.miptex < textureCount && 8 + tex.miptex * 4 <= textureSize )
		{
			const int offset = ( (const int *)textures )[1 + tex.miptex];
			if ( offset >= 0 && offset <= textureSize - 16 )
				name = textures + offset;
		}
		if ( StartsWith( name, "sky" ) )
			m_kind[i] = KIND_SKY;
		else if ( StartsWith( name, "scroll" ) )
			m_kind[i] = KIND_SKIPPED;
		else if ( name[0] != '!' && !StartsWith( name, "laser" ) && !StartsWith( name, "water" ) && ( tex.flags & 1 ) )
			m_kind[i] = KIND_SKIPPED;
		else if ( face.light < 0 || ( luxels > 0 && face.light <= lightSize - luxels * maps * 3 ) )
			m_kind[i] = KIND_NORMAL;
	}
	m_vertices = vertices;
	m_edges = edges;
	m_surfedges = surfedges;
	m_textures = textures;
	m_models = (const int *)m_map.Lump( 14, m_modelCount );
	m_modelCount /= 64;
	m_leaves = (const BspLeaf *)m_map.Lump( 10, m_leafCount );
	m_leafCount /= sizeof( BspLeaf );
	m_marks = (const unsigned short *)m_map.Lump( 11, m_markCount );
	m_markCount /= 2;
	m_vis = (const unsigned char *)m_map.Lump( 4, m_visSize );
	int textSize;
	const char *text = (const char *)m_map.Lump( 0, textSize );
	char range[32];
	WorldKey( text, textSize, "MaxRange", range, sizeof( range ) );
	m_range = (float)atof( range ) > 0 ? (float)atof( range ) : 4096;		// CWorld::Precache, world.cpp:680
	WorldKey( text, textSize, "skyname", m_skyName, sizeof( m_skyName ) );
	for ( char *c = m_skyName; *c; c++ )
		*c = *c >= 'A' && *c <= 'Z' ? *c + 32 : *c;
	m_lightSize = lightSize;
	return lightSize > 0;
}

bool CGmLight::On( int face, const float p[3], int &s, int &t ) const
{
	const BspTexinfo &tex = m_texinfo[m_faces[face].texinfo];
	const short *extents = m_extents[face];
	s = (int)( p[2] * tex.vecs[0][2] + p[1] * tex.vecs[0][1] + p[0] * tex.vecs[0][0] + tex.vecs[0][3] );
	t = (int)( p[2] * tex.vecs[1][2] + p[1] * tex.vecs[1][1] + p[0] * tex.vecs[1][0] + tex.vecs[1][3] );
	if ( s < extents[0] || t < extents[1] )
		return false;
	s -= extents[0];
	t -= extents[1];
	return s <= extents[2] && t <= extents[3];
}

static float Side( const GmPlane &plane, const float p[3] )
{
	return p[0] * plane.normal[0] + p[1] * plane.normal[1] + p[2] * plane.normal[2] - plane.dist;
}

// RecursiveLightPoint (1002CD30)
bool CGmLight::Point( int number, const float start[3], const float end[3], const int *styles, int rgb[3] ) const
{
	rgb[0] = rgb[1] = rgb[2] = 0;
	if ( number < 0 || number >= m_nodeCount )
		return false;
	const BspNode &node = m_nodes[number];
	const float front = Side( m_planes[node.plane], start ), back = Side( m_planes[node.plane], end );
	const int side = front < 0;
	if ( ( back < 0 ) == ( side != 0 ) )
		return Point( node.children[side], start, end, styles, rgb );

	const float part = front / ( front - back );
	float middle[3];
	for ( int i = 0; i < 3; i++ )
		middle[i] = start[i] + ( end[i] - start[i] ) * part;
	if ( Point( node.children[side], start, middle, styles, rgb ) )
		return true;

	for ( int n = node.firstface; n < node.firstface + node.faces && n < m_faceCount; n++ )
	{
		int s, t;
		if ( m_kind[n] != KIND_NORMAL || !On( n, middle, s, t ) )
			continue;
		const BspFace &face = m_faces[n];
		if ( face.light < 0 )
			return false;							// what is behind this node is not looked at
		const int width = ( m_extents[n][2] >> 4 ) + 1, height = ( m_extents[n][3] >> 4 ) + 1;
		const unsigned char *sample = m_light + face.light + 3 * ( ( t >> 4 ) * width + ( s >> 4 ) );
		for ( int map = 0; map < 4 && face.styles[map] != 255; map++, sample += 3 * width * height )
		{
			for ( int i = 0; i < 3; i++ )
				rgb[i] += sample[i] * styles[face.styles[map] & 63];
		}
		for ( int i = 0; i < 3; i++ )
			rgb[i] >>= 8;
		if ( !rgb[0] )
			rgb[0] = 1;
		return true;
	}
	return Point( node.children[!side], middle, end, styles, rgb );
}

// The first surface on the way (10059910), or -1
int CGmLight::Surface( int number, const float start[3], const float end[3] ) const
{
	if ( number < 0 || number >= m_nodeCount )
		return -1;
	const BspNode &node = m_nodes[number];
	const float front = Side( m_planes[node.plane], start ), back = Side( m_planes[node.plane], end );
	const int side = front < 0;
	if ( ( back < 0 ) == ( side != 0 ) )
		return Surface( node.children[side], start, end );

	const float part = front / ( front - back );
	float middle[3];
	for ( int i = 0; i < 3; i++ )
		middle[i] = start[i] + ( end[i] - start[i] ) * part;
	const int found = Surface( node.children[side], start, middle );
	if ( found >= 0 )
		return found;
	for ( int n = node.firstface; n < node.firstface + node.faces && n < m_faceCount; n++ )
	{
		int s, t;
		if ( m_kind[n] != KIND_BAD && On( n, middle, s, t ) )
			return n;
	}
	return Surface( node.children[!side], middle, end );
}

static float Normalize( float v[3] )
{
	const float length = sqrtf( v[0] * v[0] + v[1] * v[1] + v[2] * v[2] );
	for ( int i = 0; i < 3 && length > 0; i++ )
		v[i] /= length;
	return length;
}

// StudioDynamicLight (10072340). Not here: two flags in the model file that no model of the game has.
void CGmLight::Model( const float origin[3], bool fromBelow, const int *styles, const float skyColor[3], const float skyDirection[3],
	GmModelLight &out, const GmMovingLight *moving, int movingCount ) const
{
	int rgb[3] = { 0, 0, 0 }, i;
	float light[3] = { 0, 0, fromBelow ? 1.0f : -1.0f };
	float start[3] = { origin[0], origin[1], origin[2] - light[2] * 8 }, end[3];

	if ( skyColor[0] + skyColor[1] + skyColor[2] != 0 )
	{
		for ( i = 0; i < 3; i++ )
			end[i] = origin[i] - skyDirection[i] * 8192;
		const int face = Surface( 0, start, end );
		if ( face >= 0 && m_kind[face] == KIND_SKY )
		{
			for ( i = 0; i < 3; i++ )
			{
				rgb[i] = (int)skyColor[i];
				light[i] = skyDirection[i];
			}
		}
	}
	if ( rgb[0] + rgb[1] + rgb[2] == 0 )
	{
		// Around the model: the light comes from where the floor is brighter.
		static const float corner[4][2] = { { -16, -16 }, { 16, -16 }, { 16, 16 }, { -16, 16 } };
		float around[4];
		for ( i = 0; i < 3; i++ )
			end[i] = start[i] + light[i] * 2048;
		Point( 0, start, end, styles, rgb );
		for ( i = 0; i < 3; i++ )
			rgb[i] = rgb[i] > 255 ? 255 : rgb[i];
		for ( int k = 0; k < 4; k++ )
		{
			const float from[3] = { start[0] + corner[k][0], start[1] + corner[k][1], start[2] };
			const float to[3] = { end[0] + corner[k][0], end[1] + corner[k][1], end[2] };
			int value[3];
			Point( 0, from, to, styles, value );
			around[k] = 0;
			for ( i = 0; i < 3; i++ )
				around[k] += ( value[i] > 255 ? 255 : value[i] ) / 768.0f;
		}
		light[0] = around[0] - around[1] - around[2] + around[3];
		light[1] = around[1] + around[0] - around[2] - around[3];
		Normalize( light );
	}

	float total = (float)( rgb[0] > rgb[1] ? rgb[0] : rgb[1] );
	total = rgb[2] > total ? (float)rgb[2] : total;
	if ( total == 0 )
		total = 1;
	float color[3] = { (float)rgb[0], (float)rgb[1], (float)rgb[2] };
	for ( i = 0; i < 3; i++ )
		light[i] *= total;
	for ( int n = 0; n < movingCount; n++ )			// 1007283B
	{
		float way[3];
		for ( i = 0; i < 3; i++ )
			way[i] = origin[i] - moving[n].origin[i];
		const float distance = sqrtf( way[0] * way[0] + way[1] * way[1] + way[2] * way[2] ), add = moving[n].radius - distance;
		if ( add <= 0 )
			continue;
		total += add;
		for ( i = 0; i < 3; i++ )
		{
			light[i] += way[i] * ( distance > 1 ? add / distance : add );
			color[i] += moving[n].color[i] * add / 256;
		}
	}
	float most = color[0] > color[1] ? color[0] : color[1];
	most = color[2] > most ? color[2] : most;
	for ( i = 0; i < 3; i++ )
	{
		out.color[i] = most ? color[i] / most : 1.0f;
		light[i] *= 0.9f;							// v_direct
	}
	out.shade = (int)Normalize( light );
	out.ambient = (int)( total - out.shade );
	if ( out.ambient > 128 )
		out.ambient = 128;
	if ( out.ambient + out.shade > 255 )
		out.shade = 255 - out.ambient;
	for ( i = 0; i < 3; i++ )
		out.direction[i] = light[i];
}

// StudioLighting (10070550)
float GmModelLight::On( const float normal[3] ) const
{
	const float lambert = 1.4953241f;				// 100EC538
	float cosine = normal[0] * direction[0] + normal[1] * direction[1] + normal[2] * direction[2];
	cosine = cosine > 1 ? 1 : cosine;
	float value = (float)( ambient + shade );
	const float away = ( lambert - 1 + cosine ) / lambert;
	if ( away > 0 )
		value -= shade * away;
	value = value < 0 ? 0 : value > 255 ? 255 : value;
	return (int)( value * 4 ) / 1023.0f;			// lightgammatable, which is a straight line at the default settings
}

// How strong a light of the light map is on the screen, from 0 to 255 (R_BuildLightMap, and see tools/convert/bsp_to_source.py)
static float Shown( int light )
{
	const int value = light * 338 >> 14;
	return ( value > 1023 ? 1023 : value ) * 255.0f / 1023;
}

// The part of a polygon on one side of a line along s or t
static int Cut( const GmLitVertex *in, const float ( *inst )[2], int count, int axis, float at, bool above, GmLitVertex *out, float ( *outst )[2] )
{
	int n = 0;
	for ( int i = 0; i < count; i++ )
	{
		const int j = i + 1 < count ? i + 1 : 0;
		const float a = above ? inst[i][axis] - at : at - inst[i][axis], b = above ? inst[j][axis] - at : at - inst[j][axis];
		if ( a >= 0 )
		{
			out[n] = in[i];
			outst[n][0] = inst[i][0];
			outst[n++][1] = inst[i][1];
		}
		if ( ( a >= 0 ) == ( b >= 0 ) )
			continue;
		const float part = a / ( a - b );
		for ( int k = 0; k < 3; k++ )
			out[n].pos[k] = in[i].pos[k] + ( in[j].pos[k] - in[i].pos[k] ) * part;
		out[n].u = in[i].u + ( in[j].u - in[i].u ) * part;
		out[n].v = in[i].v + ( in[j].v - in[i].v ) * part;
		outst[n][0] = inst[i][0] + ( inst[j][0] - inst[i][0] ) * part;
		outst[n++][1] = inst[i][1] + ( inst[j][1] - inst[i][1] ) * part;
	}
	return n;
}

// R_AddDynamicLights (10030190): each point of the light map, 16 texels from the next, gets "radius - distance" more. The distance
// along the wall is the longer of its two sides and half of the shorter one, and is counted in texels.
void CGmLight::Walls( int model, const float eye[3], const int *styles, const GmMovingLight *moving, int movingCount, GmLitWall wall,
	void *data ) const
{
	enum { MAX_SIDE = 64, MAX_EDGES = 64, MAX_CORNERS = MAX_EDGES + 8, MAX_OUT = 3 * 256 };
	if ( !IsLoaded() || model < 0 || model >= m_modelCount )
		return;
	const int first = m_models[model * 16 + 14], last = first + m_models[model * 16 + 15];
	for ( int f = first < 0 ? 0 : first; f < last && f < m_faceCount; f++ )
	{
		const BspFace &face = m_faces[f];
		if ( m_kind[f] != KIND_NORMAL || face.edges > MAX_EDGES )
			continue;
		const GmPlane &plane = m_planes[face.plane];
		if ( ( Side( plane, eye ) < 0 ) != ( face.side != 0 ) )
			continue;
		const BspTexinfo &tex = m_texinfo[face.texinfo];
		const short *extents = m_extents[f];
		const int wide = ( extents[2] >> 4 ) + 1, tall = ( extents[3] >> 4 ) + 1;
		if ( wide > MAX_SIDE || tall > MAX_SIDE )
			continue;

		static int added[MAX_SIDE * MAX_SIDE][3];
		bool any = false;
		for ( int l = 0; l < movingCount; l++ )
		{
			const GmMovingLight &light = moving[l];
			const float away = (float)fabs( Side( plane, light.origin ) ), reach = light.radius - away;
			if ( reach <= 0 )
				continue;
			float at[2];
			for ( int k = 0; k < 2; k++ )
				at[k] = light.origin[0] * tex.vecs[k][0] + light.origin[1] * tex.vecs[k][1] + light.origin[2] * tex.vecs[k][2]
					+ tex.vecs[k][3] - extents[k];
			if ( at[0] <= -reach || at[1] <= -reach || at[0] >= extents[2] + reach || at[1] >= extents[3] + reach )
				continue;
			if ( !any )
				memset( added, 0, sizeof( added[0] ) * wide * tall );
			any = true;
			for ( int t = 0; t < tall; t++ )
			{
				const int down = abs( (int)( at[1] - t * 16 ) );
				for ( int s = 0; s < wide; s++ )
				{
					const int across = abs( (int)( at[0] - s * 16 ) );
					const float distance = (float)( across > down ? across + ( down >> 1 ) : down + ( across >> 1 ) );
					if ( distance >= reach )
						continue;
					const int more = (int)( ( reach - distance ) * 256 );
					for ( int k = 0; k < 3; k++ )
						added[t * wide + s][k] += light.color[k] * more >> 8;
				}
			}
		}
		if ( !any )
			continue;

		// On the screen the light is multiplied with the texture, so what is added can be drawn on its own.
		static float more[MAX_SIDE * MAX_SIDE][3];
		static bool lit[MAX_SIDE * MAX_SIDE];
		for ( int i = 0; i < wide * tall; i++ )
		{
			lit[i] = false;
			for ( int k = 0; k < 3; k++ )
			{
				int light = 0;
				for ( int map = 0; face.light >= 0 && map < 4 && face.styles[map] != 255; map++ )
					light += m_light[face.light + 3 * ( map * wide * tall + i ) + k] * styles[face.styles[map] & 63];
				more[i][k] = added[i][k] ? Shown( light + added[i][k] ) - Shown( light ) : 0;
				lit[i] = lit[i] || more[i][k] > 0;
			}
		}

		const char *name = m_textures + ( (const int *)m_textures )[1 + tex.miptex];
		const int width = *(const int *)( name + 16 ), height = *(const int *)( name + 20 );
		if ( name[0] == '!' || StartsWith( name, "laser" ) || StartsWith( name, "water" ) || StartsWith( name, "clip" )
			|| StartsWith( name, "origin" ) || StartsWith( name, "null" ) || StartsWith( name, "aaatrigger" ) || width <= 0 || height <= 0 )
			continue;
		GmLitVertex corners[MAX_EDGES];
		float st[MAX_EDGES][2];
		for ( int i = 0; i < face.edges; i++ )
		{
			const int e = m_surfedges[face.firstedge + i];
			const float *v = m_vertices + 3 * m_edges[( e < 0 ? -e : e ) * 2 + ( e < 0 )];
			for ( int k = 0; k < 2; k++ )
				st[i][k] = v[0] * tex.vecs[k][0] + v[1] * tex.vecs[k][1] + v[2] * tex.vecs[k][2] + tex.vecs[k][3];
			memcpy( corners[i].pos, v, 12 );
			corners[i].u = st[i][0] / width;
			corners[i].v = st[i][1] / height;
			st[i][0] -= extents[0];
			st[i][1] -= extents[1];
		}

		// Square by square of the light map; between its points the light changes evenly
		static GmLitVertex out[MAX_OUT];
		int count = 0;
		GmLitVertex a[MAX_CORNERS], b[MAX_CORNERS], row[MAX_CORNERS];
		float ast[MAX_CORNERS][2], bst[MAX_CORNERS][2], rowst[MAX_CORNERS][2];
		for ( int t = 0; t + 1 < tall; t++ )
		{
			int inrow = Cut( corners, st, face.edges, 1, t * 16.0f, true, a, ast );
			inrow = Cut( a, ast, inrow, 1, t * 16.0f + 16, false, row, rowst );
			if ( inrow < 3 )
				continue;
			for ( int s = 0; s + 1 < wide; s++ )
			{
				const int i = t * wide + s;
				if ( !lit[i] && !lit[i + 1] && !lit[i + wide] && !lit[i + wide + 1] )
					continue;
				int n = Cut( row, rowst, inrow, 0, s * 16.0f, true, a, ast );
				n = Cut( a, ast, n, 0, s * 16.0f + 16, false, b, bst );
				if ( n < 3 )
					continue;
				for ( int c = 0; c < n; c++ )
				{
					const float x = bst[c][0] / 16 - s, y = bst[c][1] / 16 - t;
					for ( int k = 0; k < 3; k++ )
						b[c].color[k] = (unsigned char)( ( more[i][k] * ( 1 - x ) + more[i + 1][k] * x ) * ( 1 - y )
							+ ( more[i + wide][k] * ( 1 - x ) + more[i + wide + 1][k] * x ) * y + 0.5f );
					b[c].color[3] = 255;
				}
				if ( count + 3 * ( n - 2 ) > MAX_OUT )
				{
					wall( name, out, count, data );
					count = 0;
				}
				for ( int c = 2; c < n; c++ )
				{
					out[count++] = b[0];
					out[count++] = b[c - 1];
					out[count++] = b[c];
				}
			}
		}
		if ( count )
			wall( name, out, count, data );
	}
}

//-----------------------------------------------------------------------------
// Liquids
//-----------------------------------------------------------------------------
struct Drop { float pos[3]; };
struct Pool
{
	enum { MAX_CORNERS = 64, MAX_OUT = 3 * 256 };
	const BspTexinfo *tex;
	const char *name;
	float height, wave;
	double time;
	GmLitWall wall;
	void *data;
	bool begun;
	int count;
	GmLitVertex out[MAX_OUT];

	void Flush()
	{
		if ( count )
			wall( name, out, count, data );
		count = 0;
	}
};

static float Turbulence( double at )							// the table at 100DC330: 8 * sin
{
	return (float)( 8 * sin( ( (int)at & 255 ) * ( 3.14159265358979 / 128 ) ) );
}

// EmitWaterPolys (1003754C)
static void Ripple( Pool &pool, const Drop *in, int count )
{
	if ( !pool.begun && in[0].pos[2] >= pool.height )			// 10037582: from below the waves go down
		pool.wave = -pool.wave;
	pool.begun = true;
	GmLitVertex v[Pool::MAX_CORNERS + 4];
	for ( int i = 0; i < count; i++ )
	{
		const float *p = in[i].pos;
		const float s = p[0] * pool.tex->vecs[0][0] + p[1] * pool.tex->vecs[0][1] + p[2] * pool.tex->vecs[0][2];
		const float t = p[0] * pool.tex->vecs[1][0] + p[1] * pool.tex->vecs[1][1] + p[2] * pool.tex->vecs[1][2];
		const float up = Turbulence( pool.time * 160 + p[1] + p[0] ) + 8 + ( Turbulence( p[0] * 5 + pool.time * 171 - p[1] ) + 8 ) * 0.8f;
		v[i].pos[0] = p[0];
		v[i].pos[1] = p[1];
		v[i].pos[2] = p[2] + up * pool.wave;
		v[i].u = ( s + Turbulence( ( t * 0.125 + pool.time ) * 40.743665 ) ) / 64;		// whatever the size of the texture
		v[i].v = ( t + Turbulence( ( s * 0.125 + pool.time ) * 40.743665 ) ) / 64;
		memset( v[i].color, 255, 4 );
	}
	if ( pool.count + 3 * ( count - 2 ) > Pool::MAX_OUT )
		pool.Flush();
	for ( int i = 2; i < count; i++ )
	{
		pool.out[pool.count++] = v[0];
		pool.out[pool.count++] = v[i - 1];
		pool.out[pool.count++] = v[i];
	}
}

// SubdividePolygon (10036AE2): pieces of 64 units
static void Subdivide( Pool &pool, const Drop *in, int count, int depth )
{
	if ( count < 3 )
		return;
	for ( int axis = 0; axis < 3 && count <= Pool::MAX_CORNERS && depth < 32; axis++ )
	{
		float low = in[0].pos[axis], high = low;
		for ( int i = 1; i < count; i++ )
		{
			low = in[i].pos[axis] < low ? in[i].pos[axis] : low;
			high = in[i].pos[axis] > high ? in[i].pos[axis] : high;
		}
		const float at = 64 * (float)floor( ( low + high ) * 0.5f / 64 + 0.5f );
		if ( high - at < 8 || at - low < 8 )
			continue;
		Drop side[2][Pool::MAX_CORNERS + 4];
		int n[2] = { 0, 0 };
		for ( int i = 0; i < count; i++ )
		{
			const Drop &p = in[i], &q = in[( i + 1 ) % count];
			const float a = p.pos[axis] - at, b = q.pos[axis] - at;
			if ( a >= 0 )
				side[0][n[0]++] = p;
			if ( a <= 0 )
				side[1][n[1]++] = p;
			if ( a == 0 || b == 0 || ( a > 0 ) == ( b > 0 ) )
				continue;
			Drop cut;
			for ( int k = 0; k < 3; k++ )
				cut.pos[k] = p.pos[k] + ( q.pos[k] - p.pos[k] ) * a / ( a - b );
			side[0][n[0]++] = side[1][n[1]++] = cut;
		}
		Subdivide( pool, side[0], n[0], depth + 1 );
		Subdivide( pool, side[1], n[1], depth + 1 );
		return;
	}
	Ripple( pool, in, count );
}

// Of the world what faces the eye. Of an entity (R_DrawBrushModel, 10031F8F to 10032062) only level surfaces above its lowest
// place, those from both sides. The map has each surface once for either side, so what one can look through is blended twice.
void CGmLight::Water( int model, const float eye[3], float height, float up, float wave, double time, GmLitWall wall, void *data ) const
{
	if ( !IsLoaded() || model < 0 || model >= m_modelCount )
		return;
	static Pool pool;
	pool.height = height;
	pool.time = time;
	pool.wall = wall;
	pool.data = data;
	pool.count = 0;
	const int first = m_models[model * 16 + 14], last = first + m_models[model * 16 + 15];
	const float lowest = ( (const float *)m_models )[model * 16 + 2] + up;
	for ( int f = first < 0 ? 0 : first; f < last && f < m_faceCount; f++ )
	{
		const BspFace &face = m_faces[f];
		if ( m_kind[f] == KIND_BAD || face.edges > Pool::MAX_CORNERS )
			continue;
		const char *name = m_textures + ( (const int *)m_textures )[1 + m_texinfo[face.texinfo].miptex];
		if ( name[0] != '!' )
			continue;
		const GmPlane &plane = m_planes[face.plane];
		if ( model ? plane.normal[2] != 1 || plane.dist <= lowest : ( Side( plane, eye ) < 0 ) != ( face.side != 0 ) )
			continue;
		if ( pool.count && pool.name != name )
			pool.Flush();
		pool.tex = &m_texinfo[face.texinfo];
		pool.name = name;
		pool.wave = wave;
		pool.begun = false;
		Drop corners[Pool::MAX_CORNERS];
		for ( int i = 0; i < face.edges; i++ )
		{
			const int e = m_surfedges[face.firstedge + i];
			memcpy( corners[i].pos, m_vertices + 3 * m_edges[( e < 0 ? -e : e ) * 2 + ( e < 0 )], 12 );
		}
		Subdivide( pool, corners, face.edges, 0 );
	}
	pool.Flush();
}

//-----------------------------------------------------------------------------
// The sky
//-----------------------------------------------------------------------------
struct SkyWalk
{
	enum { MAX_CORNERS = 64 };
	float eye[3];
	const float ( *frustum )[3];
	const unsigned char *row;					// what the leaf of the eye sees, unpacked. NULL: everything
	GmSky *out;
	bool any;
	int frame;
};
static int s_marked[65536];

// 1003801C: which side of the box a piece belongs to, and how much of that side it needs
static void SkyBounds( GmSky &out, const float ( *v )[3], int count )
{
	static const int toSide[6][3] = { { -2, 3, 1 }, { 2, 3, -1 }, { 1, 3, 2 }, { -1, 3, -2 }, { -2, -1, 3 }, { -2, 1, -3 } };	// 100DC7D8
	float sum[3] = { 0, 0, 0 }, size[3];
	int i, k;
	for ( i = 0; i < count; i++ )
	{
		for ( k = 0; k < 3; k++ )
			sum[k] += v[i][k];
	}
	for ( k = 0; k < 3; k++ )
		size[k] = (float)fabs( sum[k] );
	const int side = size[0] > size[1] && size[0] > size[2] ? ( sum[0] < 0 ? 1 : 0 )
		: size[1] > size[2] && size[1] > size[0] ? ( sum[1] < 0 ? 3 : 2 ) : ( sum[2] < 0 ? 5 : 4 );
	for ( i = 0; i < count; i++ )
	{
		float at[3];
		for ( k = 0; k < 3; k++ )
		{
			const int from = toSide[side][k];
			at[k] = from > 0 ? v[i][from - 1] : -v[i][-from - 1];
		}
		for ( k = 0; k < 2; k++ )
		{
			const float value = at[k] / at[2];
			if ( value < out.low[side][k] )
				out.low[side][k] = value;
			if ( value > out.high[side][k] )
				out.high[side][k] = value;
		}
	}
}

// ClipSkyPolygon (1003828C): cut along the six planes through the edges of the box
static void SkyPolygon( GmSky &out, const float ( *v )[3], int count, int stage )
{
	static const float clip[6][3] = { { 1, 1, 0 }, { 1, -1, 0 }, { 0, -1, 1 }, { 0, 1, 1 }, { 1, 0, 1 }, { -1, 0, 1 } };			// 100DC748
	enum { MAX = SkyWalk::MAX_CORNERS };
	if ( count < 3 || count > MAX - 2 )
		return;
	if ( stage == 6 )
	{
		SkyBounds( out, v, count );
		return;
	}
	float away[MAX];
	int side[MAX], i, k;
	bool front = false, back = false;
	for ( i = 0; i < count; i++ )
	{
		away[i] = v[i][0] * clip[stage][0] + v[i][1] * clip[stage][1] + v[i][2] * clip[stage][2];
		side[i] = away[i] > 0.1f ? 1 : away[i] < -0.1f ? -1 : 0;
		front = front || side[i] > 0;
		back = back || side[i] < 0;
	}
	if ( !front || !back )
	{
		SkyPolygon( out, v, count, stage + 1 );
		return;
	}
	float part[2][MAX][3];
	int n[2] = { 0, 0 };
	for ( i = 0; i < count; i++ )
	{
		const int j = i + 1 < count ? i + 1 : 0;
		if ( side[i] >= 0 )
			memcpy( part[0][n[0]++], v[i], 12 );
		if ( side[i] <= 0 )
			memcpy( part[1][n[1]++], v[i], 12 );
		if ( side[i] == 0 || side[j] == 0 || side[i] == side[j] )
			continue;
		const float at = away[i] / ( away[i] - away[j] );
		for ( k = 0; k < 3; k++ )
			part[0][n[0]][k] = part[1][n[1]][k] = v[i][k] + at * ( v[j][k] - v[i][k] );
		n[0]++;
		n[1]++;
	}
	SkyPolygon( out, part[0], n[0], stage + 1 );
	SkyPolygon( out, part[1], n[1], stage + 1 );
}

// R_RecursiveWorldNode, for the sky only: what is in sight of the leaf of the eye, inside the view, and faces the eye
void CGmLight::SkyNode( int number, SkyWalk &walk ) const
{
	const bool leaf = number < 0;
	if ( leaf ? -1 - number >= m_leafCount : number >= m_nodeCount )
		return;
	const short *bounds = leaf ? m_leaves[-1 - number].bounds : m_nodes[number].bounds;
	if ( leaf && ( number == -1 || m_leaves[-1 - number].contents == GM_SOLID
		|| ( walk.row && !( walk.row[( -2 - number ) >> 3] & 1 << ( ( -2 - number ) & 7 ) ) ) ) )
		return;
	for ( int i = 0; i < 4; i++ )								// R_CullBox
	{
		float most = 0;
		for ( int k = 0; k < 3; k++ )
			most += walk.frustum[i][k] * ( bounds[walk.frustum[i][k] > 0 ? 3 + k : k] - walk.eye[k] );
		if ( most < 0 )
			return;
	}
	if ( leaf )
	{
		const BspLeaf &here = m_leaves[-1 - number];
		for ( int i = here.firstmark; i < here.firstmark + here.marks && i < m_markCount; i++ )
			s_marked[m_marks[i]] = walk.frame;
		return;
	}
	const BspNode &node = m_nodes[number];
	const int side = Side( m_planes[node.plane], walk.eye ) < 0;
	SkyNode( node.children[side], walk );
	for ( int f = node.firstface; f < node.firstface + node.faces && f < m_faceCount; f++ )
	{
		const BspFace &face = m_faces[f];
		if ( m_kind[f] != KIND_SKY || s_marked[f] != walk.frame || side != ( face.side != 0 ) || face.edges > SkyWalk::MAX_CORNERS - 2 )
			continue;
		float v[SkyWalk::MAX_CORNERS][3];
		for ( int i = 0; i < face.edges; i++ )
		{
			const int e = m_surfedges[face.firstedge + i];
			const float *from = m_vertices + 3 * m_edges[( e < 0 ? -e : e ) * 2 + ( e < 0 )];
			for ( int k = 0; k < 3; k++ )
				v[i][k] = from[k] - walk.eye[k];
		}
		SkyPolygon( *walk.out, v, face.edges, 0 );
		walk.any = true;
	}
	SkyNode( node.children[!side], walk );
}

bool CGmLight::Sky( const float eye[3], const float frustum[4][3], GmSky &out ) const
{
	if ( !IsLoaded() || !m_skyName[0] || !m_nodeCount || !m_modelCount )
		return false;
	strcpy( out.name, m_skyName );
	out.size = m_range * 0.57735f;								// 100388C6
	for ( int i = 0; i < 6; i++ )
	{
		out.low[i][0] = out.low[i][1] = 9999;					// 10038896
		out.high[i][0] = out.high[i][1] = -9999;
	}

	int at = 0;
	while ( at >= 0 && at < m_nodeCount )
		at = m_nodes[at].children[Side( m_planes[m_nodes[at].plane], eye ) < 0];
	const int leaf = -1 - at, bytes = ( m_models[13] + 7 ) >> 3;
	static unsigned char row[8192];
	SkyWalk walk;
	walk.row = 0;
	if ( leaf > 0 && leaf < m_leafCount && m_leaves[leaf].visofs >= 0 && bytes <= (int)sizeof( row ) )
	{
		memset( row, 0, sizeof( row ) );
		int from = m_leaves[leaf].visofs;
		for ( int to = 0; to < bytes && from < m_visSize; from++ )
		{
			if ( m_vis[from] )
				row[to++] = m_vis[from];
			else if ( ++from < m_visSize )
				to += m_vis[from] ? m_vis[from] : 1;
		}
		walk.row = row;
	}
	static int frame;
	memcpy( walk.eye, eye, 12 );
	walk.frustum = frustum;
	walk.out = &out;
	walk.any = false;
	walk.frame = ++frame;
	SkyNode( 0, walk );
	return walk.any;
}
