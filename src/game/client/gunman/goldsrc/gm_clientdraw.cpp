// The effects of the original engine that are drawn as they are: triangles, particles, tracers, beams and sprites.
// Addresses are places in the retail hw.dll, where the code does what is written here.
#include "gm_clienteffects.h"

unsigned char g_palette[256][3];

static GmDrawView s_view;
static bool s_built;									// the triangles of this frame are there already
static float s_frametime;

//-----------------------------------------------------------------------------
// The triangles of a frame
//-----------------------------------------------------------------------------
struct Batch { int texture, count; GmBlend blend; bool behind; };
static std::vector<GmVertex> s_vertices;
static std::vector<Batch> s_batches;

static unsigned char ToByte( float v ) { return (unsigned char)( v <= 0 ? 0 : v >= 1 ? 255 : v * 255 + 0.5f ); }

static void Triangle( int texture, GmBlend blend, bool behind, const GmVertex &a, const GmVertex &b, const GmVertex &c )
{
	if ( s_batches.empty() || s_batches.back().texture != texture || s_batches.back().blend != blend || s_batches.back().behind != behind )
	{
		const Batch batch = { texture, 0, blend, behind };
		s_batches.push_back( batch );
	}
	s_vertices.push_back( a );
	s_vertices.push_back( b );
	s_vertices.push_back( c );
	s_batches.back().count += 3;
}

//-----------------------------------------------------------------------------
// The triangle API (100E59BC)
//-----------------------------------------------------------------------------
static struct
{
	GmBlend blend;
	int texture, primitive;
	bool cull;
	float stored[4], color[4], u, v;
	std::vector<GmVertex> vertices;
} s_tri;

static void TriRenderMode( int mode )						// 3 and 4 change nothing
{
	if ( mode == 0 )
		s_tri.blend = GM_DRAW_SOLID;
	else if ( mode == 1 || mode == 2 )
		s_tri.blend = GM_DRAW_BLEND;
	else if ( mode == 5 )
		s_tri.blend = GM_DRAW_ADD;
}
static void TriBegin( int primitive ) { s_tri.primitive = primitive; s_tri.vertices.clear(); }

static void Emit( const GmVertex &a, const GmVertex &b, const GmVertex &c )
{
	if ( s_tri.cull )										// away goes what runs against the clock on the screen
	{
		float ab[3], ac[3], eye[3];
		Sub3( b.pos, a.pos, ab );
		Sub3( c.pos, a.pos, ac );
		Sub3( s_view.origin, a.pos, eye );
		const float normal[3] = { ab[1] * ac[2] - ab[2] * ac[1], ab[2] * ac[0] - ab[0] * ac[2], ab[0] * ac[1] - ab[1] * ac[0] };
		if ( Dot3( normal, eye ) > 0 )
			return;
	}
	Triangle( s_tri.texture, s_tri.blend, false, a, b, c );
}

static void TriEnd()
{
	const std::vector<GmVertex> &v = s_tri.vertices;
	const int count = (int)v.size();
	switch ( s_tri.primitive )
	{
	case TRI_TRIANGLES:
		for ( int i = 0; i + 2 < count; i += 3 )
			Emit( v[i], v[i + 1], v[i + 2] );
		break;
	case TRI_TRIANGLE_FAN:
	case TRI_POLYGON:
		for ( int i = 1; i + 1 < count; i++ )
			Emit( v[0], v[i], v[i + 1] );
		break;
	case TRI_QUADS:
		for ( int i = 0; i + 3 < count; i += 4 )
		{
			Emit( v[i], v[i + 1], v[i + 2] );
			Emit( v[i], v[i + 2], v[i + 3] );
		}
		break;
	case TRI_TRIANGLE_STRIP:
		for ( int i = 0; i + 2 < count; i++ )
			Emit( v[i + ( i & 1 )], v[i + 1 - ( i & 1 )], v[i + 2] );
		break;
	case TRI_QUAD_STRIP:
		for ( int i = 0; i + 3 < count; i += 2 )
		{
			Emit( v[i], v[i + 1], v[i + 3] );
			Emit( v[i], v[i + 3], v[i + 2] );
		}
		break;
	}
	s_tri.vertices.clear();
}

static void TriColor4f( float r, float g, float b, float a )
{
	Set3( s_tri.stored, r, g, b );
	s_tri.stored[3] = a;
	Set3( s_tri.color, r * a, g * a, b * a );
	s_tri.color[3] = 1;
}
static void TriColor4ub( unsigned char r, unsigned char g, unsigned char b, unsigned char a )
{
	Set3( s_tri.stored, r / 255.0f, g / 255.0f, b / 255.0f );
	s_tri.stored[3] = a / 255.0f;
	Copy3( s_tri.stored, s_tri.color );
	s_tri.color[3] = 1;
}
static void TriBrightness( float brightness )
{
	for ( int i = 0; i < 3; i++ )
		s_tri.color[i] = s_tri.stored[i] * s_tri.stored[3] * brightness;
	s_tri.color[3] = 1;
}
static void TriTexCoord( float u, float v ) { s_tri.u = u; s_tri.v = v; }
static void TriVertex( float x, float y, float z )
{
	GmVertex v = { { x, y, z }, s_tri.u, s_tri.v };
	for ( int i = 0; i < 4; i++ )
		v.color[i] = ToByte( s_tri.color[i] );
	s_tri.vertices.push_back( v );
}
static void TriVertexV( float *p ) { TriVertex( p[0], p[1], p[2] ); }
static void TriCullFace( TRICULLSTYLE style ) { s_tri.cull = style == TRI_FRONT; }
static int TriSpriteTexture( struct model_s *model, int frame )
{
	GmSpriteFrame *picture = Picture( model, frame );
	if ( !picture )
		return 0;
	s_tri.texture = picture->texture;
	return 1;
}

// 1006AAF0: where a point is on the screen, from -1 to 1
static bool ToScreen( const float *point, float *screen )
{
	float d[3];
	Sub3( point, s_view.origin, d );
	const float w = Dot3( d, s_view.forward );
	screen[0] = Dot3( d, s_view.right ) / s_view.tanx;
	screen[1] = Dot3( d, s_view.up ) / s_view.tany;
	if ( w )
	{
		screen[0] /= w;
		screen[1] /= w;
	}
	return w <= 0;
}
static int TriWorldToScreen( float *world, float *screen ) { return ToScreen( world, screen ); }

