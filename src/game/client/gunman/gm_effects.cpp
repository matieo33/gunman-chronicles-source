// The effects of the original engine in Source: goldsrc/gm_clienteffects.cpp decides what there is, this shows it.
// Pictures in the world are drawn by gm_hud_draw.cpp, models and their light by gm_model.cpp.
#include "cbase.h"
#include "gm_hud.h"
#include "gunman/gm_link.h"
#include "engine/IEngineSound.h"
#include "engine/ivmodelinfo.h"
#include "iefx.h"
#include "gm_proxy.h"
#include "filesystem.h"
#include "utldict.h"
#include "materialsystem/imesh.h"
#include "view.h"
#include "iviewrender.h"
#include "view_shared.h"
#include "model_types.h"
#include "cliententitylist.h"
#include "gunman/native/gn_native.h"

#define WIN32_LEAN_AND_MEAN
#undef PlaySound
#include <windows.h>
#undef PlaySound

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static const GmLink *s_link;
static GmShownIndexFunction s_shownIndex;

const GmLink *GM_Link()
{
	if ( !s_link )
	{
		HMODULE server = GetModuleHandleA( "server.dll" );
		GmLinkFunction function = server ? (GmLinkFunction)GetProcAddress( server, GM_LINK_FUNCTION ) : NULL;
		s_shownIndex = server ? (GmShownIndexFunction)GetProcAddress( server, GM_SHOWNINDEX_FUNCTION ) : NULL;
		s_link = function && s_shownIndex ? function() : NULL;
		if ( s_link && s_link->version != GM_LINK_VERSION )
			s_link = NULL;
	}
	return s_link;
}

static int ShownIndex( int entity )
{
	return entity > 0 && GM_Link() ? s_shownIndex( entity ) : 0;
}

bool GM_ShownPoints( C_BaseEntity *entity, GmShown &out )		// where its attachments are. False: it has none
{
	const Vector origin = entity->GetAbsOrigin();
	const QAngle angles = entity->GetAbsAngles();
	for ( int i = 0; i < 3; i++ )
	{
		out.origin[i] = origin[i];
		out.angles[i] = angles[i];
	}
	bool any = false;
	for ( int i = 0; i < 4; i++ )
	{
		Vector at;
		QAngle turned;
		if ( entity->GetBaseAnimating() && entity->GetAttachment( i + 1, at, turned ) )
			any = true;
		else
			at = origin;
		for ( int k = 0; k < 3; k++ )
			out.attachment[i][k] = at[k];
	}
	return any;
}

bool GM_ShownEntity_( int index, GmShown &out )
{
	if ( index == 0 )
	{
		C_BaseEntity *hand = GM_ViewModel();
		return hand && GM_ShownPoints( hand, out );
	}
	const int shown = index == 1 ? 0 : ShownIndex( index );		// the player is known from GmClientState
	C_BaseEntity *entity = shown ? ClientEntityList().GetEnt( shown ) : NULL;
	if ( !entity || entity->IsDormant() )
		return false;
	GM_ShownPoints( entity, out );
	return true;
}

//-----------------------------------------------------------------------------
// Lights
//-----------------------------------------------------------------------------
// On the walls. The original adds the light to the light map, which is multiplied with the texture on the screen. So the same
// comes out when the texture times the added light is added to the picture, as colours of the screen (see gm_hud_draw.cpp).
// Source's own moving light cannot do it: it is bright in a small spot and then fades with the square of the distance.
static CUtlDict<IMaterial *, int> s_walls;
struct GmFog { int color[3], density; };
static CUtlDict<GmFog, int> s_liquids;								// what each of them looks like from inside

