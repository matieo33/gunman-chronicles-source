// See gm_clientengine.h. Addresses are places in the retail hw.dll, where the code does what is written here.
#include <math.h>
#include <stdarg.h>
#include <string.h>
#include <map>
#include "wrect.h"
#include "cl_dll.h"
#include "const.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "cvardef.h"
#include "usercmd.h"
#include "ref_params.h"
#include "pm_movevars.h"
#include "pmtrace.h"
#include "triangleapi.h"
#include "r_efx.h"
#include "event_api.h"
#include "demo_api.h"
#include "net_api.h"
#include "screenfade.h"
#include "gm_clientlocal.h"

const GmClientHost *g_host;
int g_width = 640, g_height = 480;

static HMODULE s_dll;
static std::string s_dllName;
static bool s_running;							// the HUD has been started
GmClientState s_state;
static std::string s_level;
static float s_crosshairangle[3], s_viewangles[3], s_vieworigin[3];
static int s_intermission;
cl_entity_t s_entities[2], s_viewmodel;
static int s_weaponcount;						// how many times an animation of the weapon began
static bool s_weaponstarted;					// 10E7CD68: 0 until the weapon is drawn for the first time

static void Print( bool developer, const char *format, va_list args )
{
	char text[2048];
	_vsnprintf( text, sizeof( text ) - 1, format, args );
	text[sizeof( text ) - 1] = 0;
	g_host->Print( text, developer );
}
void Printf( char *format, ... ) { va_list a; va_start( a, format ); Print( false, format, a ); va_end( a ); }
void DPrintf( char *format, ... ) { va_list a; va_start( a, format ); Print( true, format, a ); va_end( a ); }
static void NPrintf( int, char *, ... ) {}
static void NXPrintf( struct con_nprint_s *, char *, ... ) {}

//-----------------------------------------------------------------------------
// Drawing
//-----------------------------------------------------------------------------
static std::vector<GmQuad> s_quads;
static int s_texture;
static GmBlend s_blend;
static bool s_scissor;
static float s_scissorRect[4];

void G_Flush()
{
	if ( !s_quads.empty() )
		g_host->Draw( s_texture, s_blend, &s_quads[0], (int)s_quads.size() );
	s_quads.clear();
}

void G_Draw( int texture, GmBlend blend, const GmQuad &quad )
{
	if ( texture != s_texture || blend != s_blend )
		G_Flush();
	s_texture = texture;
	s_blend = blend;
	s_quads.push_back( quad );
}

// umax and vmax: how much of the texture the picture fills
int G_MakeTexture( const unsigned char *rgba, int wide, int tall, bool smooth, float &umax, float &vmax )
{
	int w = 1, h = 1;
	while ( w < wide )
		w *= 2;
	while ( h < tall )
		h *= 2;
	umax = (float)wide / w;
	vmax = (float)tall / h;
	if ( w == wide && h == tall )
		return g_host->MakeTexture( rgba, w, h, smooth );
	std::vector<unsigned char> padded( w * h * 4 );
	for ( int y = 0; y < tall; y++ )
		memcpy( &padded[y * w * 4], rgba + y * wide * 4, wide * 4 );
	return g_host->MakeTexture( &padded[0], w, h, smooth );
}

static void SetColor( GmQuad &q, int r, int g, int b, int a )
{
	const int c[4] = { r, g, b, a };
	for ( int i = 0; i < 4; i++ )
		q.color[i] = (unsigned char)( c[i] < 0 ? 0 : c[i] > 255 ? 255 : c[i] );
}

static void FillRGBA( int x, int y, int width, int height, int r, int g, int b, int a )		// 100276F0
{
	GmQuad q = { (float)x, (float)y, (float)( x + width ), (float)( y + height ), 0, 0, 1, 1 };
	SetColor( q, r, g, b, a );
	G_Draw( 0, GM_DRAW_ADD_ALPHA, q );
}

//-----------------------------------------------------------------------------
// Sprites
//-----------------------------------------------------------------------------
struct Frame { int width, height, texture; float umax, vmax; std::vector<unsigned char> pixels; };
struct Sprite
{
	std::string name;
	std::vector<Frame> frames;
	unsigned char palette[256][4];
};
static std::vector<Sprite *> s_sprites;				// a handle is the index + 1
static Sprite *s_sprite;							// set by SPR_Set
static int s_spriteColor[3];

static Sprite *GetSprite( HSPRITE handle )
{
	return handle > 0 && handle <= (int)s_sprites.size() ? s_sprites[handle - 1] : NULL;
}

static HSPRITE SPR_LoadFile( const char *name )		// 100073C0
{
	if ( !name )
		return 0;
	for ( size_t i = 0; i < s_sprites.size(); i++ )
		if ( !_stricmp( s_sprites[i]->name.c_str(), name ) )
			return (HSPRITE)i + 1;
	if ( s_sprites.size() >= 128 )
	{
		Printf( "cannot allocate more than 128 HUD sprites\n" );
		return 0;
	}
	int size = 0;
	char *file = g_host->LoadFile( name, &size );
	const unsigned char *data = (const unsigned char *)file, *end = data + size;
	if ( !file || size < 44 || memcmp( data, "IDSP", 4 ) || *(int *)( data + 4 ) != 2 )
	{
		if ( file )
			g_host->FreeFile( file );
		return 0;
	}
	Sprite *sprite = new Sprite;
	sprite->name = name;
	const int format = *(int *)( data + 12 ), count = *(int *)( data + 28 ), colors = *(short *)( data + 40 );
	const unsigned char *palette = data + 42;
	for ( int i = 0; i < 256; i++ )					// GL_Upload8 for the four formats
	{
		const unsigned char *c = palette + ( i < colors ? i : 0 ) * 3;
		if ( format == 2 && colors == 256 )			// the last colour, the index is the alpha
			c = palette + 255 * 3;
		memcpy( sprite->palette[i], c, 3 );
		sprite->palette[i][3] = format == 2 ? (unsigned char)i : 255;
	}
	if ( format == 3 )
		memset( sprite->palette[255], 0, 4 );
	const unsigned char *p = palette + colors * 3;
	for ( int i = 0; i < count && p + 4 <= end; i++ )
	{
		int inGroup = 1;
		if ( *(int *)p )							// a group: only its first picture is ever shown by the HUD
		{
			inGroup = *(int *)( p + 4 );
			p += 4 + 4 + 4 * inGroup;
		}
		else
			p += 4;
		for ( int k = 0; k < inGroup && p + 16 <= end; k++ )
		{
			Frame f;
			f.width = *(int *)( p + 8 );
			f.height = *(int *)( p + 12 );
			f.texture = -1;
			p += 16;
			const int bytes = f.width * f.height;
			if ( bytes < 0 || p + bytes > end )
				break;
			if ( !k )
			{
				f.pixels.assign( p, p + bytes );
				sprite->frames.push_back( f );
			}
			p += bytes;
		}
	}
	g_host->FreeFile( file );
	s_sprites.push_back( sprite );
	return (HSPRITE)s_sprites.size();
}

