// Paths and the trains on them: plats.cpp and pathcorner.cpp of the original. The names of the classes begin with gn_ because Source has
// its own func_train, func_tracktrain, path_corner and path_track, which went their own way since Half-Life.
#include "cbase.h"
#include "basetoggle.h"
#include "engine/IEngineSound.h"
#include "gn_level.h"
#include "gn_logic.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

LINK_ENTITY_TO_CLASS( gn_corner, CGnCorner );
BEGIN_DATADESC( CGnCorner )
	DEFINE_KEYFIELD( m_wait, FIELD_FLOAT, "wait" ),
	DEFINE_KEYFIELD( m_speed, FIELD_FLOAT, "speed" ),
	DEFINE_INPUTFUNC( FIELD_STRING, "GunmanTarget", InputTarget ),
	DEFINE_OUTPUT( m_onPass, "OnPass" ),
END_DATADESC()

void CGnCorner::Pass( CBaseEntity *who )
{
	if ( m_passed )
		return;
	m_onPass.FireOutput( who, who );
	m_passed = HasSpawnFlags( FIRE_ONCE );
}

static void Loop( CBaseEntity *entity, const char *file, float volume, int pitch, int flags )
{
	CPASAttenuationFilter filter( entity, ATTN_NORM );
	EmitSound_t sound;
	sound.m_nChannel = CHAN_STATIC;
	sound.m_pSoundName = file;
	sound.m_flVolume = volume;
	sound.m_SoundLevel = SNDLVL_75dB;		// ATTN_TO_SNDLVL rounds down
	sound.m_nPitch = pitch;
	sound.m_nFlags = flags;
	CBaseEntity::EmitSound( filter, entity->entindex(), sound );
}

//-----------------------------------------------------------------------------
// func_train: CFuncTrain
//-----------------------------------------------------------------------------
class CGnTrain : public CBaseToggle
{
	DECLARE_CLASS( CGnTrain, CBaseToggle );
	DECLARE_DATADESC();
public:
	enum { WAITS = 1, PASSABLE = 8 };						// SF_TRAIN_WAIT_RETRIGGER, SF_TRACKTRAIN_PASSABLE

