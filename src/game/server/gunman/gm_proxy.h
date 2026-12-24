// Shows one entity of the original game to the client and gives its sounds a place. It has no behaviour of its own.
#ifndef GM_PROXY_H
#define GM_PROXY_H

#include "goldsrc/gm_engine.h"

// What the host needs to know about any of the three kinds: CGmProxy, CGmModel, CGmSprite
class IGmShown
{
public:
	virtual GmModelType Kind() const = 0;
	virtual void Update( const GmEntityInfo &info, bool isView ) = 0;
};

CBaseEntity *GM_ShownEntity( int entity );					// the Source entity that stands for an original one, or NULL
int GM_SourceRenderFx( int fx );							// the two engines number the last few differently
void GM_Place( CBaseEntity *shown, const GmEntityInfo &info, bool newer );
void GM_Color( CBaseEntity *shown, int mode, int fx, int r, int g, int b, int a );
void GM_SetVisible( CBaseEntity *shown, bool visible );

// Brush models, and entities that are only heard or looked from
class CGmProxy : public CBaseEntity, public IGmShown
{
public:
	DECLARE_CLASS( CGmProxy, CBaseEntity );
	DECLARE_SERVERCLASS();

	CGmProxy();
	virtual int ObjectCaps() { return FCAP_DONT_SAVE; }		// the saved game holds the original entity instead
	virtual int UpdateTransmitState();

	virtual GmModelType Kind() const { return GM_MODEL_BRUSH; }
	virtual void Update( const GmEntityInfo &info, bool isView );

private:
	CNetworkVar( float, m_flScroll );						// texels a second, for the "scroll" textures of conveyors
	CNetworkVar( float, m_flWave );							// height of the waves of a liquid
	CNetworkVar( bool, m_adds );							// its liquid is added to the picture (render mode 5)
	CNetworkVar( bool, m_blocksGlow );
	CNetworkVar( bool, m_solid );							// for the ragdolls: client/gunman/gm_ragdoll.cpp
	int m_submodel;
	bool m_isView;
};

#endif