enum { WALL_ADD, WALL_BLEND, WALL_SOLID };
static IMaterial *WallMaterial( const char *texture, int way = WALL_ADD )
{
	char name[MAX_PATH] = "gunman/", path[MAX_PATH];
	Q_strncat( name, texture, sizeof( name ), 16 );
	Q_strlower( name );
	char key[MAX_PATH];
	Q_snprintf( key, sizeof( key ), "%s@%d", name, way );
	const int found = s_walls.Find( key );
	if ( found != s_walls.InvalidIndex() )
		return s_walls[found];
	const char first = name[7];										// the file names of tools/convert/bsp_to_source.py
	const char *word = first == '{' ? "mask_" : first == '+' ? "anim_" : first == '~' ? "glow_" : first == '!' ? "liquid_" : "";
	Q_snprintf( path, sizeof( path ), "gunman/%s%s", word, name + ( *word ? 8 : 7 ) );
	KeyValues *values = new KeyValues( "UnlitGeneric" );
	values->SetString( "$basetexture", path );
	static const char *on[] = { "$gammacolorread", "$linearwrite", "$vertexcolor", "$nocull", "$vertexalpha", "$translucent", "$additive", "$decal" };
	for ( int i = 0; i < ARRAYSIZE( on ) - ( way == WALL_ADD ? 0 : way == WALL_BLEND ? 2 : 4 ); i++ )
		values->SetInt( on[i], 1 );
	KeyValues *wall = new KeyValues( "" );
	char file[MAX_PATH];
	Q_snprintf( file, sizeof( file ), "materials/%s.vmt", path );
	if ( wall->LoadFromFile( filesystem, file, "GAME" ) )
	{
		if ( wall->FindKey( "Proxies" ) )
			values->AddSubKey( wall->FindKey( "Proxies" )->MakeCopy() );	// the frame of the texture
		GmFog fog;
		if ( first == '!' && s_liquids.Find( texture ) == s_liquids.InvalidIndex()
			&& sscanf( wall->GetString( "$gunmanfog" ), "%d %d %d %d", &fog.color[0], &fog.color[1], &fog.color[2], &fog.density ) == 4 )
			s_liquids.Insert( texture, fog );
	}
	wall->deleteThis();
	Q_snprintf( path, sizeof( path ), "__gunman_wall%d", s_walls.Count() );
	IMaterial *material = g_pMaterialSystem->CreateMaterial( path, values );
	s_walls.Insert( key, material );
	return material;
}

static void DrawWall( const char *texture, const GmLitVertex *v, int count, void *entity )
{
	CMatRenderContextPtr context( g_pMaterialSystem );
	context->Bind( WallMaterial( texture ), entity );
	IMesh *mesh = context->GetDynamicMesh();
	CMeshBuilder builder;
	builder.Begin( mesh, MATERIAL_TRIANGLES, count / 3 );
	for ( int i = 0; i < count; i++, v++ )
	{
		builder.Position3fv( v->pos );
		builder.TexCoord2f( 0, v->u, v->v );
		builder.Color4ubv( v->color );
		builder.AdvanceVertex();
	}
	builder.End();
	mesh->Draw();
}

// RenderableToWorldTransform is empty for an entity that has never moved from 0 0 0, as most walls have not
static matrix3x4_t Place( C_BaseEntity *entity )
{
	matrix3x4_t place;
	AngleMatrix( entity->GetRenderAngles(), entity->GetRenderOrigin(), place );
	return place;
}

// R_SetupGL and its neighbours (1002EF81): with the eyes under water there is fog from the eye on, in the colour of the liquid
// that was drawn last (1003736C), whichever that was
static GmFog s_fog;
bool GM_WaterFog( float *color, float &start, float &end )
{
	if ( GM_WaterLevel() <= 2 )
		return false;
	for ( int i = 0; i < 3; i++ )
		color[i] = s_fog.color[i] / 255.0f;
	start = 0;
	end = 1536 - 4 * s_fog.density;
	return true;
}

struct GmWaterLook { int way; unsigned char color, alpha; void *entity; };
static void DrawWaterWall( const char *texture, const GmLitVertex *v, int count, void *data )
{
	const GmWaterLook &look = *(const GmWaterLook *)data;
	CMatRenderContextPtr context( g_pMaterialSystem );
	context->Bind( WallMaterial( texture, look.way ), look.entity );
	bool seen = true;
	if ( !look.entity )													// of the world only what is in sight counts
	{
		Vector low, high;
		ClearBounds( low, high );
		for ( int i = 0; i < count; i++ )
			AddPointToBounds( Vector( v[i].pos[0], v[i].pos[1], v[i].pos[2] ), low, high );
		seen = engine->IsBoxVisible( low, high ) && !engine->CullBox( low, high );
	}
	const int liquid = s_liquids.Find( texture );
	if ( seen && liquid != s_liquids.InvalidIndex() )
		s_fog = s_liquids[liquid];
	IMesh *mesh = context->GetDynamicMesh();
	CMeshBuilder builder;
	builder.Begin( mesh, MATERIAL_TRIANGLES, count / 3 );
	for ( int i = 0; i < count; i++, v++ )
	{
		builder.Position3fv( v->pos );
		builder.TexCoord2f( 0, v->u, v->v );
		builder.Color4ub( look.color, look.color, look.color, look.alpha );
		builder.AdvanceVertex();
	}
	builder.End();
	mesh->Draw();
}

