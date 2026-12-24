// The functions the DLL calls (enginefuncs_t), and what stands behind them: strings, models, cvars, messages, random
// numbers, the DLL's own exports. Behaviour follows the retail hw.dll.
#include "gm_internal.h"
#include "original/engine/event_args.h"

//-----------------------------------------------------------------------------
// Math
//-----------------------------------------------------------------------------
float Normalize( float *v )
{
	float length = Length( v );
	if ( length )
		Scaled( v, 1 / length, v );
	return length;
}

void AngleVectorsGM( const float *angles, float *forward, float *right, float *up )
{
	const double unit = 3.14159265358979323846 * 2 / 360;
	float yaw = (float)( angles[1] * unit ), pitch = (float)( angles[0] * unit ), roll = (float)( angles[2] * unit );
	float sy = (float)sin( yaw ), cy = (float)cos( yaw ), sp = (float)sin( pitch ), cp = (float)cos( pitch ), sr = (float)sin( roll ), cr = (float)cos( roll );
	if ( forward )
	{
		forward[0] = cp * cy;
		forward[1] = cp * sy;
		forward[2] = -sp;
	}
	if ( right )
	{
		right[0] = -1 * sr * sp * cy + -1 * cr * -sy;
		right[1] = -1 * sr * sp * sy + -1 * cr * cy;
		right[2] = -1 * sr * cp;
	}
	if ( up )
	{
		up[0] = cr * sp * cy + -sr * -sy;
		up[1] = cr * sp * sy + -sr * cy;
		up[2] = cr * cp;
	}
}

float AngleMod( float a ) { return (float)( ( 360.0 / 65536 ) * ( (int)( a * ( 65536 / 360.0 ) ) & 65535 ) ); }

float VecToYaw( const float *v )
{
	if ( v[1] == 0 && v[0] == 0 )
		return 0;
	float yaw = (float)(int)( atan2( v[1], v[0] ) * 180 / 3.14159265358979323846 );
	return yaw < 0 ? yaw + 360 : yaw;
}

static void VecToAngles( const float *v, float *angles )
{
	float yaw, pitch;
	if ( v[1] == 0 && v[0] == 0 )
	{
		yaw = 0;
		pitch = v[2] > 0 ? 90.0f : 270.0f;
	}
	else
	{
		yaw = (float)( atan2( v[1], v[0] ) * 180 / 3.14159265358979323846 );
		if ( yaw < 0 )
			yaw += 360;
		float flat = (float)sqrt( v[0] * v[0] + v[1] * v[1] );
		pitch = (float)( atan2( v[2], flat ) * 180 / 3.14159265358979323846 );
		if ( pitch < 0 )
			pitch += 360;
	}
	angles[0] = pitch;
	angles[1] = yaw;
	angles[2] = 0;
}

// ran1 of Numerical Recipes, 1005CA20
static long s_seed, s_iy, s_iv[32];
static long Ran1()
{
	const long IA = 16807, IM = 2147483647, IQ = 127773, IR = 2836;
	long k;
	int j;
	if ( s_seed <= 0 || !s_iy )
	{
		s_seed = -s_seed < 1 ? 1 : -s_seed;
		for ( j = 32 + 7; j >= 0; j-- )
		{
			k = s_seed / IQ;
			s_seed = IA * ( s_seed - k * IQ ) - IR * k;
			if ( s_seed < 0 )
				s_seed += IM;
			if ( j < 32 )
				s_iv[j] = s_seed;
		}
		s_iy = s_iv[0];
	}
	k = s_seed / IQ;
	s_seed = IA * ( s_seed - k * IQ ) - IR * k;
	if ( s_seed < 0 )
		s_seed += IM;
	j = s_iy / ( 1 + ( IM - 1 ) / 32 );
	s_iy = s_iv[j];
	s_iv[j] = s_seed;
	return s_iy;
}

static float RandomFloat( float low, float high )
{
	float f = (float)( 4.6566128730774e-10 * Ran1() );
	if ( f > 1.0f - 1.2e-7f )
		f = 1.0f - 1.2e-7f;
	return f * ( high - low ) + low;
}

long RandomLong( long low, long high )
{
	const unsigned long range = high - low + 1;
	if ( (long)range <= 0 )
		return low;
	const unsigned long limit = 0x7fffffff - ( 0x80000000 % range );
	unsigned long n;
	do
		n = Ran1();
	while ( n > limit );
	return low + n % range;
}

//-----------------------------------------------------------------------------
// Strings. Offsets are relative to s_strings; offset 0 is the empty string. The DLL also makes offsets of its own
// constants, which lie elsewhere: any distance fits into 32 bits.
//-----------------------------------------------------------------------------
static const int STRING_POOL = 4 << 20;
static char *s_strings;
static int s_stringUsed;
static std::vector<char *> s_extraStrings;

static char *NewString( int size )
{
	if ( s_stringUsed + size <= STRING_POOL )
	{
		s_stringUsed += size;
		return s_strings + s_stringUsed - size;
	}
	char *p = (char *)malloc( size );
	s_extraStrings.push_back( p );
	return p;
}

// ED_NewString: \n becomes a new line, any other \x a single backslash
int AllocString( const char *text )
{
	if ( !text )
		return 0;
	int length = (int)strlen( text );
	char *start = NewString( length + 1 ), *out = start;
	for ( int i = 0; i < length; i++ )
	{
		if ( text[i] == '\\' && i < length - 1 )
			*out++ = text[++i] == 'n' ? '\n' : '\\';
		else
			*out++ = text[i];
	}
	*out = 0;
	return (int)( start - s_strings );
}

const char *GM_String( int offset ) { return s_strings + offset; }

//-----------------------------------------------------------------------------
// Models
//-----------------------------------------------------------------------------
struct Model
{
	char name[64];
	GmModelType type;
	float mins[3], maxs[3];
	int frames;
	char *data;
};
static Model s_models[2048];					// 512 in the original; number 0 is "none"
static int s_modelCount;

const char *GM_ModelName( int i ) { return i > 0 && i < s_modelCount ? s_models[i].name : ""; }
GmModelType GM_ModelKind( int i ) { return i > 0 && i < s_modelCount ? s_models[i].type : GM_MODEL_NONE; }
const char *StudioFile( int i ) { return GM_ModelKind( i ) == GM_MODEL_STUDIO ? s_models[i].data : NULL; }

static int FindModel( const char *name )
{
	if ( name && name[0] )
	{
		for ( int i = 1; i < s_modelCount; i++ )
		{
			if ( !_stricmp( s_models[i].name, name ) )
				return i;
		}
	}
	return 0;
}

