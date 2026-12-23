// Shows an entity with a sprite. See gm_proxy.h.
#ifndef GM_SPRITE_H
#define GM_SPRITE_H

#include "gm_proxy.h"

class CGmSprite : public CBaseEntity, public IGmShown
{
public:
	DECLARE_CLASS( CGmSprite, CBaseEntity );
	DECLARE_SERVERCLASS();

	CGmSprite();
	virtual int ObjectCaps() { return FCAP_DONT_SAVE; }
	virtual int UpdateTransmitState();
	virtual GmModelType Kind() const { return GM_MODEL_SPRITE; }
	virtual void Update( const GmEntityInfo &info, bool isView );

private:
	CNetworkVar( float, m_flGmFrame );
	CNetworkVar( float, m_flGmScale );
	CNetworkVar( int, m_attachment );			// 0: the origin of the other entity
	CNetworkHandle( CBaseEntity, m_attachedTo );
	int m_model;
	bool m_isView;
};

#endif
