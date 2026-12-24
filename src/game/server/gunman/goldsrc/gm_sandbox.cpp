// EXPERIMENT, not part of the port: the original's guns on a map that is not the original's (branch experiment/hl2-sandbox).
// The original code gets an empty map of its own, every trace against "the world" is answered by the host, the host says
// where the player is, and hidden stand-ins of type monster_generic take the damage meant for the host's creatures.
#include "gm_internal.h"
#include <string>

static const float STANDIN_HEALTH = 100000;

// An original map (version 30) with nothing in it but the world, a start, and the stand-ins
const void *GM_SandboxMap( int &size )
{
	static std::vector<char> map;
	std::string entities = "{\n\"classname\" \"worldspawn\"\n}\n{\n\"classname\" \"info_player_start\"\n\"origin\" \"0 0 0\"\n}\n";
	for ( int i = 0; i < GM_STANDINS; i++ )
		entities += "{\n\"classname\" \"monster_generic\"\n\"model\" \"models/scientist.mdl\"\n\"origin\" \"0 0 64\"\n}\n";

	const float plane[4] = { 0, 0, 1, 0 };
	const int planeType = 2, noTextures = 0;
	const short nodeData[10] = { -2, -2, -4096, -4096, -4096, 4096, 4096, 4096, 0, 0 };	// both sides: leaf 1
	const short clipData[2] = { -1, -1 };												// both sides: empty
	const int zero = 0;
	std::string lump[15];
	lump[0] = entities + '\0';
	lump[1].append( (const char *)plane, 16 ).append( (const char *)&planeType, 4 );
	lump[2].append( (const char *)&noTextures, 4 );
	lump[5].append( (const char *)&zero, 4 ).append( (const char *)nodeData, 20 );
	lump[9].append( (const char *)&zero, 4 ).append( (const char *)clipData, 4 );
	for ( int contents = -2; contents <= -1; contents++ )								// leaf 0 solid, leaf 1 empty
	{
		char leaf[28] = { 0 };
		const int visofs = -1;
		memcpy( leaf, &contents, 4 );
		memcpy( leaf + 4, &visofs, 4 );
		lump[10].append( leaf, 28 );
	}
	struct { float mins[3], maxs[3], origin[3]; int head[4], visleafs, firstface, faces; } world =
		{ { -16000, -16000, -16000 }, { 16000, 16000, 16000 }, { 0, 0, 0 }, { 0, 0, 0, 0 }, 1, 0, 0 };
	lump[14].append( (const char *)&world, sizeof( world ) );

	int directory[31] = { 30 };
	std::string body;
	for ( int i = 0; i < 15; i++ )
	{
		directory[1 + i * 2] = (int)( sizeof( directory ) + body.size() );
		directory[2 + i * 2] = (int)lump[i].size();
		body += lump[i];
		body.resize( ( body.size() + 3 ) & ~3 );
	}
	map.assign( (const char *)directory, (const char *)directory + sizeof( directory ) );
	map.insert( map.end(), body.begin(), body.end() );
	size = (int)map.size();
	return &map[0];
}

// The host moves the player. The original code only holds him where he is told to be.
void GM_SandboxPlayer( const float *origin, const float *velocity, bool onGround, float health, float armor )
{
	if ( !GM_PlayerJoined() )
		return;
	entvars_t &v = g_edicts[1].v;
	Copy( origin, v.origin );
	Copy( velocity, v.velocity );
	v.movetype = MOVETYPE_NOCLIP;						// no gravity and no walls of its own
	v.flags |= FL_GODMODE;
	v.flags = onGround ? v.flags | FL_ONGROUND : v.flags & ~FL_ONGROUND;
	v.groundentity = g_edicts;
	v.health = health < 1 ? 1 : health;
	v.armorvalue = armor;
	LinkEdict( &g_edicts[1], false );
}

int GM_StandInEntities( int *indices )
{
	int count = 0;
	for ( int i = 2; i < GM_EntityCount() && count < GM_STANDINS; i++ )
	{
		const edict_t *e = GM_Entity( i );
		if ( !e->free && e->pvPrivateData && !strcmp( GM_String( e->v.classname ), "monster_generic" ) )
			indices[count++] = i;
	}
	return count;
}

// Puts a stand-in over a creature of the host, or with null takes it out of the world
void GM_PlaceStandIn( int index, const float *origin, const float *mins, const float *maxs )
{
	edict_t *e = GM_Entity( index );
	if ( !e || e->free )
		return;
	entvars_t &v = e->v;
	v.nextthink = 0;									// no mind of its own
	v.movetype = MOVETYPE_NONE;
	v.modelindex = 0;									// shots meet the box, and nothing is drawn
	v.model = 0;
	v.effects |= EF_NODRAW;
	v.velocity[0] = v.velocity[1] = v.velocity[2] = 0;
	v.health = v.max_health = STANDIN_HEALTH;
	v.deadflag = DEAD_NO;
	v.solid = origin ? SOLID_SLIDEBOX : SOLID_NOT;
	v.takedamage = origin ? DAMAGE_AIM : DAMAGE_NO;
	v.flags = origin ? v.flags | FL_MONSTER : v.flags & ~FL_MONSTER;
	if ( origin )
	{
		Copy( origin, v.origin );
		Copy( mins, v.mins );
		Copy( maxs, v.maxs );
		for ( int i = 0; i < 3; i++ )
			v.size[i] = maxs[i] - mins[i];
	}
	LinkEdict( e, false );
}

float GM_TakeStandInDamage( int index )
{
	edict_t *e = GM_Entity( index );
	if ( !e || e->free )
		return 0;
	const float hurt = STANDIN_HEALTH - e->v.health;
	e->v.health = STANDIN_HEALTH;
	return hurt;
}
