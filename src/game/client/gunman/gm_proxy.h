// Client side of server/gunman/gm_proxy.h
#ifndef GM_PROXY_CLIENT_H
#define GM_PROXY_CLIENT_H

class C_GmProxy : public C_BaseEntity
{
public:
	DECLARE_CLASS( C_GmProxy, C_BaseEntity );
	DECLARE_CLIENTCLASS();
	C_GmProxy();
	virtual ~C_GmProxy();

	virtual int DrawModel( int flags );

	float m_flScroll, m_flWave;
	bool m_adds, m_blocksGlow, m_solid;
};

int GM_BrushCount();
C_GmProxy *GM_Brush( int number );

// Whether a world or a solid opaque brush model is between the camera and a glow sprite
bool GM_GlowBlocked( const Vector &from, const Vector &to );

#endif
