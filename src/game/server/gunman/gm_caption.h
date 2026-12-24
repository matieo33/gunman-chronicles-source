// Subtitles, see gm_caption.cpp
#ifndef GM_CAPTION_H
#define GM_CAPTION_H

void GM_CaptionLoad();										// at the start of a level
void GM_CaptionSound( const char *sample, int entity, int channel, bool stop, float loudness, float pitch );
void GM_CaptionFrame();

#endif
