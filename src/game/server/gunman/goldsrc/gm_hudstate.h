#ifndef GM_HUDSTATE_H
#define GM_HUDSTATE_H

struct GmHudState
{
	int weapons;
	short health;
	unsigned char waterlevel;
	const char *viewmodel;
};
void GM_GetHudState( GmHudState &out );

struct GmLamp									// the player's flashlight, a light without a direction where he looks
{
	float origin[3], radius;
	int color;									// 0 to 255, the same for red, green and blue
};
bool GM_GetLamp( GmLamp &out );					// false: it is off

#endif