static Frame *GetFrame( Sprite *sprite, int frame )
{
	if ( !sprite || sprite->frames.empty() )
		return NULL;
	if ( frame < 0 || frame >= (int)sprite->frames.size() )
		frame = 0;
	Frame &f = sprite->frames[frame];
	if ( f.texture < 0 )
	{
		std::vector<unsigned char> rgba( f.pixels.size() * 4 + 4 );
		for ( size_t i = 0; i < f.pixels.size(); i++ )
			memcpy( &rgba[i * 4], sprite->palette[f.pixels[i]], 4 );
		f.texture = G_MakeTexture( &rgba[0], f.width, f.height, true, f.umax, f.vmax );
	}
	return &f;
}

const char *SpriteName( HSPRITE handle )
{
	const Sprite *sprite = GetSprite( handle );
	return sprite ? sprite->name.c_str() : "";
}

static int SPR_FramesOf( HSPRITE h ) { Sprite *s = GetSprite( h ); return s ? (int)s->frames.size() : 0; }
static int SPR_HeightOf( HSPRITE h, int frame ) { Frame *f = GetFrame( GetSprite( h ), frame ); return f ? f->height : 0; }
static int SPR_WidthOf( HSPRITE h, int frame ) { Frame *f = GetFrame( GetSprite( h ), frame ); return f ? f->width : 0; }

static void SPR_SetColor( HSPRITE handle, int r, int g, int b )			// 10007660
{
	s_sprite = GetSprite( handle );
	s_spriteColor[0] = r;
	s_spriteColor[1] = g;
	s_spriteColor[2] = b;
}

static void DrawSprite( GmBlend blend, int frame, int x, int y, const wrect_t *rect )		// 100273D0
{
	Frame *f = GetFrame( s_sprite, frame );
	if ( !f || x >= g_width || y >= g_height )								// 100076F0
		return;
	GmQuad q = { (float)x, (float)y, (float)( x + f->width ), (float)( y + f->height ), 0, 0, f->umax, f->vmax };
	// 10027210: not a rectangle, or outside of the picture: all of it
	if ( rect && rect->left < rect->right && rect->top < rect->bottom && rect->right > 0 && rect->bottom > 0 )
	{
		const int l = rect->left > 0 ? rect->left : 0, t = rect->top > 0 ? rect->top : 0;
		const int r = rect->right < f->width ? rect->right : f->width, b = rect->bottom < f->height ? rect->bottom : f->height;
		if ( l < r && t < b )
		{
			q.x1 = (float)( x + r - l );
			q.y1 = (float)( y + b - t );
			q.u0 = ( l + 0.5f ) / f->width * f->umax;						// 10027350
			q.u1 = ( r - 0.5f ) / f->width * f->umax;
			q.v0 = ( t + 0.5f ) / f->height * f->vmax;
			q.v1 = ( b - 0.5f ) / f->height * f->vmax;
		}
	}
	if ( s_scissor )
	{
		GmQuad c = q;
		c.x0 = max( q.x0, s_scissorRect[0] );
		c.y0 = max( q.y0, s_scissorRect[1] );
		c.x1 = min( q.x1, s_scissorRect[2] );
		c.y1 = min( q.y1, s_scissorRect[3] );
		if ( c.x0 >= c.x1 || c.y0 >= c.y1 )
			return;
		const float du = ( q.u1 - q.u0 ) / ( q.x1 - q.x0 ), dv = ( q.v1 - q.v0 ) / ( q.y1 - q.y0 );
		c.u0 = q.u0 + ( c.x0 - q.x0 ) * du;
		c.u1 = q.u0 + ( c.x1 - q.x0 ) * du;
		c.v0 = q.v0 + ( c.y0 - q.y0 ) * dv;
		c.v1 = q.v0 + ( c.y1 - q.y0 ) * dv;
		q = c;
	}
	SetColor( q, s_spriteColor[0], s_spriteColor[1], s_spriteColor[2], 255 );
	G_Draw( f->texture, blend, q );
}
static void SPR_DrawSolid( int frame, int x, int y, const wrect_t *rect ) { DrawSprite( GM_DRAW_SOLID, frame, x, y, rect ); }		// 10027590
static void SPR_DrawWithHoles( int frame, int x, int y, const wrect_t *rect ) { DrawSprite( GM_DRAW_HOLES, frame, x, y, rect ); }	// 100275B0
static void SPR_DrawAdd( int frame, int x, int y, const wrect_t *rect ) { DrawSprite( GM_DRAW_ADD, frame, x, y, rect ); }			// 10027620

static void SPR_ScissorOn( int x, int y, int width, int height )			// 10027150
{
	x = min( max( x, 0 ), g_width );
	y = min( max( y, 0 ), g_height );
	s_scissorRect[0] = (float)x;
	s_scissorRect[1] = (float)y;
	s_scissorRect[2] = (float)( x + min( max( width, 0 ), g_width - x ) );
	s_scissorRect[3] = (float)( y + min( max( height, 0 ), g_height - y ) );
	s_scissor = true;
}
static void SPR_ScissorOff() { s_scissor = false; }

//-----------------------------------------------------------------------------
// Files
//-----------------------------------------------------------------------------
static byte *LoadFile( char *path, int, int *length )
{
	int size = 0;
	char *file = g_host->LoadFile( path, &size );
	if ( length )
		*length = file ? size : 0;
	if ( !file )
		return NULL;
	byte *copy = (byte *)malloc( size + 1 );
	memcpy( copy, file, size );
	copy[size] = 0;
	g_host->FreeFile( file );
	return copy;
}
static void FreeFile( void *data ) { free( data ); }

