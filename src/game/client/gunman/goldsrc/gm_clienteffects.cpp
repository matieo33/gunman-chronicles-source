// The effects of the original engine: what a message, an event or the client DLL starts. Addresses are places in the retail
// hw.dll, where the code does what is written here. The client DLL itself moves the temporary entities (HUD_TempEntUpdate).
#include <map>
#include "gm_clienteffects.h"
#include "pmtrace.h"
#include "dlight.h"
#include "pm_defs.h"
#include "event_args.h"

const GmEffectFunctions *g_client;
std::vector<cl_entity_t *> g_visible;

const GmLink *Link()
{
	const GmLink *link = g_host->Link();
	return link && link->Running() ? link : NULL;
}

static float *V( vec3_t &v ) { return (float *)&v; }
static float s_zero[3];
static float s_eye[3];									// of the player
static efx_api_t *s_efx;

//-----------------------------------------------------------------------------
// Models. They stay loaded; which number means which one changes with the level.
//-----------------------------------------------------------------------------
enum { OWN_MODELS = 4096 };
static std::map<std::string, model_s *> s_models;
static std::vector<model_s *> s_byIndex, s_own;

static bool LoadSprite( model_s *m, const unsigned char *data, int size )		// Mod_LoadSpriteModel
{
	const unsigned char *end = data + size;
	if ( size < 44 || memcmp( data, "IDSP", 4 ) || *(int *)( data + 4 ) != 2 )
		return false;
	const int format = *(int *)( data + 12 ), count = *(int *)( data + 28 ), colors = *(short *)( data + 40 );
	const unsigned char *palette = data + 42, *p = palette + colors * 3;
	m->type = *(int *)( data + 8 );
	const float half = *(int *)( data + 20 ) / 2.0f, tall = *(int *)( data + 24 ) / 2.0f;
	Set3( m->mins, -half, -half, -tall );
	Set3( m->maxs, half, half, tall );
	for ( int i = 0; i < 256; i++ )
	{
		const unsigned char *c = palette + ( format == 2 && colors == 256 ? 255 : i < colors ? i : 0 ) * 3;
		memcpy( m->palette[i], c, 3 );
		m->palette[i][3] = format == 2 ? (unsigned char)i : 255;
	}
	if ( format == 3 )
		memset( m->palette[255], 0, 4 );
	for ( int i = 0; i < count && p + 4 <= end; i++ )
	{
		int inGroup = 1;
		const bool group = *(int *)p != 0;
		p += 4;
		if ( group )
		{
			inGroup = *(int *)p;
			p += 4 + inGroup * 4;
		}
		for ( int k = 0; k < inGroup && p + 16 <= end; k++ )
		{
			const int *head = (const int *)p, pixels = head[2] * head[3];
			p += 16;
			if ( head[2] <= 0 || head[3] <= 0 || pixels > end - p )
				return !m->pictures.empty();
			if ( k == 0 )										// 1001A950: a group shows its first picture
			{
				GmSpriteFrame f;
				f.width = head[2];
				f.height = head[3];
				f.texture = -1;
				f.left = (float)head[0];
				f.right = (float)( head[0] + head[2] );
				f.up = (float)head[1];
				f.down = (float)( head[1] - head[3] );
				f.pixels.assign( p, p + pixels );
				m->pictures.push_back( f );
			}
			p += pixels;
		}
	}
	m->frames = (int)m->pictures.size();
	return m->frames > 0;
}

static model_s *LoadModelFile( const char *name, int kind )
{
	model_s *&m = s_models[name];
	if ( m )
		return m;
	m = new model_s;
	strncpy( m->name, name, sizeof( m->name ) - 1 )[sizeof( m->name ) - 1] = 0;
	m->index = 0;
	m->kind = kind;
	m->frames = m->bodies = 1;
	m->type = 0;
	Set3( m->mins, 0, 0, 0 );
	Set3( m->maxs, 0, 0, 0 );
	m->loaded = kind == 1;
	if ( kind == 1 )
		return m;
	int size = 0;
	char *file = g_host->LoadFile( name, &size );
	if ( !file )
		return m;
	if ( kind == 2 )
		m->loaded = LoadSprite( m, (const unsigned char *)file, size );
	else if ( size > 212 && !memcmp( file, "IDST", 4 ) )
	{
		const int parts = *(int *)( file + 204 ), offset = *(int *)( file + 208 );		// ModelFrameCount: every mix of the parts
		for ( int i = 0; i < parts && offset + ( i + 1 ) * 76 <= size; i++ )
			m->bodies *= max( *(int *)( file + offset + i * 76 + 64 ), 1 );
		m->loaded = true;
	}
	g_host->FreeFile( file );
	return m;
}

static int KindOf( const char *name )
{
	const char *dot = strrchr( name, '.' );
	return name[0] == '*' || ( dot && !_stricmp( dot, ".bsp" ) ) ? 1 : dot && !_stricmp( dot, ".spr" ) ? 2 : dot && !_stricmp( dot, ".mdl" ) ? 3 : 0;
}

model_s *Model( int index )
{
	if ( index >= OWN_MODELS && index < OWN_MODELS + (int)s_own.size() )
		return s_own[index - OWN_MODELS];
	const GmLink *link = Link();
	if ( index <= 0 || index >= OWN_MODELS || !link )
		return NULL;
	if ( index >= (int)s_byIndex.size() )
		s_byIndex.resize( index + 1, NULL );
	model_s *&m = s_byIndex[index];
	if ( !m )
	{
		const char *name = link->ModelName( index );
		if ( !name || !name[0] )
			return NULL;
		m = LoadModelFile( name, KindOf( name ) );
		m->index = index;
	}
	return m->loaded ? m : NULL;
}

static int ModelIndex( const char *name )							// EV_FindModelIndex 10025520: only what the server loaded
{
	const GmLink *link = Link();
	for ( int i = 1; link && i < OWN_MODELS; i++ )
	{
		const char *other = link->ModelName( i );
		if ( !other || !other[0] )
			break;
		if ( !_stricmp( other, name ) )
			return i;
	}
	return 0;
}

model_s *FindModel( const char *name, int *index )
{
	int i = ModelIndex( name );
	if ( i )
	{
		if ( index )
			*index = i;
		return Model( i );
	}
	for ( i = 0; i < (int)s_own.size(); i++ )
		if ( !_stricmp( s_own[i]->name, name ) )
			break;
	if ( i == (int)s_own.size() )
	{
		model_s *m = LoadModelFile( name, KindOf( name ) );
		if ( !m->loaded )
			return NULL;
		m->index = OWN_MODELS + i;
		s_own.push_back( m );
	}
	if ( index )
		*index = OWN_MODELS + i;
	return s_own[i];
}
static struct model_s *LoadModel( const char *name, int *index ) { return FindModel( name, index ); }
static const struct model_s *SpritePointer( HSPRITE sprite ) { return FindModel( SpriteName( sprite ), NULL ); }
static int FrameCount( const model_s *m ) { return !m ? 1 : m->kind == 2 ? m->frames : m->bodies; }

GmSpriteFrame *Picture( model_s *m, int frame )
{
	if ( !m || m->kind != 2 || !m->loaded )
		return NULL;
	if ( frame < 0 || frame >= m->frames )
		frame = 0;
	GmSpriteFrame &f = m->pictures[frame];
	if ( f.texture >= 0 )
		return &f;
	// GL_ResampleTexture: up to the next power of two, halfway points between the colours
	int wide = 1, tall = 1;
	while ( wide < f.width )
		wide <<= 1;
	while ( tall < f.height )
		tall <<= 1;
	std::vector<unsigned char> rgba( wide * tall * 4 );
	for ( int y = 0; y < tall; y++ )
		for ( int x = 0; x < wide; x++ )
		{
			int sum[4] = { 0, 0, 0, 0 };
			for ( int k = 0; k < 4; k++ )
			{
				const int px = ( x * 4 + ( k & 1 ? 3 : 1 ) ) * f.width / ( wide * 4 ), py = ( y * 4 + ( k & 2 ? 3 : 1 ) ) * f.height / ( tall * 4 );
				const unsigned char *c = m->palette[f.pixels[py * f.width + px]];
				for ( int n = 0; n < 4; n++ )
					sum[n] += c[n];
			}
			for ( int n = 0; n < 4; n++ )
				rgba[( y * wide + x ) * 4 + n] = (unsigned char)( sum[n] >> 2 );
		}
	f.texture = g_host->MakeTexture( &rgba[0], wide, tall, true );
	std::vector<unsigned char>().swap( f.pixels );
	return &f;
}

//-----------------------------------------------------------------------------
// The entities of the server, as the client DLL knows them
//-----------------------------------------------------------------------------
enum { MAX_ENTITIES = 2048 };
static std::vector<cl_entity_t> s_table;
static std::vector<bool> s_existed;

static void FillState( const GmLinkEntity &from, int index, entity_state_t &s )
{
	s.entityType = from.beam ? ENTITY_BEAM : ENTITY_NORMAL;
	s.number = index;
	Copy3( from.origin, V( s.origin ) );
	Copy3( from.angles, V( s.angles ) );
	Copy3( from.velocity, V( s.velocity ) );
	Copy3( from.mins, V( s.mins ) );
	Copy3( from.maxs, V( s.maxs ) );
	s.modelindex = from.model;
	s.sequence = from.sequence;
	s.frame = from.frame;
	s.skin = (short)from.skin;
	s.solid = (short)from.solid;
	s.effects = from.effects;
	s.scale = from.scale;
	s.rendermode = from.rendermode;
	s.renderamt = from.renderamt;
	s.rendercolor.r = (byte)from.color[0];
	s.rendercolor.g = (byte)from.color[1];
	s.rendercolor.b = (byte)from.color[2];
	s.renderfx = from.renderfx;
	s.movetype = from.movetype;
	s.animtime = from.animtime;
	s.framerate = from.framerate;
	s.body = from.body;
	s.aiment = from.aiment;
	s.owner = from.owner;
	s.playerclass = from.playerclass;
}

static cl_entity_t *EntityByIndex( int index )
{
	const GmLink *link = Link();
	GmLinkEntity from;
	if ( index == 0 )
		return &s_entities[0];
	if ( index < 0 || index >= MAX_ENTITIES )
		return NULL;
	if ( s_table.empty() )
	{
		s_table.resize( MAX_ENTITIES );
		memset( &s_table[0], 0, sizeof( cl_entity_t ) * MAX_ENTITIES );
	}
	cl_entity_t *e = index == 1 ? &s_entities[1] : &s_table[index];
	if ( !link || !link->Entity( index, from ) )
	{
		if ( index == 1 )
			return e;
		memset( e, 0, sizeof( *e ) );						// a slot without anything: no model
		e->index = index;
		return e;
	}
	e->index = index;
	GmShown shown;
	const bool isShown = g_host->ShownEntity( index, shown );
	if ( index != 1 )										// gm_clientengine.cpp keeps the player
	{
		FillState( from, index, e->curstate );
		Copy3( isShown ? shown.origin : from.origin, V( e->origin ) );
		Copy3( isShown ? shown.angles : from.angles, V( e->angles ) );
	}
	else
	{
		e->curstate.modelindex = from.model;
		e->curstate.solid = (short)from.solid;
		e->curstate.movetype = from.movetype;
		e->curstate.playerclass = from.playerclass;
	}
	for ( int i = 0; i < 4; i++ )
		Copy3( isShown ? shown.attachment[i] : V( e->origin ), V( e->attachment[i] ) );
	// 100715A8, 100720F7: a model that was drawn leaves its points with the entity that has its number. The weapon in the
	// hand has that of the player.
	if ( index == 1 && s_state.viewentity == 1 && g_host->ShownEntity( 0, shown ) )
		for ( int i = 0; i < 4; i++ )
			Copy3( shown.attachment[i], V( e->attachment[i] ) );
	e->model = Model( from.model );
	Copy3( V( e->origin ), V( e->ph[e->current_position & HISTORY_MASK].origin ) );
	Copy3( V( e->angles ), V( e->ph[e->current_position & HISTORY_MASK].angles ) );
	return e;
}

cl_entity_t *Entity( int index )							// 1006A3A0
{
	if ( index < 0 )
		return g_client->HUD_GetUserEntity( -index & 0xfff );
	return EntityByIndex( index & 0xfff );
}

//-----------------------------------------------------------------------------
// Traces. A "physent" of the original is here the number of the entity.
//-----------------------------------------------------------------------------
static bool s_playerSolid, s_pushedSolid;
static int s_hull = 2;

static void Trace( const float *start, const float *end, int hull, int flags, int ignore, pmtrace_t *out )
{
	const GmLink *link = Link();
	GmLinkTrace t;
	memset( out, 0, sizeof( *out ) );
	out->ent = -1;
	out->fraction = 1;
	Copy3( end, V( out->endpos ) );
	if ( !link )
		return;
	link->Trace( start, end, hull, flags, ignore > 0 ? ignore : s_playerSolid ? 0 : 1, t );
	out->allsolid = t.allsolid;
	out->startsolid = t.startsolid;
	out->inopen = t.inopen;
	out->inwater = t.inwater;
	out->fraction = t.fraction;
	Copy3( t.endpos, V( out->endpos ) );
	Copy3( t.normal, V( out->plane.normal ) );
	out->plane.dist = t.dist;
	out->ent = t.entity;
	out->hitgroup = t.hitgroup;
}

