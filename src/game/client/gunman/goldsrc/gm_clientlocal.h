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

// gm_clientvgui.cpp
void *V_Root();
void V_Start();
void V_Paint();
void V_ViewportPaintBackground( int extents[4] );					// calls E_HudRedraw
void E_HudRedraw();

#endif