static char *ParseFile( char *data, char *token )						// COM_Parse
{
	int length = 0;
	token[0] = 0;
	if ( !data )
		return NULL;
	for ( ;; )
	{
		while ( *data && (byte)*data <= ' ' )
			data++;
		if ( !*data )
			return NULL;
		if ( data[0] != '/' || data[1] != '/' )
			break;
		while ( *data && *data != '\n' )
			data++;
	}
	if ( *data == '"' )
	{
		data++;
		for ( ;; )
		{
			const char c = *data++;
			if ( c == '"' || !c )
			{
				token[length] = 0;
				return c ? data : data - 1;
			}
			token[length++] = c;
		}
	}
	if ( strchr( "{})(',", *data ) )
	{
		token[0] = *data;
		token[1] = 0;
		return data + 1;
	}
	do
		token[length++] = *data++;
	while ( (byte)*data > ' ' && !strchr( "{})(',", *data ) );
	token[length] = 0;
	return data;
}

static client_sprite_t *SPR_List( char *name, int *count )				// 10002A10
{
	static std::map<std::string, std::vector<client_sprite_t> > lists;
	*count = 0;
	std::vector<client_sprite_t> &list = lists[name];
	if ( list.empty() )
	{
		char *file = (char *)LoadFile( name, 5, NULL ), token[1024];
		if ( !file )
			return NULL;
		char *p = ParseFile( file, token );
		const int wanted = atoi( token );
		for ( int i = 0; i < wanted && p; i++ )
		{
			client_sprite_t s;
			memset( &s, 0, sizeof( s ) );
			p = ParseFile( p, token );
			strncpy( s.szName, token, sizeof( s.szName ) - 1 );
			p = ParseFile( p, token );
			s.iRes = atoi( token );
			p = ParseFile( p, token );
			strncpy( s.szSprite, token, sizeof( s.szSprite ) - 1 );
			p = ParseFile( p, token );
			s.rc.left = atoi( token );
			p = ParseFile( p, token );
			s.rc.top = atoi( token );
			p = ParseFile( p, token );
			s.rc.right = s.rc.left + atoi( token );
			p = ParseFile( p, token );
			s.rc.bottom = s.rc.top + atoi( token );
			list.push_back( s );
		}
		free( file );
	}
	*count = (int)list.size();
	return list.empty() ? NULL : &list[0];
}

//-----------------------------------------------------------------------------
// Letters: the fonts of gfx.wad and fonts.wad
//-----------------------------------------------------------------------------
struct WadFont
{
	int texture, rowheight, rows;
	float umax, vmax;
	short offset[256], width[256];
};
static WadFont s_credits, s_console;
static float s_textColor[3] = { 1, 1, 1 };

static void LoadFont( WadFont &font, const char *wad, const char *lump )
{
	int size = 0;
	memset( &font, 0, sizeof( font ) );
	char *file = g_host->LoadFile( wad, &size );
	if ( !file )
		return;
	const int count = *(int *)( file + 4 );
	for ( int i = 0; i < count; i++ )
	{
		const char *entry = file + *(int *)( file + 8 ) + i * 32;
		if ( _strnicmp( entry + 16, lump, 16 ) )
			continue;
		const byte *data = (const byte *)file + *(int *)entry;
		font.rows = *(int *)( data + 4 );
		font.rowheight = *(int *)( data + 12 );
		for ( int c = 0; c < 256; c++ )
		{
			font.offset[c] = *(short *)( data + 0x10 + c * 4 );
			font.width[c] = *(short *)( data + 0x12 + c * 4 );
		}
		const byte *pixels = data + 0x410, *palette = pixels + 256 * font.rows + 2;
		std::vector<byte> rgba( 256 * font.rows * 4 );
		for ( int k = 0; k < 256 * font.rows; k++ )
		{
			if ( pixels[k] == 255 )
				continue;
			memcpy( &rgba[k * 4], palette + pixels[k] * 3, 3 );
			rgba[k * 4 + 3] = 255;
		}
		font.texture = G_MakeTexture( &rgba[0], 256, font.rows, true, font.umax, font.vmax );
		break;
	}
	g_host->FreeFile( file );
}

static void DrawLetter( const WadFont &font, GmBlend blend, int x, int y, int c, int r, int g, int b )
{
	const int column = font.offset[c] & 255, row = font.offset[c] >> 8, wide = font.width[c];
	const float v = font.vmax / font.rows;
	GmQuad q = { (float)x, (float)y, (float)( x + wide ), (float)( y + font.rowheight ),
		column / 256.0f, row * v, ( column + wide ) / 256.0f, ( row + font.rowheight ) * v };
	SetColor( q, r, g, b, 255 );
	G_Draw( font.texture, blend, q );
}

static int DrawCharacter( int x, int y, int number, int r, int g, int b )			// 100927C0
{
	if ( ( !r && !g && !b ) || !s_credits.rows )
		return 0;
	number &= 255;
	DrawLetter( s_credits, GM_DRAW_ADD, x, y, number, r, g, b );
	return s_credits.width[number];
}

static int DrawConsoleString( int x, int y, char *text )							// 10026580
{
	if ( s_console.rows && y > -s_console.rowheight )
		for ( ; *text; text++ )
		{
			const int c = (byte)*text;
			if ( y >= 0 && c != ' ' )
				DrawLetter( s_console, GM_DRAW_HOLES, x, y, c, (int)( s_textColor[0] * 255 ), (int)( s_textColor[1] * 255 ), (int)( s_textColor[2] * 255 ) );
			x += s_console.width[c];
		}
	s_textColor[0] = s_textColor[1] = s_textColor[2] = 1;							// 10026120
	return x;
}
static void SetTextColor( float r, float g, float b ) { s_textColor[0] = r; s_textColor[1] = g; s_textColor[2] = b; }
static void ConsoleStringSize( const char *text, int *length, int *height )		// 10001D20
{
	*length = 0;
	*height = s_console.rowheight;
	for ( ; text && *text; text++ )
		*length += s_console.width[(byte)*text];
}

static int ScreenInfo( SCREENINFO *info )											// 100018F0
{
	if ( !info || info->iSize != sizeof( SCREENINFO ) )
		return 0;
	info->iWidth = g_width;
	info->iHeight = g_height;
	info->iFlags = SCRINFO_SCREENFLASH;
	info->iCharHeight = s_credits.rowheight;
	memcpy( info->charWidths, s_credits.width, sizeof( info->charWidths ) );
	return sizeof( SCREENINFO );
}

