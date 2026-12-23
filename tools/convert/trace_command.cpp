#include "filesystem.h"
// Test only: append to game/server/client.cpp of the SDK clone. Used by trace_test.py.
CON_COMMAND( gunman_trace, "Trace the moves in tracein.txt" )
{
	FileHandle_t in = filesystem->Open( "tracein.txt", "rt", "MOD" );
	FileHandle_t out = filesystem->Open( "traceout.txt", "wt", "MOD" );
	char line[256];
	int n = 0;
	while ( in && out && filesystem->ReadLine( line, sizeof( line ), in ) )
	{
		int hull;
		Vector a, b;
		if ( sscanf( line, "%d %f %f %f %f %f %f", &hull, &a.x, &a.y, &a.z, &b.x, &b.y, &b.z ) != 7 )
			continue;
		trace_t tr;
		CTraceFilterWorldOnly filter;
		if ( hull )
			UTIL_TraceHull( a, b, Vector( -16, -16, -36 ), Vector( 16, 16, 36 ), CONTENTS_PLAYERCLIP, &filter, &tr );
		else
			UTIL_TraceLine( a, b, CONTENTS_SOLID, &filter, &tr );
		filesystem->FPrintf( out, "%d %f %f %f %f\n", tr.startsolid ? 1 : 0, tr.fraction, tr.plane.normal.x, tr.plane.normal.y, tr.plane.normal.z );
		n++;
	}
	if ( in ) filesystem->Close( in );
	if ( out ) filesystem->Close( out );
	Msg( "gunman_trace: %d moves\n", n );
}