int PrecacheModel( const char *name )
{
	if ( !name )
		return 0;
	if ( *name == '!' )								// "client may have it changed"
		name++;
	int i = FindModel( name );
	if ( i || !name[0] )
		return i;
	if ( s_modelCount == (int)( sizeof( s_models ) / sizeof( s_models[0] ) ) )
	{
		Print( "PF_precache_model: '%s' overflow\n", name );
		return 0;
	}
	Model &m = s_models[s_modelCount];
	memset( &m, 0, sizeof( m ) );
	strncpy( m.name, name, sizeof( m.name ) - 1 );
	const char *ext = strrchr( name, '.' );
	if ( name[0] == '*' || ( ext && !_stricmp( ext, ".bsp" ) ) )
	{
		int number = name[0] == '*' ? atoi( name + 1 ) : 0;
		if ( number < 0 || number >= BrushModelCount() )
			return 0;
		m.type = GM_MODEL_BRUSH;
		ModelBounds( number, m.mins, m.maxs );
		for ( int k = 0; k < 3; k++ )				// the engine spreads the box by a unit when it loads the map
		{
			m.mins[k] -= 1;
			m.maxs[k] += 1;
		}
		return s_modelCount++;
	}
	int length = 0;
	m.data = sv.host->LoadFile( name, &length );
	if ( !m.data )
		Print( "Mod_NumForName: %s not found\n", name );	// the original stops here
	else if ( length > 44 && !memcmp( m.data, "IDSP", 4 ) )
	{
		const int *head = (const int *)m.data;
		m.type = GM_MODEL_SPRITE;
		m.frames = head[7];
		m.mins[0] = m.mins[1] = (float)( -head[5] / 2 );
		m.maxs[0] = m.maxs[1] = (float)( head[5] / 2 );
		m.mins[2] = (float)( -head[6] / 2 );
		m.maxs[2] = (float)( head[6] / 2 );
	}
	else if ( length > 244 && !memcmp( m.data, "IDST", 4 ) )
	{
		const int parts = *(const int *)( m.data + 204 ), offset = *(const int *)( m.data + 208 );
		m.type = GM_MODEL_STUDIO;
		m.frames = 1;
		for ( int k = 0; k < parts && offset + ( k + 1 ) * 76 <= length; k++ )
			m.frames *= *(const int *)( m.data + offset + k * 76 + 64 );
	}
	else
		Print( "%s has an unknown format\n", name );
	return s_modelCount++;							// a missing file still gets its number, the entity stays invisible
}

void ServicesLevelReset()
{
	for ( int i = 1; i < s_modelCount; i++ )
	{
		if ( s_models[i].data )
			sv.host->FreeFile( s_models[i].data );
	}
	memset( s_models, 0, sizeof( s_models[0] ) );
	s_modelCount = 1;
	for ( size_t i = 0; i < s_extraStrings.size(); i++ )
		free( s_extraStrings[i] );
	s_extraStrings.clear();
	if ( !s_strings )
		s_strings = (char *)malloc( STRING_POOL );
	s_strings[0] = 0;
	s_stringUsed = 1;
	g_globals.pStringBase = s_strings;
}

//-----------------------------------------------------------------------------
// Cvars: the engine's own, with the values hw.dll starts with, and those of the DLL
//-----------------------------------------------------------------------------
static cvar_t *s_cvars;

static cvar_t *FindCvar( const char *name )
{
	for ( cvar_t *v = s_cvars; v; v = v->next )
	{
		if ( !_stricmp( v->name, name ) )
			return v;
	}
	return NULL;
}

static void SetCvar( cvar_t *v, const char *value )
{
	const bool changed = strcmp( v->string, value ) != 0;
	char *copy = _strdup( value );					// "value" may be the old string
	free( v->string );
	v->string = copy;
	v->value = (float)atof( copy );
	if ( changed )
		sv.host->CvarChanged( v->name, v->string );
}

static void RegisterCvar( cvar_t *v )
{
	if ( FindCvar( v->name ) )
	{
		Print( "Can't register variable %s, already defined\n", v->name );
		return;
	}
	v->string = _strdup( v->string );
	v->value = (float)atof( v->string );
	v->next = s_cvars;
	s_cvars = v;
}

static void RegisterEngineCvars()
{
	static const char *const list[] = { "sv_aim", "1", "sv_gravity", "800", "sv_bounce", "1", "sv_stepsize", "18", "sv_stopspeed", "100",
		"sv_friction", "4", "sv_maxvelocity", "2000", "sv_zmax", "4096", "sv_wateramp", "0", "edgefriction", "2", "sv_maxspeed", "320",
		"sv_accelerate", "10", "sv_airaccelerate", "10", "sv_wateraccelerate", "10", "sv_waterfriction", "1", "sv_rollangle", "2",
		"sv_rollspeed", "200", "skill", "1", "deathmatch", "0", "coop", "0", "violence_hblood", "1", "violence_ablood", "1", "violence_hgibs", "1",
		"violence_agibs", "1", "mp_footsteps", "1", "sv_language", "0", "mp_consistency", "1", "suitvolume", "0.25", "room_type", "0",
		"sv_cheats", "0", "sv_skyname", "desert", "sv_newunit", "0", "sv_clienttrace", "1", "v_dark", "0", "sv_skyvec_x", "0", "sv_skyvec_y", "0",
		"sv_skyvec_z", "0", "sv_skycolor_r", "0", "sv_skycolor_g", "0", "sv_skycolor_b", "0", "developer", "0" };
	static cvar_t cvars[sizeof( list ) / sizeof( list[0] ) / 2];
	for ( int i = 0; i < (int)( sizeof( cvars ) / sizeof( cvars[0] ) ); i++ )
	{
		cvars[i].name = (char *)list[i * 2];
		cvars[i].string = (char *)list[i * 2 + 1];
		RegisterCvar( &cvars[i] );
	}
}

const char *CvarString( const char *name ) { cvar_t *v = FindCvar( name ); return v ? v->string : ""; }
float CvarFloat( const char *name ) { cvar_t *v = FindCvar( name ); return v ? v->value : 0; }

void CvarSet( const char *name, const char *value )
{
	cvar_t *v = FindCvar( name );
	if ( v )
		SetCvar( v, value );
	else
		Print( "Cvar_Set: variable %s not found\n", name );
}

static void CvarSetFloat( const char *name, float value )
{
	char text[64];
	_snprintf( text, sizeof( text ) - 1, "%f", value );
	text[sizeof( text ) - 1] = 0;
	CvarSet( name, text );
}

void GM_SetEngineCvar( const char *name, const char *value ) { CvarSet( name, value ); }
const char *GM_EngineCvar( const char *name ) { return CvarString( name ); }

//-----------------------------------------------------------------------------
// Console: lines wait here until the end of the frame, or until the DLL asks for them to be run
//-----------------------------------------------------------------------------
static std::vector<char> s_commands;
static char s_line[1024], s_args[80][256];
static int s_argc;

static void Tokenize( const char *line )
{
	s_argc = 0;
	const char *p = line;
	s_line[0] = 0;
	while ( s_argc < 80 )
	{
		while ( *p && (unsigned char)*p <= ' ' )
			p++;
		if ( !*p || ( p[0] == '/' && p[1] == '/' ) )
			break;
		if ( s_argc == 1 )
			_snprintf( s_line, sizeof( s_line ) - 1, "%s", p );
		int n = 0;
		if ( *p == '"' )
		{
			for ( p++; *p && *p != '"'; p++ )
			{
				if ( n < 255 )
					s_args[s_argc][n++] = *p;
			}
			if ( *p )
				p++;
		}
		else
		{
			for ( ; (unsigned char)*p > ' '; p++ )
			{
				if ( n < 255 )
					s_args[s_argc][n++] = *p;
			}
		}
		s_args[s_argc++][n] = 0;
	}
}