//-----------------------------------------------------------------------------
// Particles (10069540) and streaks (10069A11)
//-----------------------------------------------------------------------------
enum { MAX_PARTICLES = 2048, MAX_BEAMS = 128 };			// 10067447, 100673A0
static particle_t s_particles[MAX_PARTICLES], *s_freeParticles, *s_live, *s_streaks;
static int s_particleTexture;

static particle_t *Take( particle_t *&list )
{
	particle_t *p = s_freeParticles;
	if ( !p )
		return NULL;
	s_freeParticles = p->next;
	p->next = list;
	list = p;
	p->ramp = 0;
	p->packedColor = 0;
	p->deathfunc = NULL;
	p->callback = NULL;
	p->context = 0;
	return p;
}
particle_t *NewParticle() { return Take( s_live ); }
particle_t *NewStreak() { return Take( s_streaks ); }

static void DropDead( particle_t *&list )
{
	for ( particle_t **at = &list; *at; )
	{
		particle_t *p = *at;
		if ( p->die >= Now() )
		{
			at = &p->next;
			continue;
		}
		if ( p->deathfunc )
			p->deathfunc( p );
		p->deathfunc = NULL;
		*at = p->next;
		p->next = s_freeParticles;
		s_freeParticles = p;
	}
}

static void DrawParticle( const particle_t *p )
{
	float d[3];
	Sub3( p->org, s_view.origin, d );
	const float depth = Dot3( d, s_view.forward ), scale = depth < 20 ? 1 : 1 + depth * 0.004f;
	const unsigned char *c = g_palette[p->color & 255];
	GmVertex v[3];
	for ( int i = 0; i < 3; i++ )
	{
		v[i].u = i == 1 ? 1.0f : 0.0f;
		v[i].v = i == 2 ? 1.0f : 0.0f;
		memcpy( v[i].color, c, 3 );
		v[i].color[3] = 255;
	}
	Copy3( p->org, v[0].pos );
	Ma3( p->org, 1.5f * scale, s_view.up, v[1].pos );
	Ma3( p->org, 1.5f * scale, s_view.right, v[2].pos );
	Triangle( s_particleTexture, GM_DRAW_BLEND, false, v[0], v[1], v[2] );
}

static void MoveParticle( particle_t *p, float ft, float grav )
{
	static const int ramp1[] = { 111, 109, 107, 105, 103, 101, 99, 97 }, ramp2[] = { 111, 110, 109, 108, 107, 106, 104, 102 },
		ramp3[] = { 109, 107, 6, 5, 4, 3 }, sparks[] = { 254, 253, 252, 111, 110, 109, 108, 103, 96 };
	if ( p->type != pt_clientcustom )
		Ma3( p->org, ft, p->vel, p->org );
	switch ( p->type )
	{
	case pt_static:
		break;
	case pt_fire:
		p->ramp += ft * 5;
		if ( p->ramp >= 6 )
			p->die = -1;
		else
			p->color = ramp3[(int)p->ramp];
		p->vel[2] += grav;
		break;
	case pt_explode:
		p->ramp += ft * 10;
		if ( p->ramp >= 8 )
			p->die = -1;
		else
			p->color = ramp1[(int)p->ramp];
		for ( int i = 0; i < 3; i++ )
			p->vel[i] += p->vel[i] * ft * 4;
		p->vel[2] -= grav;
		break;
	case pt_explode2:
		p->ramp += ft * 15;
		if ( p->ramp >= 8 )
			p->die = -1;
		else
			p->color = ramp2[(int)p->ramp];
		for ( int i = 0; i < 3; i++ )
			p->vel[i] -= p->vel[i] * ft;
		p->vel[2] -= grav;
		break;
	case pt_blob:
	case pt_blob2:
		p->ramp += ft * 10;
		if ( p->ramp >= 9 )
			p->ramp = 0;
		p->color = sparks[(int)p->ramp];
		p->vel[0] -= p->vel[0] * 0.5f * ft;
		p->vel[1] -= p->vel[1] * 0.5f * ft;
		p->vel[2] -= grav * 5;
		p->type = RandomLong( 0, 3 ) ? pt_blob : pt_blob2;
		break;
	case pt_grav:
		p->vel[2] -= grav * 20;
		break;
	case pt_slowgrav:
		p->vel[2] = grav;
		break;
	case pt_vox_slowgrav:
		p->vel[2] -= grav * 4;
		break;
	case pt_vox_grav:
		p->vel[2] -= grav * 8;
		break;
	case pt_clientcustom:
		if ( p->callback )
			p->callback( p, ft );
		break;
	}
}

static float Gravity() { return Link() ? Link()->Cvar( "sv_gravity" ) : 800; }

static model_s *DotSprite()
{
	static int index;
	return FindModel( "sprites/dot.spr", &index );
}

static void DrawStreaks()
{
	// 100E54DC, the colours of r_efx.h; number 4 comes from settings (10067E00)
	static const unsigned char colors[12][3] = { { 255, 255, 255 }, { 255, 0, 0 }, { 0, 255, 0 }, { 0, 0, 255 }, { 0, 0, 0 }, { 255, 167, 17 },
		{ 255, 130, 90 }, { 55, 60, 144 }, { 255, 130, 90 }, { 255, 140, 90 }, { 200, 130, 90 }, { 255, 120, 70 } };
	static const float widths[] = { 1.5f, 0.5f, 1, 1, 1, 1, 1, 1, 1, 1, 1 };			// 100E5518
	if ( !s_streaks || !TriSpriteTexture( DotSprite(), 0 ) )
		return;
	const float strength = CvarFloat( "traceralpha" ) * 255;
	const unsigned char fromCvars[3] = { (unsigned char)( CvarFloat( "tracerred" ) * strength ), (unsigned char)( CvarFloat( "tracergreen" ) * strength ),
		(unsigned char)( CvarFloat( "tracerblue" ) * strength ) };
	TriRenderMode( 5 );
	TriCullFace( TRI_NONE );
	for ( particle_t *p = s_streaks; p; p = p->next )
	{
		const float left = p->die - (float)Now();
		const float length = left > 0.1f ? p->ramp * 0.1f : left * p->ramp;
		float start[3], end[3], a[2], b[2];
		Copy3( p->org, start );
		Ma3( start, length, p->vel, end );

		// Behind the eye: up to the plane before it
		float d[3];
		Sub3( start, s_view.origin, d );
		const float near0 = Dot3( d, s_view.forward ) - 1;
		Sub3( end, s_view.origin, d );
		const float near1 = Dot3( d, s_view.forward ) - 1;
		if ( near0 <= 0 && near1 <= 0 )
			continue;
		if ( near0 <= 0 || near1 <= 0 )
		{
			float cut[3];
			Sub3( end, start, d );
			Ma3( start, near0 / ( near0 - near1 ), d, cut );
			Copy3( cut, near0 <= 0 ? start : end );
		}
		ToScreen( start, a );
		ToScreen( end, b );
		if ( ( a[0] < -1 && b[0] < -1 ) || ( a[0] > 1 && b[0] > 1 ) || ( a[1] < -1 && b[1] < -1 ) || ( a[1] > 1 && b[1] > 1 ) )
			continue;
		float across[3] = { b[0] - a[0], b[1] - a[1], 0 }, normal[3];
		if ( !Normalize3( across ) )
			continue;
		const float width = widths[p->type <= pt_clientcustom ? p->type : 0] * 1.5f;
		for ( int i = 0; i < 3; i++ )
			normal[i] = s_view.right[i] * width * across[1] - s_view.up[i] * width * across[0];
		const unsigned char *c = p->color == 4 ? fromCvars : colors[p->color >= 0 && p->color < 12 ? p->color : 0];
		TriColor4ub( c[0], c[1], c[2], (unsigned char)p->packedColor );
		TriBegin( TRI_QUADS );
		for ( int i = 0; i < 4; i++ )
		{
			float corner[3];
			Ma3( i == 0 || i == 3 ? start : end, i < 2 ? 1.0f : -1.0f, normal, corner );
			TriBrightness( i == 1 || i == 2 ? 1.0f : 0.0f );
			TriTexCoord( i < 2 ? 0.0f : 1.0f, i == 1 || i == 2 ? 1.0f : 0.0f );
			TriVertexV( corner );
		}
		TriEnd();
	}
}