void GM_DrawWater( C_BaseEntity *entity, bool adds, float wave )
{
	GmWaterLook look = { WALL_SOLID, 255, 255, NULL };
	const Vector eye = CurrentViewOrigin();
	if ( !entity )
	{
		GM_Water( 0, eye, eye.z, 0, 0, DrawWaterWall, &look );
		return;
	}
	const char *name = entity->GetModel() ? modelinfo->GetModelName( entity->GetModel() ) : "";
	if ( name[0] != '*' )
		return;
	const int amount = entity->GetRenderColor().a;
	if ( adds )
	{
		look.way = WALL_ADD;
		look.color = amount;
	}
	else if ( entity->GetRenderMode() != kRenderNormal )
	{
		look.way = WALL_BLEND;
		look.alpha = amount;
	}
	look.entity = entity->GetClientRenderable();
	GM_BeginDrawWorld();
	CMatRenderContextPtr context( g_pMaterialSystem );
	context->MatrixMode( MATERIAL_MODEL );
	context->PushMatrix();
	context->LoadMatrix( Place( entity ) );
	GM_Water( atoi( name + 1 ), eye, eye.z, entity->GetRenderOrigin().z, wave, DrawWaterWall, &look );
	context->MatrixMode( MATERIAL_MODEL );
	context->PopMatrix();
	GM_EndDrawWorld();
}

// The far end of the view is that of the map (1002F287). False: Source's own
bool GM_ZFar( float &distance )
{
	const CGmLight *map = GM_MapLight();
	if ( map )
		distance = map->Range();
	return map != NULL;
}

// R_DrawSkyBox (10038A66). The original draws the sky as a box as large as the view is deep, and the box hides what is behind it.
// Source's own sky, which is already there, lies behind everything. Where both are drawn they are the same picture.
static ConVar gunman_skybox( "gunman_skybox", "1", FCVAR_CHEAT | FCVAR_HIDDEN );
static void DrawSky( const Vector &eye )
{
	const CGmLight *map = GM_MapLight();
	const CViewSetup *setup = view->GetPlayerViewSetup();
	if ( !map || !setup || !gunman_skybox.GetBool() )
		return;
	const float tanx = tanf( DEG2RAD( setup->fov ) * 0.5f );
	const float tany = tanx / ( setup->m_flAspectRatio ? setup->m_flAspectRatio : (float)setup->width / setup->height );
	const Vector forward = CurrentViewForward(), right = CurrentViewRight(), up = CurrentViewUp();
	const Vector sides[4] = { forward * tanx + right, forward * tanx - right, forward * tany + up, forward * tany - up };
	float frustum[4][3];
	for ( int i = 0; i < 4; i++ )
		sides[i].CopyToArray( frustum[i] );
	GmSky sky;
	if ( !map->Sky( eye.Base(), frustum, sky ) )
		return;

	static IMaterial *materials[6];
	static char made[sizeof( sky.name )];
	if ( !materials[0] || Q_strcmp( made, sky.name ) )
	{
		static const char *names[6] = { "rt", "lf", "bk", "ft", "up", "dn" };		// 100DC820
		for ( int i = 0; i < 6; i++ )
		{
			char path[MAX_PATH];
			if ( materials[i] )
				materials[i]->DecrementReferenceCount();
			KeyValues *values = new KeyValues( "UnlitGeneric" );
			Q_snprintf( path, sizeof( path ), "skybox/%s%s", sky.name, names[i] );
			values->SetString( "$basetexture", path );
			values->SetInt( "$nofog", 1 );
			values->SetInt( "$nocull", 1 );
			Q_snprintf( path, sizeof( path ), "__gunman_sky_%s%s", sky.name, names[i] );
			materials[i] = g_pMaterialSystem->CreateMaterial( path, values );
			materials[i]->IncrementReferenceCount();
		}
		Q_strncpy( made, sky.name, sizeof( made ) );
	}

	static const int toVector[6][3] = { { 3, -1, 2 }, { -3, 1, 2 }, { 1, 3, 2 }, { -1, -3, 2 }, { -2, -1, 3 }, { 2, -1, -3 } };	// 100DC790
	CMatRenderContextPtr context( g_pMaterialSystem );
	for ( int side = 0; side < 6; side++ )
	{
		if ( sky.low[side][0] >= sky.high[side][0] || sky.low[side][1] >= sky.high[side][1] )
			continue;
		context->Bind( materials[side] );
		IMesh *mesh = context->GetDynamicMesh();
		CMeshBuilder builder;
		builder.Begin( mesh, MATERIAL_QUADS, 1 );
		for ( int i = 0; i < 4; i++ )
		{
			// EmitSkyVertex (100388C6)
			const float s = clamp( i < 2 ? sky.low[side][0] : sky.high[side][0], -1.0f, 1.0f );
			const float t = clamp( i == 0 || i == 3 ? sky.low[side][1] : sky.high[side][1], -1.0f, 1.0f );
			const float at[3] = { s * sky.size, t * sky.size, sky.size };
			Vector place;
			for ( int k = 0; k < 3; k++ )
			{
				const int from = toVector[side][k];
				place[k] = eye[k] + ( from < 0 ? -at[-from - 1] : at[from - 1] );
			}
			builder.Position3fv( place.Base() );
			builder.TexCoord2f( 0, clamp( ( s + 1 ) * 0.5f, 1.0f / 512, 511.0f / 512 ), 1 - clamp( ( t + 1 ) * 0.5f, 1.0f / 512, 511.0f / 512 ) );
			builder.AdvanceVertex();
		}
		builder.End();
		mesh->Draw();
	}
}