static void AddCommands( const char *text ) { s_commands.insert( s_commands.end(), text, text + strlen( text ) ); }

static void Exec( const char *file )
{
	int length;
	char *text = sv.host->LoadFile( file, &length );
	if ( !text )
	{
		Print( "couldn't exec %s\n", file );
		return;
	}
	std::vector<char> rest;
	rest.swap( s_commands );						// the file comes before what is waiting
	AddCommands( text );
	AddCommands( "\n" );
	s_commands.insert( s_commands.end(), rest.begin(), rest.end() );
	sv.host->FreeFile( text );
}

void FlushCommands()
{
	while ( !s_commands.empty() )
	{
		bool quoted = false;
		size_t end;
		for ( end = 0; end < s_commands.size() && s_commands[end] != '\n' && ( quoted || s_commands[end] != ';' ); end++ )
		{
			if ( s_commands[end] == '"' )
				quoted = !quoted;
		}
		std::vector<char> line( s_commands.begin(), s_commands.begin() + end );
		line.push_back( 0 );
		s_commands.erase( s_commands.begin(), s_commands.begin() + ( end < s_commands.size() ? end + 1 : end ) );
		Tokenize( &line[0] );
		if ( !s_argc )
			continue;
		if ( !_stricmp( s_args[0], "exec" ) && s_argc > 1 )
			Exec( s_args[1] );
		else if ( FindCvar( s_args[0] ) )
		{
			if ( s_argc > 1 )
				CvarSet( s_args[0], s_args[1] );
		}
		else
			sv.host->ServerCommand( &line[0] );
	}
}

void RunConsoleLine( const char *line )
{
	Tokenize( line );
	if ( s_argc )
		sv.dll.pfnClientCommand( &g_edicts[1] );
}

//-----------------------------------------------------------------------------
// Entities
//-----------------------------------------------------------------------------
void ReleasePrivate( edict_t *ent )
{
	if ( ent->pvPrivateData )
	{
		if ( sv.newdll.pfnOnFreeEntPrivateData )
			sv.newdll.pfnOnFreeEntPrivateData( ent );
		free( ent->pvPrivateData );
	}
	ent->pvPrivateData = NULL;
}

void ResetEdict( edict_t *ent )
{
	memset( &ent->v, 0, sizeof( ent->v ) );
	ent->free = 0;
	ReleasePrivate( ent );
	ent->v.pContainingEntity = ent;
}

edict_t *AllocEdict()
{
	int i;
	for ( i = 2; i < sv.count; i++ )
	{
		edict_t *ent = &g_edicts[i];
		if ( ent->free && ( ent->freetime < 2 || sv.time - ent->freetime > 0.5 ) )
		{
			ResetEdict( ent );
			return ent;
		}
	}
	if ( i >= GM_MAX_EDICTS )
	{
		Print( "ED_Alloc: no free edicts\n" );		// the original stops here; reuse the last one
		FreeEdict( &g_edicts[GM_MAX_EDICTS - 1] );
		ResetEdict( &g_edicts[GM_MAX_EDICTS - 1] );
		return &g_edicts[GM_MAX_EDICTS - 1];
	}
	sv.count++;
	ResetEdict( &g_edicts[i] );
	return &g_edicts[i];
}

void FreeEdict( edict_t *ent )
{
	if ( ent->free )
		return;
	UnlinkEdict( ent );
	ReleasePrivate( ent );
	ent->freetime = (float)sv.time;
	ent->free = 1;
	ent->serialnumber++;
	ent->v.flags = 0;
	ent->v.model = 0;
	ent->v.takedamage = 0;
	ent->v.modelindex = 0;
	ent->v.colormap = 0;
	ent->v.skin = 0;
	ent->v.frame = 0;
	ent->v.scale = 0;
	ent->v.gravity = 0;
	Clear( ent->v.origin );
	Clear( ent->v.angles );
	ent->v.solid = 0;
	ent->v.nextthink = -1;
	sv.host->EntityFreed( IndexOf( ent ) );
}

typedef void ( *EntityInit )( entvars_t * );

bool InitClass( edict_t *ent, const char *classname )
{
	EntityInit init = (EntityInit)ExportAddress( classname );
	if ( init )
		init( &ent->v );
	return init != NULL;
}

static edict_t *CreateNamedEntity( int name )
{
	edict_t *ent = AllocEdict();
	ent->v.classname = name;
	if ( InitClass( ent, Str( name ) ) )
		return ent;
	FreeEdict( ent );
	Print( "Can't create entity: %s\n", Str( name ) );
	return NULL;
}

static edict_t *FindEntityByString( edict_t *after, const char *field, const char *value )
{
	static const struct { const char *name; size_t offset; } fields[] = {
#define F( x ) { #x, offsetof( entvars_t, x ) }
		F( classname ), F( model ), F( viewmodel ), F( weaponmodel ), F( netname ), F( target ), F( targetname ), F( message ),
		F( noise ), F( noise1 ), F( noise2 ), F( noise3 ), F( globalname ) };
#undef F
	int f;
	const int count = sizeof( fields ) / sizeof( fields[0] );
	for ( f = 0; f < count && strcmp( field, fields[f].name ); f++ )
		;
	if ( f == count || !value )
		return NULL;
	for ( int i = IndexOf( after ) + 1; i < sv.count; i++ )
	{
		if ( g_edicts[i].free )
			continue;
		const char *text = Str( *(int *)( (char *)&g_edicts[i].v + fields[f].offset ) );
		if ( text && *text && !strcmp( text, value ) )
			return &g_edicts[i];
	}
	return g_edicts;
}

static edict_t *FindEntityInSphere( edict_t *after, const float *org, float radius )
{
	for ( int i = IndexOf( after ) + 1; i < sv.count; i++ )
	{
		edict_t *ent = &g_edicts[i];
		if ( ent->free || !ent->v.classname || ( i == 1 && !sv.joined ) )
			continue;
		float distance = 0;
		for ( int k = 0; k < 3 && distance <= radius * radius; k++ )
		{
			float d = org[k] < ent->v.absmin[k] ? org[k] - ent->v.absmin[k] : org[k] > ent->v.absmax[k] ? org[k] - ent->v.absmax[k] : 0;
			distance += d * d;
		}
		if ( distance <= radius * radius )
			return ent;
	}
	return g_edicts;
}

static int NumberOfEntities()
{
	int n = 0;
	for ( int i = 0; i < sv.count; i++ )
		n += !g_edicts[i].free;
	return n;
}

static edict_t *EntityByVars( entvars_t *v )
{
	for ( int i = 0; i < sv.count; i++ )
	{
		if ( &g_edicts[i].v == v )
			return &g_edicts[i];
	}
	return NULL;
}

static void *AllocPrivate( edict_t *ent, long size )
{
	ReleasePrivate( ent );
	if ( size > 0 )
		ent->pvPrivateData = calloc( 1, size );
	return ent->pvPrivateData;
}