static void MoveStreak( particle_t *p, float ft, float gravity )
{
	Ma3( p->org, ft, p->vel, p->org );
	if ( p->type == pt_grav )
	{
		p->vel[0] *= 1 - ft * 0.9f;
		p->vel[1] *= 1 - ft * 0.9f;
		p->vel[2] -= ft * gravity;
		const float alpha = 510 * ( p->die - (float)Now() );
		p->packedColor = (short)( alpha > 255 ? 255 : alpha < 0 ? 0 : alpha );
	}
	else if ( p->type == pt_slowgrav )
		p->vel[2] = ft * gravity * 0.05f;
}

//-----------------------------------------------------------------------------
// Beams
//-----------------------------------------------------------------------------
static BEAM s_beams[MAX_BEAMS], *s_freeBeams, *s_activeBeams;
static float s_noise[129];								// 107940A0

static void MakeNoise( float *noise, int count )		// 1006AA20: halfway between, and a bit to the side
{
	const int half = count >> 1;
	if ( count < 2 )
		return;
	noise[half] = ( noise[0] + noise[count] ) * 0.5f + count * RandomFloat( -0.125f, 0.125f );
	if ( half > 1 )
	{
		MakeNoise( noise + half, half );
		MakeNoise( noise, half );
	}
}

static BEAM *NewBeam()									// 10069FD0
{
	BEAM *b = s_freeBeams;
	if ( !b )
		return NULL;
	s_freeBeams = b->next;
	memset( b, 0, sizeof( *b ) );
	b->next = s_activeBeams;
	s_activeBeams = b;
	b->die = (float)Now();
	return b;
}

static void SetSegments( BEAM *b )
{
	b->segments = (int)( Length3( b->delta ) * ( b->amplitude >= 0.5f ? 0.25f : 0.075f ) + 3 );
}

static void SetUpBeam( BEAM *b, const float *start, const float *end, int model, float life, float width, float amplitude, float brightness, float speed )	// 1006A050
{
	const model_s *sprite = Model( model );
	if ( !sprite )
		return;
	b->type = 0;
	b->modelIndex = model;
	b->frame = b->frameRate = 0;
	b->frameCount = sprite->frames;
	Copy3( start, b->source );
	Copy3( end, b->target );
	Sub3( end, start, b->delta );
	b->freq = speed * (float)Now();
	b->die = (float)Now() + life;
	b->width = width;
	b->amplitude = amplitude;
	b->brightness = brightness;
	b->speed = speed;
	SetSegments( b );
	b->pFollowModel = NULL;
	b->flags = 0;
	b->r = b->g = b->b = 1;
}

static void SetLook( BEAM *b, float r, float g, float bl, float framerate, int startFrame )		// 1006A150
{
	b->r = r;
	b->g = g;
	b->b = bl;
	b->frameRate = framerate;
	b->frame = (float)startFrame;
}

static bool BeamInSight( const float *start, const float *end )								// 1006C240
{
	float mins[3], maxs[3];
	if ( !Link() )
		return false;
	for ( int i = 0; i < 3; i++ )
	{
		mins[i] = min( start[i], end[i] );
		maxs[i] = max( start[i], end[i] );
		if ( mins[i] == maxs[i] )
			maxs[i] += 1;
	}
	return Link()->BoxInSight( s_view.origin, mins, maxs );
}

static BEAM *BeamLightning( float *start, float *end, int model, float life, float width, float amplitude, float brightness, float speed )
{
	BEAM *b = NewBeam();
	if ( b && model >= 0 )
		SetUpBeam( b, start, end, model, life, width, amplitude, brightness, speed );
	return model < 0 ? NULL : b;
}

static BEAM *BeamPoints( float *start, float *end, int model, float life, float width, float amplitude, float brightness, float speed, int startFrame,
	float framerate, float r, float g, float b )												// 1006A5D0
{
	if ( life != 0 && !BeamInSight( start, end ) )
		return NULL;
	BEAM *beam = BeamLightning( start, end, model, life, width, amplitude, brightness, speed );
	if ( !beam )
		return NULL;
	SetLook( beam, r, g, b, framerate, startFrame );
	if ( life == 0 )
		beam->flags |= FBEAM_FOREVER;
	return beam;
}

static BEAM *BeamCirclePoints( int type, float *start, float *end, int model, float life, float width, float amplitude, float brightness, float speed,
	int startFrame, float framerate, float r, float g, float b )
{
	BEAM *beam = BeamLightning( start, end, model, life, width, amplitude, brightness, speed );
	if ( !beam )
		return NULL;
	beam->type = type;
	if ( life == 0 )
		beam->flags |= FBEAM_FOREVER;
	SetLook( beam, r, g, b, framerate, startFrame );
	return beam;
}

static float s_zero[3];

