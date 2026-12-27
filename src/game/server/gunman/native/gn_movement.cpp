// The player's movement on native maps: pm_shared.c of the original, written as a kind of Source's CGameMovement.
// The server alone moves the player (gm_view.cpp switches the client's prediction off), so there is no client half.
// Currents are left out: none of the 72 maps has any.
#include "cbase.h"
#include "hl_gamemovement.h"
#include "in_buttons.h"
#include "movevars_shared.h"
#include "coordsize.h"
#include "collisionutils.h"
#include "filesystem.h"
#include "utlbuffer.h"
#include "gunman/native/gn_native.h"
#include "gn_level.h"
#include "gn_monster.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

extern bool g_bMovementOptimizations;

// Source's origin is at the feet, the original's in the middle of the body: 36 above them, 18 when ducked
static const float VIEW_STAND = 64, VIEW_DUCK = 30;		// VEC_VIEW 28 and VEC_DUCK_VIEW 12 above the middle
static const float DUCK_TIME = 1000, TIME_TO_DUCK_ = 0.4f;
static const float FALL_PUNCH = 350, SAFE_FALL = 580, FATAL_FALL = 1024, MIN_BOUNCE = 200;
static const float CLIMB = 200, LADDER_JUMP = 270;

//-----------------------------------------------------------------------------
// Steps: PM_CatagorizeTextureType, PM_PlayStepSound
//-----------------------------------------------------------------------------
enum { STEP_CONCRETE, STEP_METAL, STEP_DIRT, STEP_VENT, STEP_GRATE, STEP_TILE, STEP_SLOSH, STEP_WADE, STEP_LADDER, STEP_COUNT };
static const char *const s_steps[STEP_COUNT] = { "step", "metal", "dirt", "duct", "grate", "tile", "slosh", "wade", "ladder" };

struct GnTexture { char name[16], type; };
static CUtlVector<GnTexture> s_textures;

static void LoadTextures()								// PM_InitTextureTypes: sound/materials.txt
{
	CUtlBuffer text( 0, 0, CUtlBuffer::TEXT_BUFFER );
	if ( s_textures.Count() || !filesystem->ReadFile( "original/sound/materials.txt", "GAME", text ) )
		return;
	char line[256];
	while ( text.IsValid() && s_textures.Count() < 512 )
	{
		text.GetLine( line, sizeof( line ) );
		GnTexture t;
		if ( sscanf( line, " %c %12s", &t.type, t.name ) == 2 && V_isalpha( t.type ) )
		{
			t.type = toupper( t.type );
			s_textures.AddToTail( t );
		}
	}
}

char GN_TextureType( const char *material )				// "gunman/anim_0wall": the names of tools/convert/bsp_to_source.py. 0: not in the list
{
	LoadTextures();
	const char *name = V_UnqualifiedFileName( material );
	static const char *const words[] = { "mask_", "glow_", "liquid_", "anim_" };
	for ( int i = 0; i < ARRAYSIZE( words ); i++ )
		if ( !Q_strnicmp( name, words[i], Q_strlen( words[i] ) ) )
		{
			name += Q_strlen( words[i] ) + ( i == 3 );
			break;
		}
	for ( int i = 0; i < s_textures.Count(); i++ )
		if ( !Q_strnicmp( name, s_textures[i].name, 12 ) )
			return s_textures[i].type;
	return 0;
}

static int StepOf( const char *material )
{
	switch ( GN_TextureType( material ) )
	{
	case 'M': return STEP_METAL;
	case 'D': return STEP_DIRT;
	case 'V': return STEP_VENT;
	case 'G': return STEP_GRATE;
	case 'T': return STEP_TILE;
	case 'S': return STEP_SLOSH;
	default: return STEP_CONCRETE;
	}
}

static class CGnSteps : public CAutoGameSystem
{
	virtual void LevelInitPreEntity()
	{
		if ( !engine->GetMapEntitiesString() || !strstr( engine->GetMapEntitiesString(), "\"gunman_native\"" ) )
			return;
		char file[64];
		for ( int s = 0; s < STEP_COUNT; s++ )
			for ( int i = 1; i <= ( s == STEP_TILE ? 5 : 4 ); i++ )
			{
				Q_snprintf( file, sizeof( file ), "player/pl_%s%d.wav", s_steps[s], i );
				CBaseEntity::PrecacheSound( file );
			}
		CBaseEntity::PrecacheSound( "player/pl_fallpain3.wav" );
		CBaseEntity::PrecacheSound( "common/null.wav" );
	}
} s_precacheSteps;

//-----------------------------------------------------------------------------
class CGnMovement : public CHL2GameMovement
{
	typedef CHL2GameMovement BaseClass;
public:
	virtual void PlayerMove();

protected:
	virtual int CheckStuck();
	virtual void CheckParameters();
	virtual void DecayPunchAngle();
	virtual void CategorizePosition();
	virtual void FullWalkMove();
	virtual void WalkMove();
	virtual int TryPlayerMove( Vector *firstDest = NULL, trace_t *firstTrace = NULL );
	virtual void StepMove( Vector &dest, trace_t &trace );
	virtual void Duck();
	virtual bool CheckJumpButton();
	virtual void CheckFalling();
	virtual bool CheckWater();

private:
	float Half() const { return player->GetFlags() & FL_DUCKING ? 18 : 36; }
	void Box( const Vector &start, const Vector &end, bool ducked, trace_t &tr );
	virtual void TracePlayerBBox( const Vector &start, const Vector &end, unsigned int mask, int group, trace_t &tr );
	virtual CBaseHandle TestPlayerPosition( const Vector &at, int group, trace_t &tr );
	const GnLadder *Ladder();
	void LadderVelocity( const GnLadder &ladder );
	void EdgeFriction();
	void CheckLeap();
	void Leap();
	void Swim();
	void Toss();
	void Wade();
	void UpdateStep();
	void PlayStep( int step, float volume );
	int StepUnder();

