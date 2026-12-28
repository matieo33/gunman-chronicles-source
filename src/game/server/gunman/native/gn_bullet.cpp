// Bullets as one sees and hears them: ev_hldm.cpp, and TE_GUNSHOTDECAL. The damage is up to who shoots.
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "te_effect_dispatch.h"
#include "gunman/native/gn_native.h"
#include "gn_level.h"
#include "gn_gauss.h"
#include "gn_monster.h"
#include "gn_weapon.h"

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
	static const char *const models[] = { "models/shell.mdl", "models/smallwoodgib.mdl", "sprites/wallpuff.vmt", "sprites/bulletpuff.vmt" };
	for ( int i = 0; i < ARRAYSIZE( models ); i++ )
		CBaseEntity::PrecacheModel( models[i] );
	CBaseEntity::PrecacheSound( "buttons/spark5.wav" );
	CBaseEntity::PrecacheSound( "buttons/spark6.wav" );
}

// EV_HLDM_FireBullets: the client of the original traces the shot once more, with a spread of its own
static void SoundAt( const Vector &at, const char *file, float volume, float attenuation, int pitch )
{
	CPASAttenuationFilter filter( at, ATTN_TO_SNDLVL( attenuation ) );
	EmitSound_t sound;
	sound.m_nChannel = CHAN_STATIC;
	sound.m_pSoundName = file;
	sound.m_flVolume = volume;
	sound.m_SoundLevel = ATTN_TO_SNDLVL( attenuation );
	sound.m_nPitch = pitch;
	sound.m_pOrigin = &at;
	CBaseEntity::EmitSound( filter, 0, sound );
}

static const GnImpact &Impact( char type )
{
	for ( int i = 0; i < ARRAYSIZE( s_impacts ); i++ )
		if ( s_impacts[i].type == type )
			return s_impacts[i];
	return s_impacts[0];
}

Vector GN_ShowBullet( CBaseEntity *shooter, const Vector &from, const Vector &to, bool tracer, bool sound )
{
	trace_t tr;
	UTIL_TraceLine( from, to, MASK_SHOT, shooter, COLLISION_GROUP_NONE, &tr );
	if ( !shooter->IsPlayer() )									// his own come from GN_FireBullets
		UTIL_BubbleTrail( from, tr.endpos, ( tr.endpos - from ).Length() / 64 );
	if ( tracer )												// then nothing else
	{
		Send( GN_TRACER, from, tr.endpos - from, 0, NULL );
		return tr.endpos;
	}
	if ( tr.fraction == 1 || !tr.m_pEnt || tr.surface.flags & SURF_SKY )
		return tr.endpos;
	const char type = tr.m_pEnt->IsPlayer() ? 'F' : tr.m_pEnt->IsWorld() ? GN_TextureType( tr.surface.name ) : 0;
	const GnImpact &impact = Impact( type );
	if ( sound )
		SoundAt( tr.endpos, FileOf( impact, random->RandomInt( 1, impact.count ) ), impact.volume, type == 'F' ? 1 : 0.8f, 96 + random->RandomInt( 0, 15 ) );
	int parts = 0;												// EV_HLDM_TextureEffect
	if ( tr.m_pEnt->IsBSPModel() )
	{
		const char texture = GN_TextureType( tr.surface.name );
		parts = texture == 'M' ? GN_BULLET_SPARKS : !texture || texture == 'C' ? GN_BULLET_FLAME | GN_BULLET_DOTS :
			texture == 'G' ? GN_BULLET_CHIPS : texture == 'V' || texture == 'T' ? GN_BULLET_PUFF : 0;
		parts |= GN_BULLET_SOUND | ( tr.m_pEnt->GetRenderMode() == kRenderNormal ? GN_BULLET_MARK : 0 );
	}
	if ( parts )
		Send( GN_BULLET, tr.endpos, tr.plane.normal, parts, tr.m_pEnt );
	return tr.endpos;
}

void GN_ShowBullets( CBasePlayer *player, int count, float cone, float range, bool minigun )
{
	Vector forward, right, up;
	AngleVectors( player->EyeAngles(), &forward, &right, &up );		// without the kick
	const Vector from = player->Weapon_ShootPosition();
	for ( int i = 0; i < count; i++ )
	{
		const Vector end = GN_ShowBullet( player, from, from + GN_Spread( forward, right, up, cone ) * range, false, minigun );
		const Vector muzzle = from + Vector( 0, 0, -4 ) + right * 2 + forward * 16;		// EV_HLDM_CheckTracer
		if ( minigun )
			Send( GN_TRACER, muzzle, end - muzzle, 0, NULL );
	}
}