static BEAM *BeamEntPoint( int entity, float *end, int model, float life, float width, float amplitude, float brightness, float speed, int startFrame,
	float framerate, float r, float g, float b )												// 1006A500
{
	BEAM *beam = BeamLightning( s_zero, end, model, life, width, amplitude, brightness, speed );
	if ( !beam )
		return NULL;
	beam->type = 0;
	beam->flags = FBEAM_STARTENTITY;
	if ( life == 0 )
		beam->flags |= FBEAM_FOREVER;
	beam->startEntity = entity;
	beam->endEntity = 0;
	SetLook( beam, r, g, b, framerate, startFrame );
	return beam;
}

static BEAM *BeamEnts( int start, int end, int model, float life, float width, float amplitude, float brightness, float speed, int startFrame,
	float framerate, float r, float g, float b )												// 1006A410
{
	BEAM *beam = BeamLightning( s_zero, s_zero, model, life, width, amplitude, brightness, speed );
	if ( !beam )
		return NULL;
	beam->type = 0;
	beam->flags = FBEAM_STARTENTITY | FBEAM_ENDENTITY;
	if ( life == 0 )
		beam->flags |= FBEAM_FOREVER;
	beam->startEntity = start;
	beam->endEntity = end;
	SetLook( beam, r, g, b, framerate, startFrame );
	return beam;
}

static BEAM *BeamRing( int start, int end, int model, float life, float width, float amplitude, float brightness, float speed, int startFrame,
	float framerate, float r, float g, float b )
{
	BEAM *beam = BeamEnts( start, end, model, life, width, amplitude, brightness, speed, startFrame, framerate, r, g, b );
	if ( beam )
		beam->type = TE_BEAMRING;
	return beam;
}

static BEAM *BeamFollow( int entity, int model, float life, float width, float r, float g, float b, float brightness )		// 1006A6F0
{
	BEAM *beam = BeamLightning( s_zero, s_zero, model, life, width, life, brightness, 1 );
	if ( !beam )
		return NULL;
	beam->type = TE_BEAMFOLLOW;
	beam->flags = FBEAM_STARTENTITY;
	beam->startEntity = entity;
	SetLook( beam, r, g, b, 1, 0 );
	return beam;
}

static void FreeTrail( BEAM *b )
{
	while ( b->particles )
	{
		particle_t *p = b->particles;
		b->particles = p->next;
		p->next = s_freeParticles;
		s_freeParticles = p;
	}
}

void RemoveBeamsOf( int entity )						// 1006A850: the entity is gone. A trail stays until it has faded.
{
	for ( BEAM *b = s_activeBeams; b; b = b->next )
	{
		if ( !( b->flags & FBEAM_STARTENTITY ) || ( b->startEntity & 0xfff ) != entity || b->startEntity < 0 )
			continue;
		b->flags &= ~( FBEAM_STARTENTITY | FBEAM_ENDENTITY | FBEAM_FOREVER );
		if ( b->type != TE_BEAMFOLLOW )
			b->die = (float)Now() - 0.1f;
	}
}

static void BeamKill( int entity )						// 1006A8F0
{
	for ( BEAM *b = s_activeBeams; b; b = b->next )
	{
		if ( ( b->flags & FBEAM_STARTENTITY ) && b->startEntity == entity )
		{
			b->flags &= ~( FBEAM_STARTENTITY | FBEAM_FOREVER );
			if ( b->type != TE_BEAMFOLLOW )
				b->die = (float)Now();
		}
		if ( ( b->flags & FBEAM_ENDENTITY ) && b->endEntity == entity )
		{
			b->flags &= ~( FBEAM_ENDENTITY | FBEAM_FOREVER );
			b->die = (float)Now();
		}
	}
}

// Across the way from the last point to this one, as they are on the screen
static void Across( const float *screen, const float *last, float *normal )
{
	float d[3] = { screen[0] - last[0], screen[1] - last[1], 0 };
	Normalize3( d );
	for ( int i = 0; i < 3; i++ )
		normal[i] = s_view.up[i] * d[0] - s_view.right[i] * d[1];
}

static void DrawSegments( const BEAM *b )				// 1006ABD0
{
	int segments = min( b->segments, 128 );
	if ( segments < 2 )
		return;
	const bool sine = ( b->flags & FBEAM_SINENOISE ) != 0;
	float length = max( Length3( b->delta ) * 0.01f, 0.5f ), scale = b->amplitude;
	const float div = 1.0f / ( segments - 1 ), vStep = length * div;
	float vLast = fmodf( b->freq * b->speed, 1 );
	if ( sine )
	{
		if ( segments < 16 )
			segments = 16;								// sic: div stays, so the beam goes on behind its end
		scale *= 100;
		length = segments * 0.1f;
	}
	else
		scale *= length;

	float last[2], screen[2], point[3], normal[3], one[3], two[3];
	ToScreen( b->source, last );
	Ma3( b->source, div, b->delta, point );
	ToScreen( point, screen );
	Across( screen, last, normal );
	Ma3( b->source, b->width, normal, one );
	Ma3( b->source, -b->width, normal, two );
	const int noiseStep = (int)( div * 128 * 65536 );
	int at = sine ? 0 : noiseStep;
	float brightness = b->flags & FBEAM_SHADEIN ? 0.0f : 1.0f;
	for ( int i = 1; i < segments; i++ )
	{
		const float fraction = i * div;
		TriBrightness( brightness );
		TriTexCoord( 0, vLast );
		TriVertexV( one );
		TriTexCoord( 1, vLast );
		TriVertexV( two );
		if ( b->flags & FBEAM_SHADEIN )
			brightness = fraction;
		else if ( b->flags & FBEAM_SHADEOUT )
			brightness = 1 - fraction;
		Ma3( b->source, fraction, b->delta, point );
		if ( scale != 0 )
		{
			const float factor = s_noise[min( at >> 16, 128 )] * scale;
			if ( sine )
			{
				const double angle = fraction * length * 3.14159265358979 + b->freq;
				Ma3( point, factor * (float)sin( angle ), s_view.up, point );
				Ma3( point, factor * (float)cos( angle ), s_view.right, point );
			}
			else
			{
				Ma3( point, factor, s_view.up, point );
				Ma3( point, factor * (float)cos( fraction * 3.14159265358979 * 3 + b->freq ), s_view.right, point );
			}
		}
		ToScreen( point, screen );
		Across( screen, last, normal );
		Ma3( point, b->width, normal, one );
		Ma3( point, -b->width, normal, two );
		vLast += vStep;
		TriBrightness( brightness );
		TriTexCoord( 1, vLast );
		TriVertexV( two );
		TriTexCoord( 0, vLast );
		TriVertexV( one );
		last[0] = screen[0];
		last[1] = screen[1];
		vLast = fmodf( vLast, 1 );
		at += noiseStep;
	}
}

