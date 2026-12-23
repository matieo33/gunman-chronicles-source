// The whole original game without Source: the server DLL and the client DLL run against our two engine layers, and the
// HUD is drawn into picture files. For checking the HUD, the weapon selection and the view model offline.
//   hudtest <server dll> <client dll> <game folder> <map> <width> <height> <output folder> <script>
// gunman_clientengine.dll lies next to our gunman_client.dll; vgui.dll is taken from the original's folder. The client
// DLL may also be the retail one: the pictures must then be the same.
// The script has one command a line:
//   run <ticks>            of 15 ms
//   goto <classname>       to the first entity of that class that nobody carries
//   look <pitch> <yaw>
//   hunt <classname>       stand in front of the first living one, unhurt, keep aiming at it, and write down its health
//   size <width> <height> another size of the screen
//   shot <name>            write <name>.bmp: the effects in the world, which is not there itself, and the HUD
//   world                  from now on, write down in each frame what is drawn in the world and which lights and models there are
//   effect <n> <n> ...     a message TE_... to the client, bytes; a number with a point is a place (2 bytes), "eye" is a
//                          place 100 units before the eyes, "models/x.mdl" the number of a model
//   anything else          a console command: +attack, slot1, weapon_fists, ...
#include <windows.h>
#include <math.h>
#include <stdarg.h>
#include <string>
#include <map>
#include "gm_internal.h"
#include "client/gm_clientengine.h"
#include "gunman/gm_link.h"
extern "C" const GmLink *GM_GetLink( void );

static std::string s_root, s_out;
static FILE *s_log;
static int s_tick, s_width, s_height;
static float s_angles[3];
static int s_prey;							// the entity that is aimed at, or 0
static float s_preyHealth;
static const GmClientEngine *s_client;
static std::map<std::string, int> s_commands;

static void Log( const char *format, ... )
{
	va_list args;
	va_start( args, format );
	fprintf( s_log, "%d ", s_tick );
	vfprintf( s_log, format, args );
	fputc( '\n', s_log );
	fflush( s_log );
	va_end( args );
}

static char *Load( const char *path, int *length )
{
	*length = 0;
	FILE *f = fopen( ( s_root + "\\rewolf\\" + path ).c_str(), "rb" );
	if ( !f )
		return Log( "missing %s", path ), (char *)NULL;
	fseek( f, 0, SEEK_END );
	*length = ftell( f );
	fseek( f, 0, SEEK_SET );
	char *data = new char[*length + 1];
	data[fread( data, 1, *length, f )] = 0;
	fclose( f );
	return data;
}
static void Free( char *data ) { delete[] data; }

//-----------------------------------------------------------------------------
// The server's side
//-----------------------------------------------------------------------------
static void Print( const char *text ) { Log( "server print %s", text ); }
static double Seconds() { return s_tick * 0.015; }
static void NoPrecache( const char * ) {}
static void NoSound( const GmSound &s ) { if ( s.entity == 1 ) Log( "sound %s", s.sample ); }
struct Waiting { int type; std::string name, data; };		// reaches the client after the frame, as over the network
static std::vector<Waiting> s_messages;
static void Message( const GmMessage &m )
{
	if ( m.entity > 1 )
		return;
	Waiting w = { m.type, m.name, std::string( (const char *)m.data, m.size ) };
	s_messages.push_back( w );
}
static void Deliver()
{
	std::vector<Waiting> list;
	list.swap( s_messages );
	for ( size_t i = 0; i < list.size(); i++ )
	{
		const Waiting &w = list[i];
		if ( w.type >= 64 || w.type == 35 )
			Log( "message %d %s %d bytes", w.type, w.name.c_str(), (int)w.data.size() );
		s_client->Message( w.type, w.name.c_str(), w.data.data(), (int)w.data.size() );
	}
}
static void NoLight( int, const char * ) {}
static void NoDecal( const char *name, const float *o, int entity, int ) { Log( "decal of the map: %s %.1f %.1f %.1f on %d", name, o[0], o[1], o[2], entity ); }
static void NoFreed( int ) {}
static void Line( const char *line ) { Log( "server line %s", line ); }
static void NoCvar( const char *, const char * ) {}

