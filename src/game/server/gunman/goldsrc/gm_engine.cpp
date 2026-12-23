// Loading the DLL, starting levels, the server frame. See gm_engine.h. Numbers are addresses in the retail hw.dll.
#include "gm_internal.h"

GmServer sv;
globalvars_t g_globals;
edict_t *g_edicts;

static enginefuncs_t s_functions;
static std::vector<edict_t> s_edicts;

bool GM_EngineReady() { return sv.ready; }
bool GM_LevelRunning() { return sv.running; }
double GM_LevelTime() { return sv.time; }
int GM_EntityCount() { return sv.running ? sv.count : 0; }
edict_t *GM_Entity( int i ) { return sv.running && i >= 0 && i < sv.count ? &g_edicts[i] : NULL; }

bool GM_EngineInit( const GmEngineHost *host, void *module )
{
	typedef void ( __stdcall *GiveFunctions )( enginefuncs_t *, globalvars_t * );
	typedef int ( *GetApi )( DLL_FUNCTIONS *, int );

	GmMath math;
	sv.host = host;
	if ( sv.ready )
		return true;
	if ( !LoadExports( module ) )
		return false;
	GiveFunctions give = (GiveFunctions)ExportAddress( "GiveFnptrsToDll" );
	APIFUNCTION2 api2 = (APIFUNCTION2)ExportAddress( "GetEntityAPI2" );
	GetApi api = (GetApi)ExportAddress( "GetEntityAPI" );
	NEW_DLL_FUNCTIONS_FN extra = (NEW_DLL_FUNCTIONS_FN)ExportAddress( "GetNewDLLFunctions" );
	if ( !give || ( !api && !api2 ) )
		return false;

	s_edicts.resize( GM_MAX_EDICTS );
	g_edicts = &s_edicts[0];
	memset( g_edicts, 0, sizeof( edict_t ) * GM_MAX_EDICTS );
	ServicesLevelReset();
	FillEngineFunctions( s_functions );
	give( &s_functions, &g_globals );
	if ( extra )
	{
		int version = NEW_DLL_FUNCTIONS_VERSION;
		extra( &sv.newdll, &version );
	}
	int version = INTERFACE_VERSION;
	if ( !( api2 && api2( &sv.dll, &version ) ) && !( api && api( &sv.dll, INTERFACE_VERSION ) ) )
	{
		Print( "The game DLL has another interface version (%d)\n", version );
		return false;
	}
	InfoSet( g_userinfo, "name", "Player" );
	sv.dll.pfnGameInit();
	FlushCommands();
	sv.ready = true;
	return true;
}

//-----------------------------------------------------------------------------
// The entities of the map
//-----------------------------------------------------------------------------
static bool NextToken( const char *&p, char *out, int size, bool &quoted )
{
	int n = 0;
	for ( ;; )
	{
		while ( *p && (unsigned char)*p <= ' ' )
			p++;
		if ( p[0] != '/' || p[1] != '/' )
			break;
		while ( *p && *p != '\n' )
			p++;
	}
	if ( !*p )
		return false;
	quoted = *p == '"';
	if ( quoted )
	{
		for ( p++; *p && *p != '"'; p++ )
		{
			if ( n < size - 1 )
				out[n++] = *p;
		}
		if ( *p )
			p++;
	}
	else if ( *p == '{' || *p == '}' )
		out[n++] = *p++;
	else
	{
		for ( ; (unsigned char)*p > ' ' && *p != '{' && *p != '}'; p++ )
		{
			if ( n < size - 1 )
				out[n++] = *p;
		}
	}
	out[n] = 0;
	return true;
}

// The class name comes before everything else, wherever it stands
static bool FindClassname( const char *p, char *out, int size )
{
	char key[256];
	bool quoted;
	while ( NextToken( p, key, sizeof( key ), quoted ) && ( quoted || key[0] != '}' ) )
	{
		if ( !NextToken( p, out, size, quoted ) )
			break;
		if ( !strcmp( key, "classname" ) )
			return true;
	}
	return false;
}