static void DrawTorus( const BEAM *b )					// 1006B0F0
{
	const int segments = min( b->segments, 128 );
	if ( segments < 2 )
		return;
	const float length = max( Length3( b->delta ) * 0.01f, 0.5f ), div = 1.0f / ( segments - 1 ), vStep = length * div, scale = b->amplitude * length;
	const int noiseStep = (int)( div * 128 * 65536 );
	float vLast = fmodf( b->freq * b->speed, 1 ), last[2], screen[2], normal[3], point[3], corner[3];
	for ( int i = 0, at = 0; i <= segments; i++, at += noiseStep )
	{
		const float fraction = i * div, angle = fraction * 2 * 3.14159265f, radius = b->freq * b->delta[2];
		const float factor = s_noise[min( at >> 16, 128 )] * scale;
		Set3( point, sinf( angle ) * radius + b->source[0], cosf( angle ) * radius + b->source[1], b->source[2] );
		Ma3( point, factor, s_view.up, point );
		Ma3( point, factor * cosf( fraction * 3.14159265f * 3 + b->freq ), s_view.right, point );
		ToScreen( point, screen );
		if ( i )
		{
			Across( screen, last, normal );
			vLast += vStep;
			TriTexCoord( 1, vLast );
			Ma3( point, b->width, normal, corner );
			TriVertexV( corner );
			TriTexCoord( 0, vLast );
			Ma3( point, -b->width, normal, corner );
			TriVertexV( corner );
		}
		last[0] = screen[0];
		last[1] = screen[1];
		vLast = fmodf( vLast, 1 );
	}
}

static void DrawDisk( const BEAM *b, bool cylinder )	// 1006B3F0, 1006B5B0
{
	const int segments = min( b->segments, 128 );
	if ( segments < 2 )
		return;
	const float div = 1.0f / ( segments - 1 ), vStep = max( Length3( b->delta ) * 0.01f, 0.5f ) * div;
	float vLast = fmodf( b->freq * b->speed, 1 );
	for ( int i = 0; i < segments; i++ )
	{
		const float angle = i * div * 2 * 3.14159265f, s = sinf( angle ), c = cosf( angle );
		const float inner = b->freq * b->delta[2], outer = b->freq * ( b->delta[2] + b->width );
		TriBrightness( cylinder ? 0.0f : 1.0f );
		TriTexCoord( 1, vLast );
		if ( cylinder )
			TriVertex( s * inner + b->source[0], c * inner + b->source[1], b->source[2] + b->width );
		else
			TriVertexV( (float *)&b->source );
		TriBrightness( 1 );
		TriTexCoord( 0, vLast );
		if ( cylinder )
			TriVertex( s * outer + b->source[0], c * outer + b->source[1], b->source[2] - b->width );
		else
			TriVertex( s * inner + b->source[0], c * inner + b->source[1], b->source[2] );
		vLast = fmodf( vLast + vStep, 1 );
	}
}

static void DrawRing( const BEAM *b )					// 1006BBB0
{
	int segments = b->segments;
	if ( segments < 2 )
		return;
	segments = min( (int)( segments * 3.14159265358979 ), 1024 );
	const float length = max( Length3( b->delta ) * 0.0314159265f, 0.5f ), div = 1.0f / ( segments - 1 ), vStep = length * div / 8;
	const float scale = b->amplitude * length / 8;
	const int noiseStep = (int)( div * 128 * 65536 ) * 8;
	float vLast = fmodf( b->freq * b->speed, 1 ), x[3], y[3], center[3], mins[3], maxs[3];
	for ( int i = 0; i < 3; i++ )
	{
		x[i] = b->delta[i] * 0.5f;
		center[i] = b->source[i] + x[i];
	}
	const float radius = Length3( x );
	for ( int i = 0; i < 3; i++ )
	{
		mins[i] = center[i] - radius - b->width;
		maxs[i] = center[i] + radius + b->width;
	}
	if ( !Link() || !Link()->BoxInSight( s_view.origin, mins, maxs ) )
		return;
	Set3( y, x[1], -x[0], 0 );
	Normalize3( y );
	for ( int i = 0; i < 3; i++ )
		y[i] *= radius;
	float last[2], screen[2], normal[3], point[3], corner[3];
	int left = segments / 8;
	for ( int i = 0, at = 0; i <= segments; i++, at += noiseStep )
	{
		const float fraction = i * div, angle = fraction * 2 * 3.14159265f, factor = s_noise[( at >> 16 ) & 127] * scale;
		for ( int k = 0; k < 3; k++ )
			point[k] = x[k] * sinf( angle ) + y[k] * cosf( angle ) + center[k];
		Ma3( point, factor, s_view.up, point );
		Ma3( point, factor * cosf( fraction * 3.14159265f * 3 * 8 + b->freq ), s_view.right, point );
		ToScreen( point, screen );
		if ( i )
		{
			Across( screen, last, normal );
			vLast += vStep;
			TriTexCoord( 1, vLast );
			Ma3( point, b->width, normal, corner );
			TriVertexV( corner );
			TriTexCoord( 0, vLast );
			Ma3( point, -b->width, normal, corner );
			TriVertexV( corner );
		}
		last[0] = screen[0];
		last[1] = screen[1];
		vLast = fmodf( vLast, 1 );
		if ( !--left && b->amplitude != 0 )
		{
			left = segments / 8;
			MakeNoise( s_noise, 128 );
		}
	}
}