void ParticleTrace( const float *start, const float *end, int hull, int flags, GmLinkTrace &out )
{
	const GmLink *link = Link();
	memset( &out, 0, sizeof( out ) );
	out.fraction = 1;
	out.entity = -1;
	Copy3( end, out.endpos );
	if ( link )
		link->Trace( start, end, hull, flags, 1, out );
}

static pmtrace_t *TraceLine( float *start, float *end, int, int hull, int ignore )		// 10002B90
{
	static pmtrace_t t;
	Trace( start, end, hull, 0, ignore, &t );
	return &t;
}

static void SetUpPlayerPrediction( int, int ) {}
static void PushPMStates() { s_pushedSolid = s_playerSolid; }
static void PopPMStates() { s_playerSolid = s_pushedSolid; }
static void SetSolidPlayers( int player ) { s_playerSolid = player != 0; }				// that one is left out; -1: nobody is
static void SetTraceHull( int hull ) { s_hull = hull; }
static void PlayerTrace( float *start, float *end, int flags, int ignore, pmtrace_t *t ) { Trace( start, end, s_hull, flags, ignore, t ); }
static int IndexFromTrace( pmtrace_t *t ) { return t->ent; }

static physent_t *GetPhysent( int index )
{
	static physent_t all[4];								// more than one can be in use
	static int next;
	const GmLink *link = Link();
	GmLinkEntity from;
	if ( !link || index < 0 || !link->Entity( index, from ) )
		return NULL;
	physent_t *p = &all[next++ & 3];
	memset( p, 0, sizeof( *p ) );
	strncpy( p->name, index == 0 ? "world" : index == 1 ? "player" : link->ModelName( from.model ), sizeof( p->name ) - 1 );
	p->player = index == 1;
	Copy3( from.origin, V( p->origin ) );
	Copy3( from.angles, V( p->angles ) );
	Copy3( from.mins, V( p->mins ) );
	Copy3( from.maxs, V( p->maxs ) );
	( from.kind == 1 ? p->model : p->studiomodel ) = Model( from.model );
	p->info = index;
	p->solid = index ? from.solid : SOLID_BSP;
	p->skin = from.skin;
	p->rendermode = from.rendermode;
	p->frame = from.frame;
	p->sequence = from.sequence;
	p->movetype = from.movetype;
	p->takedamage = from.takedamage;
	p->classnumber = from.playerclass;
	return p;
}

static const char *TraceTexture( int ground, float *start, float *end )					// 10025680
{
	const GmLink *link = Link();
	GmLinkEntity from;
	if ( !link || ground < 0 || !link->Entity( ground, from ) || ( ground && from.kind != 1 ) )
		return NULL;
	return link->TraceTexture( ground, start, end );
}

//-----------------------------------------------------------------------------
// Sounds
//-----------------------------------------------------------------------------
static void PlaySoundAt( int entity, float *origin, int channel, const char *sample, float volume, float attenuation, int flags, int pitch )
{
	g_host->PlaySoundAt( entity, origin, channel, sample, volume, attenuation, flags, pitch );
}
static void StopSoundOf( int entity, int channel, const char *sample ) { g_host->StopSound( entity, channel, sample ); }
static void StopAllSounds( int entity, int channel ) { g_host->StopSound( entity, channel, NULL ); }

static void RandomSound( const float *origin, const char *format, int first, int count, float volume, float attenuation, int pitch )
{
	char name[64];
	sprintf( name, format, first + (int)RandomLong( 0, count - 1 ) );
	g_host->PlaySoundAt( -1, origin, 0, name, volume, attenuation, 0, pitch );
}

static void RicochetSound( float *pos ) { RandomSound( pos, "weapons/ric%d.wav", 1, 5, 1, 1, 100 ); }		// 10014790

static void TempEntPlaySound( TEMPENTITY *t, float damp )								// 10019FA0
{
	int count = 0, first = 1;
	bool shell = false;
	const char *format = NULL;
	float volume = 0.8f;
	switch ( t->hitSound )
	{
	case BOUNCE_GLASS:		format = "debris/glass%d.wav"; count = 3; break;
	case BOUNCE_METAL:		format = "debris/metal%d.wav"; count = 3; break;
	case BOUNCE_FLESH:		format = "debris/flesh%d.wav"; count = 6; break;
	case BOUNCE_WOOD:		format = "debris/wood%d.wav"; count = 3; break;
	case BOUNCE_SHRAP:		format = "weapons/ric%d.wav"; count = 5; break;
	case BOUNCE_SHOTSHELL:	format = "weapons/sshell%d.wav"; count = 3; shell = true; volume = 0.5f; break;
	case BOUNCE_SHELL:		format = "player/pl_shell%d.wav"; count = 3; shell = true; break;
	case BOUNCE_CONCRETE:	format = "debris/concrete%d.wav"; count = 3; break;
	default:				return;
	}
	const int speed = abs( (int)t->entity.baseline.origin[2] );
	if ( shell ? speed < 200 && RandomLong( 0, 3 ) : RandomLong( 0, 5 ) != 0 )
		return;
	if ( damp <= 0 )
		return;
	volume *= min( 1.0f, speed / ( shell ? 350.0f : 450.0f ) );
	const int pitch = RandomLong( 0, 3 ) || shell ? 100 : RandomLong( 90, 124 );
	int number = first + RandomLong( 0, count - 1 );
	if ( t->hitSound == BOUNCE_FLESH && number > 3 )
		number++;											// there is no flesh4 among them
	char name[64];
	sprintf( name, format, number );
	g_host->PlaySoundAt( -1, V( t->entity.origin ), 0, name, volume, 1, 0, pitch );
}

//-----------------------------------------------------------------------------
// Moving lights
//-----------------------------------------------------------------------------
enum { MAX_DLIGHTS = 32, MAX_ELIGHTS = 64 };
static dlight_t s_dlights[MAX_DLIGHTS], s_elights[MAX_ELIGHTS];

static dlight_t *AllocLight( dlight_t *lights, int count, int key )
{
	dlight_t *found = NULL;
	for ( int i = 0; key && i < count && !found; i++ )
		if ( lights[i].key == key )
			found = &lights[i];
	for ( int i = 0; i < count && !found; i++ )
		if ( lights[i].die < Now() )
			found = &lights[i];
	if ( !found )
		found = &lights[0];
	memset( found, 0, sizeof( *found ) );
	found->key = key;
	return found;
}
static dlight_t *AllocDlight( int key ) { return AllocLight( s_dlights, MAX_DLIGHTS, key ); }		// 1000DE50
static dlight_t *AllocElight( int key ) { return AllocLight( s_elights, MAX_ELIGHTS, key ); }		// 1000DF10

static void Light( dlight_t *l, const float *origin, float radius, int r, int g, int b, float life, float decay )
{
	Copy3( origin, V( l->origin ) );
	l->radius = radius;
	l->color.r = (byte)r;
	l->color.g = (byte)g;
	l->color.b = (byte)b;
	l->die = (float)Now() + life;
	l->decay = decay;
}

static void FadeLights( dlight_t *lights, int count )								// 1000E000
{
	for ( int i = 0; i < count; i++ )
	{
		if ( lights[i].die < Now() || !lights[i].radius )
			continue;
		lights[i].radius -= s_state.frametime * lights[i].decay;
		if ( lights[i].radius < 0 )
			lights[i].radius = 0;
	}
}

static void ShowLights()
{
	GmEffectLight list[MAX_DLIGHTS + MAX_ELIGHTS];
	int count = 0;
	for ( int i = 0; i < MAX_DLIGHTS + MAX_ELIGHTS; i++ )
	{
		const dlight_t &l = i < MAX_DLIGHTS ? s_dlights[i] : s_elights[i - MAX_DLIGHTS];
		if ( l.die < Now() || !l.radius )
			continue;
		GmEffectLight &to = list[count++];
		to.slot = i;
		// 10072B7F: one that belongs to an entity goes with it, or with the attachment that the number names
		const cl_entity_t *owner = i >= MAX_DLIGHTS && ( l.key & 0xfff ) ? EntityByIndex( l.key & 0xfff ) : NULL;
		const int point = ( l.key >> 12 ) & 15;
		Copy3( owner && owner->model ? (const float *)( point >= 1 && point <= 4 ? &owner->attachment[point - 1] : &owner->origin )
			: (const float *)&l.origin, to.origin );
		to.radius = l.radius;
		to.color[0] = l.color.r;
		to.color[1] = l.color.g;
		to.color[2] = l.color.b;
	}
	g_host->ShowLights( list, count );
}

//-----------------------------------------------------------------------------
// Particles
//-----------------------------------------------------------------------------
static particle_t *Particle( const float *org, int color, ptype_t type, float life )
{
	particle_t *p = NewParticle();
	if ( !p )
		return NULL;
	Copy3( org, V( p->org ) );
	Set3( V( p->vel ), 0, 0, 0 );
	p->color = (short)color;
	p->type = type;
	p->die = (float)Now() + life;
	return p;
}
static void Spread( vec3_t &v, const float *from, float low, float high )
{
	for ( int i = 0; i < 3; i++ )
		v[i] = from[i] + RandomFloat( low, high );
}

static particle_t *AllocParticle( void ( *callback )( particle_t *, float ) )			// 1006C9C0
{
	particle_t *p = Particle( s_zero, 0, pt_clientcustom, 0 );
	if ( p )
		p->callback = callback;
	return p;
}

static short LookupColor( unsigned char r, unsigned char g, unsigned char b )		// 1006CA60
{
	int best = -1;
	float bestDistance = 1e9f;
	for ( int i = 0; i < 256; i++ )
	{
		const float dr = (float)r - g_palette[i][0], dg = (float)g - g_palette[i][1], db = (float)b - g_palette[i][2];
		const float distance = dr * dr * 0.2f + dg * dg * 0.3f + db * db * 0.5f;
		if ( distance < bestDistance )
		{
			best = i;
			bestDistance = distance;
		}
	}
	return (short)max( best, 0 );
}
static void GetPackedColor( short *packed, short ) { *packed = 0; }

static void RunParticleEffect( float *org, float *dir, int color, int count )		// 100678E0
{
	for ( int i = 0; i < count; i++ )
	{
		particle_t *p = NewParticle();
		if ( !p )
			return;
		if ( count == 1024 )
		{
			p->die = (float)Now() + 5;
			p->color = 111;
			p->ramp = (float)RandomLong( 0, 3 );
			p->type = i & 1 ? pt_explode : pt_explode2;
			Spread( p->org, org, -16, 16 );
			Spread( p->vel, s_zero, -256, 256 );
			continue;
		}
		p->die = (float)Now() + 0.1f * RandomLong( 0, 4 );
		p->color = (short)( ( color & ~7 ) + RandomLong( 0, 7 ) );
		p->type = pt_slowgrav;
		Spread( p->org, org, -8, 8 );
		for ( int k = 0; k < 3; k++ )
			p->vel[k] = dir[k] * 15;
	}
}

static void ParticleExplosion( float *org )										// 10067B20
{
	for ( int i = 0; i < 1024; i++ )
	{
		particle_t *p = Particle( org, 111, i & 1 ? pt_explode : pt_explode2, 5 );
		if ( !p )
			return;
		p->ramp = (float)RandomLong( 0, 3 );
		do
			Spread( p->vel, s_zero, -512, 512 );
		while ( Dot3( V( p->vel ), V( p->vel ) ) > 512 * 512 );
		Ma3( org, 0.25f, V( p->vel ), V( p->org ) );
	}
}

static void ParticleExplosion2( float *org, int color, int length )				// 10067C50
{
	for ( int i = 0; i < 512; i++ )
	{
		particle_t *p = Particle( org, color + ( length ? i % length : 0 ), pt_blob, 0.3f );
		if ( !p )
			return;
		Spread( p->org, org, -16, 16 );
		Spread( p->vel, s_zero, -256, 256 );
	}
}

static void BlobExplosion( float *org )											// 10067D10
{
	for ( int i = 0; i < 1024; i++ )
	{
		particle_t *p = Particle( org, i & 1 ? 66 + RandomLong( 0, 5 ) : 150 + RandomLong( 0, 5 ), i & 1 ? pt_blob : pt_blob2, RandomFloat( 1, 1.4f ) );
		if ( !p )
			return;
		Spread( p->org, org, -16, 16 );
		Spread( p->vel, s_zero, -256, 256 );
	}
}

static void FlickerParticles( float *org )										// 100681F0
{
	for ( int i = 0; i < 15; i++ )
	{
		particle_t *p = Particle( org, 254, pt_blob2, 2 );
		if ( !p )
			return;
		Spread( p->vel, s_zero, -32, 32 );
		p->vel[2] = RandomFloat( 80, 143 );
	}
}

static particle_t *Streak( const float *org, int color, ptype_t type, float life, float ramp )
{
	particle_t *p = NewStreak();
	if ( !p )
		return NULL;
	Copy3( org, V( p->org ) );
	Set3( V( p->vel ), 0, 0, 0 );
	p->color = (short)color;
	p->packedColor = 255;
	p->type = type;
	p->die = (float)Now() + life;
	p->ramp = ramp;
	return p;
}

static void SparkStreaks( float *pos, int count, int low, int high )				// 10067F70
{
	for ( int i = 0; i < count; i++ )
	{
		particle_t *p = Streak( pos, 5, pt_grav, RandomFloat( 0.1f, 0.5f ), 0.5f );
		if ( !p )
			return;
		Spread( p->vel, s_zero, (float)low, (float)high );
	}
}