	bool m_onLadder;
};

static CGnMovement g_GameMovement;
IGameMovement *g_pGameMovement = (IGameMovement *)&g_GameMovement;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CGameMovement, IGameMovement, INTERFACENAME_GAMEMOVEMENT, g_GameMovement );

void CGnMovement::Box( const Vector &start, const Vector &end, bool ducked, trace_t &tr )
{
	GN_TracePlayer( start, end, ducked ? 3 : 1, player, tr );
}

void CGnMovement::TracePlayerBBox( const Vector &start, const Vector &end, unsigned int mask, int group, trace_t &tr )
{
	if ( GN_Native() && mask == PlayerSolidMask() )
		Box( start, end, ( player->GetFlags() & FL_DUCKING ) != 0, tr );
	else
		BaseClass::TracePlayerBBox( start, end, mask, group, tr );
}

CBaseHandle CGnMovement::TestPlayerPosition( const Vector &at, int group, trace_t &tr )
{
	if ( !GN_Native() )
		return BaseClass::TestPlayerPosition( at, group, tr );
	Box( at, at, ( player->GetFlags() & FL_DUCKING ) != 0, tr );
	return tr.startsolid && tr.m_pEnt ? tr.m_pEnt->GetRefEHandle() : CBaseHandle( INVALID_EHANDLE_INDEX );
}

void CGnMovement::PlayerMove()							// PM_PlayerMove
{
	if ( !GN_Native() )
	{
		BaseClass::PlayerMove();
		return;
	}
	CheckParameters();
	mv->m_outWishVel.Init();
	mv->m_outJumpVel.Init();
	MoveHelper()->ResetTouchList();
	ReduceTimers();
	AngleVectors( mv->m_vecAngles, &m_vecForward, &m_vecRight, &m_vecUp );		// with the kick of the shots, unlike Source

	if ( GN_TankOf( player ) )								// the vehicle moves us
	{
		mv->SetAbsOrigin( mv->GetAbsOrigin() + mv->m_vecVelocity * gpGlobals->frametime );
		return;
	}
	const int type = player->GetMoveType();
	if ( type != MOVETYPE_NOCLIP && type != MOVETYPE_NONE && type != MOVETYPE_OBSERVER && CheckStuck() )
		return;
	CategorizePosition();
	m_nOldWaterLevel = player->GetWaterLevel();
	if ( !player->GetGroundEntity() )
		player->m_Local.m_flFallVelocity = -mv->m_vecVelocity.z;

	const bool dead = IsDead(), train = ( player->GetFlags() & FL_ONTRAIN ) != 0;
	const GnLadder *ladder = !dead && !train && type != MOVETYPE_NOCLIP ? Ladder() : NULL;
	m_onLadder = ladder != NULL;
	UpdateStep();
	Duck();
	if ( !dead && !train )
	{
		if ( ladder )
			LadderVelocity( *ladder );
		else if ( player->GetMoveType() == MOVETYPE_LADDER )
			player->SetMoveType( MOVETYPE_WALK );
	}
	// Slow down, I'm pulling it! (a box maybe) but only when I'm standing on ground
	if ( player->GetGroundEntity() && mv->m_nButtons & IN_USE )
		mv->m_vecVelocity *= 0.3f;

	switch ( player->GetMoveType() )
	{
	case MOVETYPE_NONE:
		break;
	case MOVETYPE_NOCLIP:
		FullNoClipMove( sv_noclipspeed.GetFloat(), sv_noclipaccelerate.GetFloat() );
		break;
	case MOVETYPE_FLY:
	case MOVETYPE_FLYGRAVITY:
		Toss();
		break;
	case MOVETYPE_LADDER:
		CheckWater();
		if ( !( mv->m_nButtons & IN_JUMP ) )
			mv->m_nOldButtons &= ~IN_JUMP;
		mv->m_vecVelocity += player->GetBaseVelocity();
		TryPlayerMove();
		mv->m_vecVelocity -= player->GetBaseVelocity();
		break;
	case MOVETYPE_OBSERVER:
		FullObserverMove();
		break;
	default:
		FullWalkMove();
		break;
	}
}

int CGnMovement::CheckStuck()							// PM_CheckStuck, on the server
{
	extern void CreateStuckTable();
	extern int GetRandomStuckOffsets( CBasePlayer *player, Vector &offset );
	extern void ResetStuckOffsets( CBasePlayer *player );
	if ( !GN_Native() )
		return BaseClass::CheckStuck();
	static float s_checked;
	trace_t tr;
	CreateStuckTable();
	const Vector at = mv->GetAbsOrigin();
	if ( TestPlayerPosition( at, COLLISION_GROUP_PLAYER_MOVEMENT, tr ) == INVALID_ENTITY_HANDLE )
	{
		ResetStuckOffsets( player );
		return 0;
	}
	const float time = gpGlobals->curtime;
	if ( s_checked <= time && s_checked >= time - 0.05f )
		return 1;
	s_checked = time;
	MoveHelper()->AddToTouched( tr, mv->m_vecVelocity );
	Vector offset;
	const int i = GetRandomStuckOffsets( player, offset );
	if ( TestPlayerPosition( at + offset, COLLISION_GROUP_PLAYER_MOVEMENT, tr ) != INVALID_ENTITY_HANDLE )
		return 1;
	ResetStuckOffsets( player );
	if ( i >= 27 )											// sic: the small steps do not move him, but he may try to walk
		mv->SetAbsOrigin( at + offset );
	return 0;
}

