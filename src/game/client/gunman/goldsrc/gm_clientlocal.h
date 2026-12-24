// Shared by the files of gunman_clientengine.dll
#ifndef GM_CLIENTLOCAL_H
#define GM_CLIENTLOCAL_H

#include "gm_clientengine.h"
#include <string>
#include <vector>

#undef min
#undef max
template<class T> T min( T a, T b ) { return b < a ? b : a; }
template<class T> T max( T a, T b ) { return a < b ? b : a; }

extern const GmClientHost *g_host;
extern int g_width, g_height;

int G_MakeTexture( const unsigned char *rgba, int wide, int tall, bool smooth, float &umax, float &vmax );
void G_Draw( int texture, GmBlend blend, const GmQuad &quad );		// collects what can be drawn at once
void G_Flush();

// gm_clientengine.cpp. The headers of the original have to be there first.
#ifdef CL_ENTITYH
extern GmClientState s_state;
extern cl_entity_t s_entities[2], s_viewmodel;		// the world and the player; the weapon in the hand
void Printf( char *format, ... );
void DPrintf( char *format, ... );
void Angles( const float *angles, float *forward, float *right, float *up );
float RandomFloat( float low, float high );
long RandomLong( long low, long high );
float CvarFloat( char *name );
cvar_t *RegisterCvar( char *name, char *value, int flags );
void WeaponAnim( int sequence, int body );
const char *SpriteName( HSPRITE handle );

// gm_clienteffects.cpp
struct GmEffectFunctions							// of the client DLL
{
	void ( *HUD_TempEntUpdate )( double, double, double, struct tempent_s **, struct tempent_s **, int ( * )( cl_entity_t * ), void ( * )( struct tempent_s *, float ) );
	void ( *HUD_StudioEvent )( const struct mstudioevent_s *, const cl_entity_t * );
	void ( *HUD_DrawTransparentTriangles )( void );
	void ( *HUD_CreateEntities )( void );
	cl_entity_t *( *HUD_GetUserEntity )( int );
};
void X_Start( const GmEffectFunctions &functions, cl_enginefunc_t &engine, struct triangleapi_s &tri, struct efx_api_s &efx, struct event_api_s &event );
void X_LevelStart();
bool X_Message( int type, const char *name, const byte *data, int size );		// false: not an effect
void X_Frame();
void X_Draw( const GmDrawView &view );
void X_StudioEvent( int event, const char *options, const GmShown &entity );
void X_HandLight( const GmShown &hand );
#endif

// gm_clientvgui.cpp
void *V_Root();
void V_Start();
void V_Paint();
void V_ViewportPaintBackground( int extents[4] );					// calls E_HudRedraw
void E_HudRedraw();

#endif
