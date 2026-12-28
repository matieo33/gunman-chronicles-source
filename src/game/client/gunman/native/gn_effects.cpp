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
#include "ivieweffects.h"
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

IMaterial *GN_Material( const char *texture, bool additive, bool hud, int frame )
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
	values->SetInt( "$frame", frame );
	IMaterial *material = materials->CreateMaterial( VarArgs( "__gn_%s_%d%d_%d", texture, additive, hud, frame ), values );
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
	int picture, rate, frames;								// of a FLIP
	int entity;												// of a BOTRING
};
static CUtlVector<GnFlat> s_flats;

enum { FLAME, RING, SPHERE, CYLINDER, FIRE, BULLET_FLAME, HOOP, FLIP, BOTRING, FIRE_SMOKE };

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

// EFFECT_RING: DrawStrip, bent to a ring
static void DrawHoop( const GnFlat &flat, float radius, unsigned char light )
{
	static IMaterial *const pictures[] = { GN_Material( "gaussring", true, false ), GN_Material( "hugeball", true, false ) };
	IMaterial *const material = pictures[flat.kind == BOTRING];
	const float width = flat.kind == BOTRING ? 4.5f : 8;
	enum { SEGMENTS = 32 };
	QAngle angles;
	VectorAngles( flat.normal, angles );
	CMatRenderContextPtr context( materials );
	context->Bind( material );
	IMesh *mesh = context->GetDynamicMesh();
	CMeshBuilder builder;
	builder.Begin( mesh, MATERIAL_TRIANGLE_STRIP, SEGMENTS * 2 );
	for ( int i = 0; i <= SEGMENTS; i++ )
	{
		Vector forward, up;
		angles.z = 360.0f * i / SEGMENTS;
		AngleVectors( angles, &forward, NULL, &up );
		for ( int k = 0; k < 2; k++ )
		{
			builder.Position3fv( ( flat.origin - up * radius + forward * ( k ? 0 : width ) ).Base() );
			builder.TexCoord2f( 0, k, (float)i / SEGMENTS );
			builder.Color4ub( light, light, light, 255 );
			builder.AdvanceVertex();
		}
	}
	builder.End();
	mesh->Draw();
}