void CGnMovement::CheckParameters()						// PM_CheckParamters
{
	if ( !GN_Native() )
	{
		BaseClass::CheckParameters();
		return;
	}
	const int type = player->GetMoveType();
	if ( type != MOVETYPE_NOCLIP && type != MOVETYPE_OBSERVER )
	{
		// The walking key, which the original's client applies to its cl_forwardspeed of 400 (cl_movespeedkey 0.3, input.cpp).
		// Source's client sends 450 and leaves the key to the server.
		if ( mv->m_nButtons & IN_SPEED )
		{
			const float walk = 0.3f * 400 / 450;
			mv->m_flForwardMove *= walk;
			mv->m_flSideMove *= walk;
			mv->m_flUpMove *= walk;
		}
		if ( mv->m_flClientMaxSpeed != 0 )
			mv->m_flMaxSpeed = MIN( mv->m_flClientMaxSpeed, mv->m_flMaxSpeed );
		const float speed = Vector( mv->m_flForwardMove, mv->m_flSideMove, mv->m_flUpMove ).Length();
		if ( speed > mv->m_flMaxSpeed )
		{
			const float ratio = mv->m_flMaxSpeed / speed;
			mv->m_flForwardMove *= ratio;
			mv->m_flSideMove *= ratio;
			mv->m_flUpMove *= ratio;
		}
	}
	if ( player->GetFlags() & ( FL_FROZEN | FL_ONTRAIN ) || IsDead() )
		mv->m_flForwardMove = mv->m_flSideMove = mv->m_flUpMove = 0;

	DecayPunchAngle();

	if ( IsDead() )
	{
		mv->m_vecAngles = mv->m_vecOldAngles;
		player->SetViewOffset( Vector( 0, 0, Half() - 8 ) );		// PM_DEAD_VIEWHEIGHT
	}
	else
	{
		const QAngle angles = mv->m_vecAngles + player->m_Local.m_vecPunchAngle;
		mv->m_vecAngles[ROLL] = CalcRoll( angles, mv->m_vecVelocity, sv_rollangle.GetFloat(), sv_rollspeed.GetFloat() ) * 4;
		mv->m_vecAngles[PITCH] = angles[PITCH];
		mv->m_vecAngles[YAW] = angles[YAW];
	}
	if ( mv->m_vecAngles[YAW] > 180 )
		mv->m_vecAngles[YAW] -= 360;
}

void CGnMovement::DecayPunchAngle()						// PM_DropPunchAngle
{
	if ( !GN_Native() )
	{
		BaseClass::DecayPunchAngle();
		return;
	}
	QAngle punch = player->m_Local.m_vecPunchAngle;
	const float length = punch.Length();
	if ( length > 0 )
		player->m_Local.m_vecPunchAngle = punch * ( MAX( length - ( 10 + length * 0.5f ) * gpGlobals->frametime, 0.0f ) / length );
	player->m_Local.m_vecPunchAngleVel.Init( 0, 0, 0 );
}

void CGnMovement::CategorizePosition()					// PM_CatagorizePosition
{
	if ( !GN_Native() )
	{
		BaseClass::CategorizePosition();
		return;
	}
	CheckWater();
	if ( player->IsObserver() )
		return;
	if ( mv->m_vecVelocity.z > 180 )					// shooting up really fast
		SetGroundEntity( NULL );
	else
	{
		trace_t tr;
		Box( mv->GetAbsOrigin(), mv->GetAbsOrigin() - Vector( 0, 0, 2 ), ( player->GetFlags() & FL_DUCKING ) != 0, tr );
		if ( !tr.m_pEnt || tr.plane.normal.z < 0.7f )
			SetGroundEntity( NULL );
		else
		{
			player->m_flWaterJumpTime = 0;
			const float down = mv->m_vecVelocity.z;
			SetGroundEntity( &tr );
			mv->m_vecVelocity.z = down;					// Source ends the fall here; the original does not under water
			if ( player->GetWaterLevel() < 2 && !tr.startsolid && !tr.allsolid )
				mv->SetAbsOrigin( tr.endpos );
			if ( !tr.m_pEnt->IsWorld() )				// so signal that we are touching something
				MoveHelper()->AddToTouched( tr, mv->m_vecVelocity );
		}
	}
	player->m_surfaceFriction = 1;						// no slippery materials in the original
}

