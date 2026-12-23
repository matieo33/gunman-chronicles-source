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

private:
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
	int m_nodeCount, m_faceCount, m_lightSize;
	short m_extents[MAX_FACES][4];					// texture mins, then extents
	unsigned char m_kind[MAX_FACES];
};

#endif