static HSPRITE s_crosshair;												// stays over a new level; only 100074A0, the end of the client DLL, clears it
static wrect_t s_crosshairRect;
static int s_crosshairColor[3];
static void SetCrosshairSprite( HSPRITE sprite, wrect_t rect, int r, int g, int b )	// 10007300
{
	s_crosshair = sprite;
	s_crosshairRect = rect;
	s_crosshairColor[0] = r;
	s_crosshairColor[1] = g;
	s_crosshairColor[2] = b;
}

//-----------------------------------------------------------------------------
// Settings and commands
//-----------------------------------------------------------------------------
struct Cvar { cvar_t cvar; std::string name, string; };
struct NoCase { bool operator()( const std::string &a, const std::string &b ) const { return _stricmp( a.c_str(), b.c_str() ) < 0; } };
static std::map<std::string, Cvar *, NoCase> s_cvars;
static std::map<std::string, void ( * )( void ), NoCase> s_commands;
static std::map<std::string, pfnUserMsgHook> s_messages;
static int s_argc;
static const char **s_argv;

static cvar_t *FindCvar( const char *name )
{
	std::map<std::string, Cvar *, NoCase>::iterator i = s_cvars.find( name );
	return i == s_cvars.end() ? NULL : &i->second->cvar;
}
static void StoreCvar( Cvar *c, const char *value )
{
	c->string = value;
	c->cvar.string = (char *)c->string.c_str();
	c->cvar.value = (float)atof( value );
}
cvar_t *RegisterCvar( char *name, char *value, int flags )
{
	if ( cvar_t *old = FindCvar( name ) )
		return old;
	Cvar *c = new Cvar;
	memset( &c->cvar, 0, sizeof( c->cvar ) );
	c->name = name;
	c->cvar.name = (char *)c->name.c_str();
	c->cvar.flags = flags | FCVAR_CLIENTDLL;
	StoreCvar( c, value );
	s_cvars[name] = c;
	g_host->RegisterCvar( name, value, ( flags & FCVAR_ARCHIVE ) != 0 );
	return &c->cvar;
}
static char *CvarString( char *name )
{
	if ( cvar_t *c = FindCvar( name ) )
		return c->string;
	const char *value = g_host->CvarString( name );
	return (char *)( value ? value : "" );
}
float CvarFloat( char *name ) { return (float)atof( CvarString( name ) ); }
static cvar_t *CvarPointer( const char *name ) { return FindCvar( name ); }
static void CvarSet( char *name, float value )
{
	char text[64];
	if ( value == (int)value )
		sprintf( text, "%d", (int)value );
	else
		sprintf( text, "%f", value );
	std::map<std::string, Cvar *, NoCase>::iterator i = s_cvars.find( name );
	if ( i != s_cvars.end() )
		StoreCvar( i->second, text );
	g_host->SetCvar( name, text );
}

static int AddCommand( char *name, void ( *function )( void ) )
{
	if ( !name || s_commands.count( name ) )
		return 0;
	s_commands[name] = function;
	g_host->AddCommand( name );
	return 1;
}
static int HookMessage( char *name, pfnUserMsgHook function ) { s_messages[name] = function; return 1; }
static int ToServer( char *line ) { g_host->ServerCommand( line ); return 1; }
static int ToConsole( char *line ) { g_host->ClientCommand( line ); return 1; }
static int Argc() { return s_argc; }
static char *Argv( int i ) { return (char *)( i >= 0 && i < s_argc ? s_argv[i] : "" ); }

//-----------------------------------------------------------------------------
// Texts: titles.txt, and those that come from the map
//-----------------------------------------------------------------------------
static struct NetText { client_textmessage_t message; char name[32], text[512]; } s_netTexts[4];	// 100926E0

static std::map<std::string, client_textmessage_t *, NoCase> s_titles;

static void LoadTitles()												// TextMessageParse
{
	static client_textmessage_t now;
	char *file = (char *)LoadFile( "titles.txt", 5, NULL );
	std::string name, text;
	bool inText = false;
	for ( char *line = file; line && *line; )
	{
		char *next = line + strcspn( line, "\n" );
		const bool more = *next != 0;
		*next = 0;
		std::string raw = line, word = line;
		line = more ? next + 1 : next;
		if ( !raw.empty() && raw[raw.size() - 1] == '\r' )
			raw.erase( raw.size() - 1 );
		const size_t first = raw.find_first_not_of( " \t" ), last = raw.find_last_not_of( " \t" );
		word = first == std::string::npos ? "" : raw.substr( first, last - first + 1 );
		if ( inText )
		{
			if ( word[0] != '}' )
			{
				text += raw + "\n";
				continue;
			}
			client_textmessage_t *m = new client_textmessage_t( now );
			if ( !text.empty() )
				text.erase( text.size() - 1 );
			m->pName = _strdup( name.c_str() );
			m->pMessage = _strdup( text.c_str() );
			if ( !s_titles.count( name ) )
				s_titles[name] = m;
			inText = false;
		}
		else if ( word[0] == '{' )
		{
			inText = true;
			text = "";
		}
		else if ( word[0] == '$' )
		{
			char key[32] = "";
			float v[4] = { 0, 0, 0, 0 };
			sscanf( word.c_str() + 1, "%31s %f %f %f %f", key, &v[0], &v[1], &v[2], &v[3] );
			if ( !_stricmp( key, "position" ) ) { now.x = v[0]; now.y = v[1]; }
			else if ( !_stricmp( key, "effect" ) ) now.effect = (int)v[0];
			else if ( !_stricmp( key, "fxtime" ) ) now.fxtime = v[0];
			else if ( !_stricmp( key, "fadein" ) ) now.fadein = v[0];
			else if ( !_stricmp( key, "fadeout" ) ) now.fadeout = v[0];
			else if ( !_stricmp( key, "holdtime" ) ) now.holdtime = v[0];
			else if ( !_stricmp( key, "color" ) ) { now.r1 = (byte)v[0]; now.g1 = (byte)v[1]; now.b1 = (byte)v[2]; now.a1 = (byte)v[3]; }
			else if ( !_stricmp( key, "color2" ) ) { now.r2 = (byte)v[0]; now.g2 = (byte)v[1]; now.b2 = (byte)v[2]; now.a2 = (byte)v[3]; }
		}
		else if ( !word.empty() && word.compare( 0, 2, "//" ) )
			name = word;
	}
	free( file );
}