void CGnMovement::FullWalkMove()						// PM_PlayerMove, MOVETYPE_WALK
{
	if ( !GN_Native() )
	{
		BaseClass::FullWalkMove();
		return;
	}
	if ( player->GetWaterLevel() <= 1 && !player->m_flWaterJumpTime )
		StartGravity();
	if ( player->m_flWaterJumpTime )
	{
		Leap();
		TryPlayerMove();
		CheckWater();
		return;
	}
	if ( player->GetWaterLevel() >= 2 )
	{
		if ( player->GetWaterLevel() == 2 )
			CheckLeap();
		if ( mv->m_vecVelocity.z < 0 )					// falling again: he does not jump out any more
			player->m_flWaterJumpTime = 0;
		if ( mv->m_nButtons & IN_JUMP )
			CheckJumpButton();
		else
			mv->m_nOldButtons &= ~IN_JUMP;
		Swim();
		mv->m_vecVelocity -= player->GetBaseVelocity();
		CategorizePosition();
		if ( ( m_nOldWaterLevel == 0 ) != ( player->GetWaterLevel() == 0 ) )
			Wade();
		return;
	}
	if ( mv->m_nButtons & IN_JUMP )
	{
		if ( !m_onLadder )
			CheckJumpButton();
	}
	else
		mv->m_nOldButtons &= ~IN_JUMP;

	if ( player->GetGroundEntity() )
	{
		mv->m_vecVelocity.z = 0;
		EdgeFriction();
	}
	CheckVelocity();
	if ( player->GetGroundEntity() )
		WalkMove();
	else
	{
		const QAngle view = mv->m_vecViewAngles;		// Source steers by these in the air; the original by the ones with roll and kick
		mv->m_vecViewAngles = mv->m_vecAngles;
		AirMove();
		mv->m_vecViewAngles = view;
	}
	CategorizePosition();
	CheckVelocity();
	if ( player->GetWaterLevel() <= 1 )
		FinishGravity();
	if ( player->GetGroundEntity() )
		mv->m_vecVelocity.z = 0;
	CheckFalling();

	if ( ( m_nOldWaterLevel == 0 ) != ( player->GetWaterLevel() == 0 ) )
		Wade();											// PM_PlayWaterSounds
}

//-----------------------------------------------------------------------------
// Water: PM_CheckWater, PM_CheckWaterJump, PM_WaterJump, PM_WaterMove
//-----------------------------------------------------------------------------
bool CGnMovement::CheckWater()
{
	if ( !GN_Native() )
		return BaseClass::CheckWater();
	const Vector feet = mv->GetAbsOrigin();
	const float heights[] = { 1, Half(), player->GetViewOffset().z };
	int level = 0, type = GN_EMPTY;
	for ( ; level < 3; level++ )
	{
		const int contents = GN_Contents( feet + Vector( 0, 0, heights[level] ) );
		if ( !GN_IsLiquid( contents ) )
			break;
		if ( !level )
			type = contents;
	}
	player->SetWaterLevel( level );
	player->SetWaterType( type == GN_EMPTY ? CONTENTS_EMPTY : type == GN_WATER ? CONTENTS_WATER : CONTENTS_SLIME );
	return level > 1;
}

void CGnMovement::Wade()
{
	GN_Sound( player, CHAN_BODY, UTIL_VarArgs( "player/pl_wade%d.wav", random->RandomInt( 1, 4 ) ) );
}

void CGnMovement::CheckLeap()							// at an edge he can jump out over
{
	if ( player->m_flWaterJumpTime || mv->m_vecVelocity.z < -180 )
		return;
	Vector speed( mv->m_vecVelocity.x, mv->m_vecVelocity.y, 0 ), ahead( m_vecForward.x, m_vecForward.y, 0 );
	VectorNormalize( ahead );
	if ( VectorNormalize( speed ) != 0 && DotProduct( speed, ahead ) < 0 )		// backing in from steps or something
		return;
	Vector from = mv->GetAbsOrigin() + Vector( 0, 0, Half() + 8 );
	trace_t tr;
	GN_TracePlayer( from, from + ahead * 24, 0, player, tr );
	if ( tr.fraction == 1 || fabsf( tr.plane.normal.z ) >= 0.1f )
		return;
	from.z += Half() - 8;
	player->m_vecWaterJumpVel = tr.plane.normal * -50;
	GN_TracePlayer( from, from + ahead * 24, 0, player, tr );
	if ( tr.fraction < 1 )
		return;
	player->m_flWaterJumpTime = 2000;
	mv->m_vecVelocity.z = 225;
	mv->m_nOldButtons |= IN_JUMP;
	player->AddFlag( FL_WATERJUMP );
}

void CGnMovement::Leap()
{
	player->m_flWaterJumpTime -= 1000 * gpGlobals->frametime;
	if ( player->m_flWaterJumpTime < 0 || !player->GetWaterLevel() )
	{
		player->m_flWaterJumpTime = 0;
		player->RemoveFlag( FL_WATERJUMP );
	}
	mv->m_vecVelocity.x = player->m_vecWaterJumpVel.x;
	mv->m_vecVelocity.y = player->m_vecWaterJumpVel.y;
}

void CGnMovement::Swim()
{
	Vector wish = m_vecForward * mv->m_flForwardMove + m_vecRight * mv->m_flSideMove;
	if ( !mv->m_flForwardMove && !mv->m_flSideMove && !mv->m_flUpMove )
		wish.z -= 60;									// drift towards bottom
	else
		wish.z += mv->m_flUpMove;
	const float length = VectorNormalize( wish );
	const float wanted = MIN( length, mv->m_flMaxSpeed ) * 0.8;

	mv->m_vecVelocity += player->GetBaseVelocity();
	const float speed = mv->m_vecVelocity.Length();
	const float slower = speed ? MAX( speed - gpGlobals->frametime * speed * sv_friction.GetFloat(), 0.0f ) : 0;
	if ( speed )
		mv->m_vecVelocity *= slower / speed;
	if ( wanted < 0.1f )
		return;											// sic: he does not move at all then
	if ( wanted > slower )
		mv->m_vecVelocity += wish * MIN( sv_accelerate.GetFloat() * wanted * gpGlobals->frametime, wanted - slower );

	// Assume it is a stair or a slope, so press down from stepheight above
	const Vector dest = mv->GetAbsOrigin() + mv->m_vecVelocity * gpGlobals->frametime;
	trace_t tr;
	TracePlayerBBox( dest + Vector( 0, 0, sv_stepsize.GetFloat() + 1 ), dest, PlayerSolidMask(), COLLISION_GROUP_PLAYER_MOVEMENT, tr );
	if ( !tr.startsolid && !tr.allsolid )
		mv->SetAbsOrigin( tr.endpos );
	else
		TryPlayerMove();
}