QAngle GN_FireBullets( CBasePlayer *player, int count, float cone, float range, float damage )
{
	const QAngle aim = GN_Autoaim( player, 0.0871557427f );			// AUTOAIM_5DEGREES
	Vector forward, right, up;
	AngleVectors( aim, &forward, &right, &up );
	const Vector from = player->Weapon_ShootPosition();
	CTakeDamageInfo info( player, player, damage, DMG_BULLET | DMG_NEVERGIB );
	ClearMultiDamage();
	for ( int i = 0; i < count; i++ )
	{
		const Vector dir = GN_Spread( forward, right, up, cone );
		trace_t tr;
		UTIL_TraceLine( from, from + dir * range, MASK_SHOT, player, COLLISION_GROUP_NONE, &tr );
		if ( tr.fraction != 1 && tr.m_pEnt && tr.m_pEnt->m_takedamage != DAMAGE_NO )
		{
			CalculateBulletDamageForce( &info, 0, dir, tr.endpos );
			tr.m_pEnt->DispatchTraceAttack( info, dir, &tr );
		}
		UTIL_BubbleTrail( from, tr.endpos, range * tr.fraction / 64 );
	}
	ApplyMultiDamage();
	return aim;
}

void GN_TextureSound( const trace_t &tr )
{
	CBaseEntity *hit = tr.m_pEnt;
	const int kind = hit ? GN_KindOf( hit ) : GN_NONE;
	if ( kind != GN_NONE && kind != GN_MACHINE )
		return;													// the blow has its own
	const char type = GN_TextureType( tr.surface.name );
	const GnImpact &impact = Impact( type );
	float volume = impact.volume;
	if ( hit && FClassnameIs( hit, "func_breakable" ) )
		volume /= 1.5f;
	else if ( type == 'P' && random->RandomInt( 0, 1 ) )
	{
		Send( GN_SPARKS, tr.endpos, tr.plane.normal, 0, NULL );
		SoundAt( tr.endpos, random->RandomInt( 0, 1 ) ? "buttons/spark5.wav" : "buttons/spark6.wav", random->RandomFloat( 0.7f, 1 ), 0.8f, 100 );
	}
	SoundAt( tr.endpos, FileOf( impact, random->RandomInt( 1, impact.count ) ), volume, 0.8f, 96 + random->RandomInt( 0, 15 ) );
}

void GN_ShowGunfire( CBasePlayer *player, GnGun gun, int shells, float kick )
{
	CEffectData data;
	data.m_nColor = GN_GUNFIRE;
	data.m_nAttachmentIndex = gun;
	data.m_nHitBox = shells;
	data.m_flScale = kick;
	data.m_vOrigin = player->Weapon_ShootPosition();
	data.m_vAngles = player->EyeAngles();
	data.m_vStart = player->GetAbsVelocity();
	data.m_nEntIndex = player->entindex();
	CDisablePredictionFiltering all;
	DispatchEffect( "GnGauss", data );
}

void GN_ShowSpray( const Vector &at, const Vector &dir, const char *sprite, int count, int speed, float noise )
{
	CEffectData data;
	data.m_nColor = GN_SPRAY;
	data.m_nHitBox = modelinfo->GetModelIndex( sprite );
	data.m_vOrigin = at;
	data.m_vStart = dir * 100;									// it is sent in 32nds of a unit
	data.m_nDamageType = count;
	data.m_flMagnitude = speed;
	data.m_flScale = noise;
	CDisablePredictionFiltering all;
	DispatchEffect( "GnGauss", data );
}

void GN_ShowBlood( const Vector &at, int color, int size )
{
	CEffectData data;
	data.m_nColor = GN_BLOODSPRITE;
	data.m_nHitBox = color;
	data.m_vOrigin = at;
	data.m_flScale = size;
	CDisablePredictionFiltering all;
	DispatchEffect( "GnGauss", data );
}