static void KeyValue( edict_t *ent, const char *classname, const char *key, const char *value )
{
	KeyValueData data;
	char k[256], v[2048], c[256];
	_snprintf( k, sizeof( k ) - 1, "%s", key );
	_snprintf( v, sizeof( v ) - 1, "%s", value );
	k[sizeof( k ) - 1] = v[sizeof( v ) - 1] = 0;
	if ( classname )
	{
		_snprintf( c, sizeof( c ) - 1, "%s", classname );
		c[sizeof( c ) - 1] = 0;
	}
	data.szClassName = classname ? c : NULL;
	data.szKeyName = k;
	data.szValue = v;
	data.fHandled = 0;
	sv.dll.pfnKeyValue( ent, &data );
}

// ED_ParseEdict (1005D3E0)
static void ParseEdict( const char *&p, edict_t *ent )
{
	char key[256], value[2048], classname[256];
	bool quoted, init = false;
	if ( ent != g_edicts )
		memset( &ent->v, 0, sizeof( ent->v ) );
	ent->v.pContainingEntity = ent;
	if ( FindClassname( p, classname, sizeof( classname ) ) )
	{
		KeyValue( ent, NULL, "classname", classname );
		init = InitClass( ent, classname );
		if ( !init && InitClass( ent, "custom" ) )
		{
			init = true;
			KeyValue( ent, classname, "customclass", classname );
		}
		if ( !init )
			Print( "Can't init %s\n", classname );
	}
	else
		classname[0] = 0;
	while ( NextToken( p, key, sizeof( key ), quoted ) && ( quoted || key[0] != '}' ) )
	{
		for ( size_t n = strlen( key ); n && key[n - 1] == ' '; )
			key[--n] = 0;
		if ( !NextToken( p, value, sizeof( value ), quoted ) )
			break;
		if ( !strcmp( value, classname ) )
			continue;
		if ( !strcmp( key, "angle" ) )
		{
			float yaw = (float)atof( value );
			if ( yaw >= 0 )
				_snprintf( value, sizeof( value ) - 1, "%f %f %f", ent->v.angles[0], yaw, ent->v.angles[2] );
			else
				strcpy( value, (int)yaw == -1 ? "-90 0 0" : "90 0 0" );
			strcpy( key, "angles" );
		}
		KeyValue( ent, classname, key, value );
	}
	if ( !init )
	{
		ent->free = 1;
		ent->serialnumber++;
	}
}

// ED_LoadFromFile (1005D680)
static void LoadEntities()
{
	const char *p = WorldEntities();
	char token[256];
	bool quoted, first = true;
	g_globals.time = (float)sv.time;
	while ( NextToken( p, token, sizeof( token ), quoted ) )
	{
		if ( token[0] != '{' )
		{
			Print( "ED_LoadFromFile: found %s when expecting {\n", token );
			return;
		}
		edict_t *ent = g_edicts;
		if ( first )
		{
			ReleasePrivate( ent );
			ent->free = 0;
			ent->v.pContainingEntity = ent;
		}
		else
			ent = AllocEdict();
		first = false;
		ParseEdict( p, ent );
		if ( ent->free )
			continue;
		if ( g_globals.deathmatch != 0 && ( ent->v.spawnflags & SF_NOTINDEATHMATCH ) )
			FreeEdict( ent );
		else if ( !ent->v.classname )
		{
			Print( "No classname for entity %d\n", IndexOf( ent ) );
			FreeEdict( ent );
		}
		else if ( sv.dll.pfnSpawn( ent ) < 0 || ( ent->v.flags & FL_KILLME ) )
			FreeEdict( ent );
	}
}