void CGnMovement::EdgeFriction()						// PM_Friction
{
	const float speed = mv->m_vecVelocity.Length();
	if ( speed < 0.1f )
		return;
	Vector start = mv->GetAbsOrigin(), end;
	start.x += mv->m_vecVelocity.x / speed * 16;
	start.y += mv->m_vecVelocity.y / speed * 16;
	start.z -= Half();									// the middle of the body goes where the feet are
	end = start - Vector( 0, 0, 34 );
	trace_t tr;
	Box( start, end, ( player->GetFlags() & FL_DUCKING ) != 0, tr );
	float friction = sv_friction.GetFloat();
	if ( tr.fraction == 1 && !tr.startsolid )
		friction *= 2;									// "edgefriction"
	const float control = MAX( speed, sv_stopspeed.GetFloat() );
	mv->m_vecVelocity *= MAX( speed - control * friction * gpGlobals->frametime, 0.0f ) / speed;
}

void CGnMovement::WalkMove()							// PM_WalkMove: like Source's, but nothing holds the player to the ground
{
	if ( !GN_Native() )
	{
		BaseClass::WalkMove();
		return;
	}
	Vector forward = m_vecForward, right = m_vecRight;
	forward.z = right.z = 0;
	VectorNormalize( forward );
	VectorNormalize( right );
	Vector dir = forward * mv->m_flForwardMove + right * mv->m_flSideMove;
	const float wanted = VectorNormalize( dir );		// not inside MIN: the macro would do it twice
	const float speed = MIN( wanted, mv->m_flMaxSpeed );

	const CBaseEntity *ground = player->GetGroundEntity();
	mv->m_vecVelocity.z = 0;
	Accelerate( dir, speed, sv_accelerate.GetFloat() );
	mv->m_vecVelocity.z = 0;
	mv->m_vecVelocity += player->GetBaseVelocity();
	if ( mv->m_vecVelocity.Length() < 1 )
	{
		mv->m_vecVelocity.Init();
		mv->m_vecVelocity -= player->GetBaseVelocity();
		return;
	}
	Vector end = mv->GetAbsOrigin() + mv->m_vecVelocity * gpGlobals->frametime;
	end.z = mv->GetAbsOrigin().z;
	trace_t tr;
	TracePlayerBBox( mv->GetAbsOrigin(), end, PlayerSolidMask(), COLLISION_GROUP_PLAYER_MOVEMENT, tr );
	if ( tr.fraction == 1 )
		mv->SetAbsOrigin( tr.endpos );
	else if ( ground || player->GetWaterLevel() )		// Don't walk up stairs if not on ground.
		StepMove( end, tr );
	mv->m_vecVelocity -= player->GetBaseVelocity();
}

static void Clip( const Vector &in, const Vector &normal, Vector &out )		// PM_ClipVelocity; no bounce: the friction is always 1
{
	const float backoff = DotProduct( in, normal );
	for ( int i = 0; i < 3; i++ )
	{
		out[i] = in[i] - normal[i] * backoff;
		if ( out[i] > -0.1f && out[i] < 0.1f )			// STOP_EPSILON; Source has none
			out[i] = 0;
	}
}

void CGnMovement::Toss()								// PM_Physics_Toss: the dead
{
	if ( !GN_Native() )
	{
		FullTossMove();
		return;
	}
	CheckWater();
	if ( mv->m_vecVelocity.z > 0 )
		SetGroundEntity( NULL );
	Vector push = player->GetBaseVelocity();
	if ( player->GetGroundEntity() && push == vec3_origin && mv->m_vecVelocity == vec3_origin )
		return;
	CheckVelocity();
	if ( player->GetMoveType() == MOVETYPE_FLYGRAVITY )		// PM_AddGravity: all of it at once
	{
		mv->m_vecVelocity.z += ( push.z - ( player->GetGravity() ? player->GetGravity() : 1 ) * sv_gravity.GetFloat() ) * gpGlobals->frametime;
		push.z = 0;
		player->SetBaseVelocity( push );
		CheckVelocity();
	}
	trace_t tr;
	TracePlayerBBox( mv->GetAbsOrigin(), mv->GetAbsOrigin() + ( mv->m_vecVelocity + push ) * gpGlobals->frametime, PlayerSolidMask(), COLLISION_GROUP_PLAYER_MOVEMENT, tr );
	mv->SetAbsOrigin( tr.endpos );
	if ( tr.fraction < 1 )
		MoveHelper()->AddToTouched( tr, mv->m_vecVelocity );
	if ( tr.allsolid || ( tr.fraction < 1 && tr.plane.normal.z > 0.7f ) )
	{
		SetGroundEntity( &tr );
		mv->m_vecVelocity.Init();
	}
	else if ( tr.fraction < 1 )
		Clip( mv->m_vecVelocity, tr.plane.normal, mv->m_vecVelocity );
	CheckWater();
}

