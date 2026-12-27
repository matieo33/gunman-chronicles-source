// What the player's weapons and explosions show: ev_hldm.cpp, tri.cpp and view.cpp of the original with Source's beams, sprites and marks.
#include "cbase.h"
#include "basehlcombatweapon_shared.h"
#include "c_basehlcombatweapon.h"
#include "c_baseplayer.h"
#include "c_te_effect_dispatch.h"
#include "c_te_legacytempents.h"
#include "dlight.h"
#include "particles_simple.h"
#include "fx_trail.h"
#include "fx_sparks.h"
#include "iefx.h"
#include "itempents.h"
#include "iviewrender_beams.h"
#include "tempent.h"
#include "view.h"
#include "view_scene.h"
#include "Sprite.h"
#include "c_sprite.h"
#include "enginesprite.h"
#include "model_types.h"
#include "engine/ivmodelinfo.h"
#include "KeyValues.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialvar.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/imesh.h"
#include "gunman/native/gn_native.h"
#include "gn_client.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

IMaterial *GN_Material( const char *texture, bool additive, bool hud )
{
	KeyValues *values = new KeyValues( "UnlitGeneric" );
	values->SetString( "$basetexture", VarArgs( "sprites/%s", texture ) );
	static const char *const on[] = { "$gammacolorread", "$linearwrite", "$vertexcolor", "$vertexalpha", "$translucent", "$nocull", "$nofog" };
	for ( int i = 0; i < ARRAYSIZE( on ); i++ )
		values->SetInt( on[i], 1 );
	if ( additive )
		values->SetInt( "$additive", 1 );
	else												// the transparent colour of the original
	{
		values->SetInt( "$vertexalpha", 0 );
		values->SetInt( "$translucent", 0 );
		values->SetInt( "$alphatest", 1 );
		values->SetFloat( "$alphatestreference", 0.5f );		// its lines are one pixel wide
	}
	values->SetInt( "$ignorez", hud );
	IMaterial *material = materials->CreateMaterial( VarArgs( "__gn_%s_%d%d", texture, additive, hud ), values );
	material->IncrementReferenceCount();
	return material;
}

//-----------------------------------------------------------------------------
// Rings and flames on the wall: EFFECT_SHOCK (DrawShocks) and EFFECT_FLAME (DrawFlameFan) of tri.cpp
//-----------------------------------------------------------------------------
struct GnFlat
{
	int kind;
	Vector origin, normal;
	float start, end, speed, fade, light;					// the size at the end; speed and fading 30 times a second
};
static CUtlVector<GnFlat> s_flats;

enum { FLAME, RING, SPHERE, CYLINDER, FIRE, BULLET_FLAME };

static GnFlat &AddFlat( int kind, const Vector &origin, const Vector &normal, float end, float speed, float fade, float light = 255 )
{
	GnFlat &flat = s_flats[s_flats.AddToTail()];
	flat.kind = kind;
	flat.light = light;
	flat.origin = origin;
	flat.normal = normal;
	flat.start = gpGlobals->curtime;
	flat.end = end;
	flat.speed = speed;
	flat.fade = fade;
	return flat;
}