static void StreakSplash( float *pos, float *dir, int color, int count, float speed, int low, int high )		// 100682B0
{
	for ( int i = 0; i < count; i++ )
	{
		particle_t *p = Streak( pos, color, pt_grav, RandomFloat( 0.1f, 0.5f ), 1 );
		if ( !p )
			return;
		for ( int k = 0; k < 3; k++ )
			p->vel[k] = dir[k] * speed + RandomFloat( (float)low, (float)high );
	}
}

static void UserTracer( float *org, float *vel, float life, int color, float length, unsigned char context, void ( *death )( particle_t * ) )	// 10067EC0
{
	if ( color < 0 || color > 12 )
	{
		Printf( "UserTracer with color > %d\n", 12 );
		return;
	}
	particle_t *p = Streak( org, color, pt_static, life, length );
	if ( !p )
		return;
	Copy3( vel, V( p->vel ) );
	p->context = context;
	p->deathfunc = death;
}

static particle_t *TracerParticles( float *org, float *vel, float life )			// 10067E40
{
	particle_t *p = Streak( org, 4, pt_static, life, CvarFloat( "tracerlength" ) );
	if ( p )
		Copy3( vel, V( p->vel ) );
	return p;
}

static void TracerEffect( float *start, float *end )							// 10014890
{
	float dir[3], from[3], velocity[3];
	float speed = CvarFloat( "tracerspeed" );
	if ( speed <= 0 )
		speed = 3;
	Sub3( end, start, dir );
	const float length = Normalize3( dir );
	Ma3( start, RandomLong( -10, 9 ) + CvarFloat( "traceroffset" ), dir, from );
	Ma3( s_zero, speed, dir, velocity );
	TracerParticles( from, velocity, length / speed );
}

static void BulletImpactParticles( float *pos )									// 10068040
{
	float d[3];
	Sub3( pos, V( s_entities[1].origin ), d );
	const float distance = min( Length3( d ), 1000.0f );
	const float quality = max( ( 1000 - distance ) / 100, 1.0f );
	SparkStreaks( pos, 2, -200, 200 );
	for ( int i = 0; i < (int)( quality * 4 ); i++ )
	{
		particle_t *p = Particle( pos, (int)( 3 - 30 * quality / 100 ), pt_grav, 0.5f );
		if ( !p )
			return;
		Spread( p->vel, s_zero, -1, 1 );
		const float speed = RandomFloat( 50, 100 );
		for ( int k = 0; k < 3; k++ )
			p->vel[k] *= speed;
	}
}

static void ParticleBurst( float *pos, int size, int color, float life )			// 100683B0
{
	for ( int i = 0; i < 1024; i++ )
	{
		particle_t *p = Particle( pos, color + RandomLong( 0, 10 ), pt_static, life + RandomFloat( -0.5f, 0.5f ) );
		if ( !p )
			return;
		float to[3];
		for ( int k = 0; k < 3; k++ )
			to[k] = RandomFloat( (float)-size, (float)size );
		if ( life )
			Ma3( s_zero, 1 / life, to, V( p->vel ) );
	}
}

static void TeleportSplash( float *org )											// 10068840
{
	for ( int i = -16; i < 16; i += 4 )
		for ( int j = -16; j < 16; j += 4 )
			for ( int k = -24; k < 32; k += 4 )
			{
				particle_t *p = Particle( org, RandomLong( 7, 14 ), pt_slowgrav, RandomFloat( 0.2f, 0.34f ) );
				if ( !p )
					return;
				p->org[0] += i + RandomFloat( 0, 3 );
				p->org[1] += j + RandomFloat( 0, 3 );
				p->org[2] += k + RandomFloat( 0, 3 );
				float dir[3] = { j * 8.0f, i * 8.0f, k * 8.0f };
				Normalize3( dir );
				Ma3( s_zero, RandomFloat( 50, 113 ), dir, V( p->vel ) );
			}
}

static void LavaSplash( float *org )												// 10068520
{
	for ( int i = -128; i < 128; i += 8 )
		for ( int j = -128; j < 128; j += 8 )
		{
			particle_t *p = Particle( org, RandomLong( 224, 231 ), pt_slowgrav, RandomFloat( 2, 2.62f ) );
			if ( !p )
				return;
			float dir[3] = { j + RandomFloat( 0, 7 ), i + RandomFloat( 0, 7 ), 256 };
			p->org[0] += dir[0];
			p->org[1] += dir[1];
			p->org[2] += RandomFloat( 0, 63 );
			Normalize3( dir );
			Ma3( s_zero, RandomFloat( 50, 113 ), dir, V( p->vel ) );
		}
}

static void EntityParticles( cl_entity_t *e )									// 10067480
{
	static float normals[162][3], speeds[162][2];
	static bool made;
	if ( !made )
	{
		// The original has a table with the corners of a ball made of triangles (100D6464). These are spread as evenly.
		for ( int i = 0; i < 162; i++ )
		{
			const float z = 1 - ( i + 0.5f ) / 81, angle = i * 2.39996323f, r = sqrtf( 1 - z * z );
			Set3( normals[i], cosf( angle ) * r, sinf( angle ) * r, z );
			speeds[i][0] = RandomLong( 0, 255 ) * 0.01f;
			speeds[i][1] = RandomLong( 0, 255 ) * 0.01f;
		}
		made = true;
	}
	for ( int i = 0; i < 162; i++ )
	{
		particle_t *p = Particle( V( e->origin ), 0x6f, pt_explode, 0.01f );
		if ( !p )
			return;
		const float yaw = (float)Now() * speeds[i][0], pitch = (float)Now() * speeds[i][1];
		const float forward[3] = { cosf( pitch ) * cosf( yaw ), cosf( pitch ) * sinf( yaw ), -sinf( pitch ) };
		Ma3( V( p->org ), 64, normals[i], V( p->org ) );
		Ma3( V( p->org ), 16, forward, V( p->org ) );
	}
}

static void ParticleLine( float *start, float *end, unsigned char r, unsigned char g, unsigned char b, float life )		// 10017380, pmove's
{
	float dir[3];
	Sub3( end, start, dir );
	const float length = Normalize3( dir );
	const int color = LookupColor( r, g, b );
	for ( float at = 0; at < length; at += 2 )
	{
		particle_t *p = Particle( start, color, pt_static, life );
		if ( !p )
			return;
		Ma3( start, at, dir, V( p->org ) );
	}
}

static void ParticleBox( float *mins, float *maxs, unsigned char r, unsigned char g, unsigned char b, float life )		// 100173C0
{
	static const int faces[6][4] = { { 0, 4, 6, 2 }, { 0, 1, 5, 4 }, { 0, 2, 3, 1 }, { 7, 5, 1, 3 }, { 7, 3, 2, 6 }, { 7, 6, 4, 5 } };
	float corners[8][3];
	for ( int i = 0; i < 8; i++ )
		Set3( corners[i], i & 1 ? mins[0] : maxs[0], i & 2 ? mins[1] : maxs[1], i & 4 ? mins[2] : maxs[2] );
	for ( int i = 0; i < 6; i++ )
		for ( int k = 0; k < 4; k++ )
			ParticleLine( corners[faces[i][k]], corners[faces[i][( k + 1 ) & 3]], r, g, b, life );
}

static void ShowLine( float *start, float *end )									// 100689E0
{
	float dir[3], at[3];
	Sub3( end, start, dir );
	float left = Normalize3( dir );
	Copy3( start, at );
	for ( ; left > 0; left -= 5 )
	{
		if ( !Particle( at, 75, pt_static, 30 ) )
			return;
		Ma3( at, 5, dir, at );
	}
}

static void Blood( float *org, float *direction, int color, int speed )			// 10068E30
{
	float dir[3];
	Copy3( direction, dir );
	Normalize3( dir );
	float fast = speed * 3.0f;
	for ( int i = 0; i < speed / 2; i++, fast -= speed )
	{
		float at[3];
		for ( int k = 0; k < 3; k++ )
			at[k] = org[k] + RandomFloat( -3, 3 );
		for ( int j = 0; j < 8; j++ )
		{
			particle_t *p = Particle( at, color + RandomLong( 0, 9 ), pt_vox_grav, 1.5f );
			if ( !p )
				return;
			Spread( p->org, at, -1, 1 );
			for ( int k = 0; k < 3; k++ )
				p->vel[k] = ( dir[k] + RandomFloat( -0.06f, 0.06f ) ) * fast;
		}
	}
}

static void BloodStream( float *org, float *direction, int color, int speed )		// 10068B00
{
	float dir[3], arc = 0.05f, fast = (float)speed;
	Copy3( direction, dir );
	Normalize3( dir );
	for ( int i = 0; i < 100; i++, fast -= 1, arc -= 0.005f )
	{
		particle_t *p = Particle( org, color + RandomLong( 0, 9 ), pt_vox_grav, 2 );
		if ( !p )
			return;
		Set3( V( p->vel ), dir[0] * fast, dir[1] * fast, ( dir[2] - arc ) * fast );
	}
	arc = 0.075f;
	for ( int i = 0; i < speed / 5; i++, arc -= 0.005f )
	{
		particle_t *p = Particle( org, color + RandomLong( 0, 9 ), pt_vox_slowgrav, 3 );
		if ( !p )
			return;
		const float part = RandomFloat( 0, 1 ), velocity = part * 1.7f * (int)( speed * part );
		Set3( V( p->vel ), dir[0] * velocity, dir[1] * velocity, ( dir[2] - arc ) * velocity );
		for ( int k = 0; k < 2; k++ )
		{
			particle_t *more = Particle( org, color + RandomLong( 0, 9 ), pt_vox_slowgrav, 3 );
			if ( !more )
				return;
			Spread( more->org, org, -1, 1 );
			Copy3( V( p->vel ), V( more->vel ) );
		}
	}
}

static void RocketTrail( float *from, float *end, int type )						// 10068FE0
{
	static const int ramp[] = { 109, 107, 6, 5, 4, 3 };
	static int tracers;
	float start[3], dir[3], right[3], up[3];
	Copy3( from, start );
	Sub3( end, start, dir );
	float left = Normalize3( dir ), step = 3;
	if ( type == 7 )
	{
		step = 1;
		Set3( right, dir[1], -dir[0], 0 );
		if ( !Normalize3( right ) )
			Set3( right, 1, 0, 0 );
		Set3( up, right[1] * dir[2] - right[2] * dir[1], right[2] * dir[0] - right[0] * dir[2], right[0] * dir[1] - right[1] * dir[0] );
	}
	else if ( type >= 128 )
	{
		step = 1;
		type -= 128;
	}
	for ( ; left > 0; left -= step )
	{
		particle_t *p = Particle( start, 0, pt_static, 2 );
		if ( !p )
			return;
		switch ( type )
		{
		case 0:
		case 1:
			p->ramp = (float)( RandomLong( 0, 3 ) + ( type ? 2 : 0 ) );
			p->color = (short)ramp[(int)p->ramp];
			p->type = pt_fire;
			Spread( p->org, start, -3, 3 );
			break;
		case 2:
		case 4:
			p->type = pt_grav;
			p->color = (short)( 67 + RandomLong( 0, 3 ) );
			Spread( p->org, start, -3, 3 );
			if ( type == 4 )
				left -= 3;
			break;
		case 3:
		case 5:
			p->die = (float)Now() + 0.5f;
			tracers++;
			p->color = (short)( ( type == 3 ? 52 : 230 ) + ( ( tracers & 4 ) << 1 ) );
			if ( tracers & 1 )
				Set3( V( p->vel ), 30 * dir[1], 30 * -dir[0], 0 );
			else
				Set3( V( p->vel ), 30 * -dir[1], 30 * dir[0], 0 );
			break;
		case 6:
			p->ramp = (float)RandomLong( 0, 3 );
			p->color = (short)ramp[(int)p->ramp];
			p->type = pt_fire;
			break;
		case 7:
		{
			const float angle = RandomFloat( 0, 6.2831853f ), radius = (float)RandomLong( 8, 16 ), s = sinf( angle ) * radius, c = cosf( angle ) * radius;
			for ( int k = 0; k < 3; k++ )
				p->org[k] = start[k] + right[k] * s + up[k] * c;
			const float speed = (float)RandomLong( 96, 111 );
			for ( int k = 0; k < 3; k++ )
				p->vel[k] = ( start[k] - p->org[k] ) * 2 + dir[k] * speed;
			p->ramp = (float)RandomLong( 0, 3 );
			p->color = (short)ramp[(int)p->ramp];
			p->type = pt_explode2;
			break;
		}
		}
		Ma3( start, step, dir, start );
	}
}

static void Implosion( float *end, float radius, int count, float life )			// 1006A950
{
	const float r = radius / 100;
	for ( int i = 0; i < count; i++ )
	{
		float offset[3] = { r * RandomFloat( -100, 100 ), r * RandomFloat( -100, 100 ), r * RandomFloat( 0, 100 ) }, start[3], velocity[3];
		Ma3( end, 1, offset, start );
		Ma3( s_zero, life ? -1 / life : 0, offset, velocity );
		TracerParticles( start, velocity, life );
	}
}

