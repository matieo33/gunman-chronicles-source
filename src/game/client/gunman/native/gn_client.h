// The native trial on the client
#ifndef GN_CLIENT_H
#define GN_CLIENT_H

class IMaterial;

IMaterial *GN_Material( const char *texture, bool additive, bool hud, int frame = 0 );	// of a sprite, as the original shows it
void GN_DrawEffects();
float GN_Kick();											// of the player's own shots, degrees up are negative
float GN_Bob();												// gm_view.cpp: V_CalcBob
const QAngle &GM_AimHelp();									// gm_hud.cpp

#endif
