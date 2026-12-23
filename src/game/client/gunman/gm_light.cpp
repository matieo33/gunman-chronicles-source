// Numbers in comments are addresses in the retail hw.dll.
#include "gm_light.h"
#include <math.h>
#include <string.h>

struct BspNode { int plane; short children[2], bounds[6]; unsigned short firstface, faces; };
struct BspFace { short plane, side; int firstedge; short edges, texinfo; unsigned char styles[4]; int light; };
struct BspTexinfo { float vecs[2][4]; int miptex, flags; };

enum { KIND_NORMAL, KIND_SKIPPED, KIND_SKY, KIND_BAD };

void CGmLight::Clear()
{
	m_map.Clear();
	m_nodeCount = m_faceCount = m_lightSize = 0;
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