static void DrawTrail( BEAM *b )						// 1006B7A0
{
	DropDead( b->particles );
	float moved = 0;
	particle_t *fresh = NULL;
	if ( b->flags & FBEAM_STARTENTITY )
	{
		if ( b->particles )
		{
			float d[3];
			Sub3( b->particles->org, b->source, d );
			moved = Length3( d );
		}
		if ( !b->particles || moved >= 32 )
			fresh = Take( b->particles );
		if ( fresh )
		{
			Copy3( b->source, fresh->org );
			fresh->die = (float)Now() + b->amplitude;
			Set3( fresh->vel, 0, 0, 0 );
			b->die = fresh->die;
		}
	}
	particle_t *p = b->particles;
	if ( !p )
		return;
	float from[3], last[2], screen[2], normal[3], one[3], two[3];
	if ( !fresh && moved != 0 )
	{
		Copy3( b->source, from );
		ToScreen( from, last );
		ToScreen( p->org, screen );
	}
	else
	{
		if ( !p->next )
			return;
		Copy3( p->org, from );
		ToScreen( from, last );
		p = p->next;
		ToScreen( p->org, screen );
	}
	Across( screen, last, normal );
	Ma3( from, b->width, normal, one );
	Ma3( from, -b->width, normal, two );
	const float div = 1 / b->amplitude;
	float fraction = ( b->die - (float)Now() ) * div;
	for ( ; p; p = p->next )
	{
		TriBrightness( fraction );
		TriTexCoord( 0, 0 );
		TriVertexV( two );
		TriTexCoord( 1, 0 );
		TriVertexV( one );
		ToScreen( p->org, screen );
		Across( screen, last, normal );
		Ma3( p->org, b->width, normal, one );
		Ma3( p->org, -b->width, normal, two );
		fraction = p->next ? ( p->die - (float)Now() ) * div : 0;
		TriBrightness( fraction );
		TriTexCoord( 1, 1 );
		TriVertexV( one );
		TriTexCoord( 0, 1 );
		TriVertexV( two );
		last[0] = screen[0];
		last[1] = screen[1];
	}
}

static const float *BeamEnd( cl_entity_t *e, int index )		// 1006A3E0
{
	const int n = ( abs( index ) >> 12 ) & 15;
	return n >= 1 && n <= 4 ? (const float *)&e->attachment[n - 1] : (const float *)&e->origin;
}

static void DrawBeam( BEAM *b )							// 1006C300
{
	if ( b->modelIndex < 0 )
	{
		b->die = (float)Now();
		return;
	}
	model_s *model = Model( b->modelIndex );
	if ( !model )
		return;
	TriRenderMode( b->flags & FBEAM_SOLID ? 0 : 5 );
	b->freq += s_frametime;
	s_noise[0] = s_noise[128] = 0;
	if ( b->amplitude != 0 )
	{
		if ( b->flags & FBEAM_SINENOISE )
			for ( int i = 0; i < 128; i++ )
				s_noise[i] = sinf( i * 3.14159265f / 128 );
		else
			MakeNoise( s_noise, 128 );
	}
	if ( b->flags & ( FBEAM_STARTENTITY | FBEAM_ENDENTITY ) )
	{
		if ( b->flags & FBEAM_STARTENTITY )
		{
			cl_entity_t *e = Entity( b->startEntity );
			if ( !e )
				return;
			if ( e->model && ( !b->pFollowModel || b->pFollowModel == e->model ) )
			{
				Copy3( BeamEnd( e, b->startEntity ), b->source );
				b->flags |= FBEAM_STARTVISIBLE;
				if ( !b->pFollowModel )
					b->pFollowModel = e->model;
			}
			else if ( !( b->flags & FBEAM_FOREVER ) )
				b->flags &= ~FBEAM_STARTENTITY;
		}
		if ( b->flags & FBEAM_ENDENTITY )
		{
			cl_entity_t *e = Entity( b->endEntity );
			if ( !e )
				return;
			if ( !e->model )
			{
				if ( !( b->flags & FBEAM_FOREVER ) )
				{
					b->flags &= ~FBEAM_ENDENTITY;
					b->die = (float)Now();
				}
				return;
			}
			Copy3( BeamEnd( e, b->endEntity ), b->target );
			b->flags |= FBEAM_ENDVISIBLE;
		}
		if ( ( b->flags & FBEAM_STARTENTITY ) && !( b->flags & FBEAM_STARTVISIBLE ) )
			return;
		Sub3( b->target, b->source, b->delta );
		SetSegments( b );
	}
	if ( b->type == 0 && !BeamInSight( b->source, b->target ) )
		return;
	if ( !TriSpriteTexture( model, (int)( b->frameRate * Now() + b->frame ) % max( b->frameCount, 1 ) ) )
		return;

	const float strange = b->flags & FBEAM_SINENOISE ? CvarFloat( "egon_amplitude" ) : 0;		// 100D276C
	if ( strange > 0 )
	{
		float end[3], velocity[3];
		Ma3( b->target, strange * b->amplitude * sinf( b->freq * 10 ), s_view.up, end );
		Ma3( end, strange * b->amplitude * cosf( b->freq * 10 ), s_view.right, end );
		Sub3( b->source, end, velocity );
		const float length = Length3( velocity );
		particle_t *p = NewStreak();
		if ( p )
		{
			Copy3( end, p->org );
			if ( length )
				for ( int i = 0; i < 3; i++ )
					p->vel[i] = velocity[i] * 1000 / length;
			p->die = (float)Now() + length * 0.001f;
			p->ramp = CvarFloat( "tracerlength" );
			p->type = pt_static;
			p->packedColor = 255;
			p->color = 7;
		}
	}

	b->t = b->freq + ( b->die - (float)Now() );
	if ( b->t != 0 )
		b->t = 1 - b->freq / b->t;
	const float brightness = b->flags & FBEAM_FADEIN ? b->brightness * b->t : b->flags & FBEAM_FADEOUT ? b->brightness * ( 1 - b->t ) : b->brightness;
	TriColor4f( b->r, b->g, b->b, brightness );
	switch ( b->type )
	{
	case 0:					TriBegin( TRI_QUADS );		DrawSegments( b );		TriEnd(); break;
	case TE_BEAMTORUS:		TriBegin( TRI_QUAD_STRIP );	DrawTorus( b );			TriEnd(); break;
	case TE_BEAMDISK:		TriBegin( TRI_QUAD_STRIP );	DrawDisk( b, false );	TriEnd(); break;
	case TE_BEAMCYLINDER:	TriBegin( TRI_QUAD_STRIP );	DrawDisk( b, true );	TriEnd(); break;
	case TE_BEAMFOLLOW:		TriBegin( TRI_QUADS );		DrawTrail( b );			TriEnd(); break;
	case TE_BEAMRING:		TriBegin( TRI_QUAD_STRIP );	DrawRing( b );			TriEnd(); break;
	}
}

static int FxBlend( const cl_entity_t *e );

