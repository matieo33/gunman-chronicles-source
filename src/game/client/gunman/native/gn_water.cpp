// What was a func_water: the original draws its level surfaces with waves (gm_light.cpp), the rest is an ordinary brush model
#include "cbase.h"
#include "c_basedoor.h"
#include "model_types.h"
#include "gunman/gm_hud.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

class C_GnWater;
static CUtlVector<C_GnWater *> s_pools;

class C_GnWater : public C_BaseDoor
{
	DECLARE_CLASS( C_GnWater, C_BaseDoor );
	DECLARE_CLIENTCLASS();
public:
	C_GnWater() { s_pools.AddToTail( this ); }
	~C_GnWater() { s_pools.FindAndRemove( this ); }
	virtual int DrawModel( int flags )
	{
		const int drawn = BaseClass::DrawModel( flags );
		if ( ( flags & STUDIO_RENDER ) && !( flags & STUDIO_SHADOWDEPTHTEXTURE ) )
			GM_DrawWater( this, m_adds, m_flWave );
		return drawn;
	}
	float m_flWave;
	bool m_adds;
};
IMPLEMENT_CLIENTCLASS_DT( C_GnWater, DT_GnWater, CGnWater )
	RecvPropFloat( RECVINFO( m_flWave ) ),
	RecvPropBool( RECVINFO( m_adds ) ),
END_RECV_TABLE()

bool GN_InPool( const Vector &at, float *wave )				// by its box, which is all that the client has of it
{
	for ( int i = 0; i < s_pools.Count(); i++ )
	{
		C_GnWater *pool = s_pools[i];
		Vector low, high;
		if ( pool->IsDormant() || !pool->GetModel() )
			continue;
		modelinfo->GetModelBounds( pool->GetModel(), low, high );
		const Vector local = at - pool->GetAbsOrigin();
		if ( local.x < low.x || local.y < low.y || local.z < low.z || local.x > high.x || local.y > high.y || local.z > high.z )
			continue;
		if ( wave )
			*wave = pool->m_flWave;
		return true;
	}
	return false;
}