//-----------------------------------------------------------------------------
// The client's side
//-----------------------------------------------------------------------------
struct Texture { int w, h; bool smooth; std::vector<unsigned char> rgba; };
static std::vector<Texture> s_textures;
static std::vector<float> s_screen;
static bool s_drawing;					// off for the frames that nobody looks at

static void ClientPrint( const char *text, bool ) { Log( "client print %s", text ); }
static void CenterPrint( const char *text ) { Log( "center print %s", text ); }
static int CheckParm( const char * ) { return 0; }
static int MakeTexture( const unsigned char *rgba, int w, int h, bool smooth )
{
	Texture t;
	t.w = w;
	t.h = h;
	t.smooth = smooth;
	t.rgba.assign( rgba, rgba + w * h * 4 );
	s_textures.push_back( t );
	return (int)s_textures.size() - 1;
}
static void FreeTexture( int ) {}

static void Texel( const Texture &t, int x, int y, float weight, float *sum )
{
	const unsigned char *p = &t.rgba[( ( ( y % t.h ) + t.h ) % t.h * t.w + ( ( x % t.w ) + t.w ) % t.w ) * 4];
	for ( int i = 0; i < 4; i++ )
		sum[i] += p[i] / 255.0f * weight;
}

static void Draw( int texture, GmBlend blend, const GmQuad *quads, int count )		// OpenGL's rules
{
	if ( !s_drawing )
		return;
	const Texture &t = s_textures[texture];
	for ( ; count--; quads++ )
	{
		const GmQuad &q = *quads;
		for ( int y = max( 0, (int)ceilf( q.y0 - 0.5f ) ); y < s_height && y + 0.5f < q.y1; y++ )
			for ( int x = max( 0, (int)ceilf( q.x0 - 0.5f ) ); x < s_width && x + 0.5f < q.x1; x++ )
			{
				const float u = ( q.u0 + ( x + 0.5f - q.x0 ) / ( q.x1 - q.x0 ) * ( q.u1 - q.u0 ) ) * t.w;
				const float v = ( q.v0 + ( y + 0.5f - q.y0 ) / ( q.y1 - q.y0 ) * ( q.v1 - q.v0 ) ) * t.h;
				float c[4] = { 0, 0, 0, 0 };
				if ( t.smooth )
				{
					const float fx = floorf( u - 0.5f ), fy = floorf( v - 0.5f ), a = u - 0.5f - fx, b = v - 0.5f - fy;
					Texel( t, (int)fx, (int)fy, ( 1 - a ) * ( 1 - b ), c );
					Texel( t, (int)fx + 1, (int)fy, a * ( 1 - b ), c );
					Texel( t, (int)fx, (int)fy + 1, ( 1 - a ) * b, c );
					Texel( t, (int)fx + 1, (int)fy + 1, a * b, c );
				}
				else
					Texel( t, (int)floorf( u ), (int)floorf( v ), 1, c );
				for ( int i = 0; i < 4; i++ )
					c[i] *= q.color[i] / 255.0f;
				if ( blend == GM_DRAW_HOLES && c[3] <= 0 )
					continue;
				float *out = &s_screen[( y * s_width + x ) * 3];
				for ( int i = 0; i < 3; i++ )
				{
					const float src = blend == GM_DRAW_SOLID || blend == GM_DRAW_ADD ? 1 : c[3];
					const float dst = blend == GM_DRAW_SOLID ? 0 : blend == GM_DRAW_ADD || blend == GM_DRAW_ADD_ALPHA ? 1 : 1 - c[3];
					const float sum = c[i] * src + out[i] * dst;
					out[i] = sum > 1 ? 1 : sum;
				}
			}
	}
}

