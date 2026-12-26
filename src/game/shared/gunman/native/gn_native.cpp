#include "cbase.h"
#include "gn_native.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

// Set by the server when a map starts (gn_level.cpp). Both DLLs share it.
ConVar gn_native( "gn_native", "0", FCVAR_REPLICATED | FCVAR_DONTRECORD, "Set by the map: Source's own systems run it" );

bool GN_Native() { return gn_native.GetBool(); }
