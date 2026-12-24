// What the original renderer does with textures by their names. The map converter writes these into the materials.
#include "cbase.h"
#include "gm_proxy.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialvar.h"
#include "materialsystem/imaterialproxy.h"
#include "mathlib/vmatrix.h"
#include "collisionutils.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

IMPLEMENT_CLIENTCLASS_DT( C_GmProxy, DT_GmProxy, CGmProxy )
	RecvPropFloat( RECVINFO( m_flScroll ) ),
	RecvPropBool( RECVINFO( m_blocksGlow ) ),
END_RECV_TABLE()

static CUtlVector<C_GmProxy *> s_brushes;

C_GmProxy::C_GmProxy() : m_flScroll( 0 ), m_blocksGlow( false ) { s_brushes.AddToTail( this ); }
C_GmProxy::~C_GmProxy() { s_brushes.FindAndRemove( this ); }

int GM_BrushCount() { return s_brushes.Count(); }
C_GmProxy *GM_Brush( int number ) { return s_brushes[number]; }

// 100749E0: the sight may end up to 8 units before the sprite
bool GM_GlowBlocked( const Vector &from, const Vector &to )
{
	const float distance = ( to - from ).Length();
	Ray_t ray;
	ray.Init( from, to );
	trace_t trace;
	CTraceFilterWorldOnly worldOnly;
	enginetrace->TraceRay( ray, MASK_SOLID, &worldOnly, &trace );
	if ( ( 1 - trace.fraction ) * distance > 8 )
		return true;
	for ( int i = 0; i < s_brushes.Count(); i++ )
	{
		C_GmProxy *brush = s_brushes[i];
		if ( !brush->m_blocksGlow || brush->IsDormant() || !brush->GetModel() )
			continue;
		Vector mins, maxs;
		brush->CollisionProp()->WorldSpaceSurroundingBounds( &mins, &maxs );
		if ( !IsBoxIntersectingRay( mins, maxs, from, to - from ) )
			continue;
		enginetrace->ClipRayToEntity( ray, MASK_SOLID, brush, &trace );
		if ( ( 1 - trace.fraction ) * distance > 8 )
			return true;
	}
	return false;
}

class CGmMaterialProxy : public IMaterialProxy
{
public:
	CGmMaterialProxy() : m_var( NULL ) {}
	virtual ~CGmMaterialProxy() {}
	virtual void Release() { delete this; }
	virtual IMaterial *GetMaterial() { return m_var ? m_var->GetOwningMaterial() : NULL; }

protected:
	bool Find( IMaterial *material, const char *name )
	{
		bool found = false;
		m_var = material->FindVar( name, &found, false );
		return found;
	}
	static C_BaseEntity *Entity( void *bound )			// NULL for the world
	{
		IClientRenderable *renderable = (IClientRenderable *)bound;
		return renderable && renderable->GetIClientUnknown() ? renderable->GetIClientUnknown()->GetBaseEntity() : NULL;
	}

	IMaterialVar *m_var;
};

// R_TextureAnimation: textures named +0... play at 10 frames a second. An entity whose frame is not 0 shows the other
// row (+a...), if there is one.
class CGmFrames : public CGmMaterialProxy
{
public:
	virtual bool Init( IMaterial *material, KeyValues *keys )
	{
		m_frames = MAX( keys->GetInt( "frames", 1 ), 1 );
		m_other = MAX( keys->GetInt( "other" ), 0 );
		return Find( material, "$frame" );
	}
	virtual void OnBind( void *bound )
	{
		C_BaseEntity *entity = Entity( bound );
		const int tick = (int)( gpGlobals->curtime * 10 );
		if ( m_other && entity && entity->GetTextureFrameIndex() )
			m_var->SetIntValue( m_frames + tick % m_other );
		else
			m_var->SetIntValue( tick % m_frames );
	}

private:
	int m_frames, m_other;
};
EXPOSE_INTERFACE( CGmFrames, IMaterialProxy, "GunmanFrames" IMATERIAL_PROXY_INTERFACE_VERSION );

// Textures named scroll... move with the speed of the conveyor they are on (hw.dll, 100311E0).
class CGmScroll : public CGmMaterialProxy
{
public:
	virtual bool Init( IMaterial *material, KeyValues *keys )
	{
		m_width = MAX( keys->GetFloat( "width", 64 ), 1.0f );
		return Find( material, "$basetexturetransform" );
	}
	virtual void OnBind( void *bound )
	{
		C_GmProxy *entity = dynamic_cast<C_GmProxy *>( Entity( bound ) );
		float offset = entity ? fmod( gpGlobals->curtime * entity->m_flScroll / m_width, 1.0f ) : 0;
		VMatrix matrix;
		MatrixBuildTranslation( matrix, offset, 0, 0 );
		m_var->SetMatrixValue( matrix );
	}

private:
	float m_width;
};
EXPOSE_INTERFACE( CGmScroll, IMaterialProxy, "GunmanScroll" IMATERIAL_PROXY_INTERFACE_VERSION );

// Liquid of an additive entity. The original draws it twice in the same place (tools/convert/bsp_to_source.py, water()).
// Source leaves out a second copy, so it is added once at twice the strength.
class CGmTwice : public CGmMaterialProxy
{
public:
	virtual bool Init( IMaterial *material, KeyValues *keys ) { return Find( material, "$alpha" ); }
	virtual void OnBind( void *bound )
	{
		C_BaseEntity *entity = Entity( bound );
		if ( entity )
			m_var->SetFloatValue( MIN( entity->GetRenderColor().a * 2 / 255.0f, 1.0f ) );
	}
};
EXPOSE_INTERFACE( CGmTwice, IMaterialProxy, "GunmanTwice" IMATERIAL_PROXY_INTERFACE_VERSION );