static void AddCommand( const char *name ) { s_commands[name] = 1; }
static void Console( const char *line );
static void ToServer( const char *line ) { Log( "to server: %s", line ); GM_PlayerConsole( line ); }
static void RegisterCvar( const char *name, const char *value, bool archive ) { Log( "cvar %s %s%s", name, value, archive ? " archive" : "" ); }
static void SetCvar( const char *name, const char *value ) { Log( "set %s %s", name, value ); }
static const char *CvarString( const char *name ) { return !strcmp( name, "r_decals" ) ? "4096" : NULL; }
static void PlaySound_( const char *sample, float volume ) { Log( "client sound %s %.2f", sample, volume ); }
static const char *KeyBinding( const char * ) { return NULL; }
static void GetViewAngles( float *a ) { memcpy( a, s_angles, 12 ); }
static void SetViewAngles( const float *a ) { memcpy( s_angles, a, 12 ); }
static int PointContents( const float * ) { return -1; }
static void CalcShake() {}
static void ApplyShake( float *, float *, float ) {}

// Effects
static bool s_world;
static GmDrawView s_view;
static GmClientView s_eyes;

static void AngleAxes( const float *angles, float *forward, float *right, float *up )
{
	const float p = angles[0] * 0.0174532925f, y = angles[1] * 0.0174532925f, r = angles[2] * 0.0174532925f;
	const float sp = sinf( p ), cp = cosf( p ), sy = sinf( y ), cy = cosf( y ), sr = sinf( r ), cr = cosf( r );
	const float f[3] = { cp * cy, cp * sy, -sp }, ri[3] = { -sr * sp * cy + cr * sy, -sr * sp * sy - cr * cy, -sr * cp }, u[3] = { cr * sp * cy + sr * sy, cr * sp * sy - sr * cy, cr * cp };
	Copy( f, forward );
	Copy( ri, right );
	Copy( u, up );
}

static bool ShownEntity( int index, GmShown &out )
{
	if ( index < 0 || index >= GM_EntityCount() || GM_Entity( index )->free )
		return false;
	const entvars_t &v = GM_Entity( index ? index : 1 )->v;
	Copy( v.origin, out.origin );
	Copy( v.angles, out.angles );
	for ( int i = 0; i < 4; i++ )
	{
		Copy( v.origin, out.attachment[i] );
		if ( index )
			out.attachment[i][2] += 10 * i;						// not where they are, but each one somewhere else
		else
			for ( int k = 0; k < 3; k++ )
				out.attachment[i][k] = s_eyes.origin[k] + s_view.forward[k] * 20 + s_view.right[k] * 5 - s_view.up[k] * 5;
	}
	return true;
}

static void Pixel( const Texture &t, GmBlend blend, int x, int y, float u, float v, const float *color )
{
	float c[4] = { 0, 0, 0, 0 };
	const float fx = floorf( u * t.w - 0.5f ), fy = floorf( v * t.h - 0.5f ), a = u * t.w - 0.5f - fx, b = v * t.h - 0.5f - fy;
	Texel( t, (int)fx, (int)fy, ( 1 - a ) * ( 1 - b ), c );
	Texel( t, (int)fx + 1, (int)fy, a * ( 1 - b ), c );
	Texel( t, (int)fx, (int)fy + 1, ( 1 - a ) * b, c );
	Texel( t, (int)fx + 1, (int)fy + 1, a * b, c );
	for ( int i = 0; i < 4; i++ )
		c[i] *= color[i] / 255.0f;
	if ( ( blend == GM_DRAW_HOLES || blend == GM_DRAW_ADD || blend == GM_DRAW_SOLID ) && c[3] <= 0.25f )
		return;
	float *out = &s_screen[( y * s_width + x ) * 3];
	for ( int i = 0; i < 3; i++ )
	{
		const float sum = blend == GM_DRAW_SOLID ? c[i] : blend == GM_DRAW_ADD ? c[i] + out[i] : c[i] * c[3] + out[i] * ( 1 - c[3] );
		out[i] = sum > 1 ? 1 : sum;
	}
}

