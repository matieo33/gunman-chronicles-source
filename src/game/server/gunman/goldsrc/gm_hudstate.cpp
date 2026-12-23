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

// CL_LinkPlayers (10008FC0). The original does this in the client, with its copy of the same entities.
bool GM_GetLamp( GmLamp &out )
{
	edict_t *player = GM_Entity( 1 );
	const entvars_t &v = player->v;
	if ( !GM_PlayerJoined() )
		return false;
	if ( v.effects & EF_BRIGHTLIGHT )
	{
		Copy( v.origin, out.origin );
		out.origin[2] += 16;
		out.radius = 400;
		out.color = 250;
		return true;
	}
	if ( !( v.effects & EF_DIMLIGHT ) )
		return false;
	const double deg = 3.14159265358979323846 / 180, pitch = v.v_angle[0] * deg, yaw = v.v_angle[1] * deg;
	const float forward[3] = { (float)( cos( pitch ) * cos( yaw ) ), (float)( cos( pitch ) * sin( yaw ) ), (float)-sin( pitch ) };
	const float point[3] = { 0, 0, 0 };
	float start[3], end[3];
	for ( int i = 0; i < 3; i++ )
	{
		start[i] = v.origin[i] + v.view_ofs[i];
		end[i] = start[i] + forward[i] * 2000;
	}
	const GmMoveTrace trace = Move( start, point, point, end, 0, player, false );
	const float distance = trace.fraction * 2000;
	const float weaker = distance < 500 ? 1 : 500 / distance;
	// 10009E96: on a monster the light is at its origin. So it would be on crates with flag 512 in the model; the game has none.
	const bool monster = trace.ent && trace.ent->v.solid == SOLID_SLIDEBOX && GM_ModelKind( trace.ent->v.modelindex ) == GM_MODEL_STUDIO;
	Copy( monster ? trace.ent->v.origin : trace.endpos, out.origin );
	out.radius = 80;
	out.color = (int)( weaker * weaker * 255 );
	return true;
}