static client_textmessage_t *FindText( const char *name )
{
	if ( !name )
		return NULL;
	for ( int i = 0; i < 4; i++ )
		if ( s_netTexts[i].name[0] && !_stricmp( name, s_netTexts[i].name ) )
			return &s_netTexts[i].message;
	std::map<std::string, client_textmessage_t *, NoCase>::iterator title = s_titles.find( name );
	return title == s_titles.end() ? NULL : title->second;
}

static int CallMessage( const char *name, const void *data, int size )
{
	std::map<std::string, pfnUserMsgHook>::iterator i = s_messages.find( name );
	if ( i == s_messages.end() )
		return 0;
	std::vector<char> copy( size + 1 );
	if ( size )
		memcpy( &copy[0], data, size );
	i->second( name, size, &copy[0] );
	return 1;
}

static void NetText_( const byte *p, int size )						// TE_TEXTMESSAGE in CL_ParseTEnt
{
	if ( size < 23 )
		return;
	const int channel = p[1] & 3;
	NetText &n = s_netTexts[channel];
	client_textmessage_t &m = n.message;
	memset( &m, 0, sizeof( m ) );
#define WORD_AT( at ) ( *(const unsigned short *)( p + at ) )
	m.x = (short)WORD_AT( 2 ) / 8192.0f;
	m.y = (short)WORD_AT( 4 ) / 8192.0f;
	m.effect = p[6];
	m.r1 = p[7]; m.g1 = p[8]; m.b1 = p[9]; m.a1 = p[10];
	m.r2 = p[11]; m.g2 = p[12]; m.b2 = p[13]; m.a2 = p[14];
	m.fadein = WORD_AT( 15 ) / 256.0f;
	m.fadeout = WORD_AT( 17 ) / 256.0f;
	m.holdtime = WORD_AT( 19 ) / 256.0f;
	int at = 21;
	if ( m.effect == 2 )
	{
		m.fxtime = WORD_AT( at ) / 256.0f;
		at += 2;
	}
	int length = 0;
	while ( at < size && p[at] && length < (int)sizeof( n.text ) - 1 )
		n.text[length++] = p[at++];
	n.text[length] = 0;
	sprintf( n.name, "__NETMESSAGE__%d", channel + 1 );
	m.pName = n.name;
	m.pMessage = n.text;
	CallMessage( "HudText", n.name, (int)strlen( n.name ) + 1 );
}

//-----------------------------------------------------------------------------
// The rest of the functions for the client DLL
//-----------------------------------------------------------------------------
static void PlayerInfo( int number, hud_player_info_t *info )
{
	memset( info, 0, sizeof( *info ) );
	if ( number == 1 )
	{
		info->name = "Player";
		info->model = "";
		info->thisplayer = 1;
	}
}
static void PlayByName( char *sample, float volume )					// 10001B00
{
	g_host->PlaySound( sample, volume < 0 ? 0 : volume > 1 ? 1 : volume );
}
static void PlayByIndex( int, float ) {}								// the DLL never does this
static void PlayAt( char *sample, float volume, float *origin )			// 10001B60
{
	g_host->PlaySoundAt( 0, origin, 6, sample, volume < 0 ? 0 : volume > 1 ? 1 : volume, 1, 0, 100 );
}
void Angles( const float *a, float *forward, float *right, float *up )		// 10046C20
{
	const float k = (float)( 3.14159265358979323846 / 180 );
	const float sy = sinf( a[1] * k ), cy = cosf( a[1] * k ), sp = sinf( a[0] * k ), cp = cosf( a[0] * k ), sr = sinf( a[2] * k ), cr = cosf( a[2] * k );
	if ( forward ) { forward[0] = cp * cy; forward[1] = cp * sy; forward[2] = -sp; }
	if ( right ) { right[0] = -sr * sp * cy + cr * sy; right[1] = -sr * sp * sy - cr * cy; right[2] = -sr * cp; }
	if ( up ) { up[0] = cr * sp * cy + sr * sy; up[1] = cr * sp * sy - sr * cy; up[2] = cr * cp; }
}
static void ConsolePrintText( const char *text ) { g_host->Print( text, false ); }
static void CenterPrintText( const char *text ) { g_host->CenterPrint( text ); }
static int CenterX() { return g_width / 2; }
static int CenterY() { return g_height / 2; }
static void ReadViewAngles( float *a ) { g_host->GetViewAngles( a ); }
static void WriteViewAngles( float *a ) { g_host->SetViewAngles( a ); }
static int MaxClients() { return 1; }
static const char *NoValue( const char * ) { return ""; }
static float NoMaxspeed() { return 0; }									// no limit: the game DLL has none for the player
static int CheckParm( char *parm, char **next ) { if ( next ) *next = NULL; return g_host->CheckParm( parm ); }
static void KeyEvent( int, int ) {}										// only the original's own mouse code, which is off
static void MousePosition( int *x, int *y ) { *x = CenterX(); *y = CenterY(); }
static int Zero() { return 0; }
static cl_entity_t *LocalPlayer() { return &s_entities[1]; }
static cl_entity_t *ViewModel() { return &s_viewmodel; }
static float ClientTime() { return (float)s_state.time; }
static void CalcShake() { g_host->CalcShake(); }
static void ApplyShake( float *origin, float *angles, float factor ) { g_host->ApplyShake( origin, angles, factor ); }
static int PointContents( float *point, int *truecontents )
{
	const int contents = g_host->PointContents( point );
	if ( truecontents )
		*truecontents = contents;
	return contents;
}
static int WaterEntity( float * ) { return -1; }						// waves: Source's water has none
void WeaponAnim( int sequence, int body )						// 10002F30, svc_weaponanim 10012190
{
	s_viewmodel.curstate.weaponanim = sequence;
	s_viewmodel.curstate.body = body;
	s_weaponstarted = false;
}
float RandomFloat( float low, float high ) { return low + ( high - low ) * rand() / (float)RAND_MAX; }
long RandomLong( long low, long high ) { return high <= low ? low : low + ( rand() * 32768 + rand() ) % ( high - low + 1 ); }
static const char *GameDirectory() { return g_host->gamedir; }
static const char *LookupBinding( const char *command ) { return g_host->KeyBinding( command ); }
static const char *LevelName() { return s_level.c_str(); }
static screenfade_t s_fade;												// shown by Source, see gm_host.cpp
static void ReadFade( screenfade_t *f ) { *f = s_fade; }
static void WriteFade( screenfade_t *f ) { s_fade = *f; }

