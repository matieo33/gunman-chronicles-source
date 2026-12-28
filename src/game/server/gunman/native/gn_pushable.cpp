// func_pushable of the original (CPushable, func_break.cpp): a box that slides along and is pulled with "use". Source's own hangs in its physics.
#include "cbase.h"
#include "func_break.h"
#include "player.h"
#include "in_buttons.h"
#include "movevars_shared.h"
#include "gn_level.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

class CGnPushable : public CBreakable
{
	DECLARE_CLASS( CGnPushable, CBreakable );
	DECLARE_DATADESC();
public:
	virtual void Precache()
	{
		for ( int i = 1; i <= 3; i++ )
			PrecacheSound( VarArgs( "debris/pushbox%d.wav", i ) );
		if ( HasSpawnFlags( SF_PUSH_BREAKABLE ) )
			BaseClass::Precache();
	}
	virtual void Spawn()
	{
		if ( HasSpawnFlags( SF_PUSH_BREAKABLE ) )
			BaseClass::Spawn();
		else
			Precache();
		VPhysicsDestroyObject();
		SetModel( STRING( GetModelName() ) );
		SetSolid( SOLID_BBOX );									// the original uses the model's box too
		SetMoveType( MOVETYPE_STEP );
		SetTouch( &CGnPushable::Push );
		// The model's box is a unit larger on each side than its brushes. The original goes by the box alone. In Source the player is stopped
		// by the brushes, so that he stood in the larger box, and a box that is stuck does not move.
		const Vector unit( 1, 1, 1 ), size = CollisionProp()->OBBSize();
		m_lift = (int)( (int)m_buoyancy * size.x * size.y * 0.0005 );	// pev->skin, a whole number
		UTIL_SetSize( this, CollisionProp()->OBBMins() + unit, CollisionProp()->OBBMaxs() - unit );
		SetAbsOrigin( GetAbsOrigin() + Vector( 0, 0, 1 ) );		// Pick up off of the floor
	}
	virtual void Activate()										// the engine's two steps before the map begins, for one that floats
	{
		BaseClass::Activate();
		for ( int i = 0; !m_begun && IsPrecacheAllowed() && i < 2 && Float( 0.1f ); i++ )
		{
			SetAbsVelocity( GetAbsVelocity() - Vector( 0, 0, m_level == 1 ? sv_gravity.GetFloat() * 0.1f : 0 ) );
			SetAbsOrigin( GetAbsOrigin() + GetAbsVelocity() * 0.1f );
		}
		if ( !m_begun && m_level )								// it has not just fallen in, which would halve its speed
			SetWaterType( CONTENTS_WATER );
		m_begun = true;
	}
	virtual void PhysicsSimulate()
	{
		Float( gpGlobals->frametime );
		BaseClass::PhysicsSimulate();
	}
	virtual bool CreateVPhysics() { return true; }
	virtual int ObjectCaps() { return ( BaseClass::ObjectCaps() & ~FCAP_ACROSS_TRANSITION ) | FCAP_CONTINUOUS_USE; }
	virtual int OnTakeDamage( const CTakeDamageInfo &info ) { return HasSpawnFlags( SF_PUSH_BREAKABLE ) ? BaseClass::OnTakeDamage( info ) : 1; }
	virtual void Use( CBaseEntity *activator, CBaseEntity *caller, USE_TYPE type, float value )
	{
		if ( activator && activator->IsPlayer() && activator->GetAbsVelocity() != vec3_origin )
			Move( activator, false );
	}
	void Push( CBaseEntity *other )
	{
		if ( !other->IsWorld() )
			Move( other, true );
	}

private:
	static bool Wet( const Vector &center, float z ) { return GN_Contents( Vector( center.x, center.y, z ) ) == -3; }	// CONTENTS_WATER
	static float WaterLine( const Vector &center, float out, float in )	// 1008A720
	{
		for ( int i = 0; i < 5; i++ )
		{
			const float middle = ( out - in ) * 0.5f + in;
			( Wet( center, center.z + middle ) ? in : out ) = middle;
		}
		return ( out - in ) * 0.5f + in;
	}
	// FL_FLOAT in SV_Physics_Step: gravity and what the water lifts, by how deep it lies (SV_Submerged, 1008A7C0). While its middle is dry,
	// the engine takes gravity a second time (sic); that one Source adds by itself. absmin and absmax are two units outside the box here.
	bool Float( float time )
	{
		const Vector low = GetAbsOrigin() + CollisionProp()->OBBMins() - Vector( 2, 2, 2 ), high = GetAbsOrigin() + CollisionProp()->OBBMaxs() + Vector( 2, 2, 2 );
		const Vector center = ( low + high ) * 0.5f;
		m_level = !m_lift || !Wet( center, low.z + 1 ) ? 0 : Wet( center, center.z ) ? 3 : 1;
		if ( !m_level )
			return false;
		SetWaterLevel( m_level );								// Source finds out only after the tick, and adds gravity by it
		const float bottom = low.z - center.z, top = high.z - center.z;
		const float deep = m_level == 1 ? WaterLine( center, 0, bottom ) - bottom : Wet( center, high.z ) ? top - bottom - 2 : WaterLine( center, top, 0 ) - bottom;
		SetAbsVelocity( GetAbsVelocity() * ( 1 - 0.8f * m_level * time ) + Vector( 0, 0, ( deep * m_lift - sv_gravity.GetFloat() ) * time ) );	// the water brakes: SV_WaterMove
		return true;
	}
	void Move( CBaseEntity *other, bool push )
	{
		if ( other->GetGroundEntity() == this )
		{
			if ( m_level )										// only if it floats
				SetAbsVelocity( GetAbsVelocity() + Vector( 0, 0, other->GetAbsVelocity().z * 0.1f ) );
			return;
		}
		CBasePlayer *player = ToBasePlayer( other );
		const bool stands = player && player->GetFlags() & FL_ONGROUND;
		if ( player && ( ( push && !( player->m_nButtons & ( IN_FORWARD | IN_USE ) ) ) || ( !stands && !m_level ) ) )
			return;
		const float factor = !player ? 0.25f : stands ? 1 : 0.1f;
		const Vector pusher = other->GetAbsVelocity();
		Vector velocity = GetAbsVelocity();
		velocity.x += pusher.x * factor;
		velocity.y += pusher.y * factor;
		const float length = velocity.Length2D();
		if ( push && length > m_speed )
		{
			velocity.x *= m_speed / length;
			velocity.y *= m_speed / length;
		}
		SetAbsVelocity( velocity );
		if ( !player )
			return;
		player->SetAbsVelocity( Vector( velocity.x, velocity.y, player->GetAbsVelocity().z ) );
		if ( gpGlobals->curtime - m_sound <= 0.7f )
			return;
		m_sound = gpGlobals->curtime;
		if ( length > 0 && GetFlags() & FL_ONGROUND )
			GN_Sound( this, CHAN_WEAPON, VarArgs( "debris/pushbox%d.wav", random->RandomInt( 1, 3 ) ), 0.5f );
		else
			GN_StopSound( this, CHAN_WEAPON );
	}
	static const char *VarArgs( const char *format, int number )
	{
		static char s_name[64];
		Q_snprintf( s_name, sizeof( s_name ), format, number );
		return s_name;
	}
	float m_speed, m_sound, m_buoyancy;
	int m_lift, m_level;
	bool m_begun;
};
LINK_ENTITY_TO_CLASS( gn_pushable, CGnPushable );
BEGIN_DATADESC( CGnPushable )
	DEFINE_KEYFIELD( m_speed, FIELD_FLOAT, "maxspeed" ),
	DEFINE_FIELD( m_sound, FIELD_TIME ),
	DEFINE_KEYFIELD( m_buoyancy, FIELD_FLOAT, "buoyancy" ),
	DEFINE_FIELD( m_lift, FIELD_INTEGER ),
	DEFINE_FIELD( m_level, FIELD_INTEGER ),
	DEFINE_FIELD( m_begun, FIELD_BOOLEAN ),
	DEFINE_ENTITYFUNC( Push ),
END_DATADESC()