// After everything opaque, before what one can look through
void GM_DrawWallLights()
{
	if ( !engine->IsInGame() )
		return;
	const Vector eye = CurrentViewOrigin();
	GM_BeginDrawWorld();
	DrawSky( eye );
	GM_DrawWater( NULL );
	GM_LightWalls( 0, vec3_origin, eye, DrawWall, NULL );
	CMatRenderContextPtr context( g_pMaterialSystem );
	CUtlVector<C_BaseEntity *> brushes;
	for ( int i = 0; i < GM_BrushCount(); i++ )
		brushes.AddToTail( GM_Brush( i ) );
	if ( GN_Native() )													// there they are Source's own entities
		for ( ClientEntityHandle_t h = ClientEntityList().FirstHandle(); h != ClientEntityList().InvalidHandle(); h = ClientEntityList().NextHandle( h ) )
		{
			C_BaseEntity *entity = ClientEntityList().GetBaseEntityFromHandle( h );
			if ( entity && entity->GetModel() && entity->index > 0 && modelinfo->GetModelType( entity->GetModel() ) == mod_brush )
				brushes.AddToTail( entity );
		}
	for ( int i = 0; i < brushes.Count(); i++ )
	{
		C_BaseEntity *brush = brushes[i];
		const char *name = brush->GetModel() ? modelinfo->GetModelName( brush->GetModel() ) : "";
		if ( name[0] != '*' || !brush->ShouldDraw() || brush->IsDormant() || brush->GetRenderMode() != kRenderNormal )
			continue;														// the others are drawn without light
		const matrix3x4_t place = Place( brush );
		Vector local;
		VectorITransform( eye, place, local );
		context->MatrixMode( MATERIAL_MODEL );
		context->PushMatrix();
		context->LoadMatrix( place );
		// 10031F1E: only the place of the entity counts, not that it is turned
		GM_LightWalls( atoi( name + 1 ), brush->GetRenderOrigin(), local, DrawWall, brush->GetClientRenderable() );
		context->MatrixMode( MATERIAL_MODEL );
		context->PopMatrix();
	}
	GM_EndDrawWorld();
}

