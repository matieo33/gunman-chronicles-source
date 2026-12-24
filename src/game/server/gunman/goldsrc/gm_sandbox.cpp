// EXPERIMENT, not part of the port: the original's guns on a map that is not the original's (branch experiment/hl2-sandbox).
// The original code gets an empty map of its own, every trace against "the world" is answered by the host, the host says
// where the player is, and hidden stand-ins (monster_sandbox, tools/logic/sandbox.cpp) report what hits the host's things.
#include "gm_internal.h"
#include <string>

// An original map (version 30) with nothing in it but the world, a start, and the stand-ins
const void *GM_SandboxMap( int &size )
{
	static std::vector<char> map;
	std::string entities = "{\n\"classname\" \"worldspawn\"\n}\n{\n\"classname\" \"info_player_start\"\n\"origin\" \"0 0 0\"\n}\n";
	for ( int i = 0; i < GM_STANDINS; i++ )
		entities += "{\n\"classname\" \"monster_sandbox\"\n\"origin\" \"0 0 64\"\n}\n";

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

static const GmForeignWorld *s_world;
void GM_SetForeignWorld( const GmForeignWorld *world )
{
	s_world = world;
	SetForeign( world );
	if ( float *edge = (float *)ExportAddress( "g_flSandboxWorld" ) )
		*edge = world ? 16384.0f : 4096.0f;				// the original's own limit
}

static void Hurt( edict_t *target, float damage, int bits, const float *from )
{
	if ( s_world )
		s_world->Hurt( IndexOf( target ), damage, bits, from );
}

bool GM_SandboxStart()
{
	typedef void ( *HurtFunction )( edict_t *, float, int, const float * );
	HurtFunction *hurt = (HurtFunction *)ExportAddress( "g_pfnSandboxHurt" );
	if ( hurt )
		*hurt = Hurt;
	return hurt != NULL;
}

// The host moves the player. The original code only holds him where he is told to be.
void GM_SandboxPlayer( const GmSandboxPlayer &p )
{
	if ( !GM_PlayerJoined() )
		return;
	entvars_t &v = g_edicts[1].v;
	Copy( p.origin, v.origin );
	Copy( p.velocity, v.velocity );
	v.view_ofs[2] = p.eye;
	v.movetype = MOVETYPE_NOCLIP;						// no gravity and no walls of its own
	v.flags |= FL_GODMODE;								// the host counts his health
	v.flags = p.ground ? v.flags | FL_ONGROUND : v.flags & ~FL_ONGROUND;
	v.groundentity = g_edicts;
	v.health = p.health < 1 ? 1 : p.health;
	v.armorvalue = p.armor;
	LinkEdict( &g_edicts[1], false );
}

float GM_SandboxOwnDamage()							// counted even for gods: CBaseMonster::TakeDamage, combat.cpp:1204
{
	if ( !GM_PlayerJoined() )
		return 0;
	const float damage = g_edicts[1].v.dmg_take;
	g_edicts[1].v.dmg_take = 0;
	return damage;
}

void GM_SandboxGive( const char *item )
{
	typedef void ( *Function )( edict_t *, const char * );
	GmMath math;
	Function give = (Function)ExportAddress( "SandboxGive" );
	if ( give && GM_PlayerJoined() )
		give( &g_edicts[1], item );
}

void GM_SandboxDraw( const char *item )
{
	typedef void ( *Function )( edict_t *, const char * );
	GmMath math;
	Function draw = (Function)ExportAddress( "SandboxDraw" );
	if ( draw && GM_PlayerJoined() )
		draw( &g_edicts[1], item );
}

void GM_SandboxHands( bool away )
{
	typedef void ( *Function )( edict_t *, int );
	Function hands = (Function)ExportAddress( "SandboxHands" );
	if ( hands && GM_PlayerJoined() )
		hands( &g_edicts[1], away );
}

int GM_SandboxAmmo( const char *name, int count, int most )
{
	typedef int ( *Function )( edict_t *, const char *, int, int );
	GmMath math;
	Function ammo = (Function)ExportAddress( "SandboxAmmo" );
	return ammo && GM_PlayerJoined() ? ammo( &g_edicts[1], name, count, most ) : 0;
}

int GM_StandInEntities( int *indices )
{
	int count = 0;
	for ( int i = 2; i < GM_EntityCount() && count < GM_STANDINS; i++ )
	{
		const edict_t *e = GM_Entity( i );
		if ( !e->free && e->pvPrivateData && !strcmp( GM_String( e->v.classname ), "monster_sandbox" ) )
			indices[count++] = i;
	}
	return count;
}

// Puts a stand-in over something of the host, or with null takes it out of the world. It is never solid: the host's traces
// find the thing itself. Explosions and rockets that look for a target find the stand-in.
void GM_PlaceStandIn( int index, const float *origin, const float *mins, const float *maxs, GmStandKind kind )
{
	edict_t *e = GM_Entity( index );
	if ( !e || e->free )
		return;
	entvars_t &v = e->v;
	v.iuser1 = kind;
	v.takedamage = origin ? ( kind == GM_STAND_ENEMY ? DAMAGE_AIM : DAMAGE_YES ) : DAMAGE_NO;
	v.flags = origin && kind == GM_STAND_ENEMY ? v.flags | FL_MONSTER : v.flags & ~FL_MONSTER;
	if ( origin )
	{
		Copy( origin, v.origin );
		Copy( mins, v.mins );
		Copy( maxs, v.maxs );
		Sub( maxs, mins, v.size );
	}
	LinkEdict( e, false );
}
