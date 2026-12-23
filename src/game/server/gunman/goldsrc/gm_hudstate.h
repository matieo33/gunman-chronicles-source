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

#endif
