// Shared by gm_clienteffects.cpp (what happens) and gm_clientdraw.cpp (particles, beams, and how all of it looks)
#ifndef GM_CLIENTEFFECTS_H
#define GM_CLIENTEFFECTS_H

#include <math.h>
#include <string.h>
#include <string>
#include <vector>
#include "wrect.h"
#include "cl_dll.h"
#include "const.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "cvardef.h"
#include "triangleapi.h"
#include "r_efx.h"
#include "beamdef.h"
#include "particledef.h"
#include "event_api.h"
#include "gm_clientlocal.h"
#include "gunman/gm_link.h"

struct GmSpriteFrame { int width, height, texture; float up, down, left, right; std::vector<unsigned char> pixels; };	// texture -1: not made yet
struct model_s									// opaque for the client DLL
{
	char name[64];
	int index, kind, frames;					// kind: GmModelType. index: of the server, or from 4096 on
	bool loaded;
	int type;									// of a sprite: how it turns to the eye
	int bodies;									// of a studio model
	float mins[3], maxs[3];
	unsigned char palette[256][4];
	std::vector<GmSpriteFrame> pictures;
};

inline float Dot3( const float *a, const float *b ) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline void Copy3( const float *a, float *b ) { b[0] = a[0]; b[1] = a[1]; b[2] = a[2]; }
inline void Set3( float *a, float x, float y, float z ) { a[0] = x; a[1] = y; a[2] = z; }
inline void Sub3( const float *a, const float *b, float *c ) { for ( int i = 0; i < 3; i++ ) c[i] = a[i] - b[i]; }
inline void Ma3( const float *a, float s, const float *b, float *c ) { for ( int i = 0; i < 3; i++ ) c[i] = a[i] + b[i] * s; }
inline float Length3( const float *a ) { return sqrtf( Dot3( a, a ) ); }
inline float Normalize3( float *a )
{
	const float length = Length3( a );
	if ( length )
		for ( int i = 0; i < 3; i++ )
			a[i] /= length;
	return length;
}
inline double Now() { return s_state.time; }

// gm_clienteffects.cpp
extern const GmEffectFunctions *g_client;
extern std::vector<cl_entity_t *> g_visible;	// what is drawn in this frame besides the entities of the server
const GmLink *Link();							// null when there is no level
model_s *Model( int index );					// null: there is none
model_s *FindModel( const char *name, int *index );
GmSpriteFrame *Picture( model_s *model, int frame );
cl_entity_t *Entity( int index );				// as it is now; null: there is none. Below 0: from the client DLL
void ParticleTrace( const float *start, const float *end, int hull, int flags, GmLinkTrace &out );

// gm_clientdraw.cpp
extern unsigned char g_palette[256][3];
void D_Start( triangleapi_t &tri, efx_api_t &efx );
void D_LevelStart();
void D_Frame();									// moves the particles, forgets the old picture
void D_Draw( const GmDrawView &view );
particle_t *NewParticle();						// or null
particle_t *NewStreak();
void RemoveBeamsOf( int entity );

#endif