static void DrawEntityBeams()							// 1006A180: those that are entities, as CBeam and env_beam
{
	const GmLink *link = Link();
	for ( int i = 2; link && i < link->EntityCount(); i++ )
	{
		GmLinkEntity e;
		if ( !link->Entity( i, e ) || !e.beam || ( e.effects & EF_NODRAW ) || e.kind != 2 )
			continue;
		cl_entity_t look;
		memset( &look, 0, sizeof( look ) );
		look.index = look.curstate.number = i;
		look.curstate.renderfx = e.renderfx;
		look.curstate.rendermode = e.rendermode;
		look.curstate.renderamt = e.renderamt;
		Copy3( e.origin, look.origin );
		BEAM b;
		memset( &b, 0, sizeof( b ) );
		// delta.lst, custom_entity_state_t: the network makes a tenth of the width and of the speed
		SetUpBeam( &b, e.origin, e.angles, e.model, 0, e.scale * 0.1f, e.body * 0.01f, FxBlend( &look ) / 255.0f, e.animtime * 0.1f );
		if ( b.modelIndex != e.model )
			continue;
		SetLook( &b, e.color[0] / 255.0f, e.color[1] / 255.0f, e.color[2] / 255.0f, 0, (int)e.frame );
		const int type = e.rendermode & 15;
		if ( type == 1 )
		{
			b.flags = FBEAM_ENDENTITY;
			b.endEntity = e.skin;
		}
		else if ( type == 2 )
		{
			b.flags = FBEAM_STARTENTITY | FBEAM_ENDENTITY;
			b.startEntity = e.sequence;
			b.endEntity = e.skin;
		}
		b.flags |= e.rendermode & ( FBEAM_SINENOISE | FBEAM_SOLID | FBEAM_SHADEIN | FBEAM_SHADEOUT );
		DrawBeam( &b );
	}
}

static void DrawBeams()									// 1006C8B0
{
	TriCullFace( TRI_NONE );
	for ( BEAM **at = &s_activeBeams; *at; )
	{
		BEAM *b = *at;
		if ( ( b->flags & FBEAM_FOREVER ) || b->die >= Now() )
		{
			DrawBeam( b );
			at = &b->next;
			continue;
		}
		*at = b->next;
		FreeTrail( b );
		b->next = s_freeBeams;
		s_freeBeams = b;
	}
	DrawEntityBeams();
	TriCullFace( TRI_FRONT );
	TriRenderMode( 0 );
}

//-----------------------------------------------------------------------------
// Sprites and models
//-----------------------------------------------------------------------------
static int FxBlend( const cl_entity_t *e )				// 1001A480
{
	const double t = Now(), offset = e->curstate.number * 363.0;
	int blend = e->curstate.renderamt;
	switch ( e->curstate.renderfx )
	{
	case 1: blend += (int)( 0x10 * sin( t * 2 + offset ) ); break;
	case 2: blend += (int)( 0x10 * sin( t * 8 + offset ) ); break;
	case 3: blend += (int)( 0x40 * sin( t * 2 + offset ) ); break;
	case 4: blend += (int)( 0x40 * sin( t * 8 + offset ) ); break;
	case 9: blend = 20 * sin( t * 4 + offset ) < 0 ? 0 : blend; break;
	case 10: blend = 20 * sin( t * 16 + offset ) < 0 ? 0 : blend; break;
	case 11: blend = 20 * sin( t * 36 + offset ) < 0 ? 0 : blend; break;
	case 12: blend = 20 * ( sin( t * 2 ) + sin( t * 17 + offset ) ) < 0 ? 0 : blend; break;
	case 13: blend = 20 * ( sin( t * 16 ) + sin( t * 23 + offset ) ) < 0 ? 0 : blend; break;
	case 15:
	case 16:
	{
		float d[3];
		Sub3( (const float *)&e->origin, s_view.origin, d );
		const float distance = e->curstate.renderfx == 15 ? 1 : Dot3( d, s_view.forward );
		if ( distance <= 0 )
			return 0;
		blend = distance <= 100 ? 180 : (int)( ( 1 - ( distance - 100 ) * ( 1.0f / 400 ) ) * 180 );
		blend += RandomLong( -32, 31 );
		break;
	}
	}
	return blend < 0 ? 0 : blend > 255 ? 255 : blend;
}

static bool SpriteAxes( int type, const float *origin, const float *angles, float *right, float *up )		// 1001A9A0
{
	if ( type == 2 && angles[2] != 0 )
		type = 4;
	float toward[3];
	switch ( type )
	{
	case 0:												// upright, along the view
	case 1:												// upright, facing the eye
		if ( type == 0 )
			Copy3( s_view.forward, toward );
		else
		{
			Sub3( origin, s_view.origin, toward );
			Normalize3( toward );
		}
		if ( toward[2] > 0.999848f || toward[2] < -0.999848f )
			return false;
		Set3( up, 0, 0, 1 );
		Set3( right, toward[1], -toward[0], 0 );
		Normalize3( right );
		return true;
	case 2:
		Copy3( s_view.right, right );
		Copy3( s_view.up, up );
		return true;
	case 3:
		Angles( angles, toward, right, up );
		return true;
	case 4:
	{
		const float angle = angles[2] * 3.14159265f / 180, s = sinf( angle ), c = cosf( angle );
		for ( int i = 0; i < 3; i++ )
		{
			right[i] = s_view.right[i] * c + s_view.up[i] * s;
			up[i] = s_view.up[i] * c - s_view.right[i] * s;
		}
		return true;
	}
	}
	return false;
}