//-----------------------------------------------------------------------------
// Decals: materials made from decals.wad by tools/convert/decals_to_source.py
//-----------------------------------------------------------------------------
void GM_Decal( const char *name, int entity, const float *position, bool ofmap )
{
	enum { PERMANENT = 0x01, DONTSAVE = 0x800 };				// FDECAL_... of the engine; the first is in c_te_bspdecal.cpp too
	char path[64];
	if ( name[0] == '{' )
		name++;
	Q_snprintf( path, sizeof( path ), "decals/gunman/%s", name );
	Q_strlower( path );
	const int index = effects->Draw_DecalIndexFromName( path );
	const int shown = entity == 0 ? 0 : ShownIndex( entity );
	C_BaseEntity *on = entity == 0 || shown ? ClientEntityList().GetEnt( shown ) : NULL;
	if ( index < 0 || !on || !on->GetModel() || modelinfo->GetModelType( on->GetModel() ) != mod_brush )
		return;
	effects->DecalShoot( index, shown, on->GetModel(), on->GetAbsOrigin(), on->GetAbsAngles(),
		Vector( position[0], position[1], position[2] ), NULL, ofmap ? PERMANENT | DONTSAVE : 0 );
}
static void Decal( const char *name, int entity, const float *position, bool ofmap ) { GM_Decal( name, entity, position, ofmap ); }

//-----------------------------------------------------------------------------
// Sounds
//-----------------------------------------------------------------------------
static void PlaySoundAt( int entity, const float *origin, int channel, const char *sample, float volume, float attenuation, int flags, int pitch )
{
	enum { STOP = 1 << 5, VOLUME = 1 << 6, PITCH = 1 << 7 };				// as in server/gunman/gm_host.cpp
	const int to = SND_SHOULDPAUSE | ( flags & STOP ? SND_STOP : 0 ) | ( flags & VOLUME ? SND_CHANGE_VOL : 0 ) | ( flags & PITCH ? SND_CHANGE_PITCH : 0 );
	const Vector at( origin[0], origin[1], origin[2] );
	// Those of nobody (-1) do not cut each other off
	const int from = entity == 1 ? engine->GetLocalPlayer() : ShownIndex( entity );
	CLocalPlayerFilter filter;
	enginesound->EmitSound( filter, from, entity > 0 ? channel : CHAN_STATIC, sample, clamp( volume, 0.0f, 1.0f ), ATTN_TO_SNDLVL( attenuation ), to, pitch, 0, &at );
}

static void StopSound( int entity, int channel, const char *sample )
{
	const int from = entity == 1 ? engine->GetLocalPlayer() : ShownIndex( entity );
	if ( sample )
		enginesound->StopSound( from, channel, sample );
}

void GM_FillEffectHost( GmClientHost &host )
{
	host.Link = GM_Link;
	host.ShownEntity = GM_ShownEntity_;
	host.DrawWorld = GM_DrawWorld;
	host.ShowModels = GM_ShowEffectModels;
	host.ShowLights = GM_SetModelLights;
	host.Decal = Decal;
	host.PlaySoundAt = PlaySoundAt;
	host.StopSound = StopSound;
}

//-----------------------------------------------------------------------------
// Hook in viewrender.cpp, at the end of CRendering3dView::DrawTranslucentRenderables
//-----------------------------------------------------------------------------
void GM_DrawEffects()
{
	extern void GN_DrawEffects();
	GN_DrawEffects();										// the native trial
	const GmClientEngine *client = GM_Client();
	const CViewSetup *setup = view->GetPlayerViewSetup();
	if ( !client || !engine->IsInGame() || !setup )
		return;
	GmDrawView out;
	const Vector origin = CurrentViewOrigin(), forward = CurrentViewForward(), right = CurrentViewRight(), up = CurrentViewUp();
	for ( int i = 0; i < 3; i++ )
	{
		out.origin[i] = origin[i];
		out.forward[i] = forward[i];
		out.right[i] = right[i];
		out.up[i] = up[i];
	}
	out.tanx = tanf( DEG2RAD( setup->fov ) * 0.5f );
	out.tany = out.tanx / ( setup->m_flAspectRatio ? setup->m_flAspectRatio : (float)setup->width / setup->height );
	GM_BeginDrawWorld();
	client->DrawEffects( out );
	GM_EndDrawWorld();
}
