// Shows an entity with a studio model: monsters, items, scenery. See gm_proxy.h.
#ifndef GM_MODEL_H
#define GM_MODEL_H

#include "gm_proxy.h"
#include "baseanimating.h"

class CGmModel : public CBaseAnimating, public IGmShown
{
public:
	DECLARE_CLASS( CGmModel, CBaseAnimating );
	DECLARE_SERVERCLASS();

	CGmModel();
	virtual int ObjectCaps() { return FCAP_DONT_SAVE; }
	virtual int UpdateTransmitState();
	virtual GmModelType Kind() const { return GM_MODEL_STUDIO; }
	virtual void Update( const GmEntityInfo &info, bool isView );

private:
	// The original's own numbers. The client does with them what the original client did.
	CNetworkVar( float, m_flGmFrame );			// 0 to 256
	CNetworkVar( float, m_flGmFrameRate );
	CNetworkVar( float, m_flGmAnimTime );		// in Source's time
	CNetworkVar( int, m_controllers );			// four bytes
	CNetworkVar( int, m_blending );				// two bytes
	CNetworkVar( int, m_transform );			// render effect that is done at the client: 15, 16, 18, 19 or 0
	CNetworkVar( int, m_shell );				// glow shell (19): red, green, blue, amount from the lowest byte up
	CNetworkVar( bool, m_lightFromAbove );
	CNetworkVar( int, m_glide );
	CNetworkVar( bool, m_dead );				// 0, 1: step, 2: step unless it is carried
	float m_animtime;							// in the original's time
	int m_model;
	bool m_isView;
};

#endif
