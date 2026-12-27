// The original client DLL (HUD, weapon selection, menus, view) in Source. See goldsrc/gm_clientengine.h.
#ifndef GM_HUD_H
#define GM_HUD_H

#include "goldsrc/gm_clientengine.h"
#include "gm_light.h"

const GmClientEngine *GM_Client();								// null when the original client DLL is not there
bool GM_HasHud();
bool GM_ClientView( C_BasePlayer *player, Vector &eye, QAngle *angles );	// where his eyes are and look to, and shows the weapon in his hand

// gm_loading.cpp
bool GM_PaintLoading( int wide, int tall );						// the original's loading screen, if it is the time for it
void GM_ForgetPicture();										// the game is over: the next one begins without a last picture

// gm_hud_draw.cpp
int GM_HudMakeTexture( const unsigned char *rgba, int wide, int tall, bool smooth );
void GM_HudChangeTexture( int texture, const unsigned char *rgba );	// of the same size
void GM_HudFreeTexture( int texture );
void GM_HudDraw( int texture, GmBlend blend, const GmQuad *quads, int count );
void GM_HudDrawScreen( int texture, const GmQuad &quad, int wide, int tall, bool holes = false );	// from another panel than the HUD's
void GM_HudDrawInit();
void GM_HudDrawLevel();
void GM_HudDrawShutdown();

void GM_BeginDrawWorld();										// around GM_DrawWorld
void GM_DrawWorld( int texture, GmBlend blend, bool behind, const GmVertex *vertices, int count );
void GM_EndDrawWorld();

// gm_effects.cpp
struct GmLink;
const GmLink *GM_Link();										// null when server.dll is not Gunman's
void GM_FillEffectHost( GmClientHost &host );
void GM_Decal( const char *name, int entity, const float *position, bool ofmap );
bool GM_ShownPoints( C_BaseEntity *entity, GmShown &out );

// gm_model.cpp
C_BaseEntity *GM_ViewModel();
void GM_ShowEffectModels( const GmEffectModel *models, int count );
void GM_SetModelLights( const GmEffectLight *lights, int count );
void GM_ShowViewModel( const GmClientView &view );
void GM_ViewModelEvents();								// after the effects of the frame: fire at the muzzle
void GM_LightWalls( int model, const Vector &origin, const Vector &eye, GmLitWall wall, void *data );	// CGmLight::Walls with the lights of now
void GM_Water( int model, const Vector &eye, float height, float up, float wave, GmLitWall wall, void *data );	// CGmLight::Water at this time
const CGmLight *GM_MapLight();				// NULL on a map that is not the original's
int GM_WaterLevel();											// 3: the eyes are under water
void GM_DrawWater( class C_BaseEntity *entity, bool adds = false, float wave = 0 );					// the liquid of an entity, or of the world (NULL)
void GM_SetLamp( const Vector &origin, float radius, int color );	// the flashlight; color 0: off

#endif