static void DrawWorld( int texture, GmBlend blend, bool behind, const GmVertex *vertices, int count )
{
	if ( s_world )
	{
		double sum[5] = { 0, 0, 0, 0, 0 };
		for ( int i = 0; i < count; i++ )
			for ( int k = 0; k < 4; k++ )
			{
				sum[k] += k < 3 ? vertices[i].pos[k] / count : 0;
				sum[4] += vertices[i].color[k] / (double)count;
			}
		Log( "draw texture %d of %dx%d blend %d%s, %d corners around %.1f %.1f %.1f, colour %.1f", texture, s_textures[texture].w, s_textures[texture].h, blend,
			behind ? " through walls" : "", count, sum[0], sum[1], sum[2], sum[4] );
	}
	for ( ; s_drawing && count >= 3; count -= 3, vertices += 3 )
	{
		float corners[4][7];										// x, y, 1/w, then u, v by w; cut off before the eye
		const GmVertex *from[4];
		float w[3];
		bool good = true;
		for ( int i = 0; i < 3; i++ )
		{
			float d[3];
			for ( int k = 0; k < 3; k++ )
				d[k] = vertices[i].pos[k] - s_view.origin[k];
			w[i] = Dot( d, s_view.forward );
			good = good && w[i] > 1;
			if ( !good )
				break;
			from[i] = &vertices[i];
			corners[i][0] = ( 1 + Dot( d, s_view.right ) / w[i] / s_view.tanx ) * s_width / 2;
			corners[i][1] = ( 1 - Dot( d, s_view.up ) / w[i] / s_view.tany ) * s_height / 2;
			corners[i][2] = 1 / w[i];
		}
		if ( !good )
			continue;
		const float area = ( corners[1][0] - corners[0][0] ) * ( corners[2][1] - corners[0][1] ) - ( corners[2][0] - corners[0][0] ) * ( corners[1][1] - corners[0][1] );
		if ( !area )
			continue;
		int x0 = s_width, x1 = 0, y0 = s_height, y1 = 0;
		for ( int i = 0; i < 3; i++ )
		{
			x0 = min( x0, (int)max( corners[i][0], 0.0f ) );
			y0 = min( y0, (int)max( corners[i][1], 0.0f ) );
			x1 = max( x1, (int)min( corners[i][0] + 1, (float)s_width ) );
			y1 = max( y1, (int)min( corners[i][1] + 1, (float)s_height ) );
		}
		for ( int y = y0; y < y1; y++ )
			for ( int x = x0; x < x1; x++ )
			{
				float part[3], sum = 0, u = 0, v = 0, color[4] = { 0, 0, 0, 0 };
				bool inside = true;
				for ( int i = 0; i < 3; i++ )
				{
					const float *a = corners[( i + 1 ) % 3], *b = corners[( i + 2 ) % 3];
					part[i] = ( ( b[0] - a[0] ) * ( y + 0.5f - a[1] ) - ( x + 0.5f - a[0] ) * ( b[1] - a[1] ) ) / area;
					inside = inside && part[i] >= 0;
				}
				if ( !inside )
					continue;
				for ( int i = 0; i < 3; i++ )
				{
					part[i] *= corners[i][2];
					sum += part[i];
				}
				for ( int i = 0; i < 3; i++ )
				{
					u += from[i]->u * part[i] / sum;
					v += from[i]->v * part[i] / sum;
					for ( int k = 0; k < 4; k++ )
						color[k] += from[i]->color[k] * part[i] / sum;
				}
				Pixel( s_textures[texture], blend, x, y, u, v, color );
			}
	}
}