void SetSize( edict_t *ent, const float *mins, const float *maxs )
{
	for ( int i = 0; i < 3; i++ )
	{
		if ( mins[i] > maxs[i] )
			Print( "backwards mins/maxs on %s\n", Str( ent->v.classname ) );
	}
	float low[3], high[3];
	Copy( mins, low );
	Copy( maxs, high );
	Copy( low, ent->v.mins );
	Copy( high, ent->v.maxs );
	Sub( high, low, ent->v.size );
	LinkEdict( ent, false );
}

static void SetModel( edict_t *ent, const char *name )
{
	int i = FindModel( name );
	if ( !i && name && *name )
	{
		Print( "no precache: %s\n", name );			// the original stops here
		i = PrecacheModel( name );
	}
	ent->v.modelindex = i;
	ent->v.model = i ? (int)( s_models[i].name - g_globals.pStringBase ) : 0;
	SetSize( ent, i ? s_models[i].mins : g_origin, i ? s_models[i].maxs : g_origin );
}

static void SetOrigin( edict_t *ent, const float *origin )
{
	Copy( origin, ent->v.origin );
	LinkEdict( ent, false );
}

static void Turn( float &angle, float ideal, float speed )
{
	float current = AngleMod( angle );
	if ( current == ideal )
		return;
	float move = ideal - current;
	if ( ideal > current )
	{
		if ( move >= 180 )
			move -= 360;
	}
	else if ( move <= -180 )
		move += 360;
	if ( move > speed )
		move = speed;
	else if ( move < -speed )
		move = -speed;
	angle = AngleMod( current + move );
}

static void ChangeYaw( edict_t *ent ) { Turn( ent->v.angles[1], ent->v.ideal_yaw, ent->v.yaw_speed ); }
static void ChangePitch( edict_t *ent ) { Turn( ent->v.angles[0], ent->v.idealpitch, ent->v.pitch_speed ); }

//-----------------------------------------------------------------------------
// Traces
//-----------------------------------------------------------------------------
static void Result( const GmMoveTrace &t, TraceResult *r )
{
	r->fAllSolid = t.allsolid;
	r->fStartSolid = t.startsolid;
	r->fInOpen = t.inopen;
	r->fInWater = t.inwater;
	r->flFraction = t.fraction;
	Copy( t.endpos, r->vecEndPos );
	r->flPlaneDist = t.dist;
	Copy( t.normal, r->vecPlaneNormal );
	r->pHit = t.ent;
	r->iHitgroup = t.hitgroup;
}

static void HullSize( int hull, float *mins, float *maxs )
{
	static const float width[4] = { 0, 16, 32, 16 }, height[4] = { 0, 36, 32, 18 };
	if ( hull < 0 || hull > 3 )
		hull = 0;
	mins[0] = mins[1] = -width[hull];
	maxs[0] = maxs[1] = width[hull];
	mins[2] = -height[hull];
	maxs[2] = height[hull];
}

// "type": 0 or 1 (no monsters), + 256 to pass entities that are drawn transparent
static void TraceHull( const float *a, const float *b, int type, int hull, edict_t *skip, TraceResult *r )
{
	float mins[3], maxs[3];
	HullSize( hull, mins, maxs );
	Result( Move( a, mins, maxs, b, type & 0xff, skip, false, ( type >> 8 ) != 0 ), r );
}

// 10059650. Unlike the others it leaves nobody out by leaving the world out, fills the DLL's global trace, and ends what
// the DLL set in trace_flags.
static void TraceLine( const float *a, const float *b, int type, edict_t *skip, TraceResult *r )
{
	const GmMoveTrace t = Move( a, g_origin, g_origin, b, type & 0xff, skip ? skip : g_edicts, false, ( type >> 8 ) != 0 );
	g_globals.trace_flags = 0;
	SetGlobalTrace( t );
	Result( t, r );
	r->pHit = g_globals.trace_ent;
}

static int TraceMonsterHull( edict_t *ent, const float *a, const float *b, int type, edict_t *skip, TraceResult *r )
{
	GmMoveTrace t = Move( a, ent->v.mins, ent->v.maxs, b, type & 0xff, skip, ( ent->v.flags & FL_MONSTERCLIP ) != 0, ( type >> 8 ) != 0 );
	if ( r )
		Result( t, r );
	return t.allsolid || t.fraction != 1;
}

static void TraceModel( const float *a, const float *b, int hull, edict_t *ent, TraceResult *r )
{
	float mins[3], maxs[3];
	GmMoveTrace t;
	HullSize( hull, mins, maxs );
	const int solid = ent->v.solid, movetype = ent->v.movetype;
	if ( GM_ModelKind( ent->v.modelindex ) == GM_MODEL_BRUSH )
	{
		ent->v.solid = SOLID_BSP;
		ent->v.movetype = MOVETYPE_PUSH;
	}
	ClipMoveToEntity( ent, a, mins, maxs, b, t );
	ent->v.solid = solid;
	ent->v.movetype = movetype;
	Result( t, r );
}

static void TraceTossFor( edict_t *ent, edict_t *ignore, TraceResult *r ) { Result( TraceToss( ent, ignore ? ignore : g_edicts ), r ); }

static void GetAimVector( edict_t *ent, float, float *out )
{
	float start[3], dir[3], end[3], best[3];
	if ( !ent || ( ent->v.flags & FL_FAKECLIENT ) )
	{
		Copy( g_globals.v_forward, out );
		return;
	}
	Add( ent->v.origin, ent->v.view_ofs, start );
	Copy( g_globals.v_forward, dir );
	AddScaled( start, 2048, dir, end );
	GmMoveTrace t = Move( start, g_origin, g_origin, end, 0, ent, false );
	if ( t.ent && t.ent->v.takedamage == DAMAGE_AIM && ( ent->v.team <= 0 || ent->v.team != t.ent->v.team ) )
	{
		Copy( g_globals.v_forward, out );
		return;
	}
	Copy( dir, best );
	float distance = CvarFloat( "sv_aim" );
	for ( int i = 1; i < sv.count; i++ )
	{
		edict_t *check = &g_edicts[i];
		if ( check->free || check->v.takedamage != DAMAGE_AIM || ( check->v.flags & FL_FAKECLIENT ) || check == ent )
			continue;
		if ( ent->v.team > 0 && ent->v.team == check->v.team )
			continue;
		for ( int k = 0; k < 3; k++ )
			end[k] = check->v.origin[k] + 0.75f * ( check->v.mins[k] + check->v.maxs[k] );
		Sub( end, start, dir );
		Normalize( dir );
		float dot = Dot( dir, g_globals.v_forward );
		if ( dot < distance )
			continue;
		t = Move( start, g_origin, g_origin, end, 0, ent, false );
		if ( t.ent == check )
		{
			distance = dot;
			Copy( dir, best );
		}
	}
	Copy( best, out );
}

//-----------------------------------------------------------------------------
// Messages
//-----------------------------------------------------------------------------
static struct { bool open, hasorigin; int dest, type, entity; float origin[3]; std::vector<unsigned char> data; } s_msg;
static std::vector<char *> s_messageNames;

static int RegUserMsg( const char *name, int )
{
	for ( size_t i = 0; i < s_messageNames.size(); i++ )
	{
		if ( !strcmp( s_messageNames[i], name ) )
			return 64 + (int)i;
	}
	s_messageNames.push_back( _strdup( name ) );
	return 63 + (int)s_messageNames.size();
}