int CGnMovement::TryPlayerMove( Vector *firstDest, trace_t *firstTrace )		// PM_FlyMove
{
	if ( !GN_Native() )
		return BaseClass::TryPlayerMove( firstDest, firstTrace );
	enum { MAX_PLANES = 5 };								// MAX_CLIP_PLANES
	Vector planes[MAX_PLANES], original = mv->m_vecVelocity;
	const Vector primal = original;
	int count = 0, blocked = 0;
	float left = gpGlobals->frametime, moved = 0;
	for ( int bump = 0; bump < 4 && mv->m_vecVelocity != vec3_origin; bump++ )
	{
		trace_t tr;
		TracePlayerBBox( mv->GetAbsOrigin(), mv->GetAbsOrigin() + mv->m_vecVelocity * left, PlayerSolidMask(), COLLISION_GROUP_PLAYER_MOVEMENT, tr );
		moved += tr.fraction;
		if ( tr.allsolid )
		{
			mv->m_vecVelocity.Init();
			return 4;
		}
		if ( tr.fraction > 0 )
		{
			mv->SetAbsOrigin( tr.endpos );
			original = mv->m_vecVelocity;
			count = 0;
		}
		if ( tr.fraction == 1 )
			break;
		MoveHelper()->AddToTouched( tr, mv->m_vecVelocity );
		blocked |= ( tr.plane.normal.z > 0.7f ? 1 : 0 ) | ( !tr.plane.normal.z ? 2 : 0 );
		left -= left * tr.fraction;
		if ( count >= MAX_PLANES )
		{
			mv->m_vecVelocity.Init();
			break;
		}
		planes[count++] = tr.plane.normal;

		if ( player->GetMoveType() == MOVETYPE_WALK && !player->GetGroundEntity() )
		{
			Vector clipped = original;
			for ( int i = 0; i < count; i++ )
			{
				Clip( original, planes[i], clipped );
				if ( planes[i].z > 0.7f )				// sic: only a floor counts for the next plane
					original = clipped;
			}
			mv->m_vecVelocity = original = clipped;
			continue;
		}
		int i = 0;
		for ( ; i < count; i++ )
		{
			Clip( original, planes[i], mv->m_vecVelocity );
			int j = 0;
			while ( j < count && ( j == i || DotProduct( mv->m_vecVelocity, planes[j] ) >= 0 ) )
				j++;
			if ( j == count )
				break;
		}
		if ( i == count )								// along the crease
		{
			if ( count != 2 )
			{
				mv->m_vecVelocity.Init();
				break;
			}
			const Vector dir = CrossProduct( planes[0], planes[1] );		// sic: its length is not 1
			mv->m_vecVelocity = dir * DotProduct( dir, mv->m_vecVelocity );
		}
		if ( DotProduct( mv->m_vecVelocity, primal ) <= 0 )
		{
			mv->m_vecVelocity.Init();
			break;
		}
	}
	if ( moved == 0 )
		mv->m_vecVelocity.Init();
	return blocked;
}

void CGnMovement::StepMove( Vector &dest, trace_t &trace )		// the second half of PM_WalkMove
{
	if ( !GN_Native() )
	{
		BaseClass::StepMove( dest, trace );
		return;
	}
	const Vector start = mv->GetAbsOrigin(), velocity = mv->m_vecVelocity, step( 0, 0, sv_stepsize.GetFloat() );
	TryPlayerMove();
	const Vector down = mv->GetAbsOrigin(), downVelocity = mv->m_vecVelocity;

	mv->SetAbsOrigin( start );
	mv->m_vecVelocity = velocity;
	trace_t tr;
	TracePlayerBBox( start, start + step, PlayerSolidMask(), COLLISION_GROUP_PLAYER_MOVEMENT, tr );
	if ( !tr.startsolid && !tr.allsolid )
		mv->SetAbsOrigin( tr.endpos );
	TryPlayerMove();
	TracePlayerBBox( mv->GetAbsOrigin(), mv->GetAbsOrigin() - step, PlayerSolidMask(), COLLISION_GROUP_PLAYER_MOVEMENT, tr );
	bool up = tr.plane.normal.z >= 0.7f;
	if ( up )
	{
		if ( !tr.startsolid && !tr.allsolid )
			mv->SetAbsOrigin( tr.endpos );
		up = ( down - start ).Length2DSqr() <= ( mv->GetAbsOrigin() - start ).Length2DSqr();
	}
	if ( up )
		mv->m_vecVelocity.z = downVelocity.z;			// from the move below
	else
	{
		mv->SetAbsOrigin( down );
		mv->m_vecVelocity = downVelocity;
	}
	mv->m_outStepHeight += MAX( mv->GetAbsOrigin().z - start.z, 0.0f );
}