static void ShowModels( const GmEffectModel *m, int count )
{
	for ( int i = 0; s_world && i < count; i++ )
		Log( "model %d %s at %.1f %.1f %.1f body %d mode %d %d", m[i].slot, m[i].model, m[i].origin[0], m[i].origin[1], m[i].origin[2], m[i].body, m[i].rendermode, m[i].amount );
}
static void ShowLights( const GmEffectLight *l, int count )
{
	for ( int i = 0; s_world && i < count; i++ )
		Log( "light %d at %.1f %.1f %.1f radius %.1f colour %d %d %d", l[i].slot, l[i].origin[0], l[i].origin[1], l[i].origin[2], l[i].radius, l[i].color[0], l[i].color[1], l[i].color[2] );
}
static void ClientDecal( const char *name, int entity, const float *o, bool ) { Log( "decal %s on %d at %.1f %.1f %.1f", name, entity, o[0], o[1], o[2] ); }
static void PlaySoundAt( int entity, const float *o, int channel, const char *sample, float volume, float attenuation, int, int pitch )
{
	Log( "client sound %s of %d at %.0f %.0f %.0f channel %d volume %.2f attenuation %.2f pitch %d", sample, entity, o[0], o[1], o[2], channel, volume, attenuation, pitch );
}
static void StopSound( int entity, int channel, const char *sample ) { Log( "client sound stops: %s of %d channel %d", sample ? sample : "all", entity, channel ); }

static void SetView()
{
	Copy( s_eyes.origin, s_view.origin );
	AngleAxes( s_eyes.angles, s_view.forward, s_view.right, s_view.up );
	s_view.tanx = 1;									// 90 degrees
	s_view.tany = (float)s_height / s_width;
}

static void Effect( const char *line )
{
	std::string copy = line, data;
	for ( char *word = strtok( &copy[0], " " ); word; word = strtok( NULL, " " ) )
	{
		float place[3];
		int count = 0;
		if ( !strcmp( word, "eye" ) )
		{
			for ( int i = 0; i < 3; i++ )
				place[count++] = s_view.origin[i] + s_view.forward[i] * 100;
		}
		else if ( strchr( word, '/' ) )						// a model
		{
			const char *name;
			int index = 1;
			while ( ( name = GM_GetLink()->ModelName( index ) ) && name[0] && _stricmp( name, word ) )
				index++;
			if ( !name || !name[0] )
				Log( "the map has no %s", word );
			data.append( (const char *)&index, 2 );
		}
		else if ( strchr( word, '.' ) )
			place[count++] = (float)atof( word );
		else
			data += (char)atoi( word );
		for ( int i = 0; i < count; i++ )
		{
			const short v = (short)( place[i] * 8 );
			data.append( (const char *)&v, 2 );
		}
	}
	s_client->Message( 23, "", data.data(), (int)data.size() );
}

static void Console( const char *line )
{
	std::string copy = line;
	const char *argv[16];
	int argc = 0;
	for ( char *word = strtok( &copy[0], " \t\r\n" ); word && argc < 16; word = strtok( NULL, " \t\r\n" ) )
		argv[argc++] = word;
	if ( !argc )
		return;
	if ( s_commands.count( argv[0] ) )
		s_client->Command( argc, argv );
	else
		ToServer( line );
}

static void Shot( const std::string &name )
{
	s_screen.resize( s_width * s_height * 3 );
	for ( int i = 0; i < s_width * s_height; i++ )			// a plain scene behind it
		s_screen[i * 3] = s_screen[i * 3 + 1] = s_screen[i * 3 + 2] = 0.25f;
	s_drawing = true;
	s_client->DrawEffects( s_view );
	s_client->Paint();
	s_drawing = false;
	BITMAPFILEHEADER file = { 0x4d42, (DWORD)( 54 + s_width * s_height * 4 ), 0, 0, sizeof( BITMAPFILEHEADER ) + sizeof( BITMAPINFOHEADER ) };
	BITMAPINFOHEADER info = { sizeof( info ), s_width, -s_height, 1, 32 };
	FILE *f = fopen( ( s_out + "\\" + name + ".bmp" ).c_str(), "wb" );
	fwrite( &file, sizeof( file ), 1, f );
	fwrite( &info, sizeof( info ), 1, f );
	for ( int i = 0; i < s_width * s_height; i++ )
	{
		const unsigned char p[4] = { (unsigned char)( s_screen[i * 3 + 2] * 255 + 0.5f ), (unsigned char)( s_screen[i * 3 + 1] * 255 + 0.5f ),
			(unsigned char)( s_screen[i * 3] * 255 + 0.5f ), 255 };
		fwrite( p, 4, 1, f );
	}
	fclose( f );
}

