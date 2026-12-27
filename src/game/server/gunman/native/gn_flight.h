// How choppers and birds fly (gn_chopper.cpp)
#ifndef GN_FLIGHT_H
#define GN_FLIGHT_H

// Flight: speeds it up on its way to the place. force and speed: m_flForce and m_flGoalSpeed. Returns how fast it was after climbing.
float GN_Fly( CBaseEntity *who, const Vector &place, const Vector &desired, float &force, float speed, float turning );
inline bool GN_InRange( const Vector &at ) { return fabs( at.x ) <= 4096 && fabs( at.y ) <= 4096 && fabs( at.z ) <= 4096; }

#endif