void CGnMovement::Duck()								// PM_Duck
{
	if ( !GN_Native() )
	{
		BaseClass::Duck();
		return;
	}
	const bool held = ( mv->m_nButtons & IN_DUCK ) != 0;
	const bool pressed = held && !( mv->m_nOldButtons & IN_DUCK );
	if ( held )
		mv->m_nOldButtons |= IN_DUCK;
	else
		mv->m_nOldButtons &= ~IN_DUCK;
	if ( IsDead() || !( held || player->m_Local.m_bDucking || player->GetFlags() & FL_DUCKING ) )
		return;

	mv->m_flForwardMove *= 0.333f;
	mv->m_flSideMove *= 0.333f;
	mv->m_flUpMove *= 0.333f;
	const bool ground = player->GetGroundEntity() != NULL;
	if ( held )
	{
		if ( pressed && !( player->GetFlags() & FL_DUCKING ) )
		{
			player->m_Local.m_flDucktime = DUCK_TIME;
			player->m_Local.m_bDucking = true;
		}
		if ( !player->m_Local.m_bDucking )
			return;
		const float time = MAX( 0.0f, 1 - player->m_Local.m_flDucktime / 1000 );
		if ( time < TIME_TO_DUCK_ && ground )
		{
			const float f = SimpleSpline( time / TIME_TO_DUCK_ );
			player->SetViewOffset( Vector( 0, 0, VIEW_DUCK * f + VIEW_STAND * ( 1 - f ) ) );
			return;
		}
		player->SetViewOffset( Vector( 0, 0, VIEW_DUCK ) );
		player->AddFlag( FL_DUCKING );
		player->m_Local.m_bDucked = true;
		player->m_Local.m_bDucking = false;
		if ( ground )									// the feet stay where they are; the middle comes down
		{
			FixPlayerCrouchStuck( true );
			CategorizePosition();
		}
		else											// the middle stays where it is; the feet come up
			mv->SetAbsOrigin( mv->GetAbsOrigin() + Vector( 0, 0, 18 ) );
		return;
	}
	Vector origin = mv->GetAbsOrigin();
	if ( !ground && player->GetFlags() & FL_DUCKING )
		origin.z -= 18;
	else if ( ground && !( player->GetFlags() & FL_DUCKING ) )		// sic: let go before he is down, and he is put 18 units above the floor
		origin.z += 18;
	trace_t tr;
	Box( origin, origin, false, tr );
	if ( tr.startsolid )
		return;
	player->RemoveFlag( FL_DUCKING );
	player->m_Local.m_bDucked = false;
	player->m_Local.m_bDucking = false;
	player->m_Local.m_flDucktime = 0;
	player->SetViewOffset( Vector( 0, 0, VIEW_STAND ) );
	mv->SetAbsOrigin( origin );
	CategorizePosition();
}

bool CGnMovement::CheckJumpButton()						// PM_Jump
{
	if ( !GN_Native() )
		return BaseClass::CheckJumpButton();
	if ( !IsDead() && player->m_flWaterJumpTime )
	{
		player->m_flWaterJumpTime = MAX( player->m_flWaterJumpTime - 1000 * gpGlobals->frametime, 0.0f );
		return false;
	}
	if ( !IsDead() && player->GetWaterLevel() >= 2 )		// swimming, not jumping
	{
		SetGroundEntity( NULL );
		const int liquid = GN_Contents( mv->GetAbsOrigin() + Vector( 0, 0, 1 ) );
		mv->m_vecVelocity.z = liquid == GN_WATER ? 100 : liquid == GN_SLIME ? 80 : 50;
		if ( player->m_flSwimSoundTime <= 0 )
		{
			player->m_flSwimSoundTime = 1000;
			Wade();
		}
		return false;
	}
	if ( IsDead() || !player->GetGroundEntity() )
	{
		mv->m_nOldButtons |= IN_JUMP;					// don't jump again until released
		return false;
	}
	if ( mv->m_nOldButtons & IN_JUMP )
		return false;									// don't pogo stick
	SetGroundEntity( NULL );
	PlayStep( StepUnder(), 1 );
	mv->m_vecVelocity.z = sqrt( 2 * 800 * 45.0f );
	FinishGravity();
	mv->m_nOldButtons |= IN_JUMP;
	return true;
}

void CGnMovement::CheckFalling()						// PM_CheckFalling, and the damage from CBasePlayer::PostThink
{
	if ( !GN_Native() )
	{
		BaseClass::CheckFalling();
		return;
	}
	if ( !player->GetGroundEntity() )
		return;
	const float fall = player->m_Local.m_flFallVelocity;
	player->m_Local.m_flFallVelocity = 0;
	if ( IsDead() || fall < FALL_PUNCH )
		return;
	float volume = 0.5f;
	if ( player->GetWaterLevel() == 0 )
	{
		if ( fall > SAFE_FALL )
		{
			GN_Sound( player, CHAN_VOICE, "player/pl_fallpain3.wav" );
			volume = 1;
			CTakeDamageInfo info( GetContainingEntity( INDEXENT( 0 ) ), GetContainingEntity( INDEXENT( 0 ) ), ( fall - SAFE_FALL ) * 100 / ( FATAL_FALL - SAFE_FALL ), DMG_FALL );
			player->TakeDamage( info );
			player->m_Local.m_vecPunchAngle.SetX( 0 );
		}
		else if ( fall > SAFE_FALL / 2 )
			volume = 0.85f;
	}
	player->m_flStepSoundTime = 0;
	UpdateStep();
	PlayStep( StepUnder(), volume );
	player->m_Local.m_vecPunchAngle.SetZ( fall * 0.013f );		// punch z axis
	if ( player->m_Local.m_vecPunchAngle->x > 8 )
		player->m_Local.m_vecPunchAngle.SetX( 8 );
}

