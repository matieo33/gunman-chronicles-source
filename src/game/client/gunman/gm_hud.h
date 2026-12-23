// The original client DLL (HUD, weapon selection, menus, view) in Source. See goldsrc/gm_clientengine.h.
#ifndef GM_HUD_H
#define GM_HUD_H

#include "goldsrc/gm_clientengine.h"

const GmClientEngine *GM_Client();								// null when the original client DLL is not there
bool GM_ClientView( C_BasePlayer *player, Vector &eye );		// where his eyes are, and shows the weapon in his hand

// gm_hud_draw.cpp
int GM_HudMakeTexture( const unsigned char *rgba, int wide, int tall, bool smooth );
void GM_HudFreeTexture( int texture );
void GM_HudDraw( int texture, GmBlend blend, const GmQuad *quads, int count );
void GM_HudDrawInit();
void GM_HudDrawLevel();
void GM_HudDrawShutdown();

// gm_model.cpp
void GM_ShowViewModel( const GmClientView &view );
void GM_SetLamp( const Vector &origin, float radius, int color );	// the flashlight; color 0: off

#endif