// The decals that belong to the map, on a level that was here before. Their entities put them on the walls once and are gone
// then; the original keeps the walls in its saved level. CDecal in dlls/world.cpp
static void PlaceMapDecals()
{
	const char *p = WorldEntities();
	char token[256], key[256] = "", texture[64];
	float origin[3];
	bool quoted, wanted = false, named = false, isKey = true;
	while ( NextToken( p, token, sizeof( token ), quoted ) )
	{
		if ( !quoted && token[0] == '{' )
		{
			wanted = named = false;
			isKey = true;
			texture[0] = 0;
			Clear( origin );
		}
		else if ( !quoted && token[0] == '}' )
		{
			if ( !wanted || named || !texture[0] )
				continue;
			const float point[3] = { 0, 0, 0 }, five[3] = { 5, 5, 5 };
			float start[3], end[3];
			Sub( origin, five, start );
			Add( origin, five, end );
			edict_t *hit = Move( start, point, point, end, 1, NULL, false ).ent;
			sv.host->Decal( texture, origin, IndexOf( hit ), hit ? hit->v.modelindex : 0 );
		}
		else
		{
			if ( isKey )
				strcpy( key, token );
			else if ( !strcmp( key, "classname" ) )
				wanted = !strcmp( token, "infodecal" );
			else if ( !strcmp( key, "targetname" ) )
				named = true;
			else if ( !strcmp( key, "texture" ) )
				strncpy( texture, token, sizeof( texture ) - 1 )[sizeof( texture ) - 1] = 0;
			else if ( !strcmp( key, "origin" ) )
				sscanf( token, "%f %f %f", &origin[0], &origin[1], &origin[2] );
			isKey = !isKey;
		}
	}
}

//-----------------------------------------------------------------------------
// Levels
//-----------------------------------------------------------------------------
static char s_oldmap[64], s_landmark[64];

// SV_SpawnServer (10085EA0)
static bool SpawnServer( const char *map, const char *startspot, const void *bsp, int size )
{
	if ( !WorldLoad( bsp, size ) )
	{
		Print( "%s is not a map of the original game\n", map );
		return false;
	}
	ServicesLevelReset();
	for ( int i = 0; i < GM_MAX_EDICTS; i++ )
	{
		int serial = g_edicts[i].serialnumber;
		memset( &g_edicts[i], 0, sizeof( edict_t ) );
		g_edicts[i].serialnumber = serial;
		g_edicts[i].v.pContainingEntity = &g_edicts[i];
	}
	strncpy( sv.map, map, sizeof( sv.map ) - 1 );
	strncpy( sv.startspot, startspot, sizeof( sv.startspot ) - 1 );
	memset( sv.lightstyles, 0, sizeof( sv.lightstyles ) );
	sv.change = sv.joined = false;
	sv.count = 2;								// the world and the player
	sv.viewentity = 1;
	sv.time = 1;
	sv.frametime = 0;
	g_physinfo[0] = 0;
	g_groupmask = g_groupop = 0;

	int skill = (int)( CvarFloat( "skill" ) + 0.5 );
	CvarSet( "skill", skill < 1 ? "0" : skill == 1 ? "1" : skill == 2 ? "2" : "3" );
	if ( CvarFloat( "coop" ) != 0 )
		CvarSet( "deathmatch", "0" );

	const char *base = g_globals.pStringBase;
	memset( &g_globals, 0, sizeof( g_globals ) );
	g_globals.pStringBase = base;
	g_globals.time = 1;
	g_globals.maxClients = 1;
	g_globals.maxEntities = GM_MAX_EDICTS;
	g_globals.deathmatch = CvarFloat( "deathmatch" );
	g_globals.coop = CvarFloat( "coop" );
	g_globals.trace_ent = g_edicts;

	char name[80];
	_snprintf( name, sizeof( name ) - 1, "maps/%s.bsp", map );
	PrecacheModel( name );
	for ( int i = 1; i < BrushModelCount(); i++ )
	{
		char sub[16];
		_snprintf( sub, sizeof( sub ) - 1, "*%d", i );
		PrecacheModel( sub );
	}
	edict_t *world = g_edicts;
	world->v.model = (int)( GM_ModelName( 1 ) - base );
	world->v.modelindex = 1;
	world->v.solid = SOLID_BSP;
	world->v.movetype = MOVETYPE_PUSH;
	g_globals.mapname = AllocString( map );
	g_globals.startspot = AllocString( startspot );
	return true;
}