static void DrawRing( const GnFlat &flat, float scale, unsigned char light )
{
	static IMaterial *const material = GN_Material( "gaussshock", true, false );
	QAngle angles;
	Vector right, up;
	VectorAngles( flat.normal, angles );
	AngleVectors( angles, NULL, &right, &up );
	const Vector middle = flat.origin + flat.normal * 5;
	CMatRenderContextPtr context( materials );
	context->Bind( material );
	IMesh *mesh = context->GetDynamicMesh();
	CMeshBuilder builder;
	builder.Begin( mesh, MATERIAL_QUADS, 1 );
	static const float corners[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
	for ( int i = 0; i < 4; i++ )
	{
		builder.Position3fv( ( middle + right * ( ( corners[i][0] - 0.5f ) * scale ) + up * ( ( 0.5f - corners[i][1] ) * scale ) ).Base() );
		builder.TexCoord2f( 0, corners[i][0], corners[i][1] );
		builder.Color4ub( light, light, light, 255 );
		builder.AdvanceVertex();
	}
	builder.End();
	mesh->Draw();
}

static void DrawFlame( const GnFlat &flat, float scale, unsigned char light )
{
	static IMaterial *const materials_[] = { GN_Material( "gaussimpact", true, false ), GN_Material( "flambeam", true, false ) };
	IMaterial *const material = materials_[flat.kind == BULLET_FLAME];
	enum { SEGMENTS = 16 };
	const Vector origin = flat.origin + flat.normal * scale;
	QAngle angles;
	VectorAngles( flat.normal, angles );
	CMatRenderContextPtr context( materials );
	context->Bind( material );
	IMesh *mesh = context->GetDynamicMesh();
	CMeshBuilder builder;
	builder.Begin( mesh, MATERIAL_TRIANGLES, SEGMENTS );
	Vector rim[SEGMENTS + 1], forward, up;
	for ( int i = 0; i <= SEGMENTS; i++ )
	{
		angles.z = 360.0f * i / SEGMENTS;
		AngleVectors( angles, &forward, NULL, &up );
		rim[i] = origin + up * scale;
	}
	const Vector tip = origin - forward * scale;
	for ( int i = 0; i < SEGMENTS; i++ )
	{
		const Vector *points[] = { &tip, &rim[i], &rim[i + 1] };
		static const float where[3][2] = { { 0, 0.5f }, { 1, 0 }, { 1, 1 } };
		for ( int j = 0; j < 3; j++ )
		{
			builder.Position3fv( points[j]->Base() );
			builder.TexCoord2f( 0, where[j][0], where[j][1] );
			builder.Color4ub( light, light, light, 255 );
			builder.AdvanceVertex();
		}
	}
	builder.End();
	mesh->Draw();
}

// EFFECT_SPHERE: DrawSphere and InitSphere
static void DrawSphere( const GnFlat &flat, float scale, unsigned char light )
{
	enum { SLICES = 20, STACKS = 10 };
	static IMaterial *material;
	if ( !material )
	{
		material = GN_Material( "fthrower", true, false );
		bool found;
		IMaterialVar *frame = material->FindVar( "$frame", &found, false );
		if ( found )
			frame->SetIntValue( 4 );
	}
	CMatRenderContextPtr context( materials );
	context->Bind( material );
	IMesh *mesh = context->GetDynamicMesh();
	CMeshBuilder builder;
	builder.Begin( mesh, MATERIAL_QUADS, SLICES * ( STACKS + 1 ) );
	for ( int i = 0; i <= STACKS; i++ )						// the caps are quads with two corners in one place
		for ( int j = 0; j < SLICES; j++ )
			for ( int k = 0; k < 4; k++ )
			{
				const float down = ( i + ( k == 2 || k == 3 ) ) * M_PI / ( STACKS + 1 ), round = ( j + ( k == 1 || k == 2 ) ) * M_PI * 2 / SLICES;
				const Vector point( sinf( round ) * sinf( down ), cosf( down ), cosf( round ) * sinf( down ) );
				builder.Position3fv( ( flat.origin + point * scale ).Base() );
				builder.TexCoord2f( 0, 1 - ( point.x + 1 ) * 0.5f, 1 - ( point.z + 1 ) * 0.5f );
				builder.Color4ub( light, light, light, 255 );
				builder.AdvanceVertex();
			}
	builder.End();
	mesh->Draw();
}

// TE_BEAMCYLINDER: DrawDisk (hw.dll 1006B5B0), see gm_clientdraw.cpp. 200 units a second, light at its lower edge only.
static void DrawCylinder( const GnFlat &flat )
{
	enum { SEGMENTS = 18 };									// 200 * 0.075 + 3
	static const float WIDTH = 16, GROWTH = 200, STEP = 2.0f / ( SEGMENTS - 1 );
	static IMaterial *const material = GN_Material( "clustershock", true, false );
	const float passed = gpGlobals->curtime - flat.start;
	CMatRenderContextPtr context( materials );
	context->Bind( material );
	IMesh *mesh = context->GetDynamicMesh();
	CMeshBuilder builder;
	builder.Begin( mesh, MATERIAL_TRIANGLE_STRIP, SEGMENTS * 2 - 2 );
	for ( int i = 0; i < SEGMENTS; i++ )
	{
		const float angle = i * 2 * M_PI / ( SEGMENTS - 1 );
		const Vector way( sinf( angle ), cosf( angle ), 0 );
		for ( int low = 0; low < 2; low++ )
		{
			const Vector point = flat.origin + way * ( passed * ( GROWTH + low * WIDTH ) ) + Vector( 0, 0, low ? -WIDTH : WIDTH );
			builder.Position3fv( point.Base() );
			builder.TexCoord2f( 0, low ? 0 : 1, fmodf( i * STEP, 1 ) );
			const unsigned char light = low ? 255 : 0;
			builder.Color4ub( light, light, light, 255 );
			builder.AdvanceVertex();
		}
	}
	builder.End();
	mesh->Draw();
}

//-----------------------------------------------------------------------------
// TE_BEAMFOLLOW: BeamFollow (hw.dll 1006A6F0) and DrawTrail (1006B7A0), see gm_clientdraw.cpp. Source's own is drawn in another way.
//-----------------------------------------------------------------------------
struct GnTrailLook
{
	const char *sprite;
	float life, width, red, green, blue, light;
};
static const GnTrailLook s_looks[] =						// GnTrail: dmlrocket.cpp, demoman's rocket, clusters
{
	{ "firebeam", 2, 5, 224, 224, 100, 1 },
	{ "firebeam", 0.8f, 5, 224, 224, 255, 1 },
	{ "white2", 0.9f, 1, 255, 255, 255, 150 / 255.0f },
	{ "smoke", 2, 5, 224, 224, 255, 1 },
};
struct GnTrailPoint
{
	Vector at;
	float die;
};
struct GnTrailLine
{
	const GnTrailLook *look;
	EHANDLE entity;
	int index;												// it may come a moment after its trail
	float born;
	CUtlVector<GnTrailPoint> points;						// the newest is the last
};
static CUtlVector<GnTrailLine *> s_trails;

static void AddTrail( int index, int kind )
{
	if ( kind < 0 || kind >= ARRAYSIZE( s_looks ) )
		return;
	GnTrailLine *trail = new GnTrailLine;
	trail->look = &s_looks[kind];
	trail->index = index;
	trail->born = gpGlobals->curtime;
	s_trails.AddToTail( trail );
}

static Vector Across( const Vector &to, const Vector &from )	// the way from one point to the other as it is on the screen, turned by 90 degrees
{
	Vector a, b;
	ScreenTransform( to, a );
	ScreenTransform( from, b );
	Vector2D way( a.x - b.x, a.y - b.y );
	way.NormalizeInPlace();
	return CurrentViewUp() * way.x - CurrentViewRight() * way.y;
}

static bool DrawTrail( GnTrailLine &trail )					// false: it has faded
{
	const float now = gpGlobals->curtime;
	const GnTrailLook &look = *trail.look;
	CUtlVector<GnTrailPoint> &points = trail.points;
	while ( points.Count() && ( points[0].die < now || points[0].die > now + look.life ) )	// or of another game
		points.Remove( 0 );
	if ( trail.index && !trail.entity )
		trail.entity = ClientEntityList().GetEnt( trail.index );
	C_BaseEntity *entity = trail.entity;
	const bool there = entity && !entity->IsDormant() && !entity->IsEffectActive( EF_NODRAW );
	if ( there )
		trail.index = 0;
	else if ( !trail.index || now - trail.born > 0.5f )
	{
		trail.index = 0;
		trail.entity = NULL;
		if ( !points.Count() )
			return false;
	}
	bool fresh = false;
	const Vector source = there ? entity->GetRenderOrigin() : vec3_origin;
	const float moved = there && points.Count() ? ( points.Tail().at - source ).Length() : 0;
	if ( there && ( !points.Count() || moved >= 32 ) )
	{
		fresh = true;
		GnTrailPoint &point = points[points.AddToTail()];
		point.at = source;
		point.die = now + look.life;
	}
	int next = points.Count() - 1;
	Vector from;
	if ( !fresh && moved != 0 )
		from = source;
	else if ( next < 1 )
		return true;
	else
		from = points[next--].at;

	CMatRenderContextPtr context( materials );
	static IMaterial *material[ARRAYSIZE( s_looks )];
	const int kind = &look - s_looks;
	if ( !material[kind] )
		material[kind] = GN_Material( look.sprite, true, false );
	context->Bind( material[kind] );
	IMesh *mesh = context->GetDynamicMesh();
	CMeshBuilder builder;
	builder.Begin( mesh, MATERIAL_QUADS, next + 1 );
	Vector side = Across( points[next].at, from ) * look.width;
	float light = ( points.Tail().die - now ) / look.life;
	for ( ; next >= 0; next-- )
	{
		const Vector to = points[next].at, toSide = Across( to, from ) * look.width;
		const float toLight = next ? ( points[next].die - now ) / look.life : 0;
		const Vector corners[4] = { from - side, from + side, to + toSide, to - toSide };
		static const float where[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
		for ( int i = 0; i < 4; i++ )
		{
			const float shine = clamp( i < 2 ? light : toLight, 0.0f, 1.0f ) * look.light;
			builder.Position3fv( corners[i].Base() );
			builder.TexCoord2f( 0, where[i][0], where[i][1] );
			builder.Color4ub( look.red * shine, look.green * shine, look.blue * shine, 255 );
			builder.AdvanceVertex();
		}
		from = to;
		side = toSide;
		light = toLight;
	}
	builder.End();
	mesh->Draw();
	return true;
}

extern void DrawSpriteModel( IClientEntity *entity, CEngineSprite *sprite, const Vector &origin, float scale, float frame, int mode, int r, int g, int b, int a,
	const Vector &forward, const Vector &right, const Vector &up, float hdr );		// c_sprite.cpp

// The rocket's fireball: what CTempEnts::DefaultSprite and Sprite_Explode make, but drawn after its smoke, which is behind it. Source
// would draw the smoke over it.
static bool DrawFire( const GnFlat &flat )
{
	const model_t *model = modelinfo->GetModel( modelinfo->GetModelIndex( "sprites/part1.vmt" ) );
	if ( !model || modelinfo->GetModelType( model ) != mod_sprite )
		return false;
	CEngineSprite *sprite = (CEngineSprite *)modelinfo->GetModelExtraData( model );
	const float passed = gpGlobals->curtime - flat.start;
	const int frame = passed * flat.speed;
	if ( !sprite || passed < 0 || frame >= sprite->GetNumFrames() )
		return false;
	const Vector at = flat.origin + Vector( 0, 0, 10 + 8 * passed );
	Vector forward( 0, 0, 0 ), right( 0, 0, 0 ), up( 0, 0, 0 );
	C_SpriteRenderer::GetSpriteAxes( (C_SpriteRenderer::SPRITETYPE)sprite->GetOrientation(), at, vec3_angle, forward, right, up );
	render->SetBlend( 1 );
	DrawSpriteModel( NULL, sprite, at, flat.end, frame, kRenderTransAdd, 255, 255, 255, 180, forward, right, up, 1 );
	return true;
}

// From GM_DrawEffects, after everything else in the world
void GN_DrawEffects()
{
	static ConVarRef blend( "r_lightinterp" );				// Source lets the light on a model follow slowly, from black when it appears;
	if ( GN_Native() && blend.GetFloat() )					// the original takes it anew in each frame (R_StudioDynamicLight)
		blend.SetValue( 0 );
	for ( int i = s_trails.Count() - 1; i >= 0; i-- )
		if ( !DrawTrail( *s_trails[i] ) )
		{
			delete s_trails[i];
			s_trails.Remove( i );
		}
	for ( int i = s_flats.Count() - 1; i >= 0; i-- )
	{
		const GnFlat &flat = s_flats[i];
		if ( flat.kind == FIRE )
		{
			if ( !DrawFire( flat ) )
				s_flats.Remove( i );
			continue;
		}
		const float steps = ( gpGlobals->curtime - flat.start ) * 30, scale = 1 + flat.speed * steps;
		if ( scale > flat.end || steps < 0 )
		{
			s_flats.Remove( i );
			continue;
		}
		const unsigned char light = clamp( flat.light - flat.fade * steps, 1.0f, 255.0f );
		if ( flat.kind == CYLINDER )
			DrawCylinder( flat );
		else if ( flat.kind == SPHERE )
			DrawSphere( flat, scale, light );
		else if ( flat.kind == RING )
			DrawRing( flat, scale, light );
		else
			DrawFlame( flat, scale, light );
	}
}

//-----------------------------------------------------------------------------
// The shots
//-----------------------------------------------------------------------------
static float s_kick;										// V_PunchAxis( 0, ... )

float GN_Kick()
{
	static float last;
	const float passed = clamp( gpGlobals->curtime - last, 0.0f, 0.1f );
	last = gpGlobals->curtime;
	const float length = fabs( s_kick );					// V_DropPunchAngle
	const float rest = MAX( length - ( 10 + length * 0.5f ) * passed, 0.0f );
	return s_kick = s_kick < 0 ? -rest : rest;
}

static void Mark( const CEffectData &data, const char *name )
{
	if ( !( data.m_fFlags & GN_HIT_DECAL ) )
		return;
	C_BaseEntity *hit = ClientEntityList().GetEnt( data.m_nDamageType );
	const int decal = effects->Draw_DecalIndexFromName( const_cast<char *>( VarArgs( "decals/gunman/%s", name ) ) );
	if ( hit && hit->GetModel() && decal >= 0 )
		effects->DecalShoot( decal, hit->entindex(), hit->GetModel(), hit->GetAbsOrigin(), hit->GetAbsAngles(), data.m_vOrigin, NULL, 0 );
}

static void Puff( const Vector &position, float scale, float framerate )
{
	C_LocalTempEntity *puff = tempents->DefaultSprite( position - Vector( 0, 0, 10 ), modelinfo->GetModelIndex( "sprites/gausspuff.vmt" ), framerate );
	tempents->Sprite_Explode( puff, scale, 0 );
}

static void Light( const Vector &at, float radius, int red, int green, int blue, float life, float decay )
{
	dlight_t *light = effects->CL_AllocDlight( 0 );
	light->origin = at;
	light->radius = radius;
	light->color.r = red;
	light->color.g = green;
	light->color.b = blue;
	light->die = gpGlobals->curtime + life;
	light->decay = decay;
}

// R_FlickerParticles (hw.dll 100681F0): fifteen dots that run through the colours of fire
class CGnSparks : public CSimpleEmitter
{
public:
	CGnSparks() : CSimpleEmitter( "GnSparks" ) {}
	virtual float UpdateAlpha( const SimpleParticle * ) { return 1; }
	virtual float UpdateScale( const SimpleParticle *particle ) { return particle->m_uchStartSize * 0.3f; }
	virtual void UpdateVelocity( SimpleParticle *particle, float time )
	{
		particle->m_vecVelocity.x *= 1 - 0.5f * time;
		particle->m_vecVelocity.y *= 1 - 0.5f * time;
		particle->m_vecVelocity.z -= 200 * time;
	}
	virtual Vector UpdateColor( const SimpleParticle *particle )
	{
		static const unsigned char colors[][3] = { { 255, 255, 255 }, { 255, 247, 199 }, { 255, 243, 147 }, { 255, 243, 27 }, { 239, 203, 31 },
			{ 223, 171, 39 }, { 207, 143, 43 }, { 143, 67, 51 }, { 47, 27, 27 } };	// palette 254, 253, 252, 111, 110, 109, 108, 103, 96
		const unsigned char *color = colors[(int)( particle->m_flLifetime * 10 ) % ARRAYSIZE( colors )];
		return Vector( color[0], color[1], color[2] ) / 255;
	}
};

static void Sparks( const Vector &at )
{
	CSmartPtr<CGnSparks> sparks = new CGnSparks;
	sparks->SetSortOrigin( at );
	const PMaterialHandle dot = ParticleMgr()->GetPMaterial( "native/white2" );
	for ( int i = 0; i < 15; i++ )
	{
		SimpleParticle *particle = sparks->AddSimpleParticle( dot, at, 2, 2 );
		if ( particle )
			particle->m_vecVelocity.Init( random->RandomFloat( -32, 32 ), random->RandomFloat( -32, 32 ), random->RandomFloat( 80, 143 ) );
	}
}

// hw.dll 10016540: SparkEffect
static void SparkBurst( const Vector &at )
{
	CSmartPtr<CTrailParticles> sparks = CTrailParticles::Create( "GnSparkBurst" );
	sparks->SetSortOrigin( at );
	sparks->Setup( at, NULL, 0, 200, 200, 800, 0, bitsPARTICLE_TRAIL_VELOCITY_DAMPEN );
	const PMaterialHandle dot = ParticleMgr()->GetPMaterial( "native/white2" );
	for ( int i = 0; i < 8; i++ )
	{
		TrailParticle *spark = (TrailParticle *)sparks->AddParticle( sizeof( TrailParticle ), dot, at );
		if ( !spark )
			break;
		spark->m_flLifetime = 0;
		spark->m_flDieTime = random->RandomFloat( 0.1f, 0.5f );
		spark->m_vecVelocity = RandomVector( -200, 200 );
		spark->m_flWidth = 1;
		spark->m_flLength = 0.04f;
		const color32 color = { 255, 167, 17, 255 };
		spark->m_color = color;
	}
	tempents->RicochetSprite( at, const_cast<model_t *>( modelinfo->GetModel( modelinfo->GetModelIndex( "sprites/richo1.vmt" ) ) ), 0.1f, random->RandomFloat( 0.5f, 1 ) );
}

// hw.dll 1001AD10: see Explosion and SpriteSmoke in gm_clienteffects.cpp
static void Fireball( const Vector &at, const char *sprite, float scale, float framerate, bool particles )
{
	if ( sprite )
		tempents->Sprite_Explode( tempents->DefaultSprite( at, modelinfo->GetModelIndex( sprite ), framerate ), scale, 0 );
	if ( particles )
		Sparks( at );
	Light( at, 200, 250, 250, 150, 0.01f, 800 );
	Light( at, 150, 255, 190, 40, 1, 200 );
}

static void Explosion( const Vector &at, float scale, float framerate )
{
	if ( scale )
		Fireball( at, VarArgs( "sprites/explosion%d.vmt", random->RandomInt( 1, 4 ) ), scale, framerate, true );
	CLocalPlayerFilter filter;
	EmitSound_t sound;
	sound.m_nChannel = CHAN_AUTO;
	sound.m_pSoundName = VarArgs( "weapons/explode%d.wav", random->RandomInt( 3, 5 ) );
	sound.m_flVolume = 1;
	sound.m_SoundLevel = ATTN_TO_SNDLVL( 0.3f );
	sound.m_pOrigin = &at;
	C_BaseEntity::EmitSound( filter, 0, sound );
}

static void Smoke( const Vector &at, float scale, float framerate )
{
	tempents->Sprite_Smoke( tempents->DefaultSprite( at, modelinfo->GetModelIndex( "sprites/steam1.vmt" ), framerate ), scale );
}

//-----------------------------------------------------------------------------
// Bullets
//-----------------------------------------------------------------------------
static CTrailParticles *Streaks( const char *name, const Vector &at, float gravity )
{
	CTrailParticles *streaks = CTrailParticles::Create( name );
	streaks->SetSortOrigin( at );
	streaks->Setup( at, NULL, 0, 200, 200, gravity, 0, 0 );
	return streaks;
}

static void AddStreak( CTrailParticles *streaks, const Vector &at, const Vector &velocity, float life, float length, const color32 &color )
{
	TrailParticle *streak = (TrailParticle *)streaks->AddParticle( sizeof( TrailParticle ), ParticleMgr()->GetPMaterial( "native/white2" ), at );
	if ( !streak )
		return;
	streak->m_flLifetime = 0;
	streak->m_flDieTime = life;
	streak->m_vecVelocity = velocity;
	streak->m_flWidth = 1;
	streak->m_flLength = length;
	streak->m_color = color;
}

static void Tracer( const Vector &from, Vector way )			// hw.dll 10014890: TracerEffect
{
	const float length = VectorNormalize( way );
	const color32 color = { 102, 102, 51, 255 };				// tracerred, tracergreen, tracerblue and traceralpha
	const Vector at = from + way * ( 30 + random->RandomInt( -10, 9 ) );
	CSmartPtr<CTrailParticles> streaks = Streaks( "GnTracer", at, 0 );
	AddStreak( streaks.GetObject(), at, way * 6000, length / 6000, 0.08f, color );
}

class CGnDots : public CSimpleEmitter
{
public:
	CGnDots() : CSimpleEmitter( "GnDots" ) {}
	virtual float UpdateAlpha( const SimpleParticle * ) { return 1; }
	virtual float UpdateScale( const SimpleParticle * ) { return 0.6f; }
	virtual void UpdateVelocity( SimpleParticle *particle, float time ) { particle->m_vecVelocity.z -= 40 * time; }	// pt_grav: a twentieth of the gravity
};

static void BulletDots( const Vector &at )						// hw.dll 10068040: R_BulletImpactParticles
{
	const color32 orange = { 255, 167, 17, 255 };
	CSmartPtr<CTrailParticles> streaks = Streaks( "GnBulletStreaks", at, 40 );
	for ( int i = 0; i < 2; i++ )
		AddStreak( streaks.GetObject(), at, RandomVector( -200, 200 ), random->RandomFloat( 0.1f, 0.5f ), 0.05f, orange );
	const float quality = MAX( ( 1000 - MIN( ( at - C_BasePlayer::GetLocalPlayer()->GetAbsOrigin() ).Length(), 1000.0f ) ) / 100, 1.0f );
	CSmartPtr<CGnDots> dots = new CGnDots;
	dots->SetSortOrigin( at );
	for ( int i = 0; i < (int)( quality * 4 ); i++ )
	{
		SimpleParticle *dot = dots->AddSimpleParticle( ParticleMgr()->GetPMaterial( "native/white2" ), at, 0.5f, 1 );
		if ( !dot )
			break;
		Vector way = RandomVector( -1, 1 );
		VectorNormalize( way );
		dot->m_vecVelocity = way * random->RandomFloat( 50, 100 );
		dot->m_uchColor[0] = dot->m_uchColor[1] = dot->m_uchColor[2] = 16 * (int)( 3 - 30 * quality / 100 ) + 15;	// palette 3 to 0
	}
}

static void Bullet( const CEffectData &data )
{
	const Vector at = data.m_vOrigin;
	const int parts = data.m_nHitBox;
	if ( parts & GN_BULLET_DOTS )
		BulletDots( at );
	if ( parts & GN_BULLET_FLAME )
		AddFlat( BULLET_FLAME, at, data.m_vNormal, 3, 0.4f, 20, 200 );
	if ( parts & GN_BULLET_SPARKS )
	{
		AddFlat( BULLET_FLAME, at, data.m_vNormal, 6, 0.4f, 20, 200 );
		SparkBurst( at );
	}
	if ( parts & GN_BULLET_SOUND && random->RandomInt( 0, 1 ) )	// not every bullet makes a sound
	{
		CLocalPlayerFilter filter;
		EmitSound_t sound;
		sound.m_nChannel = CHAN_AUTO;
		sound.m_pSoundName = VarArgs( "weapons/ric%d.wav", random->RandomInt( 1, 5 ) );
		sound.m_flVolume = 1;
		sound.m_SoundLevel = ATTN_TO_SNDLVL( 0.8f );
		sound.m_pOrigin = &at;
		C_BaseEntity::EmitSound( filter, 0, sound );
	}
	Mark( data, VarArgs( "shot%d", random->RandomInt( 1, 5 ) ) );
}

static void Shells( const Vector &at, const Vector &dir )		// EV_ChopperFire
{
	const model_t *model = modelinfo->GetModel( modelinfo->GetModelIndex( "models/shell.mdl" ) );
	Vector forward, right, up;
	AngleVectors( QAngle( dir.x, dir.y, dir.z ), &forward, &right, &up );		// sic: the way of the shot taken for angles
	for ( int i = 0; model && i < 2; i++ )
	{
		const Vector velocity = right * random->RandomFloat( 50, 70 ) + up * random->RandomFloat( 100, 150 ) + forward * 25;
		C_LocalTempEntity *shell = tempents->SpawnTempModel( model, at + Vector( 0, 0, 28 ) + forward * 24 - up * 15 + right * 11, QAngle( 0, dir.y, 0 ), velocity,
			2.5f, FTENT_COLLIDEWORLD | FTENT_GRAVITY | FTENT_ROTATE );
		if ( shell )
			shell->m_vecTempEntAngVelocity.Init( random->RandomFloat( -512, 511 ), random->RandomFloat( -256, 255 ), random->RandomFloat( -256, 255 ) );
	}
}

static void GaussEffect( const CEffectData &data )
{
	const Vector end = data.m_vOrigin, normal = data.m_vNormal;
	const bool brush = ( data.m_fFlags & GN_HIT_BRUSH ) != 0;
	const int spark = modelinfo->GetModelIndex( "sprites/gausspark.vmt" );
	switch ( data.m_nColor )
	{
	case GN_SCORCH:
		Mark( data, "scorch1" );
		break;
	case GN_CRATER:
		Mark( data, "crater3" );
		break;
	case GN_TRAIL:
		AddTrail( data.entindex(), data.m_nHitBox );
		break;
	case GN_ROCKETEXPLOSION:
		Fireball( end, NULL, 0, 0, true );
		AddFlat( FIRE, end, normal, data.m_flScale, data.m_flMagnitude, 0 );
		break;
	case GN_CLUSTEREXPLOSION:
		Fireball( end, "sprites/kaboom.vmt", 3, 15, false );
		AddFlat( SPHERE, end, normal, 90, 3, 10, 240 );
		AddFlat( CYLINDER, end + Vector( 0, 0, 8 ), normal, 19, 1, 0 );	// 0.6 seconds
		break;
	case GN_EXPLOSION:
		Explosion( end, data.m_flScale, data.m_flMagnitude );
		break;
	case GN_SPARKS:
		SparkBurst( end );
		break;
	case GN_BULLET:
		Bullet( data );
		break;
	case GN_TRACER:
		Tracer( end, data.m_vStart );
		break;
	case GN_SHELLS:
		Shells( end, normal );
		break;
	case GN_SMOKE:
		Smoke( end, data.m_flScale, data.m_flMagnitude );
		break;
	case GN_SINGLESHOT:										// EV_FireGauss
		{
			C_BaseEntity *gun = data.GetEntity();
			int attachment = data.m_nAttachmentIndex;
			C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
			if ( gun && gun == player && !attachment )
			{
				s_kick = random->RandomFloat( -2.2f, -1 );
				gun = player->GetViewModel();
				attachment = 1;
			}
			if ( gun )
			{
				BeamInfo_t beam;
				beam.m_nType = TE_BEAMPOINTS;
				QAngle angles;
				gun->GetAttachment( attachment, beam.m_vecStart, angles );
				beam.m_vecEnd = end;
				beam.m_pszModelName = "native/gaussbeam2.vmt";
				beam.m_flLife = 0.1f;
				beam.m_flWidth = beam.m_flEndWidth = 1.6f;	// 0.8 to either side
				beam.m_flBrightness = 128;
				beam.m_flRed = beam.m_flGreen = beam.m_flBlue = 255;
				beam.m_nSegments = 2;
				beam.m_bRenderable = true;
				beams->CreateBeamPoints( beam );
			}
			if ( brush )
			{
				tempents->Sprite_Trail( end, end + normal, spark, 2, 0, random->RandomInt( 0, 20 ) / 100.0f, 100, 255, 200 );
				AddFlat( FLAME, end + normal * 5, normal, 8, 0.5f, 20 );
			}
			AddFlat( RING, end, normal, 30, 3, 32 );
			Mark( data, "pulse2" );
		}
		break;
	case GN_RAPIDIMPACT:
		if ( brush )
			Puff( end + normal * 5, 0.25f, 15 );
		AddFlat( RING, end, normal, 30, 4, 32 );
		Mark( data, "shot5" );
		break;
	case GN_BOLTIMPACT:
		{
			Puff( end + normal * 16, 1, 10 );
			Light( end, 130, 0, 150, 255, 0.5f, 80 );
			AddFlat( RING, end, normal, 150, 4, 8 );
			Mark( data, "charge" );
		}
		break;
	case GN_BOLTSPARKS:										// TE_SPRITETRAIL of CBoltShot::ThrowSparks
		tempents->Sprite_Trail( end, end + normal, spark, 3, 1, random->RandomInt( 1, 2 ) / 10.0f, 100, 255, 200 );
		break;
	}
}
DECLARE_CLIENT_EFFECT( "GnGauss", GaussEffect );

//-----------------------------------------------------------------------------
// The weapon in the hand
//-----------------------------------------------------------------------------
class C_GnWeapon : public C_BaseHLCombatWeapon
{
	DECLARE_CLASS( C_GnWeapon, C_BaseHLCombatWeapon );
public:
	virtual void AddViewmodelBob( CBaseViewModel *model, Vector &origin, QAngle &angles )	// V_CalcNormalRefdef
	{
		extern float g_fMaxViewModelLag;
		g_fMaxViewModelLag = 0;								// it does not trail behind the view
		const float bob = GN_Bob();
		Vector forward;
		AngleVectors( angles, &forward );
		origin += forward * ( bob * 0.4f );
		origin.z += bob - 1;
		angles.y -= bob * 0.5f;
		angles.z -= bob;
		angles.x -= bob * 0.3f;
	}
	virtual bool OnFireEvent( C_BaseViewModel *model, const Vector &origin, const QAngle &angles, int event, const char *options )
	{
		if ( event != 5001 && event != 5011 )
			return BaseClass::OnFireEvent( model, origin, angles, event, options );
		// R_MuzzleFlash: the options are type and size, 31 is the third sprite at a tenth
		Vector position;
		QAngle turn;
		model->GetAttachment( event == 5001 ? 1 : 2, position, turn );
		C_LocalTempEntity *flash = tempents->DefaultSprite( position, modelinfo->GetModelIndex( "sprites/muzzleflash3.vmt" ), 10 );
		if ( !flash )
			return true;
		const int number = atoi( options );
		flash->m_flSpriteScale = MAX( number / 10, 1 ) * 0.1f;
		flash->SetRenderMode( kRenderTransAdd );
		flash->SetRenderColor( 255, 255, 255, 255 );
		flash->SetLocalAnglesDim( Z_INDEX, random->RandomInt( 0, 359 ) );
		flash->die = gpGlobals->curtime + 0.01f;
		return true;
	}
};

#define GN_CLIENT_WEAPON( name, client, server, table ) \
	class client : public C_GnWeapon \
	{ \
		DECLARE_CLASS( client, C_GnWeapon ); \
		DECLARE_CLIENTCLASS(); \
		DECLARE_PREDICTABLE(); \
	}; \
	LINK_ENTITY_TO_CLASS( name, client ); \
	BEGIN_PREDICTION_DATA( client ) \
	END_PREDICTION_DATA() \
	IMPLEMENT_CLIENTCLASS_DT( client, table, server ) \
	END_RECV_TABLE()

GN_CLIENT_WEAPON( weapon_gausspistol, C_WeaponGaussPistol, CWeaponGaussPistol, DT_WeaponGaussPistol )
GN_CLIENT_WEAPON( weapon_dml, C_WeaponDml, CWeaponDml, DT_WeaponDml )