static void LargeFunnel( float *org, int reverse )								// 10068670
{
	for ( int i = -256; i <= 256; i += 32 )
		for ( int j = -256; j <= 256; j += 32 )
		{
			particle_t *p = Particle( org, 244, pt_static, 0 );
			if ( !p )
				return;
			float far_[3] = { org[0] + i, org[1] + j, org[2] + RandomFloat( 100, 800 ) }, dir[3];
			if ( reverse )
				Sub3( far_, org, dir );
			else
			{
				Copy3( far_, V( p->org ) );
				Sub3( org, far_, dir );
			}
			const float length = Normalize3( dir ), speed = max( ( far_[2] - org[2] ) / 8, 64.0f ) + RandomFloat( 64, 128 );
			Ma3( s_zero, speed, dir, V( p->vel ) );
			p->die = (float)Now() + length / speed;
		}
}

//-----------------------------------------------------------------------------
// Temporary entities
//-----------------------------------------------------------------------------
enum { MAX_TENTS = 500 };
static TEMPENTITY s_tents[MAX_TENTS], *s_freeTents, *s_activeTents;

static void PrepareTent( TEMPENTITY *t, model_s *model )								// 10019D70
{
	TEMPENTITY *next = t->next;
	memset( t, 0, sizeof( *t ) );
	t->next = next;
	t->die = (float)Now() + 0.75f;
	t->fadeSpeed = 0.5f;
	t->bounceFactor = 1;
	t->clientIndex = -1;
	t->entity.model = model;
}

static TEMPENTITY *TentAllocNoModel( float *org )									// 10019E70
{
	TEMPENTITY *t = s_freeTents;
	if ( !t )
	{
		DPrintf( "Overflow %d temporary ents!\n", MAX_TENTS );
		return NULL;
	}
	s_freeTents = t->next;
	PrepareTent( t, NULL );
	t->priority = TENTPRIORITY_LOW;
	t->flags |= FTENT_NOMODEL;
	Copy3( org, V( t->entity.origin ) );
	t->next = s_activeTents;
	s_activeTents = t;
	return t;
}

static TEMPENTITY *TentAlloc( float *org, model_s *model )							// 10019DE0
{
	if ( !model )
	{
		DPrintf( "efx.CL_TempEntAlloc: No model\n" );
		return NULL;
	}
	TEMPENTITY *t = TentAllocNoModel( org );
	if ( t )
	{
		t->flags &= ~FTENT_NOMODEL;
		t->entity.model = model;
	}
	return t;
}

static TEMPENTITY *TentAllocHigh( float *org, model_s *model )						// 10019EF0
{
	if ( !model )
		return NULL;
	if ( s_freeTents )
	{
		TEMPENTITY *t = TentAlloc( org, model );
		t->priority = TENTPRIORITY_HIGH;
		return t;
	}
	for ( TEMPENTITY *t = s_activeTents; t; t = t->next )
	{
		if ( t->priority != TENTPRIORITY_LOW )
			continue;
		PrepareTent( t, model );
		t->priority = TENTPRIORITY_HIGH;
		Copy3( org, V( t->entity.origin ) );
		return t;
	}
	DPrintf( "Couldn't alloc a high priority TENT!\n" );
	return NULL;
}

static TEMPENTITY *TentAllocCustom( float *org, model_s *model, int high, void ( *callback )( TEMPENTITY *, float, float ) )		// 1001AE80
{
	TEMPENTITY *t = high ? TentAllocHigh( org, model ) : TentAlloc( org, model );
	if ( t )
	{
		t->flags |= FTENT_CLIENTCUSTOM;
		t->callback = callback;
		t->die = (float)Now();
	}
	return t;
}

static float *Velocity( TEMPENTITY *t ) { return V( t->entity.baseline.origin ); }
static float *Spin( TEMPENTITY *t ) { return V( t->entity.baseline.angles ); }
static void Amount( TEMPENTITY *t, int mode, int amount, int fx )
{
	t->entity.curstate.rendermode = mode;
	t->entity.curstate.renderamt = t->entity.baseline.renderamt = amount;
	t->entity.curstate.renderfx = fx;
}
static void Tint( TEMPENTITY *t, int r, int g, int b )
{
	t->entity.curstate.rendercolor.r = (byte)r;
	t->entity.curstate.rendercolor.g = (byte)g;
	t->entity.curstate.rendercolor.b = (byte)b;
}
static void RandomPart( TEMPENTITY *t )						// a frame of a sprite, a body of a model
{
	const int count = FrameCount( t->entity.model );
	if ( t->entity.model->kind == 2 )
		t->entity.curstate.frame = (float)RandomLong( 0, count - 1 );
	else
		t->entity.curstate.body = RandomLong( 0, count - 1 );
}

static int AddVisible( cl_entity_t *e )													// 1001A360
{
	const GmLink *link = Link();
	if ( !e->model || !link )
		return 0;
	float mins[3], maxs[3];
	Ma3( V( e->origin ), 1, e->model->mins, mins );
	Ma3( V( e->origin ), 1, e->model->maxs, maxs );
	if ( !link->BoxInSight( s_eye, mins, maxs ) )
		return 0;
	Copy3( V( e->angles ), V( e->curstate.angles ) );
	Copy3( V( e->angles ), V( e->latched.prevangles ) );
	g_visible.push_back( e );
	return 1;
}

static int CreateVisibleEntity( int, cl_entity_t *e )										// CL_CreateVisibleEntity
{
	if ( !e || !e->model )
		return 0;
	g_visible.push_back( e );
	return 1;
}

static TEMPENTITY *TempSprite( float *pos, float *dir, float scale, int model, int rendermode, int renderfx, float a, float life, int flags )	// 10015980
{
	model_s *m = Model( model );
	if ( !m )
	{
		DPrintf( "No model %d!\n", model );
		return NULL;
	}
	TEMPENTITY *t = TentAlloc( pos, m );
	if ( !t )
		return NULL;
	const int frames = FrameCount( m );
	t->entity.curstate.framerate = 10;
	Amount( t, rendermode, (int)( a * 255 ), renderfx );
	t->entity.curstate.scale = scale;
	Tint( t, 255, 255, 255 );
	t->flags |= flags;
	Copy3( dir, Velocity( t ) );
	t->die = (float)Now() + ( life ? life : frames * 0.1f + 1 );
	t->frameMax = (float)frames;
	t->entity.curstate.frame = 0;
	return t;
}

static TEMPENTITY *DefaultSprite( float *pos, int model, float framerate )				// 10016CF0
{
	model_s *m = Model( model );
	if ( s_state.paused || !m || m->kind != 2 )
	{
		if ( !m || m->kind != 2 )
			DPrintf( "No Sprite %d!\n", model );
		return NULL;
	}
	TEMPENTITY *t = TentAlloc( pos, m );
	if ( !t )
		return NULL;
	t->frameMax = (float)m->frames;
	t->entity.curstate.scale = 1;
	t->flags |= FTENT_SPRANIMATE;
	if ( !framerate )
		framerate = 10;
	t->entity.curstate.framerate = framerate;
	t->die = (float)Now() + m->frames / framerate;
	t->entity.curstate.frame = 0;
	return t;
}

static void SpriteExplode( TEMPENTITY *t, float scale, int flags )						// 10016E50
{
	if ( !t )
		return;
	Amount( t, flags & TE_EXPLFLAG_NOADDITIVE ? 0 : 5, flags & TE_EXPLFLAG_NOADDITIVE ? 255 : 180, 0 );
	Tint( t, 0, 0, 0 );
	Velocity( t )[2] = 8;
	t->entity.origin[2] += 10;
	t->entity.curstate.scale = scale;
}

static void SpriteSmoke( TEMPENTITY *t, float scale )									// 10016DE0
{
	if ( !t )
		return;
	const int grey = RandomLong( 20, 35 );
	Amount( t, 4, 255, 0 );
	Tint( t, grey, grey, grey );
	Velocity( t )[2] = 30;
	t->entity.origin[2] += 20;
	t->entity.curstate.scale = scale;
}

static void SpriteWallPuff( TEMPENTITY *t, float scale )									// 10016ED0
{
	if ( !t )
		return;
	Amount( t, 4, 255, 0 );
	Tint( t, 0, 0, 0 );
	t->entity.angles[2] = (float)RandomLong( 0, 359 );
	t->entity.curstate.scale = scale;
	t->entity.curstate.frame = 0;
	t->die = (float)Now() + 0.01f;
}

static void Explosion( float *pos, int model, float scale, float framerate, int flags )		// 1001AD10
{
	if ( scale )
	{
		SpriteExplode( DefaultSprite( pos, model, framerate ), scale, flags );
		if ( !( flags & TE_EXPLFLAG_NOPARTICLES ) )
			FlickerParticles( pos );
		if ( !( flags & TE_EXPLFLAG_NODLIGHTS ) )
		{
			Light( AllocDlight( 0 ), pos, 200, 250, 250, 150, 0.01f, 800 );
			Light( AllocDlight( 0 ), pos, 150, 255, 190, 40, 1, 200 );
		}
	}
	if ( !( flags & TE_EXPLFLAG_NOSOUND ) )
		RandomSound( pos, "weapons/explode%d.wav", 3, 3, 1, 0.3f, 100 );
}

static void MuzzleFlash( float *pos, int type )											// 10017200
{
	static const char *const names[3] = { "sprites/muzzleflash1.spr", "sprites/muzzleflash2.spr", "sprites/muzzleflash3.spr" };
	const int index = ( type % 10 ) % 3;
	float scale = ( type / 10 ) * 0.1f;
	if ( !scale )
		scale = 0.5f;
	model_s *m = FindModel( names[index], NULL );
	TEMPENTITY *t = TentAlloc( pos, m );
	if ( !t )
		return;
	Amount( t, 5, 255, 0 );
	Tint( t, 255, 255, 255 );
	t->die = (float)Now() + 0.01f;
	t->entity.curstate.frame = (float)RandomLong( 0, m->frames - 1 );
	t->frameMax = (float)m->frames;
	t->entity.curstate.scale = scale;
	t->entity.angles[2] = (float)RandomLong( 0, index == 0 ? 20 : 359 );
	g_visible.push_back( &t->entity );
}

static void RicochetSprite( float *pos, model_s *model, float, float scale )	// 10016820
{
	TEMPENTITY *t = TentAlloc( pos, model );
	if ( !t )
		return;
	Amount( t, 3, 200, 14 );
	t->entity.curstate.scale = scale;
	t->flags = FTENT_FADEOUT;
	t->fadeSpeed = 8;
	t->die = (float)Now();
	t->entity.curstate.frame = 0;
	t->entity.angles[2] = 45.0f * RandomLong( 0, 7 );
}
static model_s *RicochetModel() { return FindModel( "sprites/richo1.spr", NULL ); }

static void SparkEffect( float *pos, int count, int low, int high )						// 10016540
{
	SparkStreaks( pos, count, low, high );
	RicochetSprite( pos, RicochetModel(), 0.1f, RandomFloat( 0.5f, 1 ) );
}

static void SparkShower( float *pos )													// 100158D0
{
	TEMPENTITY *t = TentAllocNoModel( pos );
	if ( !t )
		return;
	Set3( Velocity( t ), RandomFloat( -300, 300 ), RandomFloat( -300, 300 ), RandomFloat( -200, 300 ) );
	t->flags |= FTENT_SPARKSHOWER | FTENT_COLLIDEWORLD | FTENT_SLOWGRAVITY;
	t->entity.curstate.framerate = RandomFloat( 0.5f, 1.5f );
	t->entity.curstate.scale = (float)Now();
	t->die = (float)Now() + 0.5f;
}

static void RocketFlare( float *pos )													// 100168E0
{
	model_s *m = FindModel( "sprites/animglow01.spr", NULL );
	if ( s_state.paused )
		return;
	TEMPENTITY *t = TentAlloc( pos, m );
	if ( !t )
		return;
	Amount( t, 3, 255, 14 );
	t->entity.curstate.framerate = 1;
	t->entity.curstate.frame = (float)RandomLong( 0, m->frames - 1 );
	t->frameMax = (float)m->frames;
	t->die = (float)Now() + 0.01f;
}

static TEMPENTITY *TempModel( float *pos, float *dir, float *angles, float life, int model, int sound )		// 10015740
{
	model_s *m = Model( model );
	if ( !m )
	{
		DPrintf( "No model %d!\n", model );
		return NULL;
	}
	TEMPENTITY *t = TentAlloc( pos, m );
	if ( !t )
		return NULL;
	Copy3( angles, V( t->entity.angles ) );
	RandomPart( t );
	t->flags |= FTENT_COLLIDEWORLD | FTENT_GRAVITY;
	if ( sound == TE_BOUNCE_SHELL )
	{
		t->hitSound = BOUNCE_SHELL;
		t->flags |= FTENT_ROTATE;
		Set3( Spin( t ), RandomFloat( -512, 511 ), RandomFloat( -256, 255 ), RandomFloat( -256, 255 ) );
	}
	else if ( sound == TE_BOUNCE_SHOTSHELL )
	{
		t->hitSound = BOUNCE_SHOTSHELL;
		t->flags |= FTENT_ROTATE | FTENT_SLOWGRAVITY;
		Set3( Spin( t ), RandomFloat( -512, 511 ), RandomFloat( -256, 255 ), RandomFloat( -256, 255 ) );
	}
	Copy3( dir, Velocity( t ) );
	t->die = (float)Now() + life;
	return t;
}