static void MessageBegin( int dest, int type, const float *origin, edict_t *ent )
{
	if ( s_msg.open )
		Print( "New message started when msg '%d' has not been sent yet\n", s_msg.type );
	s_msg.open = true;
	s_msg.dest = dest;
	s_msg.type = type;
	s_msg.entity = IndexOf( ent );
	s_msg.hasorigin = origin != NULL;
	Copy( origin ? origin : g_origin, s_msg.origin );
	s_msg.data.clear();
}

// SV_Multicast: messages about a place only go to those who can see or hear it from their eyes
static void Send( const GmMessage &m )
{
	enum { PVS = 4, PAS = 5, PVS_R = 6, PAS_R = 7 };			// MSG_... of const.h
	if ( m.origin && ( m.dest == PVS || m.dest == PVS_R || m.dest == PAS || m.dest == PAS_R ) )
	{
		float eye[3];
		Add( g_edicts[1].v.origin, g_edicts[1].v.view_ofs, eye );
		if ( !( m.dest == PVS || m.dest == PVS_R ? InSight( m.origin, eye ) : InEarshot( m.origin, eye ) ) )
			return;
	}
	sv.host->Message( m );
}

static void MessageEnd()
{
	if ( !s_msg.open )
	{
		Print( "MESSAGE_END called with no active message\n" );
		return;
	}
	s_msg.open = false;
	GmMessage m;
	m.dest = s_msg.dest;
	m.type = s_msg.type;
	m.name = m.type >= 64 && m.type - 64 < (int)s_messageNames.size() ? s_messageNames[m.type - 64] : "";
	m.origin = s_msg.hasorigin ? s_msg.origin : NULL;
	m.entity = s_msg.entity;
	m.size = (int)s_msg.data.size();
	s_msg.data.push_back( 0 );
	m.data = &s_msg.data[0];
	m.reliable = m.dest != MSG_BROADCAST && m.dest != MSG_PVS && m.dest != MSG_PAS;
	Send( m );
}

static void WriteByte( int v ) { s_msg.data.push_back( (unsigned char)v ); }
static void WriteShort( int v ) { WriteByte( v ); WriteByte( v >> 8 ); }
static void WriteLong( int v ) { WriteShort( v ); WriteShort( v >> 16 ); }
static void WriteAngle( float v ) { WriteByte( (int)( v * 256 / 360 ) & 255 ); }
static void WriteCoord( float v ) { WriteShort( (int)( v * 8 ) ); }
static void WriteString( const char *s ) { s = s ? s : ""; s_msg.data.insert( s_msg.data.end(), s, s + strlen( s ) + 1 ); }

//-----------------------------------------------------------------------------
// Sounds and other output
//-----------------------------------------------------------------------------
void Print( const char *fmt, ... )
{
	char text[2048];
	va_list args;
	va_start( args, fmt );
	_vsnprintf( text, sizeof( text ) - 1, fmt, args );
	va_end( args );
	text[sizeof( text ) - 1] = 0;
	sv.host->Print( text );
}

static void EmitSound( edict_t *ent, int channel, const char *sample, float volume, float attenuation, int flags, int pitch )
{
	if ( !sample )
		return;
	if ( volume < 0 || volume > 1 || attenuation < 0 || attenuation > 4 || channel < 0 || channel > 7 || pitch < 0 || pitch > 255 )
	{
		Print( "EMIT_SOUND: bad value for %s\n", sample );	// the original stops here
		return;
	}
	GmSound s;
	memset( &s, 0, sizeof( s ) );
	s.entity = IndexOf( ent );
	s.channel = channel;
	s.sample = sample;
	for ( int i = 0; i < 3; i++ )
		s.origin[i] = ent->v.origin[i] + 0.5f * ( ent->v.mins[i] + ent->v.maxs[i] );
	s.volume = volume;
	s.attenuation = attenuation;
	s.flags = flags;
	s.pitch = pitch;
	sv.host->PlaySound( s );
}

static void EmitAmbientSound( edict_t *ent, float *origin, const char *sample, float volume, float attenuation, int flags, int pitch )
{
	if ( !sample )
		return;
	GmSound s;
	memset( &s, 0, sizeof( s ) );
	s.entity = IndexOf( ent );
	s.sample = sample;
	Copy( origin, s.origin );
	s.volume = volume;
	s.attenuation = attenuation;
	s.flags = flags;
	s.pitch = pitch;
	s.ambient = true;
	sv.host->PlaySound( s );
}

static void ClientCommand( edict_t *, char *fmt, ... )
{
	char text[1024];
	va_list args;
	va_start( args, fmt );
	_vsnprintf( text, sizeof( text ) - 1, fmt, args );
	va_end( args );
	text[sizeof( text ) - 1] = 0;
	sv.host->ClientCommand( text );
}

static void AlertMessage( ALERT_TYPE type, char *fmt, ... )
{
	static const char *const prefix[] = { "NOTE:  ", "", "", "WARNING:  ", "ERROR:  ", "" };
	if ( type == at_logged || ( type == at_aiconsole && CvarFloat( "developer" ) < 2 ) )
		return;
	char text[1024];
	va_list args;
	va_start( args, fmt );
	_vsnprintf( text, sizeof( text ) - 1, fmt, args );
	va_end( args );
	text[sizeof( text ) - 1] = 0;
	Print( "%s%s", (unsigned)type < 6 ? prefix[type] : "", text );
}

static void LightStyle( int style, char *pattern )
{
	if ( style < 0 || style >= 64 )
		return;
	strncpy( sv.lightstyles[style], pattern, 63 );
	sv.host->LightStyle( style, pattern );
}

// Decals are numbered by their place in decals.wad.
static std::vector<char> s_decals;				// 16 characters each
static int DecalIndex( const char *name )
{
	static bool loaded;
	if ( !loaded )
	{
		int length;
		char *wad = sv.host->LoadFile( "decals.wad", &length );
		loaded = true;
		if ( wad && length > 12 && !memcmp( wad, "WAD3", 4 ) )
		{
			int count = ( (int *)wad )[1], offset = ( (int *)wad )[2];
			for ( int i = 0; i < count && offset > 0 && offset + ( i + 1 ) * 32 <= length; i++ )
				s_decals.insert( s_decals.end(), wad + offset + i * 32 + 16, wad + offset + i * 32 + 32 );
		}
		if ( wad )
			sv.host->FreeFile( wad );
	}
	for ( size_t i = 0; name && i < s_decals.size(); i += 16 )
	{
		if ( !_strnicmp( &s_decals[i], name, 16 ) )
			return (int)( i / 16 );
	}
	return -1;
}

static void StaticDecal( const float *origin, int decal, int entity, int model )
{
	char name[17] = "";
	if ( decal >= 0 && decal * 16 < (int)s_decals.size() )
		memcpy( name, &s_decals[decal * 16], 16 );
	sv.host->Decal( name, origin, entity, model );
}

static void SetView( const edict_t *, const edict_t *view ) { sv.viewentity = IndexOf( view ); }

static void ChangeLevel( char *map, char *landmark )
{
	if ( sv.change )
		return;
	sv.change = true;
	strncpy( sv.changemap, map ? map : "", sizeof( sv.changemap ) - 1 );
	strncpy( sv.changespot, landmark ? landmark : "", sizeof( sv.changespot ) - 1 );
}

