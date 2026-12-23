// What the engine told the client about its player each frame, besides the messages (dlls/client.cpp, UpdateClientData).
#include "gm_internal.h"
#include "gm_hudstate.h"

void GM_GetHudState( GmHudState &out )
{
	const entvars_t &v = GM_Entity( 1 )->v;
	out.weapons = v.weapons;
	out.health = (short)v.health;
	out.waterlevel = (unsigned char)v.waterlevel;
	out.viewmodel = GM_String( v.viewmodel );
}