static void TempSphereModel( float *pos, float speed, float life, int count, int model )		// 10015330
{
	model_s *m = Model( model );
	for ( int i = 0; m && i < count; i++ )
	{
		TEMPENTITY *t = TentAlloc( pos, m );
		if ( !t )
			return;
		t->entity.curstate.body = RandomLong( 0, FrameCount( m ) - 1 );
		t->flags |= RandomLong( 0, 255 ) < 10 ? FTENT_SLOWGRAVITY : FTENT_GRAVITY;
		if ( RandomLong( 0, 255 ) < 220 )
		{
			t->flags |= FTENT_ROTATE;
			Set3( Spin( t ), RandomFloat( -256, -255 ), RandomFloat( -256, -255 ), RandomFloat( -256, -255 ) );
		}
		if ( RandomLong( 0, 255 ) < 100 )
			t->flags |= FTENT_SMOKETRAIL;
		t->flags |= FTENT_FLICKER | FTENT_COLLIDEWORLD;
		t->entity.curstate.effects = i & 31;
		float dir[3] = { RandomFloat( -1, 1 ), RandomFloat( -1, 1 ), RandomFloat( -1, 1 ) };
		Normalize3( dir );
		Ma3( s_zero, speed, dir, Velocity( t ) );
		t->die = (float)Now() + life;
	}
}

static void BreakModel( float *pos, float *size, float *dir, float random, float life, int count, int model, char flags )	// 100154C0
{
	model_s *m = Model( model );
	if ( !m )
		return;
	if ( !count )											// one for each 12 by 12 by 12 units of the surface
		count = (int)( ( size[0] * size[1] + size[1] * size[2] + size[2] * size[0] ) / ( 3 * 12 * 12 * 3 ) );
	count = min( count, 100 );
	for ( int i = 0; i < count; i++ )
	{
		float at[3];
		for ( int k = 0; k < 3; k++ )
			at[k] = pos[k] + RandomFloat( -0.5f, 0.5f ) * size[k];
		TEMPENTITY *t = TentAlloc( at, m );
		if ( !t )
			return;
		t->hitSound = flags & 0x4f;							// BREAK_TYPEMASK
		RandomPart( t );
		t->flags |= FTENT_COLLIDEWORLD | FTENT_FADEOUT | FTENT_SLOWGRAVITY;
		if ( RandomLong( 0, 255 ) < 200 )
		{
			t->flags |= FTENT_ROTATE;
			Set3( Spin( t ), RandomFloat( -256, 255 ), RandomFloat( -256, 255 ), RandomFloat( -256, 255 ) );
		}
		if ( RandomLong( 0, 255 ) < 100 && ( flags & BREAK_SMOKE ) )
			t->flags |= FTENT_SMOKETRAIL;
		if ( ( flags & 0x4f ) == BREAK_GLASS || ( flags & BREAK_TRANS ) )
			Amount( t, 2, 128, 0 );
		else
			Amount( t, 0, 255, 0 );
		Set3( Velocity( t ), dir[0] + RandomFloat( -random, random ), dir[1] + RandomFloat( -random, random ), dir[2] + RandomFloat( 0, random ) );
		t->die = (float)Now() + life + RandomFloat( 0, 1 );
	}
}

static void SpriteTrail( int, float *start, float *end, int model, int count, float life, float size, float amplitude, int renderamt, float speed )	// 100150F0
{
	model_s *m = Model( model );
	if ( !m )
		return;
	float delta[3], dir[3];
	Sub3( end, start, delta );
	Copy3( delta, dir );
	Normalize3( dir );
	amplitude /= 256;
	for ( int i = 0; i < count; i++ )
	{
		float at[3];
		Ma3( start, count > 1 ? (float)i / ( count - 1 ) : 0, delta, at );
		TEMPENTITY *t = TentAlloc( at, m );
		if ( !t )
			return;
		t->flags |= FTENT_COLLIDEWORLD | FTENT_SPRCYCLE | FTENT_FADEOUT | FTENT_SLOWGRAVITY;
		for ( int k = 0; k < 3; k++ )
			Velocity( t )[k] = dir[k] * speed + RandomLong( -127, 128 ) * amplitude;
		t->entity.curstate.scale = size;
		Amount( t, 3, renderamt, 14 );
		t->entity.curstate.frame = (float)RandomLong( 0, m->frames - 1 );
		t->frameMax = (float)m->frames;
		t->die = (float)Now() + life + RandomFloat( 0, 4 );
	}
}

static void SprayOf( float *pos, float *dir, int model, int count, int speed, int random, int rendermode, bool isSpray )
{
	model_s *m = Model( model );
	if ( !m )
	{
		DPrintf( "No model %d!\n", model );
		return;
	}
	const float noise = random / 100.0f, znoise = min( noise * 1.5f, 1.0f );
	for ( int i = 0; i < count; i++ )
	{
		TEMPENTITY *t = TentAlloc( pos, m );
		if ( !t )
			return;
		Amount( t, rendermode, 255, 14 );
		t->entity.curstate.framerate = 0.5f;
		t->flags |= isSpray ? FTENT_COLLIDEWORLD | FTENT_SLOWGRAVITY : FTENT_FADEOUT | FTENT_SLOWGRAVITY;
		if ( !isSpray )
			t->fadeSpeed = 2;
		const float fast = RandomFloat( speed * 0.8f, speed * 1.2f );
		Set3( Velocity( t ), ( dir[0] + RandomFloat( -noise, noise ) ) * fast, ( dir[1] + RandomFloat( -noise, noise ) ) * fast,
			( dir[2] + RandomFloat( 0, znoise ) ) * fast );
		t->die = (float)Now() + 0.35f;
		t->frameMax = (float)m->frames;
		if ( !isSpray )
			t->entity.curstate.frame = (float)RandomLong( 0, m->frames - 1 );
		else if ( m->frames > 2 )
		{
			t->flags |= FTENT_SPRANIMATE;
			t->entity.curstate.framerate = 10;
			t->die = (float)Now() + m->frames * 0.1f;
		}
		else
			t->entity.curstate.framerate = 1;
	}
}
static void SpriteSpray( float *pos, float *dir, int model, int count, int speed, int random ) { SprayOf( pos, dir, model, count, speed, random, 4, false ); }	// 10015AC0
static void Spray( float *pos, float *dir, int model, int count, int speed, int random, int mode ) { SprayOf( pos, dir, model, count, speed, random, mode, true ); }	// 10015CB0

static void Bubble( float *at, float top, model_s *m, float speed, float angle )
{
	TEMPENTITY *t = TentAlloc( at, m );
	if ( !t )
		return;
	t->flags |= FTENT_SINEWAVE;
	t->x = at[0];
	t->y = at[1];
	const float up = (float)RandomLong( 80, 140 );
	Set3( Velocity( t ), cosf( angle ) * speed, sinf( angle ) * speed, up );
	t->die = (float)Now() + ( top - at[2] ) / up - 0.1f;
	t->entity.curstate.frame = (float)RandomLong( 0, m->frames - 1 );
	t->frameMax = (float)m->frames;
	t->entity.curstate.scale = 1 / RandomFloat( 2, 5 );
	Amount( t, 4, 255, 0 );
}

static void Bubbles( float *mins, float *maxs, float height, int model, int count, float speed )		// 10014BE0
{
	model_s *m = Model( model );
	for ( int i = 0; m && i < count; i++ )
	{
		float at[3] = { (float)RandomLong( (int)mins[0], (int)maxs[0] ), (float)RandomLong( (int)mins[1], (int)maxs[1] ), (float)RandomLong( (int)mins[2], (int)maxs[2] ) };
		Bubble( at, mins[2] + height, m, speed, (float)RandomLong( -3, 3 ) );
	}
}

static void BubbleTrail( float *start, float *end, float height, int model, int count, float speed )	// 10014DB0
{
	model_s *m = Model( model );
	for ( int i = 0; m && i < count; i++ )
	{
		float at[3], delta[3];
		Sub3( end, start, delta );
		Ma3( start, RandomFloat( 0, 1 ), delta, at );
		Bubble( at, start[2] + height, m, speed, (float)RandomLong( -3, 3 ) );
	}
}

static void FizzEffect( cl_entity_t *e, int model, int density )						// 10014990
{
	const GmLink *link = Link();
	GmLinkEntity from;
	model_s *m = Model( model );
	if ( !e || !m || !link || !link->Entity( e->index, from ) )
		return;
	float speed = (float)( from.color[0] * 256 + from.color[1] );
	if ( from.color[2] )
		speed = -speed;
	const float angle = from.angles[1] * 3.14159265f / 180;
	for ( int i = 0; i <= density; i++ )
	{
		float at[3];
		for ( int k = 0; k < 2; k++ )
			at[k] = from.origin[k] + from.mins[k] + RandomLong( 0, max( (int)( from.maxs[k] - from.mins[k] ) - 1, 0 ) );
		at[2] = from.origin[2] + from.mins[2];
		Bubble( at, from.origin[2] + from.maxs[2], m, speed, angle );
	}
}

static void BloodSprite( float *org, int color, int model, int model2, float size )		// 100169A0
{
	color += RandomLong( 1, 3 );
	const unsigned char *c = g_palette[color & 255], *before = g_palette[( color - 1 ) & 255];
	model_s *drop = Model( model2 ), *impact = Model( model );
	if ( drop )
	{
		const int count = RandomLong( 1, 8 ) + RandomLong( 1, 8 ) + (int)size;
		for ( int i = 0; i < count; i++ )
		{
			TEMPENTITY *t = TentAlloc( org, drop );
			if ( !t )
				break;
			Amount( t, 0, 250, 20 );
			Tint( t, before[0], before[1], before[2] );
			t->entity.curstate.scale = RandomFloat( size / 25, size / 15 );
			t->flags = FTENT_ROTATE | FTENT_SLOWGRAVITY | FTENT_COLLIDEWORLD;
			Set3( Velocity( t ), RandomFloat( -96, 95 ), RandomFloat( -96, 95 ), RandomFloat( -32, 95 ) );
			Set3( Spin( t ), RandomFloat( -256, -255 ), RandomFloat( -256, -255 ), RandomFloat( -256, -255 ) );
			t->entity.curstate.framerate = 0;
			t->die = (float)Now() + RandomFloat( 1, 2 );
			const int frame = RandomLong( 1, max( drop->frames - 1, 1 ) );
			t->entity.curstate.frame = (float)( frame > 8 ? drop->frames - 1 : frame );
			t->frameMax = (float)drop->frames;
			t->bounceFactor = 0;
			t->entity.angles[2] = (float)RandomLong( 0, 360 );
		}
	}
	TEMPENTITY *t = impact ? TentAllocHigh( org, impact ) : NULL;
	if ( !t )
		return;
	Amount( t, 0, 250, 20 );
	Tint( t, c[0], c[1], c[2] );
	t->entity.curstate.scale = RandomFloat( size / 35, size / 25 );
	t->flags = FTENT_SPRANIMATE;
	t->entity.curstate.framerate = impact->frames * 4.0f;
	t->frameMax = (float)impact->frames;
	t->entity.curstate.frame = 0;
	t->die = (float)Now() + impact->frames / t->entity.curstate.framerate;
	t->entity.angles[2] = (float)RandomLong( 0, 360 );
	t->bounceFactor = 0;
}

static void FunnelSprite( float *org, int model, int reverse )							// 10016590
{
	model_s *m = Model( model );
	if ( !m )
		return;
	for ( int i = -256; i < 256; i += 64 )
		for ( int j = -256; j < 256; j += 64 )
		{
			float far_[3] = { org[0] + i, org[1] + j, org[2] + RandomFloat( 100, 800 ) }, dir[3];
			TEMPENTITY *t = TentAlloc( reverse ? org : far_, m );
			if ( !t )
				return;
			if ( reverse )
				Sub3( far_, org, dir );
			else
				Sub3( org, far_, dir );
			Amount( t, 3, 200, 14 );
			t->entity.curstate.framerate = RandomFloat( 0.1f, 0.4f );
			t->flags = FTENT_ROTATE | FTENT_FADEOUT;
			t->fadeSpeed = 2;
			const float length = Normalize3( dir ), speed = max( ( far_[2] - org[2] ) / 8, 64.0f ) + RandomFloat( 64, 128 );
			Ma3( s_zero, speed, dir, Velocity( t ) );
			t->die = (float)Now() + length / speed - 0.5f;
		}
}

static void VectorToAngles( const float *v, float *angles )
{
	const float flat = sqrtf( v[0] * v[0] + v[1] * v[1] );
	Set3( angles, atan2f( v[2], flat ) * 180 / 3.14159265f, flat ? atan2f( v[1], v[0] ) * 180 / 3.14159265f : 0, 0 );
}

static void Projectile( float *origin, float *velocity, int model, int life, int owner, void ( *hit )( TEMPENTITY *, pmtrace_t * ) )		// 10014F60
{
	model_s *m = Model( model );
	TEMPENTITY *t = TentAllocHigh( origin, m );
	if ( !t )
		return;
	Copy3( velocity, Velocity( t ) );
	t->entity.baseline.angles = t->entity.angles;
	Amount( t, 0, 255, 0 );
	Tint( t, 255, 255, 255 );
	t->entity.curstate.scale = 1;
	t->flags |= FTENT_COLLIDEALL | FTENT_PERSIST | FTENT_COLLIDEKILL;
	if ( m->kind == 2 )
	{
		t->flags |= FTENT_SPRANIMATE;
		t->frameMax = (float)m->frames;
		if ( m->frames < 10 )
		{
			t->flags |= FTENT_SPRANIMATELOOP;
			t->entity.curstate.framerate = 10;
		}
		else
			t->entity.curstate.framerate = (float)m->frames / max( life, 1 );
	}
	else
		VectorToAngles( velocity, V( t->entity.angles ) );
	t->die = (float)Now() + life;
	t->clientIndex = (short)( owner >= 0 && owner <= 1 ? owner : 0 );
	t->hitcallback = hit;
}