//-----------------------------------------------------------------------------
// \key\value strings
//-----------------------------------------------------------------------------
char g_physinfo[256];
char g_userinfo[256];
static char s_serverinfo[256];

static char *InfoFind( char *info, const char *key, char *&value, char *&end )
{
	const size_t length = strlen( key );
	for ( char *p = info; p && *p == '\\'; p = end )
	{
		value = strchr( p + 1, '\\' );
		if ( !value )
			break;
		end = strchr( value + 1, '\\' );
		if ( !end )
			end = value + strlen( value );
		if ( (size_t)( value - p - 1 ) == length && !strncmp( p + 1, key, length ) )
		{
			value++;
			return p;
		}
	}
	return NULL;
}

static char *InfoKeyValue( char *info, char *key )
{
	static char results[4][128];
	static int next;
	char *value, *end, *out = results[next++ & 3];
	out[0] = 0;
	if ( InfoFind( info, key, value, end ) )
		_snprintf( out, 127, "%.*s", (int)( end - value ), value );
	return out;
}

static void InfoRemove( char *info, const char *key )
{
	char *value, *end, *p;
	while ( ( p = InfoFind( info, key, value, end ) ) != NULL )
		memmove( p, end, strlen( end ) + 1 );
}

void InfoSet( char *info, const char *key, const char *value )
{
	InfoRemove( info, key );
	if ( value && *value && strlen( info ) + strlen( key ) + strlen( value ) + 3 < 256 )
	{
		strcat( info, "\\" );
		strcat( info, key );
		strcat( info, "\\" );
		strcat( info, value );
	}
}

//-----------------------------------------------------------------------------
// The DLL's exports: one function per entity class, and every think, touch and use function (for saved games)
//-----------------------------------------------------------------------------
static char *s_module;
static int s_exportCount;
static const int *s_exportNames, *s_exportFunctions;
static const unsigned short *s_exportOrdinals;

bool LoadExports( void *module )
{
	char *base = (char *)module;
	if ( !base || base[0] != 'M' || base[1] != 'Z' )
		return false;
	char *header = base + *(int *)( base + 0x3c );
	int table = *(int *)( header + 0x78 );
	if ( memcmp( header, "PE\0\0", 4 ) || !table )
		return false;
	s_module = base;
	s_exportCount = *(int *)( base + table + 0x18 );
	s_exportFunctions = (const int *)( base + *(int *)( base + table + 0x1c ) );
	s_exportNames = (const int *)( base + *(int *)( base + table + 0x20 ) );
	s_exportOrdinals = (const unsigned short *)( base + *(int *)( base + table + 0x24 ) );
	return true;
}

void *ExportAddress( const char *name )
{
	int low = 0, high = s_exportCount - 1;				// the names are sorted
	while ( name && low <= high )
	{
		int mid = ( low + high ) / 2, order = strcmp( name, s_module + s_exportNames[mid] );
		if ( !order )
			return s_module + s_exportFunctions[s_exportOrdinals[mid]];
		if ( order < 0 )
			high = mid - 1;
		else
			low = mid + 1;
	}
	return NULL;
}

static unsigned long FunctionFromName( const char *name )
{
	unsigned long f = (unsigned long)ExportAddress( name );
	if ( !f )
		Print( "Can't find proc: %s\n", name );
	return f;
}

static const char *NameForFunction( unsigned long function )
{
	for ( int i = 0; i < s_exportCount; i++ )
	{
		if ( (unsigned long)( s_module + s_exportFunctions[s_exportOrdinals[i]] ) == function )
			return s_module + s_exportNames[i];
	}
	Print( "Can't find address: %08lx\n", function );
	return NULL;
}

//-----------------------------------------------------------------------------
// The rest
//-----------------------------------------------------------------------------
static unsigned long CrcStep( unsigned long crc, unsigned char c )
{
	crc ^= c;
	for ( int i = 0; i < 8; i++ )
		crc = crc & 1 ? ( crc >> 1 ) ^ 0xEDB88320 : crc >> 1;
	return crc;
}
static void CrcInit( CRC32_t *crc ) { *crc = 0xffffffff; }
static void CrcBuffer( CRC32_t *crc, void *data, int size )
{
	for ( int i = 0; i < size; i++ )
		*crc = CrcStep( *crc, ( (unsigned char *)data )[i] );
}
static void CrcByte( CRC32_t *crc, unsigned char c ) { *crc = CrcStep( *crc, c ); }
static CRC32_t CrcFinal( CRC32_t crc ) { return crc ^ 0xffffffff; }

static unsigned char *LoadFileForMe( char *name, int *length )
{
	int size = 0;
	char *data = name ? sv.host->LoadFile( name, &size ) : NULL;
	if ( length )
		*length = size;
	return (unsigned char *)data;
}
static void FreeFile( void *data )
{
	if ( data )
		sv.host->FreeFile( (char *)data );
}

// The DLL compares a map with its node graph. The maps here are converted, so their dates mean nothing: a graph that
// exists belongs to its map (both came with the game, or the DLL has just made it).
static int CompareFileTime( char *, char *graph, int *result )
{
	int length;
	char *data = sv.host->LoadFile( graph, &length );
	*result = data ? -1 : 0;
	if ( data )
		sv.host->FreeFile( data );
	return data != NULL;
}

static int PrecacheGeneric( char * ) { return 1; }

static int PrecacheSound( char *name )
{
	static int number;
	if ( name && *name )
		sv.host->PrecacheSound( name[0] == '!' ? name + 1 : name );
	return ++number;
}

static std::vector<char *> s_eventNames;
static unsigned short PrecacheEvent( int, const char *name )
{
	for ( size_t i = 0; i < s_eventNames.size(); i++ )
	{
		if ( !strcmp( s_eventNames[i], name ) )
			return (unsigned short)( i + 1 );
	}
	s_eventNames.push_back( _strdup( name ) );
	return (unsigned short)s_eventNames.size();
}

