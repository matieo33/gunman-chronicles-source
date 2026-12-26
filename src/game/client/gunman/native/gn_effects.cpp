// What the Gauss pistol shows: ev_hldm.cpp, tri.cpp and view.cpp of the original with Source's beams, sprites and marks.
#include "cbase.h"
#include "basehlcombatweapon_shared.h"
#include "c_basehlcombatweapon.h"
#include "c_baseplayer.h"
#include "c_te_effect_dispatch.h"
#include "c_te_legacytempents.h"
#include "dlight.h"
#include "iefx.h"
#include "itempents.h"
#include "iviewrender_beams.h"
#include "tempent.h"
#include "KeyValues.h"
#include "materialsystem/imaterial.h"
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
	bool ring;
	Vector origin, normal;
	float start, end, speed, fade;							// the size at the end; speed and fading 30 times a second
};
static CUtlVector<GnFlat> s_flats;

static void AddFlat( bool ring, const Vector &origin, const Vector &normal, float end, float speed, float fade )
{
	GnFlat &flat = s_flats[s_flats.AddToTail()];
	flat.ring = ring;
	flat.origin = origin;
	flat.normal = normal;
	flat.start = gpGlobals->curtime;
	flat.end = end;
	flat.speed = speed;
	flat.fade = fade;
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
	static IMaterial *const material = GN_Material( "gaussimpact", true, false );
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

// From GM_DrawEffects, after everything else in the world
void GN_DrawEffects()
{
	for ( int i = s_flats.Count() - 1; i >= 0; i-- )
	{
		const GnFlat &flat = s_flats[i];
		const float steps = ( gpGlobals->curtime - flat.start ) * 30, scale = 1 + flat.speed * steps;
		if ( scale > flat.end || steps < 0 )
		{
			s_flats.Remove( i );
			continue;
		}
		const unsigned char light = clamp( 255 - flat.fade * steps, 1.0f, 255.0f );
		if ( flat.ring )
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

static void GaussEffect( const CEffectData &data )
{
	const Vector end = data.m_vOrigin, normal = data.m_vNormal;
	const bool brush = ( data.m_fFlags & GN_HIT_BRUSH ) != 0;
	const int spark = modelinfo->GetModelIndex( "sprites/gausspark.vmt" );
	switch ( data.m_nColor )
	{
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
				AddFlat( false, end + normal * 5, normal, 8, 0.5f, 20 );
			}
			AddFlat( true, end, normal, 30, 3, 32 );
			Mark( data, "pulse2" );
		}
		break;
	case GN_RAPIDIMPACT:
		if ( brush )
			Puff( end + normal * 5, 0.25f, 15 );
		AddFlat( true, end, normal, 30, 4, 32 );
		Mark( data, "shot5" );
		break;
	case GN_BOLTIMPACT:
		{
			Puff( end + normal * 16, 1, 10 );
			dlight_t *light = effects->CL_AllocDlight( 0 );
			light->origin = end;
			light->radius = 130;
			light->color.r = 0;
			light->color.g = 150;
			light->color.b = 255;
			light->die = gpGlobals->curtime + 0.5f;
			light->decay = 80;
			AddFlat( true, end, normal, 150, 4, 8 );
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
class C_WeaponGaussPistol : public C_BaseHLCombatWeapon
{
	DECLARE_CLASS( C_WeaponGaussPistol, C_BaseHLCombatWeapon );
	DECLARE_CLIENTCLASS();
	DECLARE_PREDICTABLE();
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
LINK_ENTITY_TO_CLASS( weapon_gausspistol, C_WeaponGaussPistol );
BEGIN_PREDICTION_DATA( C_WeaponGaussPistol )
END_PREDICTION_DATA()
IMPLEMENT_CLIENTCLASS_DT( C_WeaponGaussPistol, DT_WeaponGaussPistol, CWeaponGaussPistol )
END_RECV_TABLE()
