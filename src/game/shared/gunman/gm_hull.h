// GoldSrc collision trees and the original engine's trace through them.
//
// The converted map carries the original trees (see MAP_PORTING.md). Players are traced against those instead of
// Source brushes, so walls, clip brushes, edges and corners behave as in the original engine, for every hull size.
// No Source headers here: the movement test tool uses this file too.
#ifndef GM_HULL_H
#define GM_HULL_H

enum { GM_EMPTY = -1, GM_SOLID = -2, GM_WATER = -3, GM_SLIME = -4, GM_LAVA = -5, GM_TRANSLUCENT = -15, GM_LADDER = -16 };

// The next three have the same layout as in the original SDK (and in its map files): pm_shared.c reads them directly.
struct GmPlane
{
	float normal[3], dist;
	unsigned char type, signbits, pad[2];
};
struct GmClipNode
{
	int plane;
	short children[2];			// below 0: contents
};
struct GmHull
{
	const GmClipNode *nodes;
	const GmPlane *planes;
	int first, last;
	float mins[3], maxs[3];
};

struct GmTrace
{
	int allsolid, startsolid, inopen, inwater;
	float fraction, endpos[3], normal[3], dist;
};

class CGmCollision
{
public:
	CGmCollision() : m_data( 0 ), m_size( 0 ), m_hull0( 0 ), m_modelCount( 0 ) {}
	~CGmCollision() { Clear(); }

	void Clear();
	// The original map file, or the part of it that the converter keeps. False when it is damaged.
	bool Load( const void *bsp, int size );
	const void *Lump( int number, int &size ) const;
	bool IsLoaded() const { return m_modelCount > 0; }
	int ModelCount() const { return m_modelCount; }

	// hull: 0 point, 1 standing (32x32x72), 2 large (64x64x64), 3 crouched (32x32x36), as in the map file.
	// False where the map compiler wrote no such hull.
	bool GetHull( int model, int hull, GmHull &out ) const;
	void GetBounds( int model, float mins[3], float maxs[3] ) const;

private:
	char *m_data;
	int m_size;
	GmClipNode *m_hull0;
	const GmPlane *m_planes;
	const GmClipNode *m_clipnodes;
	int m_nodeCount, m_clipCount;
	const struct GmModel *m_models;
	int m_modelCount;
};

// The original map inside a file: a converted map (the GMHL game lump), or an original map itself. Null if there is none.
// "LCNG" instead: only the collision trees, which a native map has.
const void *GM_FindMap( const void *file, int size, int &mapSize, const char *lump = "LHMG" );

// A box as a hull, for entities without a brush model.
struct GmBoxHull
{
	GmClipNode nodes[6];
	GmPlane planes[6];
	GmHull hull;
	void Set( const float mins[3], const float maxs[3] );
};

int GM_HullContents( const GmHull &hull, int node, const float p[3] );

// Move a point through a hull, as the player movement does it: fraction is 0 when the start is in solid.
void GM_TraceHull( const GmHull &hull, const float start[3], const float end[3], GmTrace &trace );
// The same for everything else on the server. The engine has a second copy of the code for that: it steps back
// further when it ends up inside a wall, and leaves the fraction alone when the start is in solid.
void GM_TraceHullServer( const GmHull &hull, const float start[3], const float end[3], GmTrace &trace );

#endif
