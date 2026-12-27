// The Gauss pistol's shots, which the bandits use as well (gaussshots.h of the original)
#ifndef GN_GAUSS_H
#define GN_GAUSS_H

#include "gunman/native/gn_native.h"

void GN_PrecacheGauss();
// EV_FireGauss: the beam from a gun to where the trace ended. gun: attachment of the shooter's model, from 1; 0 for the player's
void GN_ShowSingleShot( CBaseEntity *shooter, int gun, const trace_t &tr );
void GN_FastShot( CBaseEntity *owner, const Vector &from, const QAngle &angles, float damage, const QAngle *turned = NULL );
void GN_BoltShot( CBaseEntity *owner, const Vector &from, const QAngle &angles );
void GN_ShowTrail( CBaseEntity *entity, int trail );			// GnTrail
void GN_ShowScorch( const trace_t &tr, bool crater = false );	// the mark of an explosion
void GN_ShowHit( GnEffect effect, const trace_t &tr, int what = 0 );	// something on what was hit
Vector GN_Spread( const Vector &dir, const Vector &right, const Vector &up, float cone );

#endif