static int Nothing() { return 0; }										// takes any arguments

static cl_enginefunc_t s_functions =
{
	SPR_LoadFile, SPR_FramesOf, SPR_HeightOf, SPR_WidthOf, SPR_SetColor, SPR_DrawSolid, SPR_DrawWithHoles, SPR_DrawAdd,
	SPR_ScissorOn, SPR_ScissorOff, SPR_List, FillRGBA, ScreenInfo, SetCrosshairSprite, RegisterCvar, CvarFloat, CvarString,
	AddCommand, HookMessage, ToServer, ToConsole, PlayerInfo, PlayByName, PlayByIndex, Angles, FindText, DrawCharacter,
	DrawConsoleString, SetTextColor, ConsoleStringSize, ConsolePrintText, CenterPrintText, CenterX, CenterY, ReadViewAngles,
	WriteViewAngles, MaxClients, CvarSet, Argc, Argv, Printf, DPrintf, NPrintf, NXPrintf, NoValue, NoValue, NoMaxspeed, CheckParm,
	KeyEvent, MousePosition, Zero, LocalPlayer, ViewModel, NULL, ClientTime, CalcShake, ApplyShake, PointContents,
	WaterEntity, NULL, NULL, NULL, NULL, PlayAt, NULL, NULL, WeaponAnim,
	RandomFloat, RandomLong, NULL, Zero, GameDirectory, CvarPointer, LookupBinding, LevelName, ReadFade, WriteFade,
	V_Root, V_ViewportPaintBackground, LoadFile, ParseFile, FreeFile
};

//-----------------------------------------------------------------------------
// The client DLL
//-----------------------------------------------------------------------------
static struct
{
	int ( *Initialize )( cl_enginefunc_t *, int );
	int ( *HUD_Init )( void );
	int ( *HUD_VidInit )( void );
	int ( *HUD_Redraw )( float, int );
	int ( *HUD_UpdateClientData )( client_data_t *, float );
	void ( *HUD_Frame )( double );
	void ( *HUD_Shutdown )( void );
	void ( *CL_CreateMove )( float, usercmd_t *, int );
	void ( *V_CalcRefdef )( ref_params_t * );
	int ( *CL_IsThirdPerson )( void );
	GmEffectFunctions effects;
} s_client;

static bool Start( const GmClientHost *host, const char *clientdll, int width, int height )
{
	g_host = host;
	g_width = width;
	g_height = height;
	s_dllName = clientdll;
	s_dll = LoadLibraryA( clientdll );
	if ( !s_dll )
	{
		Printf( "Gunman: cannot load %s (error %d)\n", clientdll, (int)GetLastError() );
		return false;
	}
	static const char *names[] = { "Initialize", "HUD_Init", "HUD_VidInit", "HUD_Redraw", "HUD_UpdateClientData", "HUD_Frame", "HUD_Shutdown",
		"CL_CreateMove", "V_CalcRefdef", "CL_IsThirdPerson",
		"HUD_TempEntUpdate", "HUD_StudioEvent", "HUD_DrawTransparentTriangles", "HUD_CreateEntities", "HUD_GetUserEntity" };
	for ( int i = 0; i < ARRAYSIZE( names ); i++ )
	{
		( (FARPROC *)&s_client )[i] = GetProcAddress( s_dll, names[i] );
		if ( !( (FARPROC *)&s_client )[i] )
		{
			Printf( "Gunman: %s has no %s\n", clientdll, names[i] );
			return false;
		}
	}

	static triangleapi_t tri;
	static efx_api_t efx;
	static event_api_t event;
	static demo_api_t demo;
	static net_api_t net;
	static const struct { void *table; size_t size; } tables[] = { { &tri, sizeof( tri ) }, { &efx, sizeof( efx ) }, { &event, sizeof( event ) },
		{ &demo, sizeof( demo ) }, { &net, sizeof( net ) } };
	for ( int i = 0; i < ARRAYSIZE( tables ); i++ )
		for ( size_t k = 0; k < tables[i].size / sizeof( void * ); k++ )
			( (void **)tables[i].table )[k] = (void *)Nothing;
	tri.version = TRI_API_VERSION;
	event.version = EVENT_API_VERSION;
	event.EV_WeaponAnimation = WeaponAnim;
	X_Start( s_client.effects, s_functions, tri, efx, event );
	s_functions.pTriAPI = &tri;
	s_functions.pEfxAPI = &efx;
	s_functions.pEventAPI = &event;
	s_functions.pDemoAPI = &demo;
	s_functions.pNetAPI = &net;

	if ( s_titles.empty() )
	{
		LoadFont( s_credits, "gfx.wad", "creditsfont" );
		LoadFont( s_console, "fonts.wad", "font1" );					// 10025F80
		LoadTitles();
	}
	RegisterCvar( "crosshair", "1", FCVAR_ARCHIVE );					// of the engine: 100EC5AC
	for ( int i = 0; i < 2; i++ )
		s_entities[i].index = i;
	s_entities[1].player = 1;

	V_Start();
	if ( !s_client.Initialize( &s_functions, CLDLL_INTERFACE_VERSION ) )
	{
		Printf( "Gunman: %s has another version\n", clientdll );
		return false;
	}
	s_client.HUD_Init();												// 10010C34
	s_client.HUD_VidInit();
	s_running = true;
	return true;
}

static void Stop()
{
	if ( s_running )
		s_client.HUD_Shutdown();
	s_running = false;
}

// What the server told that still counts, in the order it came, for a client DLL that is started again in the middle of a
// level. The server says each of these once; its ForceClientDllUpdate leaves the ammunition out.
struct Told { std::string key, name, data; };
static std::vector<Told> s_told;