// EFFECT_SPRITE: DrawSprites, a moving picture flat on what was hit. False: it is over.
static const char *const s_pictures[] = { "gausspoof", "ballpop", "kataimpact" };
enum { POOF, BALLPOP, KATA };
static GnFlat &AddFlip( int picture, const Vector &origin, const Vector &normal, float size, float fade, int rate, int frames )
{
	GnFlat &flat = AddFlat( FLIP, origin, normal, size, 0, fade );
	flat.picture = picture;
	flat.rate = rate;
	flat.frames = frames;
	return flat;
}
static bool DrawFlip( const GnFlat &flat )
{
	enum { FRAMES = 18 };
	static IMaterial *looks[ARRAYSIZE( s_pictures )][FRAMES];
	const float passed = gpGlobals->curtime - flat.start;
	const int frame = passed * flat.rate;
	if ( passed < 0 || passed * flat.rate > flat.frames )
		return false;
	IMaterial *&material = looks[flat.picture][( frame % flat.frames ) % FRAMES];
	if ( !material )
		material = GN_Material( s_pictures[flat.picture], true, false, frame % flat.frames );
	const float half = ( flat.speed ? passed * flat.speed * 30 + 1 : flat.end ) / 2;
	const unsigned char light = clamp( 255 - passed * flat.fade * 30, 1.0f, 255.0f );
	QAngle angles;
	Vector right, up;
	VectorAngles( flat.normal, angles );
	AngleVectors( angles, NULL, &right, &up );
	const Vector middle = flat.origin + flat.normal;
	CMatRenderContextPtr context( materials );
	context->Bind( material );
	IMesh *mesh = context->GetDynamicMesh();
	CMeshBuilder builder;
	builder.Begin( mesh, MATERIAL_QUADS, 1 );
	static const float corners[4][4] = { { -1, 1, 0, 0 }, { 1, 1, 0, 1 }, { 1, -1, 1, 1 }, { -1, -1, 1, 0 } };
	for ( int i = 0; i < 4; i++ )
	{
		builder.Position3fv( ( middle + right * ( corners[i][0] * half ) + up * ( corners[i][1] * half ) ).Base() );
		builder.TexCoord2f( 0, corners[i][2], corners[i][3] );
		builder.Color4ub( light, light, light, 255 );
		builder.AdvanceVertex();
	}
	builder.End();
	mesh->Draw();
	return true;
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

// TE_BEAMCYLINDER: DrawDisk (hw.dll 1006B5B0), see gm_clientdraw.cpp. flat.fade units a second, light at its lower edge only.
static void DrawCylinder( const GnFlat &flat )
{
	const int SEGMENTS = MIN( (int)( flat.fade * 0.075f ) + 3, 128 );
	const float WIDTH = 16, GROWTH = flat.fade, STEP = 2.0f / ( SEGMENTS - 1 );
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
	{ "dmlsmoke", 0.3f, 5, 255, 255, 255, 1 },
	{ "firebeam", 1.5f, 5, 224, 224, 255, 1 },
};
struct GnTrailPoint
{
	Vector at;
	float die;
};
struct GnTrailLine
{
	GnTrailLook look;
	int attachment;
	EHANDLE entity;
	int index;												// it may come a moment after its trail
	float born;
	CUtlVector<GnTrailPoint> points;						// the newest is the last
};
static CUtlVector<GnTrailLine *> s_trails;

static void AddTrail( int index, const GnTrailLook &look, int attachment = 0 )
{
	GnTrailLine *trail = new GnTrailLine;
	trail->look = look;
	trail->attachment = attachment;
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
	const GnTrailLook &look = trail.look;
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
	Vector source = there ? entity->GetRenderOrigin() : vec3_origin;
	if ( there && trail.attachment )
	{
		QAngle turned;
		entity->GetAttachment( trail.attachment, source, turned );
	}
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
	static CUtlDict<IMaterial *, int> pictures;
	int picture = pictures.Find( look.sprite );
	if ( picture == pictures.InvalidIndex() )
		picture = pictures.Insert( look.sprite, GN_Material( look.sprite, true, false ) );
	context->Bind( pictures[picture] );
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

// The rocket's fireball and its smoke: what CTempEnts::DefaultSprite with Sprite_Explode or Sprite_Smoke makes. Drawn here because Source would
// draw the smoke over the fire always; the original draws whichever is further away first.
static Vector FirePlace( const GnFlat &flat )
{
	const float passed = gpGlobals->curtime - flat.start;
	return flat.origin + Vector( 0, 0, flat.kind == FIRE ? 10 + 8 * passed : 20 + 30 * passed );
}
static bool DrawFire( const GnFlat &flat )
{
	const bool fire = flat.kind == FIRE;
	const model_t *model = modelinfo->GetModel( modelinfo->GetModelIndex( fire ? "sprites/part1.vmt" : "sprites/steam1.vmt" ) );
	if ( !model || modelinfo->GetModelType( model ) != mod_sprite )
		return false;
	CEngineSprite *sprite = (CEngineSprite *)modelinfo->GetModelExtraData( model );
	const float passed = gpGlobals->curtime - flat.start;
	const int frame = passed * flat.speed;
	if ( !sprite || passed < 0 || frame >= sprite->GetNumFrames() )
		return false;
	const Vector at = FirePlace( flat );
	const int light = fire ? 255 : flat.light;
	Vector forward( 0, 0, 0 ), right( 0, 0, 0 ), up( 0, 0, 0 );
	C_SpriteRenderer::GetSpriteAxes( (C_SpriteRenderer::SPRITETYPE)sprite->GetOrientation(), at, vec3_angle, forward, right, up );
	render->SetBlend( 1 );
	DrawSpriteModel( NULL, sprite, at, flat.end, frame, fire ? kRenderTransAdd : kRenderTransAlpha, light, light, light, fire ? 180 : 255, forward, right, up, 1 );
	return true;
}

// R_GlowSightDistance and GlowBlend (hw.dll 100749E0): Source's StandardGlowBlend asks here first. The sight may end up to 8 units before the
// sprite; what is no wall does not hide it. See C_GmSprite.
class CGnGlowFilter : public CTraceFilter
{
public:
	virtual bool ShouldHitEntity( IHandleEntity *handle, int )
	{
		C_BaseEntity *entity = EntityFromEntityHandle( handle );
		return !entity || entity->IsWorld() || ( entity->IsBSPModel() && entity->GetRenderMode() == kRenderNormal && entity->IsSolid() );
	}
};
bool GN_GlowBlend( const Vector &at, int effect, int alpha, float *scale, float *blend )
{
	if ( !GN_Native() )
		return false;
	const float distance = ( at - CurrentViewOrigin() ).Length();
	trace_t tr;
	CGnGlowFilter walls;
	UTIL_TraceLine( CurrentViewOrigin(), at, MASK_SOLID, &walls, &tr );
	if ( ( 1 - tr.fraction ) * distance > 8 )
		*blend = 0;
	else if ( effect == kRenderFxNoDissipation )
		*blend = alpha / 255.0f;
	else
	{
		*blend = clamp( 19000 / MAX( distance * distance, 1.0f ), 0.05f, 1.0f );
		*scale = distance * 0.005f;								// always as large on the screen, whatever its own scale says
	}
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
	struct { int index; float distance; } fires[32];
	int burning = 0;
	for ( int i = 0; i < s_flats.Count() && burning < ARRAYSIZE( fires ); i++ )
		if ( s_flats[i].kind == FIRE || s_flats[i].kind == FIRE_SMOKE )
		{
			const float distance = ( FirePlace( s_flats[i] ) - CurrentViewOrigin() ).LengthSqr();
			int at = burning++;
			for ( ; at > 0 && fires[at - 1].distance < distance; at-- )
				fires[at] = fires[at - 1];
			fires[at].index = i;
			fires[at].distance = distance;
		}
	for ( int i = 0; i < burning; i++ )
		if ( !DrawFire( s_flats[fires[i].index] ) )
			s_flats[fires[i].index].end = 0;					// it is over
	for ( int i = s_flats.Count() - 1; i >= 0; i-- )
	{
		const GnFlat &flat = s_flats[i];
		if ( flat.kind == FIRE || flat.kind == FIRE_SMOKE )
		{
			if ( !flat.end )
				s_flats.Remove( i );
			continue;
		}
		if ( flat.kind == FLIP )
		{
			if ( !DrawFlip( flat ) )
				s_flats.Remove( i );
			continue;
		}
		if ( flat.kind == BOTRING )
		{
			const float light = flat.light - flat.fade * ( gpGlobals->curtime - flat.start ) * 30;
			C_BaseEntity *bot = ClientEntityList().GetEnt( flat.entity );
			if ( light < 5 || light > flat.light || !bot )
			{
				s_flats.Remove( i );
				continue;
			}
			GnFlat ring = flat;
			ring.origin = bot->GetAbsOrigin() + flat.normal * ( ( gpGlobals->curtime - flat.start ) * flat.end * 30 );
			DrawHoop( ring, 0.1f + 8, light );
			continue;
		}
		if ( flat.kind == HOOP )
		{
			const float light = flat.light - flat.fade * ( gpGlobals->curtime - flat.start ) * 30;
			if ( light < 5 || light > flat.light )
				s_flats.Remove( i );
			else
				DrawHoop( flat, flat.speed * ( gpGlobals->curtime - flat.start ) * 30 + 8, light );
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

static void TankBlast( const Vector &at, bool rocket )
{
	Fireball( at, rocket ? "sprites/explosion4.vmt" : "sprites/tank1.vmt", rocket ? 6 : 7.5f, rocket ? 15 : 20, false );
	Explosion( at, 0, 0 );										// the sound
	if ( !rocket )
		return;
	CSmartPtr<CTrailParticles> streaks = Streaks( "GnTankRocket", at, 0 );
	const color32 color = { 255, 167, 17, 255 };
	for ( int i = 0; i < 30; i++ )
	{
		const Vector velocity = RandomVector( -600, 600 );
		if ( velocity.Length() >= 100 )
			AddStreak( streaks.GetObject(), at, velocity, 1, 0.08f, color );
	}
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

static void Dust( const Vector &at, const Vector &velocity, const char *sprite, float scale, int rate, bool adds, int light )	// R_TempSprite
{
	const int model = modelinfo->GetModelIndex( sprite );
	if ( model < 0 )
		return;
	C_LocalTempEntity *puff = tempents->TempSprite( at, velocity, scale, model, adds ? kRenderTransAdd : kRenderTransAlpha, kRenderFxNoDissipation, light / 255.0f, 10, FTENT_SPRANIMATE );
	if ( puff )
		puff->m_flFrameRate = rate;
}

static void WallPuff( const Vector &at, const Vector &normal )	// EV_HLDM_TextureEffect for tiles and ducts
{
	QAngle angles;
	Vector forward, right, up;
	VectorAngles( normal, angles );
	AngleVectors( angles, &forward, &right, &up );
	Dust( at + normal * 3, forward * random->RandomFloat( 10, 35 ) + up * random->RandomFloat( -15, 15 ) + right * random->RandomFloat( -15, 15 ),
		"sprites/wallpuff.vmt", 0.5f, 20, true, 70 );
	if ( normal.z > 0.5f )
		Dust( at + Vector( 0, 0, 10 ), vec3_origin, "sprites/bulletpuff.vmt", 0.75f, 40, false, 255 );
}

static void Ricochet( const Vector &at, float attenuation )		// hw.dll 10014790
{
	CLocalPlayerFilter filter;
	EmitSound_t sound;
	sound.m_nChannel = CHAN_AUTO;
	sound.m_pSoundName = VarArgs( "weapons/ric%d.wav", random->RandomInt( 1, 5 ) );
	sound.m_flVolume = 1;
	sound.m_SoundLevel = ATTN_TO_SNDLVL( attenuation );
	sound.m_pOrigin = &at;
	C_BaseEntity::EmitSound( filter, 0, sound );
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
	if ( parts & GN_BULLET_CHIPS )								// a splinter of wood off a grate, sic
		tempents->BreakModel( at, vec3_angle, Vector( 1, 1, 1 ), data.m_vNormal, 1, 1, 1, modelinfo->GetModelIndex( "models/smallwoodgib.mdl" ), 0 );
	if ( parts & GN_BULLET_PUFF )
		WallPuff( at, data.m_vNormal );
	if ( parts & GN_BULLET_SOUND && random->RandomInt( 0, 1 ) )	// not every bullet makes a sound
		Ricochet( at, 0.8f );
	Mark( data, VarArgs( "shot%d", random->RandomInt( 1, 5 ) ) );
}

static void Brass( const char *file, const Vector &at, float yaw, const Vector &velocity, int sound )		// R_TempModel
{
	const model_t *model = modelinfo->GetModel( modelinfo->GetModelIndex( file ) );
	C_LocalTempEntity *shell = model ? tempents->SpawnTempModel( model, at, QAngle( 0, yaw, 0 ), velocity, 2.5f,
		FTENT_COLLIDEWORLD | FTENT_GRAVITY | FTENT_ROTATE | ( sound == BOUNCE_SHOTSHELL ? FTENT_SLOWGRAVITY : 0 ) ) : NULL;
	if ( !shell )
		return;
	shell->hitSound = sound;
	shell->m_vecTempEntAngVelocity.Init( random->RandomFloat( -512, 511 ), random->RandomFloat( -256, 255 ), random->RandomFloat( -256, 255 ) );
}

static void Shell( const char *file, const Vector &at, const QAngle &angles, const Vector &carried, int sound )	// EV_GetDefaultShellInfo
{
	Vector forward, right, up;
	AngleVectors( angles, &forward, &right, &up );
	Brass( file, at, angles.y, carried + right * random->RandomFloat( 50, 70 ) + up * random->RandomFloat( 100, 150 ) + forward * 25, sound );
}

// CTempEnts::PlaySound asks here first: hw.dll 10019FA0
bool GN_TempSound( C_LocalTempEntity *entity, float damp )
{
	if ( !GN_Native() )
		return false;
	static const struct { int kind; const char *file; int count; } sounds[] = { { BOUNCE_GLASS, "debris/glass%d.wav", 3 }, { BOUNCE_METAL, "debris/metal%d.wav", 3 },
		{ BOUNCE_FLESH, "debris/flesh%d.wav", 6 }, { BOUNCE_WOOD, "debris/wood%d.wav", 3 }, { BOUNCE_SHRAP, "weapons/ric%d.wav", 5 }, { BOUNCE_CONCRETE, "debris/concrete%d.wav", 3 },
		{ BOUNCE_SHOTSHELL, "weapons/sshell%d.wav", 3 }, { BOUNCE_SHELL, "player/pl_shell%d.wav", 3 } };
	int which = 0;
	while ( which < ARRAYSIZE( sounds ) && sounds[which].kind != ( entity->hitSound & 0x4f ) && sounds[which].kind != entity->hitSound )
		which++;
	if ( which == ARRAYSIZE( sounds ) )
		return true;
	const bool shell = which >= 6;
	const int speed = abs( (int)entity->GetVelocity().z );
	if ( ( shell ? speed < 200 && random->RandomInt( 0, 3 ) : random->RandomInt( 0, 5 ) != 0 ) || damp <= 0 )
		return true;
	int number = random->RandomInt( 1, sounds[which].count );
	if ( which == 2 && number > 3 )
		number++;												// there is no flesh4 among them
	CLocalPlayerFilter filter;
	EmitSound_t sound;
	sound.m_nChannel = CHAN_AUTO;
	sound.m_pSoundName = VarArgs( sounds[which].file, number );
	sound.m_flVolume = ( which == 6 ? 0.5f : 0.8f ) * MIN( 1.0f, speed / ( shell ? 350.0f : 450.0f ) );
	sound.m_nPitch = shell || random->RandomInt( 0, 3 ) ? 100 : random->RandomInt( 90, 124 );
	sound.m_SoundLevel = ATTN_TO_SNDLVL( 1.0f );
	sound.m_pOrigin = &entity->GetAbsOrigin();
	C_BaseEntity::EmitSound( filter, 0, sound );
	return true;
}

static void Shells( const Vector &at, const Vector &dir, bool shotgun )	// EV_ChopperFire and EV_MonsterShotgun
{
	const QAngle angles( dir.x, dir.y, dir.z );					// sic: the way of the shot taken for angles
	Vector forward, right, up;
	AngleVectors( angles, &forward, &right, &up );
	for ( int i = 0; i < ( shotgun ? 3 : 2 ); i++ )
		Shell( shotgun ? "models/shotgunshell.mdl" : "models/shell.mdl", at + Vector( 0, 0, 28 ) + forward * 24 - up * 15 + right * 11, angles, vec3_origin,
			shotgun ? BOUNCE_SHOTSHELL : BOUNCE_SHELL );
}

static void Gunfire( const CEffectData &data )					// EV_FireGWShotgun and EV_FireGWMinigun
{
	const bool minigun = data.m_nAttachmentIndex == 1;
	Vector forward, right, up;
	AngleVectors( data.m_vAngles, &forward, &right, &up );
	const Vector at = data.m_vOrigin + ( minigun ? forward * 22 - up * 4 + right * 12 : forward * 32 - up * 12 + right * 6 );
	for ( int i = 0; i < data.m_nHitBox; i++ )
		Shell( minigun ? "models/shell.mdl" : "models/shotgunshell.mdl", at, data.m_vAngles, data.m_vStart, minigun ? BOUNCE_SHELL : BOUNCE_SHOTSHELL );
	s_kick = data.m_flScale;
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	C_BaseViewModel *hand = player ? player->GetViewModel() : NULL;
	Vector muzzle;
	QAngle turn;
	if ( !hand || !hand->GetAttachment( 1, muzzle, turn ) )
		return;
	dlight_t *light = effects->CL_AllocElight( 0 );				// hw.dll 10072DF0: only on the weapon itself
	light->origin = muzzle;
	light->radius = 16;
	light->color.r = 255;
	light->color.g = 192;
	light->color.b = 64;
	light->die = gpGlobals->curtime + 0.05f;
	light->decay = 320;
}

static int s_heat;												// the glow of the weapon in the hand

static void SniperShot( const CEffectData &data )				// EV_SniperShot
{
	const bool charged = data.m_nHitBox != 0;
	s_kick = -2.2f;
	Vector way = data.m_vOrigin - data.m_vStart;
	const float length = VectorNormalize( way );
	for ( int i = 80; charged && i < length; i += 80 )
		AddFlat( HOOP, data.m_vStart + way * i, way, 0, 0.1f, 5, 240 );
	const float size = charged ? 100 : 60;
	AddFlip( POOF, data.m_vOrigin, data.m_vNormal, size, 3, 13, 9 );
	Light( data.m_vOrigin, size + 40, 0, 255, 0, 0.7f, 80 );
	Mark( data, "pulse2" );
}

static void BallPop( const CEffectData &data )					// EV_BallLightning
{
	const bool ball = data.m_nAttachmentIndex != 0;
	if ( ball )
		Light( data.m_vOrigin + data.m_vNormal * 16 - Vector( 0, 0, 8 ), 130, 180, 0, 255, 1, 80 );
	Mark( data, ball ? "balburn" : "pulse" );
	AddFlip( BALLPOP, data.m_vOrigin, data.m_vNormal, ball ? 130 : 65, 3, 10, 11 );
}

static void Spray( const Vector &at, const Vector &dir, int sprite, int count, float speed, float noise )	// hw.dll 10015AC0. Source draws them half as large
{
	const model_t *model = modelinfo->GetModel( sprite );
	if ( !model )
		return;
	const float up = MIN( noise * 1.5f, 1.0f );
	const int frames = modelinfo->GetModelFrameCount( model );
	for ( int i = 0; i < count; i++ )
	{
		Vector way( dir.x + random->RandomFloat( -noise, noise ), dir.y + random->RandomFloat( -noise, noise ), dir.z + random->RandomFloat( 0, up ) );
		way *= random->RandomFloat( speed * 0.8f, speed * 1.2f );
		C_LocalTempEntity *part = tempents->TempSprite( at, way, 1, sprite, kRenderTransAlpha, kRenderFxNoDissipation, 1, 0.35f, FTENT_FADEOUT | FTENT_SLOWGRAVITY );
		if ( !part )
			break;
		part->fadeSpeed = 2;
		part->m_flFrame = random->RandomInt( 0, frames - 1 );
		part->m_flFrameRate = 0.5f;
	}
}
// A sprite with the hard edges it has in the original, whose shader draws whole pixels or none (kRenderNormal). Source has its own draw them soft
static int DrawHard( C_LocalTempEntity *part, int flags )
{
	const model_t *model = part->GetModel();
	CEngineSprite *sprite = model && modelinfo->GetModelType( model ) == mod_sprite ? (CEngineSprite *)modelinfo->GetModelExtraData( model ) : NULL;
	if ( !sprite || !( flags & STUDIO_RENDER ) )
		return 0;
	Vector forward( 0, 0, 0 ), right( 0, 0, 0 ), up( 0, 0, 0 );
	C_SpriteRenderer::GetSpriteAxes( (C_SpriteRenderer::SPRITETYPE)sprite->GetOrientation(), part->GetAbsOrigin(), part->GetAbsAngles(), forward, right, up );
	const color32 color = part->GetRenderColor();
	render->SetBlend( 1 );
	DrawSpriteModel( NULL, sprite, part->GetAbsOrigin(), part->m_flSpriteScale, part->m_flFrame, kRenderNormal, color.r, color.g, color.b, 255, forward, right, up, 1 );
	return 1;
}

static void BloodSprite( const Vector &at, int kind, float size )	// hw.dll 100169A0
{
	static const unsigned char colors[3][4][3] = { { { 35, 35, 0 }, { 43, 43, 7 }, { 47, 47, 7 }, { 55, 55, 7 } },		// palette 53, 247 and 195
		{ { 103, 0, 0 }, { 139, 0, 0 }, { 179, 0, 0 }, { 215, 0, 0 } }, { { 203, 183, 15 }, { 187, 167, 15 }, { 171, 151, 11 }, { 155, 131, 7 } } };
	const int shade = random->RandomInt( 1, 3 ), drop = modelinfo->GetModelIndex( "sprites/blood.vmt" ), spray = modelinfo->GetModelIndex( "sprites/bloodspray.vmt" );
	const unsigned char *color = colors[kind][shade], *before = colors[kind][shade - 1];
	const int frames = modelinfo->GetModelFrameCount( modelinfo->GetModel( drop ) );
	for ( int i = random->RandomInt( 1, 8 ) + random->RandomInt( 1, 8 ) + (int)size; i > 0; i-- )
	{
		const Vector velocity( random->RandomFloat( -96, 95 ), random->RandomFloat( -96, 95 ), random->RandomFloat( -32, 95 ) );
		C_LocalTempEntity *part = tempents->TempSprite( at, velocity, random->RandomFloat( size / 25, size / 15 ), drop, kRenderTransTexture, kRenderFxClampMinScale, 1,
			random->RandomFloat( 1, 2 ), FTENT_ROTATE | FTENT_SLOWGRAVITY | FTENT_COLLIDEWORLD );
		if ( !part )
			break;
		const int frame = random->RandomInt( 1, MAX( frames - 1, 1 ) );
		part->SetRenderColor( before[0], before[1], before[2] );
		part->m_flFrame = frame > 8 ? frames - 1 : frame;
		part->m_flFrameRate = 0;
		part->bounceFactor = 0;
		part->SetDrawHelper( DrawHard );
		part->m_vecTempEntAngVelocity.Init( -255.5f, -255.5f, -255.5f );
		part->SetLocalAnglesDim( Z_INDEX, random->RandomInt( 0, 360 ) );
	}
	const model_t *impact = modelinfo->GetModel( spray );
	const int pictures = impact ? modelinfo->GetModelFrameCount( impact ) : 0;
	C_LocalTempEntity *cloud = pictures ? tempents->TempSprite( at, vec3_origin, random->RandomFloat( size / 35, size / 25 ), spray, kRenderTransTexture, kRenderFxClampMinScale, 1, 0.25f,
		FTENT_SPRANIMATE ) : NULL;
	if ( !cloud )
		return;
	cloud->SetRenderColor( color[0], color[1], color[2] );
	cloud->m_flFrameRate = pictures * 4;
	cloud->SetLocalAnglesDim( Z_INDEX, random->RandomInt( 0, 360 ) );
	cloud->SetDrawHelper( DrawHard );
}

static void UserTracers( const Vector &at, float reach )		// EV_SphereExplode: thirty of them
{
	CSmartPtr<CTrailParticles> streaks = Streaks( "GnTracers", at, 0 );
	const color32 color = { 255, 167, 17, 255 };
	for ( int i = 0; i < 30; i++ )
	{
		const Vector velocity = RandomVector( -600, 600 );
		if ( velocity.Length() >= 100 )
			AddStreak( streaks.GetObject(), at, velocity, reach / velocity.Length(), 0.08f, color );
	}
}

static void Implosion( const Vector &at, float radius, int count, float life )		// hw.dll 1006A950
{
	CSmartPtr<CTrailParticles> streaks = Streaks( "GnImplosion", at, 0 );
	const color32 color = { 102, 102, 51, 255 };
	for ( int i = 0; i < count; i++ )
	{
		const Vector offset( random->RandomFloat( -radius, radius ), random->RandomFloat( -radius, radius ), random->RandomFloat( 0, radius ) );
		AddStreak( streaks.GetObject(), at + offset, offset / -life, life, 0.08f, color );
	}
}

static void Funnel( const Vector &at, int sprite, bool reverse )	// hw.dll 10016590: FunnelSprite, and the dots of 10068670 between its pictures
{
	CSmartPtr<CGnDots> dots = new CGnDots;
	dots->SetSortOrigin( at );
	const PMaterialHandle dot = ParticleMgr()->GetPMaterial( "native/white2" );
	for ( int i = -256; i <= 256; i += 32 )
		for ( int j = -256; j <= 256; j += 32 )
			for ( int k = 0; k < 2; k++ )
			{
				if ( k && ( i & 63 || j & 63 || i == 256 || j == 256 ) )
					continue;
				const Vector far_ = at + Vector( i, j, random->RandomFloat( 100, 800 ) );
				Vector way = reverse ? far_ - at : at - far_;
				const float length = VectorNormalize( way ), speed = MAX( ( far_.z - at.z ) / 8, 64.0f ) + random->RandomFloat( 64, 128 );
				if ( !k )
				{
					SimpleParticle *part = dots->AddSimpleParticle( dot, reverse ? at : far_, length / speed, 1 );
					if ( part )
					{
						part->m_vecVelocity = way * speed;
						part->m_uchColor[0] = part->m_uchColor[2] = 0;
						part->m_uchColor[1] = 255;
					}
					continue;
				}
				C_LocalTempEntity *part = tempents->TempSprite( reverse ? at : far_, way * speed, 1, sprite, kRenderGlow, kRenderFxNoDissipation, 200 / 255.0f,
					MAX( length / speed - 0.5f, 0.1f ), FTENT_ROTATE | FTENT_FADEOUT );
				if ( part )
					part->fadeSpeed = 2;
			}
}

static bool Bubble( const Vector &at, float top, const model_t *model, int sprite, float speed, float angle )	// gm_clienteffects.cpp: Bubble
{
	const float up = random->RandomInt( 80, 140 );
	C_LocalTempEntity *part = tempents->TempSprite( at, Vector( cosf( angle ) * speed, sinf( angle ) * speed, up ), 1 / random->RandomFloat( 2, 5 ), sprite,
		kRenderTransAlpha, kRenderFxNone, 1, ( top - at.z ) / up - 0.1f, FTENT_SINEWAVE );
	if ( !part )
		return false;
	part->x = at.x;
	part->y = at.y;
	part->m_flFrame = random->RandomInt( 0, MAX( modelinfo->GetModelFrameCount( model ) - 1, 0 ) );
	return true;
}

static void Bubbles( const CEffectData &data )					// hw.dll 10014BE0 and 10014DB0
{
	const model_t *model = modelinfo->GetModel( data.m_nHitBox );
	const Vector &from = data.m_vOrigin, &to = data.m_vStart;
	const float top = data.m_flMagnitude + ( data.m_fFlags & GN_BUBBLE_END ? to.z : from.z );
	for ( int i = 0; model && i < data.m_nDamageType; i++ )
	{
		const Vector at = data.m_fFlags & GN_BUBBLE_TRAIL ? from + ( to - from ) * random->RandomFloat( 0, 1 ) :
			Vector( random->RandomInt( from.x, to.x ), random->RandomInt( from.y, to.y ), random->RandomInt( from.z, to.z ) );
		if ( top - at.z > 8 && !Bubble( at, top, model, data.m_nHitBox, 8, random->RandomInt( -3, 3 ) ) )	// above the water they are gone at once
			return;
	}
}

static void Fizz( const Vector &mins, const Vector &maxs, int sprite, int count, float speed, float yaw )	// hw.dll 10014990
{
	const model_t *model = modelinfo->GetModel( sprite );
	for ( int i = 0; model && i <= count; i++ )
	{
		const Vector at( random->RandomFloat( mins.x, maxs.x ), random->RandomFloat( mins.y, maxs.y ), mins.z );
		if ( !Bubble( at, maxs.z, model, sprite, speed, DEG2RAD( yaw ) ) )
			return;
	}
}

static void Dots( const CEffectData &data )						// hw.dll 100678F0: R_RunParticleEffect
{
	static const unsigned char greys[] = { 0, 15, 31, 47, 63, 75, 91, 107 };	// palette 0 to 7
	CSmartPtr<CGnDots> dots = new CGnDots;
	dots->SetSortOrigin( data.m_vOrigin );
	for ( int i = 0; i < data.m_nDamageType; i++ )
	{
		SimpleParticle *dot = dots->AddSimpleParticle( ParticleMgr()->GetPMaterial( "native/white2" ), data.m_vOrigin + RandomVector( -8, 8 ), 0.1f * random->RandomInt( 0, 4 ) + 0.01f, 1 );
		if ( !dot )
			return;
		dot->m_vecVelocity = data.m_vStart * 15;
		dot->m_uchColor[0] = dot->m_uchColor[1] = dot->m_uchColor[2] = greys[random->RandomInt( 0, 7 )];
	}
}

static const char *const s_trailPictures[GN_PICTURES] = { "smoke", "laserbeam", "firebeam", "white2", "dmlsmoke", "xbeam1", "lgtning" };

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
		if ( data.m_nHitBox >= 0 && data.m_nHitBox < ARRAYSIZE( s_looks ) )
			AddTrail( data.entindex(), s_looks[data.m_nHitBox] );
		break;
	case GN_ROCKETEXPLOSION:
		Fireball( end, NULL, 0, 0, true );
		AddFlat( FIRE, end, normal, data.m_flScale, data.m_flMagnitude, 0 );
		break;
	case GN_CLUSTEREXPLOSION:
		Fireball( end, "sprites/kaboom.vmt", 3, 15, false );
		AddFlat( SPHERE, end, normal, 90, 3, 10, 240 );
		AddFlat( CYLINDER, end + Vector( 0, 0, 8 ), normal, 19, 1, 200 );	// 0.6 seconds
		break;
	case GN_EXPLOSION:
		Explosion( end, data.m_flScale, data.m_flMagnitude );
		break;
	case GN_SPHERE:
		AddFlat( SPHERE, end, normal, data.m_flRadius, data.m_flMagnitude, data.m_nHitBox, data.m_flScale );
		if ( data.m_fFlags & GN_SHOCKWAVE )						// as long as the sphere grows, half as far again
			AddFlat( CYLINDER, end + Vector( 0, 0, 8 ), normal, (int)( data.m_flRadius / ( data.m_flMagnitude * 3 ) ) * 3 + 1, 1, data.m_flRadius * 1.5f );
		if ( data.m_fFlags & GN_TRACERS )
			UserTracers( end, data.m_flRadius * 2.5f );
		if ( data.m_fFlags & GN_IMPLODES )
			Implosion( end, data.m_flRadius * 1.4f, 70, 1 );
		break;
	case GN_FIREBALL:
		{
			const char *picture = modelinfo->GetModelName( modelinfo->GetModel( data.m_nHitBox ) );
			if ( data.m_fFlags & GN_NOLIGHT )
				tempents->Sprite_Explode( tempents->DefaultSprite( end, data.m_nHitBox, data.m_flMagnitude ), data.m_flScale, 0 );
			else
				Fireball( end, picture, data.m_flScale, data.m_flMagnitude, false );
			if ( !( data.m_fFlags & GN_NOPARTICLES ) )
				Sparks( end );
			if ( !( data.m_fFlags & GN_NOSOUND ) )
				Explosion( end, 0, 0 );
		}
		break;
	case GN_IMPLOSION:
		Implosion( end, data.m_flRadius, data.m_nHitBox, data.m_flScale );
		break;
	case GN_FUNNEL:
		Funnel( end, data.m_nHitBox, data.m_fFlags != 0 );
		break;
	case GN_MODEL:
		{
			const model_t *model = modelinfo->GetModel( data.m_nHitBox );
			C_LocalTempEntity *part = model ? tempents->SpawnTempModel( model, end, QAngle( 0, data.m_vAngles.y, 0 ), data.m_vStart, data.m_flScale, FTENT_COLLIDEWORLD | FTENT_GRAVITY ) : NULL;
			if ( part )
				part->m_nBody = random->RandomInt( 0, MAX( modelinfo->GetModelFrameCount( model ) - 1, 0 ) );
		}
		break;
	case GN_FIZZ:
		Fizz( end, data.m_vStart, data.m_nHitBox, data.m_nDamageType, data.m_flMagnitude, data.m_vAngles.y );
		break;
	case GN_BUBBLES:
		Bubbles( data );
		break;
	case GN_BOTRING:
		AddFlat( BOTRING, end, Vector( 0, 0, -1 ), 4, 0, 6, 240 ).entity = data.entindex();
		break;
	case GN_OWNTRAIL:
		if ( data.m_nHitBox < GN_PICTURES )
		{
			const GnTrailLook look = { s_trailPictures[data.m_nHitBox], data.m_flMagnitude / 10, data.m_flRadius, data.m_vStart.x, data.m_vStart.y, data.m_vStart.z, data.m_flScale };
			AddTrail( data.entindex(), look, data.m_nAttachmentIndex );
		}
		break;
	case GN_PARTICLES:
		Dots( data );
		break;
	case GN_TANKSHELL:
	case GN_TANKROCKET:
		TankBlast( end, data.m_nColor == GN_TANKROCKET );
		break;
	case GN_SPARKS:
		SparkBurst( end );
		break;
	case GN_RICOCHET:
		tempents->RicochetSprite( end, const_cast<model_t *>( modelinfo->GetModel( modelinfo->GetModelIndex( "sprites/richo1.vmt" ) ) ), 0.1f, data.m_flScale );
		Ricochet( end, 1 );
		break;
	case GN_BULLET:
		Bullet( data );
		break;
	case GN_TRACER:
		Tracer( end, data.m_vStart );
		break;
	case GN_SHELLS:
		Shells( end, normal, data.m_nHitBox != 0 );
		break;
	case GN_GUNFIRE:
		Gunfire( data );
		break;
	case GN_BRASS:
		Brass( data.m_nHitBox ? "models/shellengine.mdl" : "models/shelltip.mdl", data.m_vOrigin, 0, data.m_vStart, BOUNCE_SHOTSHELL );
		break;
	case GN_SNIPERSHOT:
		SniperShot( data );
		break;
	case GN_BALLPOP:
		BallPop( data );
		break;
	case GN_KATAIMPACT:
		Light( end + normal * 16 - Vector( 0, 0, 8 ), 130, 0, 255, 255, 1, 80 );
		Mark( data, "scorch1" );
		AddFlip( KATA, end, normal, 130, 3, 12, 18 );
		break;
	case GN_CHEMRED:
		Mark( data, "cg_red" );
		break;
	case GN_CHEMGREEN:
		Mark( data, "cg_grn" );
		break;
	case GN_CHEMYELLOW:
		Mark( data, "cg_yel" );
		break;
	case GN_SPRAY:
		Spray( data.m_vOrigin, data.m_vStart / 100, data.m_nHitBox, data.m_nDamageType, data.m_flMagnitude, data.m_flScale );
		break;
	case GN_BLOODSPRITE:
		BloodSprite( data.m_vOrigin, data.m_nHitBox, data.m_flScale );
		break;
	case GN_HEAT:
		s_heat = data.m_nHitBox;
		break;
	case GN_SMOKE:
		{
			int i = s_flats.Count() - 1;						// of a rocket whose fire still burns?
			while ( i >= 0 && ( s_flats[i].kind != FIRE || ( s_flats[i].origin - end ).LengthSqr() > 64 * 64 ) )
				i--;
			if ( i >= 0 )
				AddFlat( FIRE_SMOKE, end, normal, data.m_flScale, data.m_flMagnitude, 0, random->RandomInt( 20, 35 ) );
			else
				Smoke( end, data.m_flScale, data.m_flMagnitude );
		}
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
// R_MuzzleFlash (hw.dll 10017200): the options are size and type, 31 is the second sprite at three tenths
static void MuzzleFlash( C_BaseAnimating *model, int attachment, const char *options )
{
	Vector position;
	QAngle turn;
	model->GetAttachment( attachment, position, turn );
	const int number = atoi( options ), kind = number % 10 % 3;
	const int sprite = modelinfo->GetModelIndex( VarArgs( "sprites/muzzleflash%d.vmt", kind + 1 ) );
	C_LocalTempEntity *flash = sprite < 0 ? NULL : tempents->DefaultSprite( position, sprite, 10 );
	if ( !flash )
		return;
	flash->m_flSpriteScale = number / 10 ? number / 10 * 0.1f : 0.5f;
	flash->m_flFrame = random->RandomInt( 0, MAX( modelinfo->GetModelFrameCount( modelinfo->GetModel( sprite ) ) - 1, 0 ) );
	flash->SetRenderMode( kRenderTransAdd );
	flash->SetRenderColor( 255, 255, 255, 255 );
	flash->SetLocalAnglesDim( Z_INDEX, random->RandomInt( 0, kind ? 359 : 20 ) );
	// 0.01 s in the original, which draws no more than 72 to 100 pictures a second: so it stands on the screen for one of them. With several hundred
	// pictures a second it could begin and end between two pictures of the screen. 1/60 s is the shortest that every screen shows.
	flash->die = gpGlobals->curtime + 1 / 60.0f;
}

bool GN_MuzzleEvent( C_BaseAnimating *model, int event, const char *options )	// from C_BaseAnimating::FireObsoleteEvent
{
	if ( !GN_Native() || event < 5001 || event > 5031 || event % 10 != 1 )
		return false;
	MuzzleFlash( model, ( event - 5001 ) / 10 + 1, options );
	return true;
}

// From C_BaseAnimating::DoInternalDrawModel: the model a second time, with the shell's texture and larger (C_GmModel::DrawShell)
void GN_DrawShell( C_BaseAnimating *model, DrawModelState_t &state, ModelRenderInfo_t &info, matrix3x4_t *bones )
{
	const CStudioHdr *hdr = model->GetModelPtr();
	const int skins = hdr ? hdr->numskinfamilies() / 3 : 0;
	if ( !skins )
		return;
	const color32 amount = model->GetRenderColor();
	const float color[3] = { amount.r / 255.0f, amount.g / 255.0f, amount.b / 255.0f };
	float oldColor[3];
	const float oldBlend = render->GetBlend();
	render->GetColorModulation( oldColor );
	const int skin = info.skin;
	info.skin = skins * 2 + skin % skins;
	render->SetColorModulation( color );
	render->SetBlend( MAX( amount.a, 1 ) / 255.0f );
	modelrender->DrawModelExecute( state, info, bones );
	info.skin = skin;
	render->SetColorModulation( oldColor );
	render->SetBlend( oldBlend );
}

class C_GnWeapon : public C_BaseHLCombatWeapon
{
	DECLARE_CLASS( C_GnWeapon, C_BaseHLCombatWeapon );
public:
	virtual void AddViewmodelBob( CBaseViewModel *model, Vector &origin, QAngle &angles )	// V_CalcNormalRefdef
	{
		extern float g_fMaxViewModelLag;
		g_fMaxViewModelLag = 0;								// it does not trail behind the view
		// The eyes, from which this starts, go up and down with the steps already, and so does the weapon in the original: once, not twice.
		// Its angles are those of the mouse and of the help in aiming (V_CalcGunAngle). The kick of a shot and the leaning only turn the view.
		// Up and down are the other way round for its models (hw.dll 1006EEE4).
		const float bob = GN_Bob();
		QAngle aim, shaken = vec3_angle;
		Vector forward, shift = vec3_origin;
		engine->GetViewAngles( aim );
		AngleVectors( aim, &forward );
		origin += forward * ( bob * 0.4f );
		origin.z -= 1;
		angles = aim + QAngle( bob * 0.3f - GM_AimHelp().x * 0.25f, GM_AimHelp().y - bob * 0.5f, -bob );
		vieweffects->ApplyShake( shift, shaken, 1 );			// nine tenths of what shakes the view; CalcViewModelView adds the last one
		origin -= shift * 0.2f;
		angles += shaken * 0.8f;
	}
	virtual bool OnFireEvent( C_BaseViewModel *model, const Vector &origin, const QAngle &angles, int event, const char *options )
	{
		if ( event != 5001 && event != 5011 )
			return BaseClass::OnFireEvent( model, origin, angles, event, options );
		MuzzleFlash( model, event == 5001 ? 1 : 2, options );
		return true;
	}
	virtual void ViewModelDrawn( C_BaseViewModel *model )	// kRenderFxGlowShell: see C_GmModel::DrawShell
	{
		BaseClass::ViewModelDrawn( model );
		const CStudioHdr *hdr = s_heat ? model->GetModelPtr() : NULL;
		const int skins = hdr ? hdr->numskinfamilies() / 3 : 0, skin = model->m_nSkin;
		if ( !skins )
			return;
		static const float colors[2][3] = { { 1, 100 / 255.0f, 0 }, { 100 / 255.0f, 100 / 255.0f, 1 } };
		float oldColor[3];
		const float oldBlend = render->GetBlend();
		render->GetColorModulation( oldColor );
		model->m_nSkin = skins * 2 + skin % skins;
		render->SetColorModulation( colors[s_heat - 1] );
		render->SetBlend( 60 / 255.0f );
		model->C_BaseAnimating::DrawModel( STUDIO_RENDER );
		model->m_nSkin = skin;
		render->SetColorModulation( oldColor );
		render->SetBlend( oldBlend );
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
GN_CLIENT_WEAPON( weapon_dmlGrenade, C_WeaponDmlGrenade, CWeaponDmlGrenade, DT_WeaponDmlGrenade )
GN_CLIENT_WEAPON( weapon_shotgun, C_WeaponShotgun_, CWeaponShotgun_, DT_WeaponShotgun_ )
GN_CLIENT_WEAPON( weapon_minigun, C_WeaponMinigun, CWeaponMinigun, DT_WeaponMinigun )
GN_CLIENT_WEAPON( weapon_beamgun, C_WeaponBeamGun, CWeaponBeamGun, DT_WeaponBeamGun )
GN_CLIENT_WEAPON( weapon_SPchemicalgun, C_WeaponChemicalGun, CWeaponChemicalGun, DT_WeaponChemicalGun )
GN_CLIENT_WEAPON( weapon_fists, C_WeaponFists, CWeaponFists, DT_WeaponFists )
GN_CLIENT_WEAPON( weapon_aicore, C_WeaponAiCore, CWeaponAiCore, DT_WeaponAiCore )
GN_CLIENT_WEAPON( cust_2GaussPistolSniper, C_GnSniperCase, CGnSniperCase, DT_GnSniperCase )
GN_CLIENT_WEAPON( cust_2MinigunCooled, C_GnCoolers, CGnCoolers, DT_GnCoolers )