// UTIL_Bubbles and UTIL_BubbleTrail of util.cpp ask here first. False: not a native map
bool GN_ShowBubbles( const Vector &from, const Vector &to, int count, bool trail )
{
	if ( !GN_Native() )
		return false;
	CEffectData data;
	data.m_nColor = GN_BUBBLES;
	data.m_vOrigin = from;
	data.m_vStart = to;
	data.m_nHitBox = modelinfo->GetModelIndex( "sprites/bubble.vmt" );
	data.m_nDamageType = MIN( count, 255 );
	float height;
	if ( trail )
	{
		data.m_fFlags = GN_BUBBLE_TRAIL;
		height = UTIL_WaterLevel( from, from.z, from.z + 256 ) - from.z;
		if ( height < 8 )
		{
			height = UTIL_WaterLevel( to, to.z, to.z + 256 ) - to.z;
			if ( height < 8 )
				return true;
			data.m_fFlags |= GN_BUBBLE_END;
		}
	}
	else
	{
		const Vector middle = ( from + to ) * 0.5f;
		height = UTIL_WaterLevel( middle, middle.z, middle.z + 1024 ) - from.z;
	}
	data.m_flMagnitude = MIN( height, 1023.0f );				// more cannot be sent
	CDisablePredictionFiltering all;
	if ( trail )
	{
		CBroadcastRecipientFilter everyone;
		te->DispatchEffect( everyone, 0, from, "GnGauss", data );
		return true;
	}
	CPASFilter filter( ( from + to ) * 0.5f );
	te->DispatchEffect( filter, 0, from, "GnGauss", data );
	return true;
}

void GN_ShowHeat( CBasePlayer *player, int color )
{
	CEffectData data;
	data.m_nColor = GN_HEAT;
	data.m_nHitBox = color;
	data.m_vOrigin = player->Weapon_ShootPosition();
	CDisablePredictionFiltering all;
	DispatchEffect( "GnGauss", data );
}

void GN_ShowShells( const Vector &from, const Vector &dir, bool shotgun ) { Send( GN_SHELLS, from, dir, shotgun, NULL ); }

// CBaseEntity::FireBullets (combat.cpp:1773) with a range of 4096. Source's own would show Source's dust.
static Vector MonsterBullets( CBaseEntity *shooter, int count, const Vector &from, const Vector &dir, float cone, float damage, int type )	// where the last one ends
{
	Vector end = from;
	Vector right, up;
	AngleVectors( shooter->GetAbsAngles(), NULL, &right, &up );
	CTakeDamageInfo info( shooter, shooter, damage, type );
	ClearMultiDamage();
	for ( int i = 0; i < count; i++ )
	{
		const Vector way = GN_Spread( dir, right, up, cone );
		trace_t tr;
		UTIL_TraceLine( from, from + way * 4096, MASK_SHOT, shooter, COLLISION_GROUP_NONE, &tr );
		end = tr.endpos;
		if ( tr.fraction == 1 || !tr.m_pEnt || tr.m_pEnt->m_takedamage == DAMAGE_NO )
			continue;
		CalculateBulletDamageForce( &info, 0, way, tr.endpos );
		tr.m_pEnt->DispatchTraceAttack( info, way, &tr );
	}
	ApplyMultiDamage();
	return end;
}

// With VECTOR_CONE_15DEGREES, and what the client shows for it: EV_MonsterShotgun (ev_hldm.cpp:994), eight shots of its own whatever the server fires
void GN_MonsterShotgun( CBaseEntity *shooter, int count, const Vector &from, const Vector &dir, float damage, int type, const Vector &muzzle )
{
	const float cone = 0.13053f;
	MonsterBullets( shooter, count, from, dir, cone, damage, type );
	GN_ShowShells( muzzle, dir, true );
	for ( int i = 0; i < 8; i++ )								// sic: the way of the shot taken for angles, so its sides are those of the map
		GN_ShowBullet( shooter, muzzle, muzzle + GN_Spread( dir, Vector( 0, -1, 0 ), Vector( 0, 0, 1 ), cone ) * 2048, false, false );
}

// One bullet with VECTOR_CONE_3DEGREES (banditgrunt.cpp:480) and EV_MonsterMechagun: two shells, and a shot of its own with a tracer, a hole and a sound
void GN_MonsterMinigun( CBaseEntity *shooter, const Vector &from, const Vector &dir, float damage, const Vector &muzzle )
{
	const float cone = 0.02618f;
	static int count;										// tracerCount: every fourth shows a line from where it really starts
	const Vector end = MonsterBullets( shooter, 1, from, dir, cone, damage, DMG_BULLET | ( damage > 16 ? DMG_ALWAYSGIB : DMG_NEVERGIB ) );
	if ( count++ % 4 == 0 )
		Send( GN_TRACER, from, end - from, 0, NULL );
	GN_ShowShells( muzzle, dir );
	const Vector shown = GN_ShowBullet( shooter, muzzle, muzzle + GN_Spread( dir, Vector( 0, -1, 0 ), Vector( 0, 0, 1 ), cone ) * 2048, false, true );	// sic: as above
	Send( GN_TRACER, muzzle, shown - muzzle, 0, NULL );
}