// PF_playback_event_I (1005AF50). The shot is not predicted, so FEV_NOTHOST has nobody to leave out.
static void PlaybackEvent( int flags, const edict_t *invoker, unsigned short index, float delay, float *origin, float *angles,
	float fparam1, float fparam2, int iparam1, int iparam2, int bparam1, int bparam2 )
{
	enum { RELIABLE = 2, GLOBAL = 4, HOSTONLY = 16 };			// FEV_... of event_flags.h
	if ( !index || index > s_eventNames.size() || ( ( flags & HOSTONLY ) && invoker && IndexOf( invoker ) != 1 ) )
		return;
	struct
	{
		GmEventHeader header;
		event_args_t args;
	} e;
	memset( &e, 0, sizeof( e ) );
	if ( origin && !IsZero( origin ) )
	{
		Copy( origin, e.args.origin );
		e.args.flags |= FEVENT_ORIGIN;
	}
	if ( angles && !IsZero( angles ) )
	{
		Copy( angles, e.args.angles );
		e.args.flags |= FEVENT_ANGLES;
	}
	float place[3];
	Copy( e.args.origin, place );
	if ( invoker )
	{
		e.args.entindex = IndexOf( invoker );
		if ( !( e.args.flags & FEVENT_ORIGIN ) )
			Copy( invoker->v.origin, e.args.origin );
		if ( !( e.args.flags & FEVENT_ANGLES ) )
			Copy( invoker->v.angles, e.args.angles );
		Copy( invoker->v.origin, place );
		Copy( invoker->v.velocity, e.args.velocity );
		e.args.ducking = ( invoker->v.flags & FL_DUCKING ) != 0;
	}
	e.args.fparam1 = fparam1;
	e.args.fparam2 = fparam2;
	e.args.iparam1 = iparam1;
	e.args.iparam2 = iparam2;
	e.args.bparam1 = bparam1;
	e.args.bparam2 = bparam2;
	e.header.flags = flags;
	e.header.delay = delay;
	e.header.entity = e.args.entindex;

	GmMessage m;
	m.dest = ( flags & GLOBAL ) || e.args.entindex == 1 ? MSG_ALL : 4;		// MSG_PVS
	m.type = GM_EVENT;
	m.name = s_eventNames[index - 1];
	m.origin = place;
	m.entity = 0;
	m.data = (const unsigned char *)&e;
	m.size = sizeof( e );
	m.reliable = ( flags & RELIABLE ) != 0;
	Send( m );
}

// SV_StartParticle: the direction in sixteenths
static void ParticleEffect( const float *origin, const float *direction, float color, float count )
{
	s_msg.data.clear();
	for ( int i = 0; i < 3; i++ )
		WriteCoord( origin[i] );
	for ( int i = 0; i < 3; i++ )
	{
		const int v = (int)( direction[i] * 16 );
		WriteByte( v > 127 ? 127 : v < -128 ? -128 : v );
	}
	WriteByte( (int)count );
	WriteByte( (int)color );
	GmMessage m = { MSG_BROADCAST, GM_PARTICLE, "", origin, 0, &s_msg.data[0], (int)s_msg.data.size(), false };
	Send( m );
}

static int ModelFrames( int i ) { return i > 0 && i < s_modelCount && s_models[i].frames ? s_models[i].frames : 1; }
static void *GetModelPtr( edict_t *ent )
{
	int i = ent ? ent->v.modelindex : 0;
	return GM_ModelKind( i ) == GM_MODEL_STUDIO ? s_models[i].data : NULL;
}
static void GetBonePosition( const edict_t *ent, int bone, float *origin, float * )
{
	if ( origin )
		BonePosition( (const char *)GetModelPtr( (edict_t *)ent ), ent, bone, origin );
}
static void GetAttachment( const edict_t *ent, int attachment, float *origin, float * )
{
	if ( origin )
		AttachmentPosition( (const char *)GetModelPtr( (edict_t *)ent ), ent, attachment, origin );
}

static float VecToYawFor( const float *v ) { return VecToYaw( v ); }
static void MoveToOriginFor( edict_t *e, const float *goal, float dist, int type ) { MoveToOrigin( e, goal, dist, type ); }
static int EntityIllum( edict_t *e ) { return !e ? -1 : IndexOf( e ) == 1 ? e->v.light_level : 0x80; }
static void MakeVectors( const float *a ) { AngleVectorsGM( a, g_globals.v_forward, g_globals.v_right, g_globals.v_up ); }
static int EntIsOnFloor( edict_t *e ) { return CheckBottom( e ); }
static int PointContentsFor( const float *p ) { return PointContents( p ); }
static struct entvars_s *VarsOf( edict_t *e ) { return e ? &e->v : NULL; }
static edict_t *EntityOfOffset( int o ) { return (edict_t *)( (char *)g_edicts + o ); }
static int OffsetOfEntity( const edict_t *e ) { return (int)( (const char *)e - (const char *)g_edicts ); }
static int IndexOfEdict( const edict_t *e ) { return IndexOf( e ); }
static edict_t *EntityOfIndex( int i )
{
	if ( i < 0 || i >= sv.count || g_edicts[i].free || ( i && !g_edicts[i].pvPrivateData ) )
		return NULL;
	return &g_edicts[i];
}
static void ClientPrintf( edict_t *, PRINT_TYPE, const char *text ) { sv.host->Print( text ); }
static void ServerPrint( const char *text ) { sv.host->Print( text ); }
static const char *CmdArgs() { return s_line; }
static const char *CmdArgv( int i ) { return i >= 0 && i < s_argc ? s_args[i] : ""; }
static int CmdArgc() { return s_argc; }
static float Time() { return (float)sv.host->Seconds(); }
static void GetGameDir( char *out ) { strcpy( out, sv.host->gamedir ); }
static void SetClientMaxspeed( const edict_t *e, float speed ) { ( (edict_t *)e )->v.maxspeed = speed; }
static char *InfoBuffer( edict_t *e ) { return IndexOf( e ) == 1 ? g_userinfo : s_serverinfo; }
static void SetKeyValue( char *info, char *key, char *value ) { InfoSet( info, key, value ); }
static void SetClientKeyValue( int, char *info, char *key, char *value ) { InfoSet( info, key, value ); }
static const char *PhysicsKey( const edict_t *, const char *key ) { return InfoKeyValue( g_physinfo, (char *)key ); }
static void SetPhysicsKey( const edict_t *, const char *key, const char *value ) { InfoSet( g_physinfo, key, value ); }
static const char *PhysicsInfo( const edict_t * ) { return g_physinfo; }
static cvar_t *CvarPointer( const char *name ) { return FindCvar( name ); }
static void CvarDirectSet( cvar_t *v, char *value ) { SetCvar( v, value ); }
static void ServerCommand( char *text ) { AddCommands( text ); }
static void SetGroupMask( int mask, int op ) { g_groupmask = mask; g_groupop = op; }
static int WalkMoveFor( edict_t *e, float yaw, float dist, int mode ) { return WalkMove( e, yaw, dist, mode ); }
static void PlayerStats( const edict_t *, int *ping, int *loss ) { *ping = *loss = 0; }
static void EndSection( const char *name ) { Print( "End of section: %s\n", name ); sv.host->ServerCommand( "disconnect" ); }
static void *PrivateOf( edict_t *e ) { return e ? e->pvPrivateData : NULL; }
static int StringFor( const char *s ) { return AllocString( s ); }
static int DropToFloorFor( edict_t *e ) { return DropToFloor( e ); }
static int PrecacheModelFor( char *s ) { return PrecacheModel( s ); }
static float RandomFloatFor( float a, float b ) { return RandomFloat( a, b ); }

// What is only looked at by the original client (effects, prediction) or by a network game
static int NothingInt() { return 0; }
static void Unsupported() { Print( "The original code called an engine function that this engine does not have\n" ); }
static void MakeStatic( edict_t *e ) { FreeEdict( e ); }
static void CrosshairAngle( const edict_t *, float, float ) {}
static void SpawnParms( edict_t * ) {}
static void ForceUnmodified( FORCE_TYPE, float *, float *, const char * ) {}
static void DeltaAddEncoder( char *, void ( * )( struct delta_s *, const unsigned char *, const unsigned char * ) ) {}
static int InstancedBaseline( int, struct entity_state_s * ) { return 0; }
static int One( edict_t * ) { return 1; }
static int MapValid( char * ) { return 1; }