static void PlayerSprites( int client, int model, int count, int size )					// 10015EC0
{
	model_s *m = Model( model );
	cl_entity_t *e = client >= 1 && client <= 1 ? EntityByIndex( client ) : NULL;
	if ( !m || !e )
		return;
	const float noise = size / 100.0f;
	for ( int i = 0; i < count; i++ )
	{
		float at[3] = { e->origin[0] + RandomFloat( -10, 10 ), e->origin[1] + RandomFloat( -10, 10 ), e->origin[2] + RandomFloat( -20, 36 ) };
		TEMPENTITY *t = TentAlloc( at, m );
		if ( !t )
			return;
		for ( int k = 0; k < 3; k++ )
			t->tentOffset[k] = at[k] - e->origin[k];
		if ( i )
		{
			t->flags |= FTENT_PLYRATTACHMENT;
			t->clientIndex = (short)client;
		}
		else
		{
			float dir[3];
			Copy3( V( t->tentOffset ), dir );
			Normalize3( dir );
			Ma3( s_zero, 60, dir, Velocity( t ) );
			Velocity( t )[2] = RandomFloat( 20, 60 );
		}
		Amount( t, 0, 255, 14 );
		t->entity.curstate.framerate = RandomFloat( 1 - noise, 1 );
		t->die = (float)Now() + 0.35f;
		t->frameMax = (float)m->frames;
		if ( m->frames > 1 )
		{
			t->flags |= FTENT_SPRANIMATE;
			t->entity.curstate.framerate = 20;
			t->die = (float)Now() + ( m->frames - 1 ) * 0.05f;
		}
	}
}

static void FireField( float *org, int radius, int model, int count, int flags, float life )		// 10016140
{
	model_s *m = Model( model );
	for ( int i = 0; m && i < count; i++ )
	{
		float at[3];
		for ( int k = 0; k < 3; k++ )
			at[k] = org[k] + ( k == 2 && ( flags & TEFIRE_FLAG_PLANAR ) ? 0 : RandomFloat( (float)-radius, (float)radius ) );
		TEMPENTITY *t = TentAlloc( at, m );
		if ( !t )
			return;
		if ( flags & TEFIRE_FLAG_ALPHA )
			Amount( t, 4, 128, 14 );
		else
			Amount( t, 0, 255, 14 );
		t->entity.curstate.framerate = RandomFloat( 0.75f, 1.25f );
		const float time = life + RandomFloat( -0.25f, 0.5f );
		t->die = (float)Now() + time;
		t->frameMax = (float)m->frames;
		if ( m->frames > 1 )
		{
			t->flags |= FTENT_SPRANIMATE;
			if ( flags & TEFIRE_FLAG_LOOP )
			{
				t->flags |= FTENT_SPRANIMATELOOP;
				t->entity.curstate.framerate = 15;
			}
			else
				t->entity.curstate.framerate = m->frames / time;
		}
		if ( ( flags & TEFIRE_FLAG_ALLFLOAT ) || ( ( flags & TEFIRE_FLAG_SOMEFLOAT ) && !RandomLong( 0, 1 ) ) )
			Set3( Velocity( t ), 0, 0, RandomFloat( 10, 30 ) );
	}
}

static void AttachTentToPlayer( int client, int model, float zoffset, float life )			// 10016370
{
	cl_entity_t *e = client >= 1 && client <= 1 ? EntityByIndex( client ) : NULL;
	model_s *m = Model( model );
	if ( !e || !m )
		return;
	float at[3] = { e->origin[0], e->origin[1], e->origin[2] + zoffset };
	TEMPENTITY *t = TentAllocHigh( at, m );
	if ( !t )
		return;
	Amount( t, 0, 255, 14 );
	t->entity.curstate.framerate = 1;
	t->clientIndex = (short)client;
	Set3( V( t->tentOffset ), 0, 0, zoffset );
	t->die = (float)Now() + life;
	t->flags |= FTENT_PLYRATTACHMENT | FTENT_PERSIST;
	if ( m->kind == 2 )
	{
		t->flags |= FTENT_SPRANIMATE | FTENT_SPRANIMATELOOP;
		t->entity.curstate.framerate = 10;
		t->frameMax = (float)m->frames;
	}
}

static void KillAttachedTents( int client )												// 100164F0
{
	for ( TEMPENTITY *t = s_activeTents; t; t = t->next )
		if ( ( t->flags & FTENT_PLYRATTACHMENT ) && t->clientIndex == client )
			t->die = (float)Now();
}

//-----------------------------------------------------------------------------
// Decals. The host draws them; here are the names. Numbers are places in decals.wad, as in the server's layer.
//-----------------------------------------------------------------------------
static std::vector<std::string> s_decals;

static void LoadDecalNames()
{
	int size = 0;
	char *wad = g_host->LoadFile( "decals.wad", &size );
	if ( !wad )
		return;
	const int count = size > 12 ? ( (int *)wad )[1] : 0, offset = size > 12 ? ( (int *)wad )[2] : 0;
	s_decals.clear();
	for ( int i = 0; i < count && offset > 0 && offset + ( i + 1 ) * 32 <= size; i++ )
		s_decals.push_back( std::string( wad + offset + i * 32 + 16, strnlen( wad + offset + i * 32 + 16, 16 ) ) );
	g_host->FreeFile( wad );
}

static int DecalIndex( int id ) { return id; }
static int DecalIndexFromName( char *name )
{
	for ( size_t i = 0; i < s_decals.size(); i++ )
		if ( !_stricmp( s_decals[i].c_str(), name ) )
			return (int)i;
	return 0;
}

static void DecalShoot( int decal, int entity, int, float *position, int flags )			// 10033BB0
{
	if ( decal >= 0 && decal < (int)s_decals.size() )
		g_host->Decal( s_decals[decal].c_str(), entity, position, ( flags & 1 ) != 0 );
}

static void MultiGunshot( float *org, float *dir, float *noise, int count, int decalCount, int *decals )	// 10016F50
{
	float right[3], up[3], angles[3], forward[3];
	VectorToAngles( dir, angles );
	angles[0] = -angles[0];
	Angles( angles, forward, right, up );
	for ( int i = 1; i <= count; i++ )
	{
		float x, y, end[3];
		do
		{
			x = RandomFloat( -0.5f, 0.5f ) + RandomFloat( -0.5f, 0.5f );
			y = RandomFloat( -0.5f, 0.5f ) + RandomFloat( -0.5f, 0.5f );
		}
		while ( x * x + y * y > 1 );
		for ( int k = 0; k < 3; k++ )
			end[k] = org[k] + ( dir[k] + x * noise[0] * right[k] + y * noise[1] * up[k] ) * 4096;
		pmtrace_t t;
		Trace( org, end, 2, 0, -1, &t );
		if ( t.fraction >= 1 )
			continue;
		if ( i & 1 )
			RicochetSound( V( t.endpos ) );
		BulletImpactParticles( V( t.endpos ) );
		if ( t.ent >= 0 && decalCount > 0 && CvarFloat( "r_decals" ) )
			DecalShoot( decals[RandomLong( 0, decalCount - 1 )], t.ent, 0, V( t.endpos ), 0 );
	}
}

//-----------------------------------------------------------------------------
// Messages: CL_ParseTEnt (10017AE0)
//-----------------------------------------------------------------------------
struct Reader
{
	const byte *p, *end;
	int Byte() { return p < end ? *p++ : 0; }
	int Char() { return (signed char)Byte(); }
	int Short() { const int low = Byte(); return (short)( low | Byte() << 8 ); }
	float Coord() { return Short() / 8.0f; }
	void Vector( float *v ) { for ( int i = 0; i < 3; i++ ) v[i] = Coord(); }
	// A place. EXPERIMENT: it has 16 bits, enough for the original's maps. HL2's are larger: there it is the one nearest to the eyes.
	void Place( float *v )
	{
		Vector( v );
		for ( int i = 0; i < 3 && Link() && Link()->Sandbox(); i++ )
			v[i] += 8192 * floorf( ( s_eye[i] - v[i] ) / 8192 + 0.5f );
	}
};

static void DecalMessage( int decal, int entity, float *pos, int flags = 0 )
{
	if ( CvarFloat( "r_decals" ) )
		DecalShoot( decal, entity, 0, pos, flags );
}

