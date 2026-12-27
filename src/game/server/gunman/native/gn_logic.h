// The points of a path, for the entities that follow it
#ifndef GN_LOGIC_H
#define GN_LOGIC_H

#include "entityoutput.h"

// path_corner: the way of trains and cameras. Its target and its values are read when somebody comes by.
class CGnCorner : public CPointEntity
{
	DECLARE_CLASS( CGnCorner, CPointEntity );
	DECLARE_DATADESC();
public:
	enum { WAIT_FOR_TRIGGER = 1, TELEPORT = 2, FIRE_ONCE = 4 };
	void Pass( CBaseEntity *who );							// fires its "message"
	void InputTarget( inputdata_t &data ) { m_target = data.value.StringID(); }	// trigger_changetarget
	float m_wait, m_speed;

private:
	COutputEvent m_onPass;
	bool m_passed;
};

#endif