// Aims from the eyes at the middle of the prey, and tells when its health changes.
static void Aim()
{
	const edict_t *e = GM_Entity( s_prey );
	const entvars_t &v = GM_Entity( 1 )->v;
	if ( e->free || e->v.health != s_preyHealth )
	{
		Log( "prey: health %.1f -> %.1f%s", s_preyHealth, e->free ? 0 : e->v.health, e->free ? ", gone" : "" );
		s_preyHealth = e->free ? 0 : e->v.health;
	}
	if ( e->free )
	{
		s_prey = 0;
		return;
	}
	float d[3];
	for ( int i = 0; i < 3; i++ )
		d[i] = ( e->v.absmin[i] + e->v.absmax[i] ) * 0.5f - v.origin[i] - v.view_ofs[i];
	s_angles[0] = -atan2f( d[2], sqrtf( d[0] * d[0] + d[1] * d[1] ) ) * 57.29578f;
	s_angles[1] = atan2f( d[1], d[0] ) * 57.29578f;
}

static void Hunt( const char *classname )
{
	edict_t *player = GM_Entity( 1 );
	const float mins[3] = { -16, -16, -36 }, maxs[3] = { 16, 16, 36 };
	for ( int i = 2; i < GM_EntityCount(); i++ )
	{
		edict_t *e = GM_Entity( i );
		if ( e->free || strcmp( GM_String( e->v.classname ), classname ) || e->v.health <= 0 )
			continue;
		for ( int k = 0; k < 16; k++ )				// a free place with a free view
		{
			float middle[3], at[3];
			for ( int n = 0; n < 3; n++ )
				middle[n] = at[n] = ( e->v.absmin[n] + e->v.absmax[n] ) * 0.5f;
			at[0] += cosf( k * 0.3926991f ) * 110;
			at[1] += sinf( k * 0.3926991f ) * 110;
			at[2] = e->v.absmin[2] + 40;
			if ( Move( at, mins, maxs, at, 0, player, false ).startsolid )
				continue;
			const float point[3] = { 0, 0, 0 };
			if ( Move( at, point, point, middle, 0, player, false ).ent != e )
				continue;
			Copy( at, player->v.origin );
			LinkEdict( player, true );
			GM_SetCheat( GM_CHEAT_GOD, true );
			s_prey = i;
			s_preyHealth = e->v.health;
			Log( "prey: %s %d, health %.1f", classname, i, s_preyHealth );
			return;
		}
	}
	Log( "prey: no %s that can be reached", classname );
}

