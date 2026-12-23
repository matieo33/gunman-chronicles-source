// Shows one entity of the original game to the client and gives its sounds a place. It has no behaviour of its own.
#ifndef GM_PROXY_H
#define GM_PROXY_H

#include "goldsrc/gm_engine.h"

class CGmProxy : public CBaseEntity
{
public:
	DECLARE_CLASS( CGmProxy, CBaseEntity );
	DECLARE_SERVERCLASS();

	CGmProxy();
	virtual int ObjectCaps() { return FCAP_DONT_SAVE; }		// the saved game holds the original entity instead
	virtual int UpdateTransmitState();

	// Only brush models so far; sprites and studio models need converted files first.
	static bool IsVisible( const GmEntityInfo &info ) { return info.submodel > 0 && !info.nodraw; }
	void Update( const GmEntityInfo &info, bool isView );

private:
	CNetworkVar( float, m_flScroll );						// texels a second, for the "scroll" textures of conveyors
	int m_submodel;
	bool m_isView;
};

#endif
