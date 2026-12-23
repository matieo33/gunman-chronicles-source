// Client side of server/gunman/gm_proxy.h
#ifndef GM_PROXY_CLIENT_H
#define GM_PROXY_CLIENT_H

class C_GmProxy : public C_BaseEntity
{
public:
	DECLARE_CLASS( C_GmProxy, C_BaseEntity );
	DECLARE_CLIENTCLASS();
	C_GmProxy() : m_flScroll( 0 ) {}

	float m_flScroll;
};

#endif
