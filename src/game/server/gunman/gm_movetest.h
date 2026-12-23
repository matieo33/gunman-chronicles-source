// Movement test: "gm_movetest <file>" plays recorded input through the real movement code and logs every tick.
// tools/movement plays the same file through the retail DLL. See TESTING.md.
#ifndef GM_MOVETEST_H
#define GM_MOVETEST_H

class CBasePlayer;
class CMoveData;
struct GmPlayer;

bool GM_MoveTestInput( CBasePlayer *player, CMoveData *move );		// true when a run starts
double GM_MoveTestSeconds();		// the test's own clock, so that every run gives the same result; 0 when none is running
void GM_MoveTestRecord( const GmPlayer &result );

#endif