static void Remember( const char *name, const char *data, int size )
{
	static const char *const once[] = { "InitHUD", "ResetHUD", "GameMode", "HideWeapon", "SetFOV", "Health", "Battery", "Train", "Tank", "TankBody",
		"TurretPos", "Flashlight", "FlashBat", "Logo", "Zoom" };
	Told told = { name, name, std::string( data, size ) };
	bool found = false;
	for ( int i = 0; i < ARRAYSIZE( once ); i++ )
		found = found || !strcmp( name, once[i] );
	if ( !strcmp( name, "WeaponList" ) )								// one for each weapon, by its name
		told.key += told.data.c_str();
	else if ( ( !strcmp( name, "AmmoX" ) || !strcmp( name, "SliderX" ) || !strcmp( name, "TempX" ) ) && size > 0 )
		told.key += data[0];
	else if ( !strcmp( name, "CurWeapon" ) && size > 1 )				// the state, then the weapon
		told.key += data[1];
	else if ( !found )
		return;
	for ( size_t i = 0; i < s_told.size(); i++ )
	{
		if ( s_told[i].key == told.key )
		{
			s_told.erase( s_told.begin() + i );
			break;
		}
	}
	s_told.push_back( told );
}

static void LevelStart( const char *map )
{
	if ( !s_running )
		return;
	s_told.clear();
	s_level = map;
	s_intermission = 0;
	s_state.viewmodel = "";
	s_state.weapons = 0;
	memset( s_crosshairangle, 0, sizeof( s_crosshairangle ) );
	WeaponAnim( 0, 0 );
	X_LevelStart();
	s_client.HUD_VidInit();												// 10010CA4
}

// The client DLL makes its panels once, for the size of the screen that it finds. The original started all over when the
// size was changed, so this does too.
static void Resize( int width, int height )
{
	if ( !s_running || ( width == g_width && height == g_height ) )
		return;
	const std::string dll = s_dllName;
	const int sequence = s_viewmodel.curstate.weaponanim, body = s_viewmodel.curstate.body;
	Stop();
	for ( size_t i = 0; i < s_sprites.size(); i++ )
	{
		for ( size_t k = 0; k < s_sprites[i]->frames.size(); k++ )
			if ( s_sprites[i]->frames[k].texture >= 0 )
				g_host->FreeTexture( s_sprites[i]->frames[k].texture );
		delete s_sprites[i];
	}
	s_sprites.clear();
	s_sprite = NULL;
	s_crosshair = 0;
	s_commands.clear();
	s_messages.clear();
	FreeLibrary( s_dll );
	if ( !Start( g_host, dll.c_str(), width, height ) || s_level.empty() )
		return;
	const std::string level = s_level;
	const std::vector<Told> told = s_told;
	LevelStart( level.c_str() );
	WeaponAnim( sequence, body );
	s_told = told;
	for ( size_t i = 0; i < told.size(); i++ )
		CallMessage( told[i].name.c_str(), told[i].data.data(), (int)told[i].data.size() );
}

static void Message( int type, const char *name, const void *data, int size )
{
	enum { STUFFTEXT = 9, TEMPENTITY = 23, INTERMISSION = 30, FINALE = 31, CUTSCENE = 34, WEAPONANIM = 35, CROSSHAIRANGLE = 47, TE_TEXT = 29 };
	const byte *p = (const byte *)data;
	if ( !s_running )
		return;
	if ( type >= 64 )
	{
		Remember( name, (const char *)data, size );
		if ( !CallMessage( name, data, size ) )
			DPrintf( "Gunman: nobody wants the message %s\n", name );
	}
	else if ( type == TEMPENTITY && size > 0 && p[0] == TE_TEXT )
		NetText_( p, size );
	else if ( X_Message( type, name, p, size ) )
		return;
	else if ( type == WEAPONANIM && size >= 2 )
		WeaponAnim( p[0], p[1] );
	else if ( type == CROSSHAIRANGLE && size >= 2 )						// 10011FC0
	{
		s_crosshairangle[0] = (signed char)p[0] * 0.2f;
		s_crosshairangle[1] = (signed char)p[1] * 0.2f;
	}
	else if ( type == INTERMISSION )
		s_intermission = 1;
	else if ( type == FINALE )
		s_intermission = 2;
	else if ( type == CUTSCENE )
		s_intermission = 3;
}

static void Command( int argc, const char **argv )
{
	std::map<std::string, void ( * )( void ), NoCase>::iterator i = s_commands.find( argv[0] );
	if ( i == s_commands.end() )
		return;
	s_argc = argc;
	s_argv = argv;
	i->second();
	s_argc = 0;
}

static void CvarChanged( const char *name, const char *value )
{
	std::map<std::string, Cvar *, NoCase>::iterator i = s_cvars.find( name );
	if ( i != s_cvars.end() )
		StoreCvar( i->second, value );
}

static void SetState( const GmClientState &state )
{
	static std::string viewmodel;
	if ( viewmodel != state.viewmodel )
		viewmodel = state.viewmodel;
	s_state = state;
	s_state.viewmodel = viewmodel.c_str();
}

static void Update( GmClientState &state )								// 100027D0
{
	SetState( state );
	if ( !s_running )
		return;
	cl_entity_t &player = s_entities[1];
	memcpy( &player.origin, state.origin, 12 );
	memcpy( &player.curstate.origin, state.origin, 12 );
	player.curstate.health = state.health;

	client_data_t data;
	memcpy( &data.origin, state.origin, 12 );
	g_host->GetViewAngles( (float *)&data.viewangles );
	memcpy( &player.angles, &data.viewangles, 12 );
	float before[3];
	memcpy( before, &data.viewangles, 12 );
	data.iWeaponBits = state.weapons;
	data.fov = state.fov;
	if ( s_client.HUD_UpdateClientData( &data, (float)state.time ) )
	{
		if ( memcmp( before, &data.viewangles, 12 ) )
			g_host->SetViewAngles( (float *)&data.viewangles );
		state.fov = data.fov;
	}
	s_client.HUD_Frame( state.time );									// 1003FFA9
}

static void CreateMove( float frametime, bool active, GmClientCommand &out )
{
	memset( &out, 0, sizeof( out ) );
	if ( !s_running )
		return;
	usercmd_t cmd;
	memset( &cmd, 0, sizeof( cmd ) );
	s_client.CL_CreateMove( frametime, &cmd, active );
	out.buttons = (unsigned short)cmd.buttons;
	out.impulse = cmd.impulse;
	out.forwardmove = cmd.forwardmove;
	out.sidemove = cmd.sidemove;
	out.upmove = cmd.upmove;
}

