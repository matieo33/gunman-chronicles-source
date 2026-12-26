// The native trial: maps that run on Source's own systems instead of the original game code. See docs/NATIVE_TRIAL.md.
// Such a map says "gunman_native" "1" in its worldspawn (tools/convert/native_map.py) and has no GMHL lump.
#ifndef GN_NATIVE_H
#define GN_NATIVE_H

bool GN_Native();

// What the server tells the client to show, as the effect "GnGauss". Sent by gn_gauss.cpp, shown by gn_effects.cpp.
enum GnEffect
{
	GN_SINGLESHOT = 1,		// EV_FireGauss; entity: who fired; attachment: which gun, 0 for the player's
	GN_RAPIDIMPACT,			// EV_RapidImpact
	GN_BOLTIMPACT,			// EV_ChargedImpact
	GN_BOLTSPARKS,			// CBoltShot::ThrowSparks
};
enum { GN_HIT_BRUSH = 1, GN_HIT_DECAL = 2 };

#endif
