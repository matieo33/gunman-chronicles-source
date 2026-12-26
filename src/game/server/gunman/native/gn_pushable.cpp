// func_pushable of the original (CPushable, func_break.cpp): a box that slides along and is pulled with "use". Source's own hangs in its physics.
#include "cbase.h"
#include "func_break.h"
#include "player.h"
#include "in_buttons.h"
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
		const Vector unit( 1, 1, 1 );
		UTIL_SetSize( this, CollisionProp()->OBBMins() + unit, CollisionProp()->OBBMaxs() - unit );
		SetAbsOrigin( GetAbsOrigin() + Vector( 0, 0, 1 ) );		// Pick up off of the floor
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
	void Move( CBaseEntity *other, bool push )
	{
		if ( other->GetGroundEntity() == this )
			return;												// the original pushes it down if it floats; none of ours does
		CBasePlayer *player = ToBasePlayer( other );
		if ( player && ( ( push && !( player->m_nButtons & ( IN_FORWARD | IN_USE ) ) ) || !( player->GetFlags() & FL_ONGROUND ) ) )
			return;
		const float factor = player ? 1 : 0.25f;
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
	float m_speed, m_sound;
};
LINK_ENTITY_TO_CLASS( gn_pushable, CGnPushable );
BEGIN_DATADESC( CGnPushable )
	DEFINE_KEYFIELD( m_speed, FIELD_FLOAT, "maxspeed" ),
	DEFINE_FIELD( m_sound, FIELD_TIME ),
	DEFINE_ENTITYFUNC( Push ),
END_DATADESC()