static void DrawSprite( const cl_entity_t *e )			// 1002D780
{
	GmSpriteFrame *picture = Picture( e->model, (int)e->curstate.frame );
	const int mode = e->curstate.rendermode;
	const float *origin = (const float *)&e->origin;
	float right[3], up[3], blend = mode ? FxBlend( e ) / 255.0f : 1, scale = e->curstate.scale > 0 ? e->curstate.scale : 1;
	if ( !picture )
		return;
	if ( mode == 3 )									// 100749E0
	{
		float d[3];
		GmLinkTrace t;
		Sub3( origin, s_view.origin, d );
		const float distance = Length3( d );
		ParticleTrace( s_view.origin, origin, 2, GM_TRACE_NO_GLASS | GM_TRACE_NO_STUDIO, t );
		if ( ( 1 - t.fraction ) * distance > 8 )
			return;
		if ( e->curstate.renderfx == 14 )
			blend *= e->curstate.renderamt / 255.0f;
		else
		{
			const float strength = 19000 / max( distance * distance, 1.0f );
			blend *= strength < 0.05f ? 0.05f : strength > 1 ? 1 : strength;
			scale = distance * 0.005f;
		}
	}
	if ( blend <= ( mode == 0 || mode == 3 || mode == 5 ? 0 : 0.25f ) || !SpriteAxes( e->model->type, origin, (const float *)&e->angles, right, up ) )
		return;
	const bool adds = mode == 3 || mode == 5;
	const color24 &c = e->curstate.rendercolor;
	const bool white = !c.r && !c.g && !c.b;			// 1001AC40
	const int factor = adds ? (int)( blend * 255 ) : 256;
	GmVertex v[4];
	for ( int i = 0; i < 4; i++ )
	{
		const bool top = i == 1 || i == 2, far_ = i > 1;
		Ma3( origin, ( top ? picture->up : picture->down ) * scale, up, v[i].pos );
		Ma3( v[i].pos, ( far_ ? picture->right : picture->left ) * scale, right, v[i].pos );
		v[i].u = far_ ? 1.0f : 0.0f;
		v[i].v = top ? 0.0f : 1.0f;
		v[i].color[0] = (unsigned char)( ( white ? 255 : c.r ) * factor >> 8 );
		v[i].color[1] = (unsigned char)( ( white ? 255 : c.g ) * factor >> 8 );
		v[i].color[2] = (unsigned char)( ( white ? 255 : c.b ) * factor >> 8 );
		v[i].color[3] = adds ? 255 : ToByte( blend );
	}
	const GmBlend look = adds ? GM_DRAW_ADD : mode == 0 ? GM_DRAW_SOLID : GM_DRAW_HOLES;
	Triangle( picture->texture, look, mode == 3, v[0], v[1], v[2] );
	Triangle( picture->texture, look, mode == 3, v[0], v[2], v[3] );
}

static void DrawSprites()
{
	std::vector<std::pair<float, const cl_entity_t *> > list;
	for ( size_t i = 0; i < g_visible.size(); i++ )
	{
		const cl_entity_t *e = g_visible[i];
		if ( !e->model || e->model->kind != 2 )
			continue;
		float d[3];
		Sub3( (const float *)&e->origin, s_view.origin, d );
		list.push_back( std::make_pair( e->curstate.rendermode ? Dot3( d, d ) : 1e30f, e ) );		// first what covers the rest
	}
	for ( size_t i = 1; i < list.size(); i++ )			// 10074EC0: from far to near
		for ( size_t k = i; k > 0 && list[k - 1].first < list[k].first; k-- )
			std::swap( list[k - 1], list[k] );
	for ( size_t i = 0; i < list.size(); i++ )
		DrawSprite( list[i].second );
}

//-----------------------------------------------------------------------------
// The frame
//-----------------------------------------------------------------------------
static void MakeParticleTexture()						// 1002F900
{
	static const char dots[8][9] = { "01100000", "11110000", "11110000", "01100000", "00000000", "00000000", "00000000", "00000000" };
	unsigned char rgba[8 * 8 * 4];
	for ( int y = 0; y < 8; y++ )
		for ( int x = 0; x < 8; x++ )
		{
			unsigned char *p = rgba + ( y * 8 + x ) * 4;
			p[0] = p[1] = p[2] = 255;
			p[3] = dots[x][y] == '1' ? 255 : 0;
		}
	s_particleTexture = g_host->MakeTexture( rgba, 8, 8, true );
}

void D_Start( triangleapi_t &tri, efx_api_t &efx )
{
	tri.RenderMode = TriRenderMode;
	tri.Begin = TriBegin;
	tri.End = TriEnd;
	tri.Color4f = TriColor4f;
	tri.Color4ub = TriColor4ub;
	tri.TexCoord2f = TriTexCoord;
	tri.Vertex3fv = TriVertexV;
	tri.Vertex3f = TriVertex;
	tri.Brightness = TriBrightness;
	tri.CullFace = TriCullFace;
	tri.SpriteTexture = TriSpriteTexture;
	tri.WorldToScreen = TriWorldToScreen;
	efx.R_BeamCirclePoints = BeamCirclePoints;
	efx.R_BeamEntPoint = BeamEntPoint;
	efx.R_BeamEnts = BeamEnts;
	efx.R_BeamFollow = BeamFollow;
	efx.R_BeamKill = BeamKill;
	efx.R_BeamLightning = BeamLightning;
	efx.R_BeamPoints = BeamPoints;
	efx.R_BeamRing = BeamRing;
	static bool made;
	if ( !made )
		MakeParticleTexture();
	made = true;
	D_LevelStart();
}

void D_LevelStart()
{
	memset( s_particles, 0, sizeof( s_particles ) );
	for ( int i = 0; i + 1 < MAX_PARTICLES; i++ )
		s_particles[i].next = &s_particles[i + 1];
	s_freeParticles = s_particles;
	s_live = s_streaks = NULL;
	memset( s_beams, 0, sizeof( s_beams ) );
	for ( int i = 0; i + 1 < MAX_BEAMS; i++ )
		s_beams[i].next = &s_beams[i + 1];
	s_freeBeams = s_beams;
	s_activeBeams = NULL;
	s_frametime = 0;
	s_built = true;
	s_vertices.clear();
	s_batches.clear();
	s_tri.texture = 0;
	s_tri.blend = GM_DRAW_SOLID;
	s_tri.cull = true;
}

// The original draws and moves in one go. Source can ask for the picture more than once, or not at all, so the moving of the
// last frame is done at the start of the next.
void D_Frame()
{
	const float gravity = Gravity();
	for ( particle_t *p = s_live; p; p = p->next )
		MoveParticle( p, s_frametime, s_frametime * gravity * 0.05f );
	for ( particle_t *p = s_streaks; p; p = p->next )
		MoveStreak( p, s_frametime, gravity );
	DropDead( s_live );
	DropDead( s_streaks );
	s_frametime = s_state.paused ? 0 : s_state.frametime;
	s_built = false;
}

void D_Draw( const GmDrawView &view )
{
	if ( !s_built )
	{
		s_built = true;
		s_view = view;
		s_vertices.clear();
		s_batches.clear();
		DrawSprites();
		s_tri.cull = true;
		g_client->HUD_DrawTransparentTriangles();
		TriRenderMode( 0 );
		for ( const particle_t *p = s_live; p; p = p->next )
			if ( p->type != pt_blob )								// 10069585: these are only seen when they are of the other kind
				DrawParticle( p );
		DrawStreaks();
		DrawBeams();
	}
	const GmVertex *v = s_vertices.empty() ? NULL : &s_vertices[0];
	for ( size_t i = 0; i < s_batches.size(); i++ )
	{
		const Batch &b = s_batches[i];
		g_host->DrawWorld( b.texture, b.blend, b.behind, v, b.count );
		v += b.count;
	}
}
