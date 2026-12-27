// Bullets as one sees and hears them: ev_hldm.cpp, and TE_GUNSHOTDECAL. The damage is up to who shoots.
#include "cbase.h"
#include "te_effect_dispatch.h"
#include "gunman/native/gn_native.h"
#include "gn_level.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static void Send( GnEffect effect, const Vector &at, const Vector &normal, int parts, CBaseEntity *hit )
{
	CEffectData data;
	data.m_nColor = effect;
	data.m_vOrigin = at;
	data.m_vNormal = normal;
	data.m_vStart = normal;
	data.m_nHitBox = parts;
	data.m_nDamageType = hit ? hit->entindex() : 0;
	data.m_fFlags = parts & GN_BULLET_MARK ? GN_HIT_BRUSH | GN_HIT_DECAL : 0;
	CDisablePredictionFiltering all;
	DispatchEffect( "GnGauss", data );
}

static bool Marks( const trace_t &tr )
{
	return tr.fraction != 1 && tr.m_pEnt && tr.m_pEnt->IsBSPModel() && !( tr.surface.flags & SURF_SKY );
}

void GN_ShowGunshot( const trace_t &tr )
{
	if ( Marks( tr ) )
		Send( GN_BULLET, tr.endpos, tr.plane.normal, GN_BULLET_DOTS | GN_BULLET_SOUND | ( tr.m_pEnt->GetRenderMode() == kRenderNormal ? GN_BULLET_MARK : 0 ), tr.m_pEnt );
}

struct GnImpact { char type; const char *format; int count; float volume; };
static const GnImpact s_impacts[] =							// EV_HLDM_PlayTextureSound
{
	{ 'C', "player/pl_step%d.wav", 2, 0.9f }, { 'M', "player/pl_metal%d.wav", 2, 0.9f }, { 'D', "player/pl_dirt%d.wav", 3, 0.9f },
	{ 'V', "player/pl_duct%d.wav", 1, 0.5f }, { 'W', "player/pl_grate%d.wav", 2, 0.9f },		// sic: grate for wood and wood for grates
	{ 'T', "player/pl_tile%d.wav", 4, 0.8f }, { 'S', "player/pl_slosh%d.wav", 4, 0.9f }, { 'G', "debris/wood%d.wav", 3, 0.9f },
	{ 'Y', "debris/glass%d.wav", 3, 0.8f }, { 'P', "debris/glass%d.wav", 3, 0.8f }, { 'F', "weapons/bullet_hit%d.wav", 2, 1 },
};

static const char *FileOf( const GnImpact &impact, int number )
{
	return UTIL_VarArgs( impact.format, impact.type == 'W' && number == 2 ? 4 : number );	// pl_grate1 and 4
}

void GN_PrecacheBullets()
{
	for ( int i = 0; i < ARRAYSIZE( s_impacts ); i++ )
		for ( int n = 1; n <= s_impacts[i].count; n++ )
			CBaseEntity::PrecacheSound( FileOf( s_impacts[i], n ) );
	for ( int i = 1; i <= 5; i++ )
	{
		CBaseEntity::PrecacheSound( UTIL_VarArgs( "weapons/ric%d.wav", i ) );
		engine->PrecacheDecal( UTIL_VarArgs( "decals/gunman/shot%d", i ) );
	}
	CBaseEntity::PrecacheModel( "models/shell.mdl" );
}

// EV_HLDM_FireBullets: the client of the original traces the shot once more, with a spread of its own
void GN_ShowBullet( CBaseEntity *shooter, const Vector &from, const Vector &to, bool tracer )
{
	trace_t tr;
	UTIL_TraceLine( from, to, MASK_SHOT, shooter, COLLISION_GROUP_NONE, &tr );
	if ( tracer )												// then nothing else
	{
		Send( GN_TRACER, from, tr.endpos - from, 0, NULL );
		return;
	}
	if ( tr.fraction == 1 || !tr.m_pEnt || tr.surface.flags & SURF_SKY )
		return;
	const char type = tr.m_pEnt->IsPlayer() ? 'F' : tr.m_pEnt->IsWorld() ? GN_TextureType( tr.surface.name ) : 0;
	const GnImpact *impact = s_impacts;
	for ( int i = 0; i < ARRAYSIZE( s_impacts ); i++ )
		if ( s_impacts[i].type == type )
			impact = &s_impacts[i];
	CPASAttenuationFilter filter( tr.endpos, ATTN_TO_SNDLVL( 0.8f ) );
	EmitSound_t sound;
	sound.m_nChannel = CHAN_STATIC;
	sound.m_pSoundName = FileOf( *impact, random->RandomInt( 1, impact->count ) );
	sound.m_flVolume = impact->volume;
	sound.m_SoundLevel = ATTN_TO_SNDLVL( type == 'F' ? 1 : 0.8f );
	sound.m_nPitch = 96 + random->RandomInt( 0, 15 );
	sound.m_pOrigin = &tr.endpos;
	CBaseEntity::EmitSound( filter, 0, sound );
	int parts = 0;												// EV_HLDM_TextureEffect
	if ( tr.m_pEnt->IsBSPModel() )
	{
		const char texture = GN_TextureType( tr.surface.name );
		parts = texture == 'M' ? GN_BULLET_SPARKS : !texture || texture == 'C' ? GN_BULLET_FLAME | GN_BULLET_DOTS : 0;
		parts |= GN_BULLET_SOUND | ( tr.m_pEnt->GetRenderMode() == kRenderNormal ? GN_BULLET_MARK : 0 );
	}
	if ( parts )
		Send( GN_BULLET, tr.endpos, tr.plane.normal, parts, tr.m_pEnt );
}

void GN_ShowShells( const Vector &from, const Vector &dir ) { Send( GN_SHELLS, from, dir, 0, NULL ); }
