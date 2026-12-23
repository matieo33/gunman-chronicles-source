#ifndef GM_MESSAGE_H
#define GM_MESSAGE_H

#include "goldsrc/gm_engine.h"

const int GM_MESSAGE_STATE = 0;		// not one of the original's numbers: the player's state, name = model in the hand
const int GM_MESSAGE_LAMP = 1;		// the flashlight: brightness, radius, place

void GM_SendMessage( CBasePlayer *player, const GmMessage &message );
void GM_SendPlayerState( CBasePlayer *player );		// if it has changed
void GM_SendLamp( CBasePlayer *player );				// the flashlight, each tick
void GM_ForgetPlayerState();						// a new client: send it again

#endif
