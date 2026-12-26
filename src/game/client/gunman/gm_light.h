// The light on a studio model, as the original renderer works it out: from the light on the floor below it.
// No Source headers here, so that a test tool can use this file too.
#ifndef GM_LIGHT_H
#define GM_LIGHT_H

#include "gunman/gm_hull.h"

struct GmModelLight
{
	int ambient, shade;			// from everywhere, and from one side. Together at most 255
	float color[3];				// the largest is 1
	float direction[3];			// the way the light goes

	// How bright a surface that faces this way is, from 0 to 1, as a value of the screen.
	float On( const float normal[3] ) const;
};

struct GmMovingLight
{
	float origin[3], radius;
	int color[3];				// 0 to 255
};

struct GmLitVertex
{
	float pos[3], u, v;			// u and v in textures
	unsigned char color[4];		// what the moving lights add to the light of the wall
};
// The sky as the original draws it: a box around the eye, of which each side covers only the part where sky is in sight.
struct GmSky
{
	char name[32];				// of the pictures, in lower case
	float size;					// from the eye to the middle of a side
	float low[6][2], high[6][2];	// on each side, from -1 to 1. Nothing to draw where low is not below high
};
typedef void ( *GmLitWall )( const char *texture, const GmLitVertex *triangles, int count, void *data );

class CGmLight
{
public:
	CGmLight() { Clear(); }
	void Clear();
	bool Load( const void *bsp, int size );			// the original map; false when it is damaged or has no light in it
	bool IsLoaded() const { return m_lightSize > 0; }

	// styles: 64 brightnesses, 264 is normal. sky: color and direction of the sun. fromBelow: look at the ceiling.
	void Model( const float origin[3], bool fromBelow, const int *styles, const float skyColor[3], const float skyDirection[3],
		GmModelLight &out, const GmMovingLight *moving = 0, int movingCount = 0 ) const;

	// What moving lights add to the walls of a model of the map (0 is the world), wall by wall. The places are those of the map.
	void Walls( int model, const float eye[3], const int *styles, const GmMovingLight *moving, int movingCount, GmLitWall wall,
		void *data ) const;

	// The liquids of a model as they are now, to be drawn in this order. height: of the eye in the world. up: how far the
	// entity is above its place in the map. wave: its "scale".
	void Water( int model, const float eye[3], float height, float up, float wave, double time, GmLitWall wall, void *data ) const;

	// frustum: normals of the four sides of the view, pointing inwards. False when no sky is in sight.
	bool Sky( const float eye[3], const float frustum[4][3], GmSky &out ) const;
	// How far one can see, "MaxRange" of the map
	float Range() const { return m_range; }

private:
	void SkyNode( int node, struct SkyWalk &walk ) const;
	bool Point( int node, const float start[3], const float end[3], const int *styles, int rgb[3] ) const;
	int Surface( int node, const float start[3], const float end[3] ) const;
	bool On( int face, const float point[3], int &s, int &t ) const;

	enum { MAX_FACES = 65535 };
	CGmCollision m_map;
	const GmPlane *m_planes;
	const struct BspNode *m_nodes;
	const struct BspFace *m_faces;
	const struct BspTexinfo *m_texinfo;
	const unsigned char *m_light;
	const float *m_vertices;
	const unsigned short *m_edges;
	const int *m_surfedges, *m_models;
	const char *m_textures;
	const struct BspLeaf *m_leaves;
	const unsigned short *m_marks;
	const unsigned char *m_vis;
	int m_leafCount, m_markCount, m_visSize;
	float m_range;
	char m_skyName[32];
	int m_modelCount, m_nodeCount, m_faceCount, m_lightSize;
	short m_extents[MAX_FACES][4];					// texture mins, then extents
	unsigned char m_kind[MAX_FACES];
};

#endif
