// The effects of the original engine in Source: goldsrc/gm_clienteffects.cpp decides what there is, this shows it.
// Pictures in the world are drawn by gm_hud_draw.cpp, models and their light by gm_model.cpp.
#include "cbase.h"
#include "gm_hud.h"
#include "gunman/gm_link.h"
#include "engine/IEngineSound.h"
#include "engine/ivmodelinfo.h"
#include "iefx.h"
#include "dlight.h"
#include "view.h"
#include "iviewrender.h"
#include "view_shared.h"
#include "model_types.h"
#include "cliententitylist.h"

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
// On the walls. The original adds "radius - distance" to the 0 to 255 of the light map, times the colour; Source's own moving
// light has another falloff, but is as bright in the middle. The numbers are those of GM_SetLamp, whose radius is 80.
static void LightWalls( const GmEffectLight &l )
{
	dlight_t *light = effects->CL_AllocDlight( 100 + l.slot );
	float linear[3], most = 0;
	for ( int i = 0; i < 3; i++ )
	{
		linear[i] = 0.5f * powf( l.color[i] / 255.0f * MIN( l.radius, 255.0f ) / 80, 2.2f );
		most = MAX( most, linear[i] );
	}
	int exponent = 0;
	while ( most > 1 )
	{
		most *= 0.5f;
		exponent++;
	}
	while ( most > 0 && most <= 0.5f && exponent > -30 )
	{
		most *= 2;
		exponent--;
	}
	const float scale = 255 * powf( 2, -exponent );
	light->flags = DLIGHT_NO_MODEL_ILLUMINATION;
	light->origin.Init( l.origin[0], l.origin[1], l.origin[2] );
	light->radius = l.radius;
	light->color.r = (byte)MIN( linear[0] * scale, 255.0f );
	light->color.g = (byte)MIN( linear[1] * scale, 255.0f );
	light->color.b = (byte)MIN( linear[2] * scale, 255.0f );
	light->color.exponent = exponent;
	light->die = gpGlobals->curtime + 0.1f;
}

static void ShowLights( const GmEffectLight *lights, int count )
{
	static bool was[32];
	bool is[32] = { false };
	for ( int i = 0; i < count; i++ )
	{
		if ( lights[i].slot >= 32 )
			continue;
		LightWalls( lights[i] );
		is[lights[i].slot] = true;
	}
	for ( int i = 0; i < 32; i++ )
	{
		if ( was[i] && !is[i] )
		{
			dlight_t *light = effects->CL_AllocDlight( 100 + i );
			light->radius = 0;
			light->die = gpGlobals->curtime;
		}
		was[i] = is[i];
	}
	GM_SetModelLights( lights, count );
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
	host.ShowLights = ShowLights;
	host.Decal = Decal;
	host.PlaySoundAt = PlaySoundAt;
	host.StopSound = StopSound;
}

//-----------------------------------------------------------------------------
// Hook in viewrender.cpp, at the end of CRendering3dView::DrawTranslucentRenderables
//-----------------------------------------------------------------------------
void GM_DrawEffects()
{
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