static void Tick()
{
	if ( s_prey )
		Aim();
	const entvars_t &v = GM_Entity( 1 )->v;
	GmClientState state;
	memset( &state, 0, sizeof( state ) );
	state.time = GM_LevelTime();
	state.frametime = 0.015f;
	Copy( v.origin, state.origin );
	Copy( v.velocity, state.velocity );
	Copy( v.view_ofs, state.viewheight );
	Copy( v.punchangle, state.punchangle );
	state.health = (int)v.health;
	state.weapons = v.weapons;
	state.waterlevel = v.waterlevel;
	state.onground = ( v.flags & FL_ONGROUND ) != 0;
	state.ducked = ( v.flags & FL_DUCKING ) != 0;
	state.viewentity = 1;
	state.viewmodel = GM_String( v.viewmodel );
	state.fov = v.fov;
	Deliver();
	s_client->Update( state );
	GmClientCommand move;
	s_client->CreateMove( 0.015f, true, move );
	GmCommand cmd;
	memset( &cmd, 0, sizeof( cmd ) );
	cmd.msec = 15;
	cmd.buttons = move.buttons;
	cmd.impulse = move.impulse;
	cmd.forwardmove = move.forwardmove;
	cmd.sidemove = move.sidemove;
	cmd.upmove = move.upmove;
	Copy( s_angles, cmd.viewangles );
	GM_PlayerCommand( cmd );
	GM_Frame( 0.015f );
	GM_FrameShown();
	GmPlayerView turn = GM_TakePlayerView();
	if ( turn.fixangle == 1 )
		Copy( turn.angles, s_angles );
	GmClientView &view = s_eyes;
	static std::string model;
	const int before = view.sequencecount;
	s_client->CalcView( view );
	if ( view.sequencecount != before || ( view.model ? view.model : "" ) != model )
	{
		model = view.model ? view.model : "";
		Log( "in the hand: %s sequence %d body %d at %.2f %.2f %.2f, eyes %.2f %.2f %.2f", view.model ? view.model : "nothing", view.sequence, view.body,
			view.modelorigin[0], view.modelorigin[1], view.modelorigin[2], view.origin[0], view.origin[1], view.origin[2] );
	}
	SetView();
	s_client->Effects();
	s_client->DrawEffects( s_view );
	s_client->Paint();					// the panels need several frames to find their places,
	Sleep( 15 );						// and vgui.dll counts the time by the clock
	s_tick++;
}

static LONG WINAPI Crash( EXCEPTION_POINTERS *e )
{
	HMODULE module = NULL;
	char name[MAX_PATH] = "?";
	GetModuleHandleExA( 6, (char *)e->ExceptionRecord->ExceptionAddress, &module );
	GetModuleFileNameA( module, name, sizeof( name ) );
	Log( "CRASH %08lx in %s+%x", e->ExceptionRecord->ExceptionCode, name, (unsigned)( (char *)e->ExceptionRecord->ExceptionAddress - (char *)module ) );
	const DWORD *stack = (const DWORD *)e->ContextRecord->Esp;
	for ( int i = 0, n = 0; i < 300 && n < 24; i++ )
	{
		HMODULE m = NULL;
		if ( stack[i] > 0x10000 && GetModuleHandleExA( 6, (char *)stack[i], &m ) && m )
		{
			GetModuleFileNameA( m, name, sizeof( name ) );
			Log( " %s+%x", strrchr( name, '\\' ) + 1, (unsigned)( stack[i] - (DWORD)m ) );
			n++;
		}
	}
	TerminateProcess( GetCurrentProcess(), 3 );
	return 0;
}