static void CalcView( GmClientView &out )								// 10096D90, 10096A10
{
	memset( &out, 0, sizeof( out ) );
	if ( !s_running )
		return;
	static movevars_t movevars;
	const char *roll = g_host->CvarString( "sv_rollangle" ), *speed = g_host->CvarString( "sv_rollspeed" );
	movevars.rollangle = roll ? (float)atof( roll ) : 0;
	movevars.rollspeed = speed ? (float)atof( speed ) : 0;
	usercmd_t cmd;
	memset( &cmd, 0, sizeof( cmd ) );

	ref_params_t p;
	memset( &p, 0, sizeof( p ) );
	memcpy( p.vieworg, s_vieworigin, 12 );
	memcpy( p.viewangles, s_viewangles, 12 );
	p.frametime = s_state.frametime;
	p.time = (float)s_state.time;
	p.intermission = s_intermission != 0;
	p.paused = s_state.paused;
	p.onground = s_state.onground;
	p.waterlevel = s_state.waterlevel;
	memcpy( p.simvel, s_state.velocity, 12 );
	memcpy( p.simorg, s_state.origin, 12 );
	memcpy( p.viewheight, s_state.viewheight, 12 );
	g_host->GetViewAngles( p.cl_viewangles );
	// The original turns the view back to level (view.cpp, V_DriftPitch) unless its own mouse look stops that every frame
	// (inputw32.cpp, IN_MouseMove). Here Source moves the mouse, so the wanted pitch is the one the player has.
	p.idealpitch = p.cl_viewangles[0];
	p.health = s_state.health;
	memcpy( p.crosshairangle, s_crosshairangle, 12 );
	p.viewsize = 120;
	memcpy( p.punchangle, s_state.punchangle, 12 );
	p.maxclients = 1;
	p.viewentity = 1;													// Source looks through other eyes itself
	p.max_entities = 2;
	p.hardware = 1;
	p.cmd = &cmd;
	p.movevars = &movevars;
	s_client.V_CalcRefdef( &p );
	memcpy( s_vieworigin, p.vieworg, 12 );
	memcpy( s_viewangles, p.viewangles, 12 );
	memcpy( out.origin, p.vieworg, 12 );
	memcpy( out.angles, p.viewangles, 12 );

	// R_DrawViewModel, 1002E890
	if ( s_state.viewmodel[0] && !p.intermission && s_state.health > 0 && s_state.viewentity <= 1 && !s_client.CL_IsThirdPerson() )
	{
		if ( !s_weaponstarted )
		{
			s_weaponstarted = true;
			s_weaponcount++;
			s_viewmodel.curstate.animtime = (float)s_state.time;
		}
		out.model = s_state.viewmodel;
	}
	memcpy( out.modelorigin, &s_viewmodel.origin, 12 );
	memcpy( out.modelangles, &s_viewmodel.angles, 12 );
	out.sequence = s_viewmodel.curstate.weaponanim;
	out.body = s_viewmodel.curstate.body;
	out.animtime = s_viewmodel.curstate.animtime;
	out.sequencecount = s_weaponcount;
	out.renderfx = s_viewmodel.curstate.renderfx;
	out.renderamt = s_viewmodel.curstate.renderamt;
	out.rendercolor[0] = s_viewmodel.curstate.rendercolor.r;
	out.rendercolor[1] = s_viewmodel.curstate.rendercolor.g;
	out.rendercolor[2] = s_viewmodel.curstate.rendercolor.b;
}

void E_HudRedraw()														// 10002780
{
	s_client.HUD_Redraw( (float)s_state.time, s_intermission == 1 );
}

static void DrawCrosshair()												// 100450C0
{
	if ( !s_crosshair || !CvarFloat( "crosshair" ) )
		return;
	float x = 0, y = 0;
	if ( s_crosshairangle[0] || s_crosshairangle[1] )
	{
		float forward[3], right[3], up[3], angles[3], to[3];
		Angles( s_viewangles, forward, right, up );
		for ( int i = 0; i < 3; i++ )
			angles[i] = s_viewangles[i] + s_crosshairangle[i];
		Angles( angles, to, NULL, NULL );
		const float depth = to[0] * forward[0] + to[1] * forward[1] + to[2] * forward[2];
		const float scale = tanf( ( s_state.fov > 0 ? s_state.fov : 90 ) * 3.14159265f / 360 );
		if ( depth > 0 )
		{
			x = ( to[0] * right[0] + to[1] * right[1] + to[2] * right[2] ) / depth / scale;
			y = -( to[0] * up[0] + to[1] * up[1] + to[2] * up[2] ) / depth / scale * g_width / g_height;
		}
	}
	const wrect_t &r = s_crosshairRect;
	SPR_SetColor( s_crosshair, s_crosshairColor[0], s_crosshairColor[1], s_crosshairColor[2] );
	SPR_DrawWithHoles( 0, (int)( ( x + 1 ) * g_width * 0.5f ) - ( r.right - r.left ) / 2, (int)( ( y + 1 ) * g_height * 0.5f ) - ( r.bottom - r.top ) / 2, &r );
}

static void Paint()														// SCR_UpdateScreen, 100350C0
{
	if ( !s_running )
		return;
	V_Paint();
	if ( s_intermission == 1 )
		E_HudRedraw();
	else if ( !s_intermission )
		DrawCrosshair();
	G_Flush();
	s_scissor = false;
}

static void Effects() { if ( s_running ) X_Frame(); }
static void DrawEffects( const GmDrawView &view ) { if ( s_running ) X_Draw( view ); }
static void StudioEvent( int event, const char *options, const GmShown &entity ) { if ( s_running ) X_StudioEvent( event, options, entity ); }
static void HandLight( const GmShown &hand ) { if ( s_running ) X_HandLight( hand ); }

static const GmClientEngine s_engine = { GM_CLIENTENGINE_VERSION, Start, Stop, LevelStart, Resize, Message, Command, CvarChanged, Update, SetState,
	CreateMove, CalcView, Paint, Effects, DrawEffects, StudioEvent, HandLight };

extern "C" __declspec( dllexport ) const GmClientEngine *GM_GetClientEngine( void ) { return &s_engine; }
