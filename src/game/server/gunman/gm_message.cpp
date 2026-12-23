// The way to the original client DLL: its messages go through one message of Source, unchanged. See client/gunman/gm_hud.cpp.
#include "cbase.h"
#include "gm_message.h"
#include "goldsrc/gm_hudstate.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static char s_model[64];
static GmHudState s_sent;
static bool s_known;				// the client has heard of s_sent

static void Send( CBasePlayer *player, int type, const char *name, const void *data, int size, bool reliable = true )
{
	if ( size + Q_strlen( name ) + 2 > 255 )
	{
		Warning( "Gunman: message %s is too long (%d)\n", name, size );
		return;
	}
	CSingleUserRecipientFilter filter( player );
	if ( reliable )
		filter.MakeReliable();
	UserMessageBegin( filter, "Gunman" );
		WRITE_BYTE( type );
		WRITE_STRING( name );
		for ( int i = 0; i < size; i++ )
			WRITE_BYTE( ( (const unsigned char *)data )[i] );
	MessageEnd();
}

void GM_SendMessage( CBasePlayer *player, const GmMessage &m ) { Send( player, m.type, m.name, m.data, m.size, m.reliable ); }
void GM_ForgetPlayerState() { s_known = false; }

void GM_SendPlayerState( CBasePlayer *player )
{
	GmHudState now;
	GM_GetHudState( now );
	if ( s_known && now.weapons == s_sent.weapons && now.health == s_sent.health && now.waterlevel == s_sent.waterlevel && !Q_strcmp( now.viewmodel, s_model ) )
		return;
	Q_strncpy( s_model, now.viewmodel, sizeof( s_model ) );
	s_sent = now;
	s_known = true;
	unsigned char data[7];
	V_memcpy( data, &now.weapons, 4 );
	V_memcpy( data + 4, &now.health, 2 );
	data[6] = now.waterlevel;
	Send( player, GM_MESSAGE_STATE, s_model, data, sizeof( data ) );
}

void GM_SendLamp( CBasePlayer *player )
{
	static bool s_on;
	GmLamp lamp;
	V_memset( &lamp, 0, sizeof( lamp ) );
	const bool on = GM_GetLamp( lamp );
	if ( !on && !s_on )
		return;
	s_on = on;
	CSingleUserRecipientFilter filter( player );		// not reliable: the next one comes in the next tick
	UserMessageBegin( filter, "Gunman" );
		WRITE_BYTE( GM_MESSAGE_LAMP );
		WRITE_STRING( "" );
		WRITE_BYTE( lamp.color );
		WRITE_FLOAT( lamp.radius );
		for ( int i = 0; i < 3; i++ )
			WRITE_FLOAT( lamp.origin[i] );
	MessageEnd();
}