static void TempEntity( Reader &r )
{
	const int type = r.Byte();
	float a[3], b[3], c[3];
	switch ( type )
	{
	case TE_BEAMPOINTS:
	case TE_BEAMENTPOINT:
	case TE_BEAMENTS:
	case TE_BEAMRING:
	case TE_BEAMTORUS:
	case TE_BEAMDISK:
	case TE_BEAMCYLINDER:
	{
		int first = 0, second = 0;
		if ( type == TE_BEAMENTPOINT || type == TE_BEAMENTS || type == TE_BEAMRING )
			first = r.Short();
		else
			r.Place( a );
		if ( type == TE_BEAMENTS || type == TE_BEAMRING )
			second = r.Short();
		else
			r.Place( b );
		const int model = r.Short(), start = r.Byte();
		const float framerate = r.Byte() * 0.1f, life = r.Byte() * 0.1f;
		const bool round = type == TE_BEAMTORUS || type == TE_BEAMDISK || type == TE_BEAMCYLINDER;
		const float width = r.Byte() * ( round ? 1 : 0.1f ), amplitude = r.Byte() * 0.01f;
		const float red = r.Byte() / 255.0f, green = r.Byte() / 255.0f, blue = r.Byte() / 255.0f, brightness = r.Byte() / 255.0f;
		const float speed = (float)(int)( r.Byte() * 0.1f );
		if ( round )
			s_efx->R_BeamCirclePoints( type, a, b, model, life, width, amplitude, brightness, speed, start, framerate, red, green, blue );
		else if ( type == TE_BEAMPOINTS )
			s_efx->R_BeamPoints( a, b, model, life, width, amplitude, brightness, speed, start, framerate, red, green, blue );
		else if ( type == TE_BEAMENTPOINT )
			s_efx->R_BeamEntPoint( first, b, model, life, width, amplitude, brightness, speed, start, framerate, red, green, blue );
		else if ( type == TE_BEAMENTS )
			s_efx->R_BeamEnts( first, second, model, life, width, amplitude, brightness, speed, start, framerate, red, green, blue );
		else
			s_efx->R_BeamRing( first, second, model, life, width, amplitude, brightness, speed, start, framerate, red, green, blue );
		break;
	}
	case TE_GUNSHOT:
		r.Place( a );
		RunParticleEffect( a, s_zero, 0, 20 );
		RicochetSound( a );
		break;
	case TE_EXPLOSION:
	{
		r.Place( a );
		const int model = r.Short();
		const float scale = r.Byte() * 0.1f, framerate = (float)r.Byte();
		Explosion( a, model, scale, framerate, r.Byte() );
		break;
	}
	case TE_TAREXPLOSION:
		r.Place( a );
		BlobExplosion( a );
		RandomSound( a, "weapons/explode%d.wav", 3, 1, 1, 1, 100 );
		break;
	case TE_SMOKE:
	{
		r.Place( a );
		const int model = r.Short();
		const float scale = r.Byte() * 0.1f;
		SpriteSmoke( DefaultSprite( a, model, (float)r.Byte() ), scale );
		break;
	}
	case TE_TRACER:
		r.Place( a );
		r.Place( b );
		TracerEffect( a, b );
		break;
	case TE_LIGHTNING:
	{
		r.Place( a );
		r.Place( b );
		const float life = r.Byte() * 0.1f, width = r.Byte() * 0.1f, amplitude = r.Byte() * 0.01f;
		s_efx->R_BeamLightning( a, b, r.Short(), life, width, amplitude, 0.6f, 3.5f );
		break;
	}
	case TE_SPARKS:
		r.Place( a );
		SparkEffect( a, 8, -200, 200 );
		break;
	case TE_LAVASPLASH:
		r.Place( a );
		LavaSplash( a );
		break;
	case TE_TELEPORT:
		r.Place( a );
		TeleportSplash( a );
		break;
	case TE_EXPLOSION2:
	{
		r.Place( a );
		const int color = r.Byte();
		ParticleExplosion2( a, color, r.Byte() );
		Light( AllocDlight( 0 ), a, 350, 250, 250, 150, 0.5f, 300 );
		RandomSound( a, "weapons/explode%d.wav", 3, 1, 1, 0.6f, 100 );
		break;
	}
	case TE_BSPDECAL:
	{
		r.Place( a );
		const int decal = r.Short(), entity = r.Short();
		DecalMessage( decal, entity, a, 1 );
		break;
	}
	case TE_IMPLOSION:
	{
		r.Place( a );
		const float radius = (float)r.Byte();
		const int count = r.Byte();
		Implosion( a, radius, count, r.Byte() / 10.0f );
		break;
	}
	case TE_SPRITETRAIL:
	{
		r.Place( a );
		r.Place( b );
		const int model = r.Short(), count = r.Byte();
		const float life = r.Byte() * 0.1f;
		const int size = r.Byte();
		const float speed = r.Byte() * 10.0f, amplitude = r.Byte() * 10.0f;
		SpriteTrail( type, a, b, model, count, life, size ? size * 0.1f : 1, amplitude, 255, speed );
		break;
	}
	case TE_BEAM:
	case TE_BEAMHOSE:
		break;
	case TE_SPRITE:
	{
		r.Place( a );
		const int model = r.Short();
		const float scale = r.Byte() * 0.1f;
		TempSprite( a, s_zero, scale, model, 5, 0, r.Byte() / 255.0f, 0, FTENT_SPRANIMATE );
		break;
	}
	case TE_BEAMSPRITE:
	{
		r.Place( a );
		r.Place( b );
		const int beam = r.Short(), sprite = r.Short();
		s_efx->R_BeamPoints( a, b, beam, 0.01f, 0.4f, 0, RandomFloat( 0.5f, 0.655f ), 5, 0, 0, 1, 0, 0 );
		TempSprite( b, s_zero, 0.1f, sprite, 5, 0, 0.35f, 0.01f, 0 );
		break;
	}
	case TE_BEAMFOLLOW:
	{
		const int entity = r.Short(), model = r.Short();
		const float life = r.Byte() * 0.1f, width = (float)r.Byte();
		const float red = r.Byte() / 255.0f, green = r.Byte() / 255.0f, blue = r.Byte() / 255.0f;
		s_efx->R_BeamFollow( entity, model, life, width, red, green, blue, r.Byte() / 255.0f );
		break;
	}
	case TE_GLOWSPRITE:
	{
		r.Place( a );
		const int model = r.Short();
		const float life = r.Byte() * 0.1f, scale = r.Byte() * 0.1f;
		TempSprite( a, s_zero, scale, model, 3, 14, r.Byte() / 255.0f, life, FTENT_FADEOUT );
		break;
	}
	case TE_STREAK_SPLASH:
	{
		r.Place( a );
		r.Vector( b );
		const int color = r.Byte(), count = r.Short(), speed = r.Short(), random = r.Short();
		StreakSplash( a, b, color, count, (float)speed, -random, random );
		break;
	}
	case TE_DLIGHT:
	case TE_ELIGHT:
	{
		const int key = type == TE_ELIGHT ? r.Short() : 0;
		r.Place( a );
		const float radius = type == TE_ELIGHT ? r.Coord() : r.Byte() * 10.0f;
		const int red = r.Byte(), green = r.Byte(), blue = r.Byte();
		const float life = r.Byte() * 0.1f;
		float decay = type == TE_ELIGHT ? r.Coord() : r.Byte() * 10.0f;
		if ( type == TE_ELIGHT && life )
			decay /= life;
		Light( type == TE_ELIGHT ? AllocElight( key ) : AllocDlight( 0 ), a, radius, red, green, blue, life, decay );
		break;
	}
	case 30:													// TE_LINE and TE_BOX, not in the headers of the game
	case 31:
	{
		r.Place( a );
		r.Place( b );
		const float life = r.Short() * 0.1f;
		const int red = r.Byte(), green = r.Byte(), blue = r.Byte();
		( type == 31 ? ParticleBox : ParticleLine )( a, b, (byte)red, (byte)green, (byte)blue, life );
		break;
	}
	case TE_SHOWLINE:
		r.Place( a );
		r.Place( b );
		ShowLine( a, b );
		break;
	case TE_KILLBEAM:
		s_efx->R_BeamKill( r.Short() );
		break;
	case TE_LARGEFUNNEL:
	{
		r.Place( a );
		const int model = r.Short(), flags = r.Short();
		LargeFunnel( a, flags );
		FunnelSprite( a, model, flags );
		break;
	}
	case TE_BLOODSTREAM:
	case TE_BLOOD:
	{
		r.Place( a );
		r.Vector( b );
		const int color = r.Byte();
		( type == TE_BLOOD ? Blood : BloodStream )( a, b, color, r.Byte() );
		break;
	}
	case TE_DECAL:
	case TE_DECALHIGH:
	{
		r.Place( a );
		const int decal = r.Byte() + ( type == TE_DECALHIGH ? 256 : 0 );
		DecalMessage( decal, r.Short(), a );
		break;
	}
	case TE_WORLDDECAL:
	case TE_WORLDDECALHIGH:
		r.Place( a );
		DecalMessage( r.Byte() + ( type == TE_WORLDDECALHIGH ? 256 : 0 ), 0, a );
		break;
	case TE_FIZZ:
	{
		const int entity = r.Short(), model = r.Short();
		FizzEffect( EntityByIndex( entity ), model, r.Byte() );
		break;
	}
	case TE_MODEL:
	{
		r.Place( a );
		r.Vector( b );
		Set3( c, 0, r.Byte() * 360 / 256.0f, 0 );
		const int model = r.Short(), sound = r.Byte();
		TempModel( a, b, c, r.Byte() * 0.1f, model, sound );
		break;
	}
	case TE_EXPLODEMODEL:
	{
		r.Place( a );
		const float speed = r.Coord();
		const int model = r.Short(), count = r.Short();
		TempSphereModel( a, speed, r.Byte() * 0.1f, count, model );
		break;
	}
	case TE_BREAKMODEL:
	{
		r.Place( a );
		r.Vector( b );
		r.Vector( c );
		const float random = r.Byte() * 10.0f;
		const int model = r.Short(), count = r.Byte();
		const float life = r.Byte() * 0.1f;
		BreakModel( a, b, c, random, life, count, model, (char)r.Byte() );
		break;
	}
	case TE_GUNSHOTDECAL:
	{
		r.Place( a );
		const int entity = r.Short(), decal = r.Byte();
		BulletImpactParticles( a );
		if ( RandomLong( 0, 32767 ) < 16383 )
			RicochetSound( a );
		DecalMessage( decal, entity, a );
		break;
	}
	case TE_SPRITE_SPRAY:
	case TE_SPRAY:
	{
		r.Place( a );
		r.Vector( b );
		const int model = r.Short(), count = r.Byte(), speed = r.Byte() * ( type == TE_SPRITE_SPRAY ? 2 : 1 ), noise = r.Byte();
		if ( type == TE_SPRITE_SPRAY )
			SpriteSpray( a, b, model, count, speed, noise );
		else
			Spray( a, b, model, count, speed, noise, r.Byte() );
		break;
	}
	case TE_ARMOR_RICOCHET:
		r.Place( a );
		RicochetSprite( a, RicochetModel(), 0.1f, r.Byte() * 0.1f );
		RicochetSound( a );
		break;
	case TE_PLAYERDECAL:
	{
		r.Byte();
		r.Place( a );
		const int entity = r.Short(), decal = r.Byte();
		DecalMessage( decal, entity, a, 4 );
		break;
	}
	case TE_BUBBLES:
	case TE_BUBBLETRAIL:
	{
		r.Place( a );
		r.Place( b );
		const float height = r.Coord();
		const int model = r.Short(), count = r.Byte();
		( type == TE_BUBBLES ? Bubbles : BubbleTrail )( a, b, height, model, count, r.Coord() );
		break;
	}
	case TE_BLOODSPRITE:
	{
		r.Place( a );
		const int impact = r.Short(), drops = r.Short(), color = r.Byte();
		BloodSprite( a, color, impact, drops, (float)r.Byte() );
		break;
	}
	case TE_PROJECTILE:
	{
		r.Place( a );
		r.Vector( b );
		const int model = r.Short(), life = r.Byte();
		Projectile( a, b, model, life, r.Byte(), NULL );
		break;
	}
	case TE_PLAYERSPRITES:
	{
		const int client = r.Short(), model = r.Short(), count = r.Byte();
		PlayerSprites( client, model, count, r.Byte() );
		break;
	}
	case TE_PARTICLEBURST:
	{
		r.Place( a );
		const int radius = r.Short(), color = r.Byte();
		ParticleBurst( a, radius, color, r.Byte() * 0.1f );
		break;
	}
	case TE_FIREFIELD:
	{
		r.Place( a );
		const int radius = r.Short(), model = r.Short(), count = r.Byte(), flags = r.Byte();
		FireField( a, radius, model, count, flags, r.Byte() * 0.1f );
		break;
	}
	case TE_PLAYERATTACHMENT:
	{
		const int client = r.Byte();
		const float offset = r.Coord();
		const int model = r.Short();
		AttachTentToPlayer( client, model, offset, r.Short() * 0.1f );
		break;
	}
	case TE_KILLPLAYERATTACHMENTS:
		KillAttachedTents( r.Byte() );
		break;
	case TE_MULTIGUNSHOT:
	{
		r.Place( a );
		r.Vector( b );
		for ( int i = 0; i < 3; i++ )
			b[i] *= 0.1f;
		c[0] = r.Coord() * 0.01f;
		c[1] = r.Coord() * 0.01f;
		c[2] = 0;
		const int count = r.Byte();
		int decal = r.Byte();
		MultiGunshot( a, b, c, count, 1, &decal );
		break;
	}
	case TE_USERTRACER:
	{
		r.Place( a );
		r.Vector( b );
		const float life = r.Byte() * 0.1f;
		const int color = r.Byte();
		UserTracer( a, b, life, color, r.Byte() * 0.1f, 0, NULL );
		break;
	}
	default:
		DPrintf( "CL_ParseTEnt: bad type %d\n", type );
	}
}

//-----------------------------------------------------------------------------
// Events
//-----------------------------------------------------------------------------
struct EventHeader { int flags; float delay; int entity; };				// GmEventHeader of the server's layer
struct Event { bool used; std::string name; EventHeader header; float when; event_args_t args; };
enum { MAX_EVENTS = 64, EVENT_RELIABLE = 2, EVENT_UPDATE = 8 };
static Event s_events[MAX_EVENTS];
static std::map<std::string, void ( * )( event_args_t * )> s_hooks;
static std::vector<std::string> s_eventNames;

static void HookEvent( char *name, void ( *function )( event_args_t * ) ) { s_hooks[name] = function; }
static unsigned short PrecacheEvent( int, const char *name )
{
	for ( size_t i = 0; i < s_eventNames.size(); i++ )
		if ( s_eventNames[i] == name )
			return (unsigned short)( i + 1 );
	s_eventNames.push_back( name );
	return (unsigned short)s_eventNames.size();
}

static void QueueEvent( const char *name, const EventHeader &header, const event_args_t &args )		// 10012670
{
	Event *to = NULL;
	for ( int i = 0; ( header.flags & EVENT_UPDATE ) && i < MAX_EVENTS && !to; i++ )
		if ( s_events[i].used && s_events[i].header.entity == header.entity && s_events[i].name == name )
			to = &s_events[i];
	for ( int i = 0; i < MAX_EVENTS && !to; i++ )
		if ( !s_events[i].used )
			to = &s_events[i];
	for ( int i = 0; ( header.flags & EVENT_RELIABLE ) && i < MAX_EVENTS && !to; i++ )
		if ( !( s_events[i].header.flags & EVENT_RELIABLE ) )
			to = &s_events[i];
	if ( !to )
		return;
	to->used = true;
	to->name = name;
	to->header = header;
	to->args = args;
	to->when = header.delay ? (float)Now() + header.delay : 0;
}

static void FireEvents()														// 10012500
{
	for ( int i = 0; i < MAX_EVENTS; i++ )
	{
		Event &e = s_events[i];
		if ( !e.used || ( e.when && e.when > Now() ) )
			continue;
		event_args_t args = e.args;
		e.used = false;
		std::map<std::string, void ( * )( event_args_t * )>::iterator hook = s_hooks.find( e.name );
		if ( hook == s_hooks.end() )
			DPrintf( "CL_FireEvents:  Unknown event %i:%s\n", i, e.name.c_str() );
		else
			hook->second( &args );
	}
}

static void PlaybackEvent( int flags, const struct edict_s *, unsigned short index, float delay, float *origin, float *angles, float fparam1,
	float fparam2, int iparam1, int iparam2, int bparam1, int bparam2 )			// 100256E0: of the player himself
{
	if ( !index || index > s_eventNames.size() )
		return;
	event_args_t args;
	memset( &args, 0, sizeof( args ) );
	args.entindex = 1;
	Copy3( origin, args.origin );
	Copy3( angles, args.angles );
	args.fparam1 = fparam1;
	args.fparam2 = fparam2;
	args.iparam1 = iparam1;
	args.iparam2 = iparam2;
	args.bparam1 = bparam1;
	args.bparam2 = bparam2;
	const EventHeader header = { flags, delay, 1 };
	QueueEvent( s_eventNames[index - 1].c_str(), header, args );
}

static void KillEvents( int entity, const char *name )
{
	for ( int i = 0; i < MAX_EVENTS; i++ )
		if ( s_events[i].used && s_events[i].header.entity == entity && s_events[i].name == name )
			s_events[i].used = false;
}

static int IsLocal( int player ) { return player == 0; }							// 100254B0
static int LocalPlayerDucking() { return s_state.ducked; }
static void LocalPlayerViewheight( float *v ) { Copy3( s_state.viewheight, v ); }
static void LocalPlayerBounds( int hull, float *mins, float *maxs )
{
	const float side = hull == 2 ? 0.0f : hull == 3 ? 32.0f : 16.0f, half = hull == 0 ? 36.0f : hull == 1 ? 18.0f : side;
	Set3( mins, -side, -side, -half );
	Set3( maxs, side, side, half );
}