	virtual int ObjectCaps() { return BaseClass::ObjectCaps() & ~FCAP_ACROSS_TRANSITION; }
	virtual void Precache()									// CBasePlatTrain::Precache
	{
		static const char *const moves[] = { NULL, "bigmove1", "bigmove2", "elevmove1", "elevmove2", "elevmove3", "freightmove1", "freightmove2",
			"heavymove1", "rackmove1", "railmove1", "squeekmove1", "talkmove1", "talkmove2" };
		static const char *const stops[] = { NULL, "bigstop1", "bigstop2", "freightstop1", "heavystop2", "rackstop1", "railstop1", "squeekstop1", "talkstop1" };
		m_moving = Sound( moves, ARRAYSIZE( moves ), m_moveSound );
		m_arrived = Sound( stops, ARRAYSIZE( stops ), m_stopSound );
	}
	virtual void Spawn()
	{
		Precache();
		if ( !m_flSpeed )
			m_flSpeed = 100;
		if ( !m_damage )
			m_damage = 2;
		if ( !m_volume )
			m_volume = 0.85f;
		SetMoveType( MOVETYPE_PUSH );
		SetSolid( HasSpawnFlags( PASSABLE ) ? SOLID_NONE : SOLID_BSP );
		SetModel( STRING( GetModelName() ) );
		if ( HasSpawnFlags( PASSABLE ) )
			AddSolidFlags( FSOLID_NOT_SOLID );
	}
	virtual void Activate()
	{
		BaseClass::Activate();
		CGnCorner *corner = m_activated ? NULL : Corner();
		if ( !corner )
			return;
		m_activated = true;
		m_target = corner->m_target;
		m_corner = corner;
		SetLocalOrigin( Place( corner ) );
		if ( GetEntityName() == NULL_STRING )				// not triggered, so start immediately
			Later( 0.1f );
		else
			AddSpawnFlags( WAITS );
	}
	virtual void Blocked( CBaseEntity *other )
	{
		if ( gpGlobals->curtime < m_nextHurt )
			return;
		m_nextHurt = gpGlobals->curtime + 0.5f;
		other->TakeDamage( CTakeDamageInfo( this, this, m_damage, DMG_CRUSH ) );
	}
	void InputToggle( inputdata_t & )						// Use
	{
		if ( HasSpawnFlags( WAITS ) )
		{
			RemoveSpawnFlags( WAITS );						// move toward my target
			Next();
			return;
		}
		AddSpawnFlags( WAITS );
		if ( m_last )										// back to the last target
			m_target = m_last->GetEntityName();
		SetMoveDoneTime( -1 );
		m_movementType = 0;
		SetLocalVelocity( vec3_origin );
		Arrive();											// sic: the sound of moving goes on
	}
	void Wait()
	{
		CGnCorner *corner = m_corner;
		if ( !corner )
			return;
		corner->Pass( this );
		if ( corner->HasSpawnFlags( CGnCorner::WAIT_FOR_TRIGGER ) || HasSpawnFlags( WAITS ) )
		{
			AddSpawnFlags( WAITS );
			Silence();
			Arrive();
			SetMoveDoneTime( -1 );
		}
		else if ( m_flWait )
		{
			Later( m_flWait );								// less than nothing: forever
			Silence();
			Arrive();
		}
		else
			Next();
	}
	void Next()
	{
		CGnCorner *corner = Corner();
		if ( !corner )
		{
			Silence();
			Arrive();
			return;
		}
		m_target = corner->m_target;
		m_flWait = corner->m_wait;
		if ( m_corner && m_corner->m_speed )				// the speed is that of the corner that it leaves
			m_flSpeed = m_corner->m_speed;
		m_corner = m_last = corner;
		if ( corner->HasSpawnFlags( CGnCorner::TELEPORT ) )
		{
			IncrementInterpolationFrame();					// EF_NOINTERP
			SetLocalOrigin( Place( corner ) );
			Wait();
			return;
		}
		Silence();
		if ( m_moving != NULL_STRING )
			Loop( this, STRING( m_moving ), m_volume, PITCH_NORM, 0 );
		SetMoveDone( &CGnTrain::Wait );
		LinearMove( Place( corner ), m_flSpeed );
	}

private:
	static string_t Sound( const char *const *names, int count, int number )
	{
		if ( number <= 0 || number >= count )
			return NULL_STRING;
		const string_t file = AllocPooledString( UTIL_VarArgs( "plats/%s.wav", names[number] ) );
		PrecacheSound( STRING( file ) );
		return file;
	}
	CGnCorner *Corner() { return m_target == NULL_STRING ? NULL : dynamic_cast<CGnCorner *>( gEntList.FindEntityByName( NULL, m_target ) ); }
	Vector Place( CBaseEntity *corner ) { return corner->GetAbsOrigin() - ( WorldAlignMins() + WorldAlignMaxs() ) * 0.5f; }
	void Later( float time )
	{
		SetMoveDone( &CGnTrain::Next );
		SetMoveDoneTime( time < 0 ? -1 : time );
	}
	void Silence()
	{
		if ( m_moving != NULL_STRING )
			StopSound( entindex(), CHAN_STATIC, STRING( m_moving ) );
	}
	void Arrive()
	{
		if ( m_arrived != NULL_STRING )
			GN_Sound( this, CHAN_VOICE, STRING( m_arrived ), m_volume );
	}
	int m_moveSound, m_stopSound;
	string_t m_moving, m_arrived;
	float m_volume, m_damage, m_nextHurt;
	CHandle<CGnCorner> m_corner, m_last;					// m_pevCurrentTarget, enemy
	bool m_activated;
};
LINK_ENTITY_TO_CLASS( gn_train, CGnTrain );
BEGIN_DATADESC( CGnTrain )
	DEFINE_KEYFIELD( m_moveSound, FIELD_INTEGER, "movesnd" ),
	DEFINE_KEYFIELD( m_stopSound, FIELD_INTEGER, "stopsnd" ),
	DEFINE_KEYFIELD( m_volume, FIELD_FLOAT, "volume" ),
	DEFINE_KEYFIELD( m_damage, FIELD_FLOAT, "dmg" ),
	DEFINE_FIELD( m_moving, FIELD_SOUNDNAME ),
	DEFINE_FIELD( m_arrived, FIELD_SOUNDNAME ),
	DEFINE_FIELD( m_nextHurt, FIELD_TIME ),
	DEFINE_FIELD( m_corner, FIELD_EHANDLE ),
	DEFINE_FIELD( m_last, FIELD_EHANDLE ),
	DEFINE_FIELD( m_activated, FIELD_BOOLEAN ),
	DEFINE_FUNCTION( Wait ),
	DEFINE_FUNCTION( Next ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Toggle", InputToggle ),
END_DATADESC()

//-----------------------------------------------------------------------------
// path_track: CPathTrack
//-----------------------------------------------------------------------------
class CGnTrack : public CPointEntity
{
	DECLARE_CLASS( CGnTrack, CPointEntity );
	DECLARE_DATADESC();
public:
	enum { DISABLED = 1, FIRE_ONCE = 2, ALTERNATE_BACK = 4, DISABLE_TRAIN = 8, ALTERNATE = 0x8000 };

	virtual void Activate()
	{
		BaseClass::Activate();
		if ( GetEntityName() == NULL_STRING || m_linked )
			return;
		m_linked = true;
		m_next = Find( m_target );
		if ( m_next )
			m_next->SetPrevious( this );
		m_other = Find( m_otherName );
		if ( m_other )
			m_other->SetPrevious( this );
	}
	CGnTrack *Next() { return m_other && HasSpawnFlags( ALTERNATE ) && !HasSpawnFlags( ALTERNATE_BACK ) ? m_other.Get() : m_next.Get(); }
	CGnTrack *Previous() { return m_other && HasSpawnFlags( ALTERNATE ) && HasSpawnFlags( ALTERNATE_BACK ) ? m_other.Get() : m_previous.Get(); }
	static bool Valid( CGnTrack *track, bool move ) { return track && !( move && track->HasSpawnFlags( DISABLED ) ); }	// ValidPath
	CGnTrack *LookAhead( Vector &place, float distance, bool move );

	void Use( CBaseEntity *, CBaseEntity *, USE_TYPE type, float )
	{
		const int flag = m_other ? ALTERNATE : DISABLED;
		const bool on = !HasSpawnFlags( flag );
		if ( !ShouldToggle( type, on ) )
			return;
		if ( on )
			AddSpawnFlags( flag );
		else
			RemoveSpawnFlags( flag );
	}
	void InputToggle( inputdata_t &data ) { Use( data.pActivator, data.pCaller, USE_TOGGLE, 0 ); }
	void InputTurnOn( inputdata_t &data ) { Use( data.pActivator, data.pCaller, USE_ON, 0 ); }
	void InputTurnOff( inputdata_t &data ) { Use( data.pActivator, data.pCaller, USE_OFF, 0 ); }

	float m_speed;
	COutputEvent m_onPass, m_onDeadEnd;							// message, netname
	bool m_passed;

private:
	static CGnTrack *Find( string_t name ) { return name == NULL_STRING ? NULL : dynamic_cast<CGnTrack *>( gEntList.FindEntityByName( NULL, name ) ); }
	void SetPrevious( CGnTrack *track )
	{
		if ( !FStrEq( STRING( track->GetEntityName() ), STRING( m_otherName ) ) )	// not if it is the other way
			m_previous = track;
	}
	static void Project( CGnTrack *from, CGnTrack *to, Vector &place, float distance )
	{
		if ( !from || !to )
			return;
		Vector dir = to->GetAbsOrigin() - from->GetAbsOrigin();
		VectorNormalize( dir );
		place = to->GetAbsOrigin() + dir * distance;
	}
	string_t m_otherName;
	CHandle<CGnTrack> m_next, m_previous, m_other;
	bool m_linked;
};
LINK_ENTITY_TO_CLASS( gn_track, CGnTrack );
BEGIN_DATADESC( CGnTrack )
	DEFINE_KEYFIELD( m_speed, FIELD_FLOAT, "speed" ),
	DEFINE_KEYFIELD( m_otherName, FIELD_STRING, "altpath" ),
	DEFINE_FIELD( m_next, FIELD_EHANDLE ),
	DEFINE_FIELD( m_previous, FIELD_EHANDLE ),
	DEFINE_FIELD( m_other, FIELD_EHANDLE ),
	DEFINE_FIELD( m_passed, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_linked, FIELD_BOOLEAN ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Toggle", InputToggle ),
	DEFINE_INPUTFUNC( FIELD_VOID, "TurnOn", InputTurnOn ),
	DEFINE_INPUTFUNC( FIELD_VOID, "TurnOff", InputTurnOff ),
	DEFINE_OUTPUT( m_onPass, "OnPass" ),
	DEFINE_OUTPUT( m_onDeadEnd, "OnDeadEnd" ),
END_DATADESC()

CGnTrack *CGnTrack::LookAhead( Vector &place, float distance, bool move )
{
	const float whole = distance;
	CGnTrack *current = this;
	Vector at = place;
	if ( distance < 0 )											// backwards through the path
	{
		distance = -distance;
		while ( distance > 0 )
		{
			const Vector dir = current->GetAbsOrigin() - at;
			const float length = dir.Length();
			if ( !length )
			{
				if ( !Valid( current->Previous(), move ) )
				{
					if ( !move )
						Project( current->Next(), current, place, distance );
					return NULL;
				}
				current = current->Previous();
			}
			else if ( length > distance )						// enough left in this path to move
			{
				place = at + dir * ( distance / length );
				return current;
			}
			else
			{
				distance -= length;
				place = at = current->GetAbsOrigin();
				if ( !Valid( current->Previous(), move ) )
					return NULL;
				current = current->Previous();
			}
		}
		place = at;
		return current;
	}
	while ( distance > 0 )
	{
		if ( !Valid( current->Next(), move ) )
		{
			if ( !move )
				Project( current->Previous(), current, place, distance );
			return NULL;
		}
		const Vector dir = current->Next()->GetAbsOrigin() - at;
		const float length = dir.Length();
		if ( !length && !Valid( current->Next()->Next(), move ) )
			return distance == whole ? NULL : current;			// up against a dead end
		if ( length > distance )
		{
			place = at + dir * ( distance / length );
			return current;
		}
		distance -= length;
		current = current->Next();
		place = at = current->GetAbsOrigin();
	}
	place = at;
	return current;
}

//-----------------------------------------------------------------------------
// func_tracktrain: CFuncTrackTrain. None of the original's maps has func_traincontrols, so nobody can drive one.
//-----------------------------------------------------------------------------
class CGnTrackTrain : public CBaseEntity
{
	DECLARE_CLASS( CGnTrackTrain, CBaseEntity );
	DECLARE_DATADESC();
public:
	enum { NO_PITCH = 1, NO_CONTROL = 2, PASSABLE = 8 };

	virtual int ObjectCaps() { return BaseClass::ObjectCaps() & ~FCAP_ACROSS_TRANSITION; }
	virtual void Precache()
	{
		static const char *const names[] = { NULL, "ttrain1", "ttrain2", "ttrain3", "ttrain4", "ttrain6", "ttrain7" };
		if ( !m_volume )
			m_volume = 1;
		m_noise = m_sound > 0 && m_sound < ARRAYSIZE( names ) ? AllocPooledString( UTIL_VarArgs( "plats/%s.wav", names[m_sound] ) ) : NULL_STRING;
		if ( m_noise != NULL_STRING )
			PrecacheSound( STRING( m_noise ) );
		PrecacheSound( "plats/ttrain_brake1.wav" );
		PrecacheSound( "plats/ttrain_start1.wav" );
	}
	virtual void Spawn()
	{
		m_full = m_speed ? m_speed : 100;
		m_speed = 0;
		SetSolid( HasSpawnFlags( PASSABLE ) ? SOLID_NONE : SOLID_BSP );
		SetMoveType( MOVETYPE_PUSH );
		SetModel( STRING( GetModelName() ) );
		if ( HasSpawnFlags( PASSABLE ) )
			AddSolidFlags( FSOLID_NOT_SOLID );
		Precache();
		SetThink( &CGnTrackTrain::Find );						// its targets must be there
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	virtual void Blocked( CBaseEntity *other )
	{
		Vector velocity = other->GetAbsVelocity();
		if ( other->GetFlags() & FL_ONGROUND && other->GetGroundEntity() == this )
		{
			if ( !velocity.z )
				velocity.z = MIN( fabs( m_speed ), 50.0f );
			other->SetAbsVelocity( velocity );
			return;
		}
		velocity = other->GetAbsOrigin() - GetAbsOrigin();
		VectorNormalize( velocity );
		other->SetAbsVelocity( velocity * m_damage );
		if ( m_damage > 0 )
			other->TakeDamage( CTakeDamageInfo( this, this, m_damage, DMG_CRUSH ) );
	}
	void Use( CBaseEntity *, CBaseEntity *, USE_TYPE type, float )
	{
		if ( !ShouldToggle( type, m_speed != 0 ) )
			return;
		if ( !m_speed )
		{
			m_speed = m_full;
			Next();
			return;
		}
		m_speed = 0;
		SetLocalVelocity( vec3_origin );
		SetLocalAngularVelocity( vec3_angle );
		SetMoveDoneTime( -1 );
		Silence();
		SetThink( NULL );
	}
	void InputToggle( inputdata_t &data ) { Use( data.pActivator, data.pCaller, USE_TOGGLE, 0 ); }
	void InputTurnOn( inputdata_t &data ) { Use( data.pActivator, data.pCaller, USE_ON, 0 ); }
	void InputTurnOff( inputdata_t &data ) { Use( data.pActivator, data.pCaller, USE_OFF, 0 ); }
	virtual void OnRestore()									// OverrideReset: it came from another map, whose tracks are not here
	{
		BaseClass::OnRestore();
		if ( gpGlobals->eLoadType != MapLoad_Transition || m_iGlobalname == NULL_STRING || m_track )
			return;
		SetThink( &CGnTrackTrain::NearestPath );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	void Find();
	void Next();
	void DeadEnd();
	void NearestPath();

private:
	static float Fix( float angle )
	{
		while ( angle < 0 )
			angle += 360;
		while ( angle > 360 )
			angle -= 360;
		return angle;
	}
	static QAngle Way( const Vector &delta )					// the train points west
	{
		QAngle angles;
		VectorAngles( delta, angles );
		return QAngle( -angles.x, angles.y + 180, 0 );
	}
	void Silence();
	void Sound();
	int m_sound;
	string_t m_noise;
	bool m_playing;												// not saved: the sound starts again after loading
	float m_volume, m_length, m_height, m_speed, m_full, m_startSpeed, m_oldSpeed, m_damage, m_bank;
	CHandle<CGnTrack> m_track;
};
LINK_ENTITY_TO_CLASS( gn_tracktrain, CGnTrackTrain );
BEGIN_DATADESC( CGnTrackTrain )
	DEFINE_KEYFIELD( m_sound, FIELD_INTEGER, "sounds" ),
	DEFINE_KEYFIELD( m_volume, FIELD_FLOAT, "trainvolume" ),
	DEFINE_KEYFIELD( m_length, FIELD_FLOAT, "wheels" ),
	DEFINE_KEYFIELD( m_height, FIELD_FLOAT, "height" ),
	DEFINE_KEYFIELD( m_speed, FIELD_FLOAT, "speed" ),
	DEFINE_KEYFIELD( m_startSpeed, FIELD_FLOAT, "startspeed" ),
	DEFINE_KEYFIELD( m_damage, FIELD_FLOAT, "dmg" ),
	DEFINE_KEYFIELD( m_bank, FIELD_FLOAT, "bank" ),
	DEFINE_FIELD( m_noise, FIELD_SOUNDNAME ),
	DEFINE_FIELD( m_full, FIELD_FLOAT ),
	DEFINE_FIELD( m_oldSpeed, FIELD_FLOAT ),
	DEFINE_FIELD( m_track, FIELD_EHANDLE ),
	DEFINE_FUNCTION( Find ),
	DEFINE_FUNCTION( NearestPath ),
	DEFINE_FUNCTION( Next ),
	DEFINE_FUNCTION( DeadEnd ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Toggle", InputToggle ),
	DEFINE_INPUTFUNC( FIELD_VOID, "TurnOn", InputTurnOn ),
	DEFINE_INPUTFUNC( FIELD_VOID, "TurnOff", InputTurnOff ),
END_DATADESC()

void CGnTrackTrain::Silence()
{
	if ( m_playing && m_noise != NULL_STRING )
	{
		StopSound( entindex(), CHAN_STATIC, STRING( m_noise ) );
		GN_Sound( this, CHAN_ITEM, "plats/ttrain_brake1.wav", m_volume );
	}
	m_playing = false;
}

void CGnTrackTrain::Sound()										// UpdateSound, and events/train.sc for the pitch
{
	if ( m_noise == NULL_STRING )
		return;
	const float pitch = 60 + abs( (int)m_speed ) * 140 / 1000.0f;
	if ( m_playing )
	{
		Loop( this, STRING( m_noise ), (int)( m_volume * 40 ) / 40.0f, (int)( pitch / 10 ) * 10, SND_CHANGE_PITCH );
		return;
	}
	GN_Sound( this, CHAN_ITEM, "plats/ttrain_start1.wav", m_volume );
	Loop( this, STRING( m_noise ), m_volume, (int)pitch, 0 );
	m_playing = true;
}

void CGnTrackTrain::Find()
{
	m_track = dynamic_cast<CGnTrack *>( gEntList.FindEntityByName( NULL, m_target ) );
	if ( !m_track )
		return;
	const Vector place = m_track->GetAbsOrigin() + Vector( 0, 0, m_height );
	Vector look = m_track->GetAbsOrigin();
	m_track->LookAhead( look, m_length, false );
	look.z += m_height;
	QAngle angles = Way( look - place );
	if ( HasSpawnFlags( NO_PITCH ) )
		angles.x = 0;
	SetLocalAngles( angles );
	SetLocalOrigin( place );
	SetThink( &CGnTrackTrain::Next );
	SetNextThink( gpGlobals->curtime + 0.1f );
	m_speed = m_startSpeed;
	Sound();
}

void CGnTrackTrain::NearestPath()								// plats.cpp:1412
{
	const Vector here = GetAbsOrigin();
	CGnTrack *nearest = NULL;
	float closest = 1024;
	for ( CBaseEntity *it = gEntList.FirstEnt(); it; it = gEntList.NextEnt( it ) )
	{
		CGnTrack *track = dynamic_cast<CGnTrack *>( it );
		const float distance = track ? ( here - track->GetAbsOrigin() ).Length() : closest;
		if ( distance >= closest )
			continue;
		closest = distance;
		nearest = track;
	}
	if ( !nearest )
	{
		SetThink( NULL );
		return;
	}
	CGnTrack *next = nearest->Next();							// closer to that one: then it is on its way there
	m_track = next && ( here - next->GetAbsOrigin() ).Length() < closest ? next : nearest;
	if ( !m_speed )
		return;
	SetThink( &CGnTrackTrain::Next );
	SetNextThink( gpGlobals->curtime + 0.1f );
}

void CGnTrackTrain::Next()
{
	if ( !m_speed || !m_track )
	{
		Silence();
		return;
	}
	Sound();
	const Vector here = GetLocalOrigin(), up( 0, 0, m_height );
	Vector place = here - up;
	CGnTrack *next = m_track->LookAhead( place, m_speed * 0.1f, true );
	place += up;
	SetLocalVelocity( ( place - here ) * 10 );
	Vector front = here - up;
	m_track->LookAhead( front, m_length > 0 ? m_length : 100, false );
	const Vector delta = front + up - here;
	QAngle to = Way( delta ), angles = GetLocalAngles();
	for ( int i = 0; i < 3; i++ )
	{
		to[i] = Fix( to[i] );
		angles[i] = Fix( angles[i] );
	}
	SetLocalAngles( angles );
	if ( !next || ( !delta.x && !delta.y ) )
		to = angles;
	QAngle turn( HasSpawnFlags( NO_PITCH ) ? 0 : UTIL_AngleDistance( to.x, angles.x ) * 10, UTIL_AngleDistance( to.y, angles.y ) * 10, 0 );
	if ( m_bank )
	{
		if ( turn.y < -5 )
			turn.z = UTIL_AngleDistance( UTIL_ApproachAngle( -m_bank, angles.z, m_bank * 2 ), angles.z );
		else if ( turn.y > 5 )
			turn.z = UTIL_AngleDistance( UTIL_ApproachAngle( m_bank, angles.z, m_bank * 2 ), angles.z );
		else
			turn.z = UTIL_AngleDistance( UTIL_ApproachAngle( 0, angles.z, m_bank * 4 ), angles.z ) * 4;
	}
	SetLocalAngularVelocity( turn );
	if ( next )
	{
		if ( next != m_track )
		{
			CGnTrack *fire = m_speed >= 0 ? next : m_track.Get();
			m_track = next;
			if ( !fire->m_passed )
			{
				fire->m_onPass.FireOutput( this, this );
				fire->m_passed = fire->HasSpawnFlags( CGnTrack::FIRE_ONCE );
			}
			if ( fire->HasSpawnFlags( CGnTrack::DISABLE_TRAIN ) )
				AddSpawnFlags( NO_CONTROL );
			if ( HasSpawnFlags( NO_CONTROL ) && fire->m_speed )
				m_speed = fire->m_speed;
		}
		SetThink( &CGnTrackTrain::Next );						// FL_ALWAYSTHINK: every tick
		SetNextThink( gpGlobals->curtime );
		SetMoveDone( NULL );
		SetMoveDoneTime( 0.5f );
		return;
	}
	Silence();													// end of the path
	SetThink( NULL );
	SetLocalAngularVelocity( vec3_angle );
	const Vector rest = place - here;
	const float distance = rest.Length();
	m_oldSpeed = m_speed;
	m_speed = 0;
	if ( distance > 0 )
	{
		SetLocalVelocity( rest * ( m_oldSpeed / distance ) );
		SetMoveDone( &CGnTrackTrain::DeadEnd );
		SetMoveDoneTime( distance / m_oldSpeed );
	}
	else
		DeadEnd();
}

void CGnTrackTrain::DeadEnd()
{
	CGnTrack *track = m_track;
	while ( track )												// it can stop at another point, depending on its speed
	{
		CGnTrack *next = m_oldSpeed < 0 ? track->Previous() : track->Next();
		if ( !CGnTrack::Valid( next, true ) )
			break;
		track = next;
	}
	SetLocalVelocity( vec3_origin );
	SetLocalAngularVelocity( vec3_angle );
	if ( track )
		track->m_onDeadEnd.FireOutput( this, this );
}