//-----------------------------------------------------------------------------
// Ladders: PM_Ladder and PM_LadderMove. Being inside one is enough to be on it.
//-----------------------------------------------------------------------------
const GnLadder *CGnMovement::Ladder()
{
	for ( int i = 0; i < g_gnLadders.Count(); i++ )
		if ( GN_OnLadder( g_gnLadders[i], mv->GetAbsOrigin(), ( player->GetFlags() & FL_DUCKING ) != 0 ) )
			return &g_gnLadders[i];
	return NULL;
}

void CGnMovement::LadderVelocity( const GnLadder &ladder )
{
	player->SetMoveType( MOVETYPE_LADDER );
	const Vector body = mv->GetAbsOrigin() + Vector( 0, 0, Half() );
	const bool floor = enginetrace->GetPointContents( mv->GetAbsOrigin() - Vector( 0, 0, 1 ) ) & CONTENTS_SOLID;
	trace_t tr;
	UTIL_TraceLine( body, ( ladder.mins + ladder.maxs ) * 0.5f, CONTENTS_LADDER, player, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction == 1 )
		return;
	if ( mv->m_nButtons & IN_JUMP )
	{
		player->SetMoveType( MOVETYPE_WALK );
		mv->m_vecVelocity = tr.plane.normal * LADDER_JUMP;
		return;
	}
	float forward = 0, right = 0;
	if ( mv->m_nButtons & IN_BACK )
		forward -= CLIMB;
	if ( mv->m_nButtons & IN_FORWARD )
		forward += CLIMB;
	if ( mv->m_nButtons & IN_MOVELEFT )
		right -= CLIMB;
	if ( mv->m_nButtons & IN_MOVERIGHT )
		right += CLIMB;
	if ( !forward && !right )
	{
		mv->m_vecVelocity.Init();
		return;
	}
	const Vector way = m_vecForward * forward + m_vecRight * right, normal = tr.plane.normal;
	Vector across = CrossProduct( Vector( 0, 0, 1 ), normal );
	VectorNormalize( across );
	const float into = DotProduct( way, normal );
	// The speed into the face of the ladder becomes speed up it
	mv->m_vecVelocity = way - normal * into - CrossProduct( normal, across ) * into;
	if ( floor && into > 0 )							// on ground moving away from the ladder
		mv->m_vecVelocity += normal * CLIMB;
}

bool GN_IsMetal( const char *material ) { return GN_TextureType( material ) == 'M'; }

//-----------------------------------------------------------------------------
int CGnMovement::StepUnder()
{
	const Vector body = mv->GetAbsOrigin() + Vector( 0, 0, Half() );
	trace_t tr;
	UTIL_TraceLine( body, body - Vector( 0, 0, 64 ), MASK_SOLID_BRUSHONLY, player, COLLISION_GROUP_NONE, &tr );
	return tr.fraction < 1 ? StepOf( tr.surface.name ) : STEP_CONCRETE;
}

void CGnMovement::PlayStep( int step, float volume )	// PM_PlayStepSound: 1 and 3 are the right foot, 2 and 4 the left
{
	player->m_Local.m_nStepside = !player->m_Local.m_nStepside;
	int foot = random->RandomInt( 0, 1 ) * 2 + 1 + ( player->m_Local.m_nStepside ? 1 : 0 );
	if ( step == STEP_TILE && !random->RandomInt( 0, 4 ) )
		foot = 5;
	if ( step == STEP_WADE )
	{
		static int s_skip;
		if ( s_skip++ == 0 )
			return;
		if ( s_skip > 3 )
			s_skip = 0;
	}
	char file[64];
	Q_snprintf( file, sizeof( file ), "player/pl_%s%d.wav", s_steps[step], foot );
	GN_Sound( player, CHAN_BODY, file, volume );
}

void CGnMovement::UpdateStep()							// PM_UpdateStepSound
{
	if ( player->m_flStepSoundTime > 0 )				// PM_ReduceTimers
		player->m_flStepSoundTime = MAX( player->m_flStepSoundTime - 1000 * gpGlobals->frametime, 0.0f );
	if ( player->m_flStepSoundTime > 0 || player->GetFlags() & FL_FROZEN )
		return;
	const float speed = mv->m_vecVelocity.Length();
	const bool ladder = player->GetMoveType() == MOVETYPE_LADDER, ducked = ( player->GetFlags() & FL_DUCKING ) != 0;
	if ( ( !ladder && !player->GetGroundEntity() ) || speed <= 0 )
		return;
	const bool walking = speed < ( ducked || ladder ? 80 : 210 );
	int step;
	float volume;
	if ( ladder )
	{
		step = STEP_LADDER;
		volume = 0.35f;
		player->m_flStepSoundTime = 350;
	}
	else if ( GN_Contents( mv->GetAbsOrigin() + Vector( 0, 0, Half() * 0.4f ) ) == GN_WATER )		// the knees
	{
		step = STEP_WADE;
		volume = 0.65f;
		player->m_flStepSoundTime = 600;
	}
	else
	{
		step = GN_Contents( mv->GetAbsOrigin() ) == GN_WATER ? STEP_SLOSH : StepUnder();
		volume = step == STEP_DIRT ? ( walking ? 0.25f : 0.55f ) : step == STEP_VENT ? ( walking ? 0.4f : 0.7f ) : walking ? 0.2f : 0.5f;
		player->m_flStepSoundTime = walking ? 400 : 300;
	}
	if ( ducked || ladder )
		player->m_flStepSoundTime += 100;				// slower step time if ducking
	if ( ducked )
		volume *= 0.35f;
	PlayStep( step, volume );
}