bool X_Message( int type, const char *name, const byte *data, int size )
{
	enum { SVC_EVENT = 3, SVC_PARTICLE = 18, SVC_TEMPENTITY = 23 };
	Reader r = { data, data + size };
	if ( type == SVC_TEMPENTITY )
		TempEntity( r );
	else if ( type == SVC_PARTICLE )											// 10067A90
	{
		float org[3], dir[3];
		r.Place( org );
		for ( int i = 0; i < 3; i++ )
			dir[i] = r.Char() / 16.0f;
		const int count = r.Byte(), color = r.Byte();
		RunParticleEffect( org, dir, color, count == 255 ? 1024 : count );
	}
	else if ( type == SVC_EVENT && size == sizeof( EventHeader ) + sizeof( event_args_t ) )		// 100126E0
	{
		EventHeader header;
		event_args_t args;
		memcpy( &header, data, sizeof( header ) );
		memcpy( &args, data + sizeof( header ), sizeof( args ) );
		if ( args.entindex == 1 )
			args.angles[0] *= -3;
		QueueEvent( name, header, args );
	}
	else
		return false;
	return true;
}

//-----------------------------------------------------------------------------
// Each frame
//-----------------------------------------------------------------------------
static void EntityEffects()														// CL_LinkPacketEntities
{
	enum { BRIGHTFIELD = 1, BRIGHTLIGHT = 4, DIMLIGHT = 8, LIGHT = 64, NODRAW = 128 };
	const GmLink *link = Link();
	if ( !link )
		return;
	const int count = min( link->EntityCount(), (int)MAX_ENTITIES );
	s_existed.resize( MAX_ENTITIES, false );
	for ( int i = 1; i < MAX_ENTITIES; i++ )
	{
		GmLinkEntity e;
		if ( i >= count || !link->Entity( i, e ) )
		{
			if ( s_existed[i] )
				RemoveBeamsOf( i );
			s_existed[i] = false;
			continue;
		}
		s_existed[i] = true;
		const bool flash = link->TakeFlash( i );
		if ( ( e.effects & NODRAW ) || !( flash || ( e.effects & ( BRIGHTFIELD | BRIGHTLIGHT | DIMLIGHT | LIGHT ) ) ) )
			continue;
		cl_entity_t *shown = EntityByIndex( i );
		float mins[3], maxs[3], at[3];
		Ma3( e.origin, 1, e.mins, mins );
		Ma3( e.origin, 1, e.maxs, maxs );
		if ( i != 1 && !link->BoxInSight( s_eye, mins, maxs ) )
			continue;
		Copy3( V( shown->origin ), at );
		if ( e.effects & BRIGHTFIELD )
			EntityParticles( shown );
		if ( i != 1 && ( e.effects & ( BRIGHTLIGHT | DIMLIGHT ) ) )				// the player's is the flashlight
		{
			const float high[3] = { at[0], at[1], at[2] + 16 };
			if ( e.effects & BRIGHTLIGHT )
				Light( AllocDlight( i ), high, RandomFloat( 400, 431 ), 250, 250, 250, 0.001f, 0 );
			if ( e.effects & DIMLIGHT )
				Light( AllocDlight( i ), at, RandomFloat( 200, 231 ), 100, 100, 100, 0.001f, 0 );
		}
		if ( e.effects & LIGHT )
		{
			Light( AllocDlight( i ), at, 200, 100, 100, 100, 0.001f, 0 );
			RocketFlare( at );
		}
		if ( flash && i != 1 && e.kind == 3 )									// 10072DF0
			Light( AllocElight( 0 ), V( shown->attachment[0] ), 16, 255, 192, 64, 0.05f, 320 );
	}
}

static void ShowModels()
{
	static GmEffectModel list[GM_EFFECT_MODELS];
	int count = 0;
	for ( size_t i = 0; i < g_visible.size() && count < GM_EFFECT_MODELS; i++ )
	{
		const cl_entity_t *e = g_visible[i];
		if ( !e->model || e->model->kind != 3 )
			continue;
		GmEffectModel &m = list[count];
		const TEMPENTITY *t = (const TEMPENTITY *)( (const char *)e - offsetof( TEMPENTITY, entity ) );
		m.slot = t >= s_tents && t < s_tents + MAX_TENTS ? (int)( t - s_tents ) : min( MAX_TENTS + count, GM_EFFECT_MODELS - 1 );
		m.model = e->model->name;
		Copy3( (const float *)&e->origin, m.origin );
		Copy3( (const float *)&e->angles, m.angles );
		m.frame = e->curstate.frame;
		m.sequence = e->curstate.sequence;
		m.body = e->curstate.body;
		m.skin = e->curstate.skin;
		m.rendermode = e->curstate.rendermode;
		m.amount = e->curstate.rendermode ? min( max( e->curstate.renderamt, 0 ), 255 ) : 255;
		count++;
	}
	g_host->ShowModels( list, count );
}

void X_Frame()
{
	const GmLink *link = Link();
	Ma3( s_state.origin, 1, s_state.viewheight, s_eye );
	D_Frame();
	g_visible.clear();
	if ( !s_state.paused )
	{
		FadeLights( s_dlights, MAX_DLIGHTS );
		FadeLights( s_elights, MAX_ELIGHTS );
	}
	FireEvents();
	EntityEffects();
	g_client->HUD_CreateEntities();
	g_client->HUD_TempEntUpdate( s_state.paused ? 0 : s_state.frametime, Now(), link ? link->Cvar( "sv_gravity" ) : 800, &s_freeTents, &s_activeTents,
		AddVisible, TempEntPlaySound );
	ShowModels();
	ShowLights();
}

void X_Draw( const GmDrawView &view ) { D_Draw( view ); }

struct mstudioevent_s { int frame, event, type; char options[64]; };				// studio.h

void X_StudioEvent( int event, const char *options, const GmShown &from )
{
	static cl_entity_t e;
	mstudioevent_s info = { 0, event, 0 };
	strncpy( info.options, options, sizeof( info.options ) - 1 );
	memset( &e, 0, sizeof( e ) );
	Copy3( from.origin, V( e.origin ) );
	Copy3( from.angles, V( e.angles ) );
	for ( int i = 0; i < 4; i++ )
		Copy3( from.attachment[i], V( e.attachment[i] ) );
	g_client->HUD_StudioEvent( &info, &e );
}

// 10072DF0 for the weapon in the hand. EV_MuzzleFlash of the client DLL (ev_common.cpp) asks for it.
void X_HandLight( const GmShown &hand )
{
	enum { MUZZLEFLASH = 2 };
	if ( !( s_viewmodel.curstate.effects & MUZZLEFLASH ) )
		return;
	s_viewmodel.curstate.effects &= ~MUZZLEFLASH;
	Light( AllocElight( 0 ), hand.attachment[0], 16, 255, 192, 64, 0.05f, 320 );
	ShowLights();
}

void X_Start( const GmEffectFunctions &functions, cl_enginefunc_t &engine, triangleapi_t &tri, efx_api_t &efx, event_api_t &event )
{
	g_client = &functions;
	s_efx = &efx;

	engine.GetEntityByIndex = EntityByIndex;
	engine.PM_TraceLine = TraceLine;
	engine.CL_LoadModel = LoadModel;
	engine.CL_CreateVisibleEntity = CreateVisibleEntity;
	engine.GetSpritePointer = SpritePointer;
	engine.pfnPrecacheEvent = PrecacheEvent;
	engine.pfnPlaybackEvent = PlaybackEvent;
	engine.pfnHookEvent = HookEvent;

	event.EV_PlaySound = PlaySoundAt;
	event.EV_StopSound = StopSoundOf;
	event.EV_FindModelIndex = ModelIndex;
	event.EV_IsLocal = IsLocal;
	event.EV_LocalPlayerDucking = LocalPlayerDucking;
	event.EV_LocalPlayerViewheight = LocalPlayerViewheight;
	event.EV_LocalPlayerBounds = LocalPlayerBounds;
	event.EV_IndexFromTrace = IndexFromTrace;
	event.EV_GetPhysent = GetPhysent;
	event.EV_SetUpPlayerPrediction = SetUpPlayerPrediction;
	event.EV_PushPMStates = PushPMStates;
	event.EV_PopPMStates = PopPMStates;
	event.EV_SetSolidPlayers = SetSolidPlayers;
	event.EV_SetTraceHull = SetTraceHull;
	event.EV_PlayerTrace = PlayerTrace;
	event.EV_WeaponAnimation = WeaponAnim;
	event.EV_PrecacheEvent = PrecacheEvent;
	event.EV_PlaybackEvent = PlaybackEvent;
	event.EV_TraceTexture = TraceTexture;
	event.EV_StopAllSounds = StopAllSounds;
	event.EV_KillEvents = KillEvents;

	efx.R_AllocParticle = AllocParticle;
	efx.R_BlobExplosion = BlobExplosion;
	efx.R_Blood = Blood;
	efx.R_BloodSprite = BloodSprite;
	efx.R_BloodStream = BloodStream;
	efx.R_BreakModel = BreakModel;
	efx.R_Bubbles = Bubbles;
	efx.R_BubbleTrail = BubbleTrail;
	efx.R_BulletImpactParticles = BulletImpactParticles;
	efx.R_EntityParticles = EntityParticles;
	efx.R_Explosion = Explosion;
	efx.R_FizzEffect = FizzEffect;
	efx.R_FireField = FireField;
	efx.R_FlickerParticles = FlickerParticles;
	efx.R_FunnelSprite = FunnelSprite;
	efx.R_Implosion = Implosion;
	efx.R_LargeFunnel = LargeFunnel;
	efx.R_LavaSplash = LavaSplash;
	efx.R_MultiGunshot = MultiGunshot;
	efx.R_MuzzleFlash = MuzzleFlash;
	efx.R_ParticleBox = ParticleBox;
	efx.R_ParticleBurst = ParticleBurst;
	efx.R_ParticleExplosion = ParticleExplosion;
	efx.R_ParticleExplosion2 = ParticleExplosion2;
	efx.R_ParticleLine = ParticleLine;
	efx.R_PlayerSprites = PlayerSprites;
	efx.R_Projectile = Projectile;
	efx.R_RicochetSound = RicochetSound;
	efx.R_RicochetSprite = RicochetSprite;
	efx.R_RocketFlare = RocketFlare;
	efx.R_RocketTrail = RocketTrail;
	efx.R_RunParticleEffect = RunParticleEffect;
	efx.R_ShowLine = ShowLine;
	efx.R_SparkEffect = SparkEffect;
	efx.R_SparkShower = SparkShower;
	efx.R_SparkStreaks = SparkStreaks;
	efx.R_Spray = Spray;
	efx.R_Sprite_Explode = SpriteExplode;
	efx.R_Sprite_Smoke = SpriteSmoke;
	efx.R_Sprite_Spray = SpriteSpray;
	efx.R_Sprite_Trail = SpriteTrail;
	efx.R_Sprite_WallPuff = SpriteWallPuff;
	efx.R_StreakSplash = StreakSplash;
	efx.R_TracerEffect = TracerEffect;
	efx.R_UserTracerParticle = UserTracer;
	efx.R_TracerParticles = TracerParticles;
	efx.R_TeleportSplash = TeleportSplash;
	efx.R_TempSphereModel = TempSphereModel;
	efx.R_TempModel = TempModel;
	efx.R_DefaultSprite = DefaultSprite;
	efx.R_TempSprite = TempSprite;
	efx.Draw_DecalIndex = DecalIndex;
	efx.Draw_DecalIndexFromName = DecalIndexFromName;
	efx.R_DecalShoot = DecalShoot;
	efx.R_AttachTentToPlayer = AttachTentToPlayer;
	efx.R_KillAttachedTents = KillAttachedTents;
	efx.CL_AllocDlight = AllocDlight;
	efx.CL_AllocElight = AllocElight;
	efx.CL_TempEntAlloc = TentAlloc;
	efx.CL_TempEntAllocNoModel = TentAllocNoModel;
	efx.CL_TempEntAllocHigh = TentAllocHigh;
	efx.CL_TentEntAllocCustom = TentAllocCustom;
	efx.R_GetPackedColor = GetPackedColor;
	efx.R_LookupColor = LookupColor;

	// 10067420, 100D2760
	RegisterCvar( "tracerred", "0.8", 0 );
	RegisterCvar( "tracergreen", "0.8", 0 );
	RegisterCvar( "tracerblue", "0.4", 0 );
	RegisterCvar( "traceralpha", "0.5", 0 );
	RegisterCvar( "tracerspeed", "6000", 0 );
	RegisterCvar( "tracerlength", "0.8", 0 );
	RegisterCvar( "traceroffset", "30", 0 );
	RegisterCvar( "egon_amplitude", "0", 0 );

	int size = 0;
	char *palette = g_host->LoadFile( "gfx/palette.lmp", &size );
	if ( palette && size >= 768 )
		memcpy( g_palette, palette, 768 );
	if ( palette )
		g_host->FreeFile( palette );
	LoadDecalNames();
	s_hooks.clear();
	D_Start( tri, efx );
	X_LevelStart();
}

void X_LevelStart()
{
	s_byIndex.clear();
	s_table.clear();
	s_existed.clear();
	g_visible.clear();
	memset( s_tents, 0, sizeof( s_tents ) );
	for ( int i = 0; i + 1 < MAX_TENTS; i++ )
		s_tents[i].next = &s_tents[i + 1];
	s_freeTents = s_tents;
	s_activeTents = NULL;
	memset( s_dlights, 0, sizeof( s_dlights ) );
	memset( s_elights, 0, sizeof( s_elights ) );
	for ( int i = 0; i < MAX_EVENTS; i++ )
		s_events[i].used = false;
	s_playerSolid = false;
	s_hull = 2;
	D_LevelStart();
}