int main( int argc, char **argv )
{
	if ( argc < 9 )
		return puts( "hudtest <server dll> <client dll> <game folder> <map> <width> <height> <output folder> <script>" ), 2;
	s_root = argv[3];
	s_width = atoi( argv[5] );
	s_height = atoi( argv[6] );
	s_out = argv[7];
	CreateDirectoryA( argv[7], NULL );
	s_log = fopen( ( s_out + "\\log.txt" ).c_str(), "w" );
	if ( !s_log )
		return puts( "cannot write into the output folder" ), 2;
	SetErrorMode( SEM_NOGPFAULTERRORBOX | SEM_FAILCRITICALERRORS );
	SetUnhandledExceptionFilter( Crash );
	const unsigned char white[4] = { 255, 255, 255, 255 };
	MakeTexture( white, 1, 1, false );

	char self[MAX_PATH];
	GetModuleFileNameA( NULL, self, sizeof( self ) );
	*strrchr( self, '\\' ) = 0;
	HMODULE server = LoadLibraryA( argv[1] );
	if ( !LoadLibraryA( ( s_root + "\\vgui.dll" ).c_str() ) )
		return puts( "cannot load vgui.dll" ), 2;
	HMODULE client = LoadLibraryA( ( std::string( self ) + "\\gunman_clientengine.dll" ).c_str() );
	if ( !server || !client )
		return printf( "cannot load the DLLs (error %lu)\n", GetLastError() ), 2;
	s_client = ( (GmClientEngineFunction)GetProcAddress( client, GM_CLIENTENGINE_FUNCTION ) )();
	for ( size_t i = 0; i < s_root.size(); i++ )
		if ( s_root[i] == '\\' )
			s_root[i] = '/';
	static const std::string folder = s_root + "/rewolf";
	static const GmClientHost clienthost = { folder.c_str(), Load, Free, ClientPrint, CenterPrint, CheckParm, MakeTexture, FreeTexture, Draw, AddCommand, ToServer,
		Console, RegisterCvar, SetCvar, CvarString, PlaySound_, KeyBinding, GetViewAngles, SetViewAngles, PointContents, CalcShake, ApplyShake,
		GM_GetLink, ShownEntity, DrawWorld, ShowModels, ShowLights, ClientDecal, PlaySoundAt, StopSound };
	static const GmEngineHost serverhost = { s_out.c_str(), Load, Free, Print, Seconds, NoPrecache, NoSound, Message, NoLight, NoDecal, NoFreed, Line, Line, NoCvar };
	if ( s_client->version != GM_CLIENTENGINE_VERSION || !s_client->Start( &clienthost, argv[2], s_width, s_height ) || !GM_EngineInit( &serverhost, server ) )
		return puts( "did not start" ), 2;

	GM_SetEngineCvar( "sv_cheats", "1" );						// for impulse 101
	int size;
	const std::string map = argv[4];
	char *bsp = Load( ( "maps\\" + map + ".bsp" ).c_str(), &size );
	const void *original = bsp ? GM_FindMap( bsp, size, size ) : NULL;
	if ( !original || !GM_LevelStart( map.c_str(), original, size, GM_START_NEW ) )
		return puts( "the map did not start" ), 2;
	s_client->LevelStart( ( "maps/" + map + ".bsp" ).c_str() );
	GM_PlayerJoin( "Player", s_angles );

	FILE *script = fopen( argv[8], "r" );
	char line[256], word[128];
	while ( script && fgets( line, sizeof( line ), script ) )
	{
		int ticks;
		line[strcspn( line, "\r\n" )] = 0;
		if ( !line[0] )
			continue;
		Log( "> %s", line );
		if ( sscanf( line, "run %d", &ticks ) == 1 )
			while ( ticks-- > 0 )
				Tick();
		else if ( sscanf( line, "look %f %f", &s_angles[0], &s_angles[1] ) == 2 )
			;
		else if ( sscanf( line, "size %d %d", &s_width, &s_height ) == 2 )
			s_client->Resize( s_width, s_height );
		else if ( !strcmp( line, "world" ) )
			s_world = true;
		else if ( !strncmp( line, "effect ", 7 ) )
			Effect( line + 7 );
		else if ( sscanf( line, "shot %127s", word ) == 1 )
			Shot( word );
		else if ( sscanf( line, "hunt %127s", word ) == 1 )
			Hunt( word );
		else if ( sscanf( line, "goto %127s", word ) == 1 )
		{
			for ( int i = 2; i < GM_EntityCount(); i++ )
			{
				edict_t *e = GM_Entity( i );
				if ( e->free || strcmp( GM_String( e->v.classname ), word ) || e->v.owner )
					continue;
				edict_t *player = GM_Entity( 1 );
				for ( int k = 0; k < 3; k++ )
					player->v.origin[k] = ( e->v.absmin[k] + e->v.absmax[k] ) * 0.5f;
				player->v.origin[2] += 20;
				LinkEdict( player, true );
				break;
			}
		}
		else
			Console( line );
	}
	Log( "DONE" );
	fclose( s_log );
	TerminateProcess( GetCurrentProcess(), 0 );				// the DLLs are not made to be unloaded
}