// SV_ActivateServer (10085C60)
static void ActivateServer( bool fresh )
{
	CvarSet( "sv_newunit", "0" );
	sv.dll.pfnServerActivate( g_edicts, sv.count, 1 );
	sv.running = true;
	sv.frametime = fresh ? 0.1 : 0.001;			// lets things settle
	g_globals.frametime = (float)sv.frametime;
	Physics();
	if ( fresh )
		Physics();
	FlushCommands();
}

bool GM_LevelStart( const char *map, const void *bsp, int size, GmStart how )
{
	GmMath math;
	if ( !sv.ready )
		return false;
	GM_LevelEnd();
	if ( how == GM_START_NEW )
	{
		SaveReset();
		sv.dll.pfnResetGlobalState();
	}
	if ( !SpawnServer( map, how == GM_START_CHANGE ? s_landmark : "", bsp, size ) )
		return false;
	if ( how == GM_START_NEW )
	{
		LoadEntities();
		ActivateServer( true );
		return true;
	}
	if ( how == GM_START_LOAD )
	{
		RestoreGlobals();
		if ( !LoadLevelState( map, true ) )
			return false;
		ActivateServer( false );
		PlaceMapDecals();
		return true;
	}
	// Host_Changelevel2_f (100439D0)
	bool fresh = !LoadLevelState( map, false );
	if ( fresh )
		LoadEntities();
	LoadAdjacentEntities( s_oldmap, s_landmark );
	g_globals.time = (float)sv.time;
	if ( fresh && CvarFloat( "sv_newunit" ) != 0 )
		SaveReset();
	ActivateServer( false );
	if ( !fresh )
		PlaceMapDecals();
	return true;
}

void GM_LevelEnd()
{
	if ( !g_edicts || !sv.count )
		return;
	GmMath math;
	if ( sv.running )
	{
		strcpy( s_oldmap, sv.map );
		strcpy( s_landmark, sv.changespot );
		sv.dll.pfnServerDeactivate();
	}
	sv.running = sv.joined = false;
	for ( int i = 0; i < sv.count; i++ )
	{
		UnlinkEdict( &g_edicts[i] );
		ReleasePrivate( &g_edicts[i] );
		g_edicts[i].free = 1;
	}
	sv.count = 0;
	sv.change = false;
	sv.changemap[0] = sv.changespot[0] = 0;
	WorldClear();
}

bool GM_ChangePending( const char **map, const char **landmark )
{
	*map = sv.changemap;
	*landmark = sv.changespot;
	return sv.running && sv.change;
}

void GM_CancelChange() { sv.change = false; }

// SV_Frame
void GM_Frame( float frametime )
{
	if ( !sv.running )
		return;
	GmMath math;
	sv.frametime = frametime;
	g_globals.frametime = frametime;
	Physics();
	sv.time += frametime;
	FlushCommands();
}

// SV_CleanupEnts (10084A50): what only counts for the frame that was just shown. Without this a monster that has played a
// script keeps EF_NOINTERP and jerks from place to place for the rest of the map.
void GM_FrameShown()
{
	for ( int i = 1; sv.running && i < sv.count; i++ )
	{
		if ( g_edicts[i].v.effects & EF_MUZZLEFLASH )
			RememberFlash( i );
		g_edicts[i].v.effects &= ~( EF_MUZZLEFLASH | EF_NOINTERP );
	}
}