void FillEngineFunctions( enginefuncs_t &f )
{
	void **all = (void **)&f;
	for ( size_t i = 0; i < sizeof( f ) / sizeof( void * ); i++ )
		all[i] = (void *)Unsupported;
	RegisterEngineCvars();
	f.pfnPrecacheModel = PrecacheModelFor;
	f.pfnPrecacheSound = PrecacheSound;
	f.pfnSetModel = SetModel;
	f.pfnModelIndex = FindModel;
	f.pfnModelFrames = ModelFrames;
	f.pfnSetSize = SetSize;
	f.pfnChangeLevel = ChangeLevel;
	f.pfnGetSpawnParms = f.pfnSaveSpawnParms = SpawnParms;
	f.pfnVecToYaw = VecToYawFor;
	f.pfnVecToAngles = VecToAngles;
	f.pfnMoveToOrigin = MoveToOriginFor;
	f.pfnChangeYaw = ChangeYaw;
	f.pfnChangePitch = ChangePitch;
	f.pfnFindEntityByString = FindEntityByString;
	f.pfnGetEntityIllum = EntityIllum;
	f.pfnFindEntityInSphere = FindEntityInSphere;
	f.pfnFindClientInPVS = CheckClientInPVS;
	f.pfnEntitiesInPVS = EntitiesInPVS;
	f.pfnMakeVectors = MakeVectors;
	f.pfnAngleVectors = AngleVectorsGM;
	f.pfnCreateEntity = AllocEdict;
	f.pfnRemoveEntity = FreeEdict;
	f.pfnCreateNamedEntity = CreateNamedEntity;
	f.pfnMakeStatic = MakeStatic;
	f.pfnEntIsOnFloor = EntIsOnFloor;
	f.pfnDropToFloor = DropToFloorFor;
	f.pfnWalkMove = WalkMoveFor;
	f.pfnSetOrigin = SetOrigin;
	f.pfnEmitSound = EmitSound;
	f.pfnEmitAmbientSound = EmitAmbientSound;
	f.pfnTraceLine = TraceLine;
	f.pfnTraceToss = TraceTossFor;
	f.pfnTraceMonsterHull = TraceMonsterHull;
	f.pfnTraceHull = TraceHull;
	f.pfnTraceModel = TraceModel;
	f.pfnTraceTexture = TraceTexture;
	f.pfnGetAimVector = GetAimVector;
	f.pfnServerCommand = ServerCommand;
	f.pfnServerExecute = FlushCommands;
	f.pfnClientCommand = ClientCommand;
	f.pfnParticleEffect = ParticleEffect;
	f.pfnLightStyle = LightStyle;
	f.pfnDecalIndex = DecalIndex;
	f.pfnPointContents = PointContentsFor;
	f.pfnMessageBegin = MessageBegin;
	f.pfnMessageEnd = MessageEnd;
	f.pfnWriteByte = f.pfnWriteChar = WriteByte;
	f.pfnWriteShort = f.pfnWriteEntity = WriteShort;
	f.pfnWriteLong = WriteLong;
	f.pfnWriteAngle = WriteAngle;
	f.pfnWriteCoord = WriteCoord;
	f.pfnWriteString = WriteString;
	f.pfnCVarRegister = f.pfnCvar_RegisterVariable = RegisterCvar;
	f.pfnCVarGetFloat = CvarFloat;
	f.pfnCVarGetString = CvarString;
	f.pfnCVarSetFloat = CvarSetFloat;
	f.pfnCVarSetString = CvarSet;
	f.pfnAlertMessage = AlertMessage;
	f.pfnPvAllocEntPrivateData = AllocPrivate;
	f.pfnPvEntPrivateData = PrivateOf;
	f.pfnFreeEntPrivateData = ReleasePrivate;
	f.pfnSzFromIndex = GM_String;
	f.pfnAllocString = StringFor;
	f.pfnGetVarsOfEnt = VarsOf;
	f.pfnPEntityOfEntOffset = EntityOfOffset;
	f.pfnEntOffsetOfPEntity = OffsetOfEntity;
	f.pfnIndexOfEdict = IndexOfEdict;
	f.pfnPEntityOfEntIndex = EntityOfIndex;
	f.pfnFindEntityByVars = EntityByVars;
	f.pfnGetModelPtr = GetModelPtr;
	f.pfnRegUserMsg = RegUserMsg;
	f.pfnGetBonePosition = GetBonePosition;
	f.pfnGetAttachment = GetAttachment;
	f.pfnFunctionFromName = FunctionFromName;
	f.pfnNameForFunction = NameForFunction;
	f.pfnClientPrintf = ClientPrintf;
	f.pfnServerPrint = ServerPrint;
	f.pfnCmd_Args = CmdArgs;
	f.pfnCmd_Argv = CmdArgv;
	f.pfnCmd_Argc = CmdArgc;
	f.pfnCRC32_Init = CrcInit;
	f.pfnCRC32_ProcessBuffer = CrcBuffer;
	f.pfnCRC32_ProcessByte = CrcByte;
	f.pfnCRC32_Final = CrcFinal;
	f.pfnRandomLong = RandomLong;
	f.pfnRandomFloat = RandomFloatFor;
	f.pfnSetView = SetView;
	f.pfnTime = Time;
	f.pfnCrosshairAngle = CrosshairAngle;
	f.pfnLoadFileForMe = LoadFileForMe;
	f.pfnFreeFile = FreeFile;
	f.pfnEndSection = EndSection;
	f.pfnCompareFileTime = CompareFileTime;
	f.pfnGetGameDir = GetGameDir;
	f.pfnSetClientMaxspeed = SetClientMaxspeed;
	f.pfnNumberOfEntities = NumberOfEntities;
	f.pfnGetInfoKeyBuffer = InfoBuffer;
	f.pfnInfoKeyValue = InfoKeyValue;
	f.pfnSetKeyValue = SetKeyValue;
	f.pfnSetClientKeyValue = SetClientKeyValue;
	f.pfnIsMapValid = MapValid;
	f.pfnStaticDecal = StaticDecal;
	f.pfnPrecacheGeneric = PrecacheGeneric;
	f.pfnGetPlayerUserId = One;
	f.pfnIsDedicatedServer = NothingInt;
	f.pfnCVarGetPointer = CvarPointer;
	f.pfnInfo_RemoveKey = InfoRemove;
	f.pfnGetPhysicsKeyValue = PhysicsKey;
	f.pfnSetPhysicsKeyValue = SetPhysicsKey;
	f.pfnGetPhysicsInfoString = PhysicsInfo;
	f.pfnPrecacheEvent = PrecacheEvent;
	f.pfnPlaybackEvent = PlaybackEvent;
	f.pfnGetCurrentPlayer = NothingInt;
	f.pfnSetGroupMask = SetGroupMask;
	f.pfnCreateInstancedBaseline = InstancedBaseline;
	f.pfnCvar_DirectSet = CvarDirectSet;
	f.pfnForceUnmodified = ForceUnmodified;
	f.pfnGetPlayerStats = PlayerStats;
	f.pfnDeltaAddEncoder = DeltaAddEncoder;
}
