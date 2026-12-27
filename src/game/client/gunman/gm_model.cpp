// Client side of server/gunman/gm_model.h: moves the bones of a studio model as the renderer in hw.dll did.
#include "cbase.h"
#include "c_baseanimating.h"
#include "bone_setup.h"
#include "filesystem.h"
#include "istudiorender.h"
#include "iefx.h"
#include "dlight.h"
#include "engine/ivmodelrender.h"
#include "gm_mouth.h"
#include "gm_light.h"
#include "gm_hud.h"
#include "gm_ragdoll.h"
#include "gm_launch.h"
#include "model_types.h"
#include "tier0/vprof.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

class C_GmModel : public C_BaseAnimating
{
public:
	DECLARE_CLASS( C_GmModel, C_BaseAnimating );
	DECLARE_CLIENTCLASS();

	C_GmModel();
	virtual ~C_GmModel() { delete m_doll; }
	virtual int DrawModel( int flags );
	void ShowInHand( const GmClientView &view );
	void RunEvents();
	void ShowEffect( const GmEffectModel &from );
	virtual RenderGroup_t GetRenderGroup() { return m_inHand ? RENDER_GROUP_VIEW_MODEL_OPAQUE : BaseClass::GetRenderGroup(); }
	virtual void PostDataUpdate( DataUpdateType_t type );
	virtual const QAngle &GetRenderAngles();
	virtual bool Interpolate( float time );
	virtual bool ShouldInterpolate() { return m_glide || BaseClass::ShouldInterpolate(); }
	virtual void GetRenderBounds( Vector &mins, Vector &maxs );
	void Fall();
	void Fallen();
	virtual ShadowType_t ShadowCastType() { return SHADOWS_NONE; }		// the original has none
	virtual void DoAnimationEvents( CStudioHdr * ) {}						// see RunEvents
	virtual void StandardBlendingRules( CStudioHdr *hdr, Vector pos[], Quaternion q[], float time, int boneMask );
	virtual void BuildTransformations( CStudioHdr *hdr, Vector *pos, Quaternion q[], const matrix3x4_t &camera, int boneMask,
		CBoneBitList &computed );

private:
	struct State { int sequence; float frame, framerate, animtime; unsigned controllers, blending; Vector origin; QAngle angles; };
	bool Glides() { return m_glide && !GetFollowedEntity(); }
	float Frame( CStudioHdr *hdr, float time );
	void DrawShell( int flags );
	void PoseParameters( CStudioHdr *hdr, float time, float *pose );

	float m_flGmFrame, m_flGmFrameRate, m_flGmAnimTime;
	int m_controllers, m_blending, m_transform, m_glide;		// m_transform: the render effect, if it is one that is done here
	int m_shell;						// colour and size of the glow shell: red, green, blue, amount from the lowest byte up
	bool m_lightFromAbove;
	bool m_inHand;						// Source asks for the group again every frame; in the wrong one the hand goes through walls

	State m_now, m_before;				// what the server said last, and what it said before the time changed
	float m_carriedUntil;				// something else moved it, for example a lift: it does not glide
	int m_oldSequence;					// the sequence that is being left,
	float m_sequenceTime, m_oldFrame;	// since when, and the frame it was left at
	int m_modelIndexSeen;
	bool m_dead, m_wasDead;
	CGmRagdoll *m_doll;					// the body, if Source moves it: gm_ragdoll.cpp
	int m_eventFrame;					// the frame of the screen in which the events were run
	QAngle m_renderAngles;
};

IMPLEMENT_CLIENTCLASS_DT( C_GmModel, DT_GmModel, CGmModel )
	RecvPropFloat( RECVINFO( m_flGmFrame ) ),
	RecvPropFloat( RECVINFO( m_flGmFrameRate ) ),
	RecvPropFloat( RECVINFO( m_flGmAnimTime ) ),
	RecvPropInt( RECVINFO( m_controllers ) ),
	RecvPropInt( RECVINFO( m_blending ) ),
	RecvPropInt( RECVINFO( m_transform ) ),
	RecvPropInt( RECVINFO( m_shell ) ),
	RecvPropBool( RECVINFO( m_lightFromAbove ) ),
	RecvPropInt( RECVINFO( m_glide ) ),
	RecvPropBool( RECVINFO( m_dead ) ),
END_RECV_TABLE()

C_GmModel::C_GmModel()
{
	m_flGmFrame = m_flGmFrameRate = m_flGmAnimTime = 0;
	m_controllers = m_blending = m_transform = m_glide = m_shell = 0;
	m_lightFromAbove = m_inHand = m_dead = m_wasDead = false;
	m_doll = NULL;
	V_memset( &m_now, 0, sizeof( m_now ) );
	m_carriedUntil = -1;
	m_before = m_now;
	m_oldSequence = 0;
	m_sequenceTime = m_oldFrame = 0;
	m_modelIndexSeen = m_eventFrame = -1;
}

static ConVar gunman_ragdolls( "gunman_ragdolls", "0", FCVAR_CLIENTDLL | FCVAR_DONTRECORD, "Gunman: bodies fall as ragdolls. The launcher sets it" );
static CUtlVector<CHandle<C_GmModel> > s_dying;

// As R_UpdateLatchedVars (10073BD0) and R_ResetLatched (10073CB0)
void C_GmModel::PostDataUpdate( DataUpdateType_t type )
{
	BaseClass::PostDataUpdate( type );
	const State state = { GetSequence(), m_flGmFrame, m_flGmFrameRate, m_flGmAnimTime, (unsigned)m_controllers, (unsigned)m_blending,
		GetNetworkOrigin(), GetNetworkAngles() };
	if ( type == DATA_UPDATE_CREATED || GetModelIndex() != m_modelIndexSeen )
	{
		m_modelIndexSeen = GetModelIndex();
		m_wasDead = m_dead;								// a body that was there before stays as it lies
		delete m_doll;
		m_doll = NULL;
		m_now = m_before = state;
		m_sequenceTime = 0;
		m_carriedUntil = -1;
		return;
	}
	if ( m_dead != m_wasDead )
	{
		m_wasDead = m_dead;
		if ( m_dead )
			s_dying.AddToTail( this );
		delete m_doll;
		m_doll = NULL;
	}
	if ( state.animtime != m_now.animtime )
		m_before = m_now;
	else if ( state.origin != m_now.origin )
		m_carriedUntil = gpGlobals->curtime + 0.2f;					// 10009529
	if ( state.sequence != m_now.sequence )
	{
		m_oldSequence = m_now.sequence;
		m_sequenceTime = state.animtime;
	}
	m_now = state;
	if ( IsNoInterpolationFrame() || ( m_glide == 2 && m_carriedUntil >= gpGlobals->curtime ) )	// 100096B3, 1000958A
	{
		m_before = m_now;
		m_oldSequence = m_now.sequence;				// 10073CB0: nothing to fade from. The old pose at the new place would hang in the air
	}
}

// StudioSetUpTransform (1006ED60): from the last place to the present one in the time that lay between the two, and on
// in the same direction until the next one comes. Source's own way needs places at even times and hesitates otherwise.
bool C_GmModel::Interpolate( float time )
{
	if ( !Glides() )
		return BaseClass::Interpolate( time );
	float f = 0;
	if ( time < m_now.animtime + 1.0f && m_now.animtime != m_before.animtime )
		f = ( time - m_now.animtime ) / ( m_now.animtime - m_before.animtime );
	f -= 1;
	QAngle angles;
	for ( int i = 0; i < 3; i++ )
	{
		float d = m_now.angles[i] - m_before.angles[i];
		if ( d > 180 )
			d -= 360;
		else if ( d < -180 )
			d += 360;
		angles[i] = m_now.angles[i] + d * f;
	}
	SetLocalOrigin( m_now.origin + ( m_now.origin - m_before.origin ) * f );
	SetLocalAngles( angles );
	return true;
}

const QAngle &C_GmModel::GetRenderAngles()
{
	m_renderAngles = GetAbsAngles();
	m_renderAngles.x = -m_renderAngles.x;		// 1006EEE4: up and down are the other way round for studio models only
	return m_renderAngles;
}

static mstudioanimdesc_t &Animation( CStudioHdr *hdr, int sequence )
{
	return hdr->pAnimdesc( hdr->iRelativeAnim( sequence, hdr->pSeqdesc( sequence ).anim( 0, 0 ) ) );
}

// StudioEstimateFrame (1006F1C0). A frame number of the sequence.
float C_GmModel::Frame( CStudioHdr *hdr, float time )
{
	const mstudioanimdesc_t &animation = Animation( hdr, m_now.sequence );
	const int frames = animation.numframes;
	if ( frames <= 1 )
		return 0;
	double f = m_now.frame * ( frames - 1 ) / 256.0;
	if ( time > m_now.animtime )
		f += ( (double)time - m_now.animtime ) * m_now.framerate * animation.fps;
	if ( hdr->pSeqdesc( m_now.sequence ).flags & STUDIO_LOOPING )
	{
		// The original draws right after the server has run, so a monster's next thought, 0.1 s later, comes before the end of its
		// animation is passed. Source's client is up to a step ahead of the server: wait for its word, or the mouse ship of
		// city1b, which is removed at the end of its flight, is back at the start for a moment.
		const double late = (double)time - m_now.animtime - 0.1, step = m_now.framerate * animation.fps;
		if ( late > 0 && late < 2 * TICK_INTERVAL && f >= frames - 1.0 && f - late * step <= frames - 1.0 + 0.01 )
			return frames - 1.001f;
		f = fmod( f, frames - 1.0 );
		return (float)( f < 0 ? f + frames - 1 : f );
	}
	return (float)clamp( f, 0.0, frames - 1.001 );
}

static float Cycle( CStudioHdr *hdr, int sequence, float frame )
{
	const int frames = Animation( hdr, sequence ).numframes;
	return frames > 1 ? frame / ( frames - 1 ) : 0;
}

// The turning of heads and turrets is shown gliding from the last value to the new one (1006D270, 1006EF80).
void C_GmModel::PoseParameters( CStudioHdr *hdr, float time, float *pose )
{
	float d = 1;
	if ( m_now.animtime >= m_before.animtime + 0.01f )
		d = MIN( ( time - m_now.animtime ) / 0.1f, 2.0f );

	GetPoseParameters( hdr, pose );
	for ( int i = 0; i < hdr->GetNumPoseParameters(); i++ )
	{
		const mstudioposeparamdesc_t &parameter = hdr->pPoseParameter( i );
		const char *name = parameter.pszName();
		if ( !Q_strnicmp( name, "controller", 10 ) )
		{
			const int shift = ( name[10] - '0' & 3 ) * 8;
			const int before = m_before.controllers >> shift & 255, now = m_now.controllers >> shift & 255;
			if ( !parameter.loop )
				pose[i] = clamp( ( before * ( 1 - d ) + now * d ) / 255.0f, 0.0f, 1.0f );
			else
			{
				float value;
				if ( abs( now - before ) > 128 )			// the short way round
					value = ( before + 128 ) % 256 * ( 1 - d ) + ( now + 128 ) % 256 * d - 128;
				else
					value = before * ( 1 - d ) + now * d;
				value = fmod( value / 256.0f, 1.0f );
				pose[i] = value < 0 ? value + 1 : value;
			}
		}
		else if ( !Q_stricmp( name, "mouth" ) )
			pose[i] = GM_MouthOpen( entindex() );
		else if ( !Q_strnicmp( name, "blend", 5 ) )
		{
			const int shift = ( name[5] - '0' & 1 ) * 8;
			pose[i] = clamp( ( ( m_before.blending >> shift & 255 ) * ( 1 - d ) + ( m_now.blending >> shift & 255 ) * d ) / 255.0f, 0.0f, 1.0f );
		}
	}
}

// StudioSetupBones (1006F3C0)
void C_GmModel::StandardBlendingRules( CStudioHdr *hdr, Vector pos[], Quaternion q[], float time, int boneMask )
{
	VPROF( "C_GmModel::StandardBlendingRules" );
	if ( !hdr || !hdr->SequencesAvailable() || hdr->GetNumSeq() < 1 )
		return;
	if ( m_now.sequence < 0 || m_now.sequence >= hdr->GetNumSeq() )
		m_now.sequence = 0;

	float pose[MAXSTUDIOPOSEPARAM];
	PoseParameters( hdr, time, pose );
	const float frame = Frame( hdr, time );

	IBoneSetup setup( hdr, boneMask, pose );
	setup.InitPose( pos, q );
	setup.AccumulatePose( pos, q, m_now.sequence, Cycle( hdr, m_now.sequence, frame ), 1.0f, time, NULL );
	if ( m_sequenceTime && m_sequenceTime + 0.2f > time && m_oldSequence >= 0 && m_oldSequence < hdr->GetNumSeq() )
	{
		const float weight = clamp( 1 - ( time - m_sequenceTime ) / 0.2f, 0.0f, 1.0f );
		setup.AccumulatePose( pos, q, m_oldSequence, Cycle( hdr, m_oldSequence, m_oldFrame ), weight, time, NULL );
	}
	else
		m_oldFrame = frame;
	setup.CalcAutoplaySequences( pos, q, time, NULL );		// controllers and mouth
}

// R_StudioFxTransform (1001A830): now and then a hologram is stretched or shifted for one frame. What explodes becomes up to
// twice as wide in a tenth of a second, counted from the time of its animation. The original changes the bones without a parent
// before it hangs the others on them (1006FA0C); here all of them are ready, so each gets the change of its root.
void C_GmModel::BuildTransformations( CStudioHdr *hdr, Vector *pos, Quaternion q[], const matrix3x4_t &camera, int boneMask,
	CBoneBitList &computed )
{
	BaseClass::BuildTransformations( hdr, pos, q, camera, boneMask, computed );
	if ( m_doll )
	{
		for ( int i = 0; i < hdr->numbones(); i++ )
			if ( hdr->boneFlags( i ) & boneMask )
				m_doll->Bone( i, GetBoneForWrite( i ) );
		return;
	}
	if ( !m_transform || m_transform == 19 || IsEffectActive( EF_BONEMERGE ) )
		return;
	if ( m_transform == 18 )
	{
		const float wider = MIN( 1 + ( gpGlobals->curtime - m_now.animtime ) * 10.0f, 2.0f );
		matrix3x4_t change[MAXSTUDIOBONES];						// of each bone's root
		for ( int i = 0; i < hdr->numbones(); i++ )
		{
			if ( !( hdr->boneFlags( i ) & boneMask ) )
				continue;
			matrix3x4_t &bone = GetBoneForWrite( i );
			const int parent = hdr->boneParent( i );
			if ( parent < 0 )
			{
				matrix3x4_t back, wide = bone;
				MatrixInvert( bone, back );
				for ( int k = 0; k < 3; k++ )
					wide[k][1] *= wider;
				ConcatTransforms( wide, back, change[i] );
			}
			else
				change[i] = change[parent];
			const matrix3x4_t was = bone;
			ConcatTransforms( change[i], was, bone );
		}
		return;
	}
	const int stretch = random->RandomInt( 0, 49 ) == 0 ? random->RandomInt( 0, 1 ) * 2 : -1;
	const int shift = stretch < 0 && random->RandomInt( 0, 49 ) == 0 ? random->RandomInt( 0, 2 ) : -1;
	if ( stretch < 0 && shift < 0 )
		return;
	const float scale = random->RandomFloat( 1.0f, 1.484f ), offset = random->RandomFloat( -10.0f, 10.0f );
	float middle[MAXSTUDIOBONES];							// of each bone's root, before the change
	for ( int i = 0; i < hdr->numbones(); i++ )
	{
		if ( !( hdr->boneFlags( i ) & boneMask ) )
			continue;
		matrix3x4_t &bone = GetBoneForWrite( i );
		if ( shift >= 0 )
		{
			bone[shift][3] += offset;
			continue;
		}
		const int parent = hdr->boneParent( i );
		middle[i] = parent < 0 ? bone[stretch][3] : middle[parent];
		for ( int k = 0; k < 3; k++ )
			bone[stretch][k] *= scale;
		bone[stretch][3] = middle[i] + ( bone[stretch][3] - middle[i] ) * scale;
	}
}

//-----------------------------------------------------------------------------
// Ragdolls
//-----------------------------------------------------------------------------
void C_GmModel::Fall()										// from the pose it died in
{
	CStudioHdr *hdr = GetModelPtr();
	matrix3x4_t bones[MAXSTUDIOBONES];
	if ( m_doll || !m_dead || !hdr || IsDormant() || IsEffectActive( EF_NODRAW ) || GetFollowedEntity()
		|| !SetupBones( bones, MAXSTUDIOBONES, BONE_USED_BY_ANYTHING, gpGlobals->curtime ) )
		return;
	Vector velocity( 0, 0, 0 );
	const float time = m_now.animtime - m_before.animtime;
	if ( time > 0.01f && time < 0.5f )
		velocity = ( m_now.origin - m_before.origin ) / time;
	if ( velocity.Length() > 1000 )
		velocity.Init();
	m_doll = CGmRagdoll::Create( this, hdr, bones, velocity );
	Fallen();
}

void C_GmModel::Fallen()									// what it looks like has moved
{
	if ( !m_doll )
		return;
	InvalidateBoneCache();
	if ( GetRenderHandle() != INVALID_CLIENT_RENDER_HANDLE )
		ClientLeafSystem()->RenderableChanged( GetRenderHandle() );
}

void C_GmModel::GetRenderBounds( Vector &mins, Vector &maxs )
{
	if ( !m_doll )
	{
		BaseClass::GetRenderBounds( mins, maxs );
		return;
	}
	const float radius = m_doll->Radius( GetRenderOrigin() );	// however it is turned
	mins.Init( -radius, -radius, -radius );
	maxs.Init( radius, radius, radius );
}

class CGmFalling : public CAutoGameSystemPerFrame
{
public:
	CGmFalling() : CAutoGameSystemPerFrame( "GunmanFalling" ) {}
	virtual void PostInit() { gunman_ragdolls.SetValue( GM_LaunchChoice( "ragdolls", 0 ) ); }
	virtual void LevelShutdownPreEntity()
	{
		s_dying.Purge();
		m_fallen.Purge();
	}
	virtual void Update( float )
	{
		for ( int i = 0; i < s_dying.Count(); i++ )
		{
			C_GmModel *model = s_dying[i];
			if ( !model || !gunman_ragdolls.GetBool() )
				continue;
			model->Fall();
			m_fallen.AddToTail( model );
		}
		s_dying.RemoveAll();
		for ( int i = m_fallen.Count() - 1; i >= 0; i-- )
		{
			if ( m_fallen[i] )
				m_fallen[i]->Fallen();
			else
				m_fallen.Remove( i );
		}
	}

private:
	CUtlVector<CHandle<C_GmModel> > m_fallen;
};
static CGmFalling s_falling;

//-----------------------------------------------------------------------------
// Light. Source would light a model evenly, with the light of the room; the original looks at the floor below it.
//-----------------------------------------------------------------------------
static ConVar gunman_skylight( "gunman_skylight", "0 0 0 0 0 0", FCVAR_REPLICATED | FCVAR_DONTRECORD | FCVAR_HIDDEN );

class CGmModelLight : public CAutoGameSystem
{
public:
	CGmModelLight() : CAutoGameSystem( "GunmanModelLight" ), m_movingCount( 1 ), m_lampUntil( 0 ), m_native( false ) {}
	virtual void LevelInitPreEntity()
	{
		CUtlBuffer file;
		int size = 0;
		m_light.Clear();
		if ( !filesystem->ReadFile( engine->GetLevelName(), "GAME", file ) )
			return;
		const void *map = GM_FindMap( file.Base(), file.TellPut(), size );
		m_native = !map && ( map = GM_FindMap( file.Base(), file.TellPut(), size, "LCNG" ) ) != NULL;
		if ( map && !m_light.Load( map, size ) )
			Warning( "Gunman: %s has no light for models. Convert it again.\n", engine->GetLevelName() );
	}
	virtual void LevelShutdownPostEntity()
	{
		m_light.Clear();
		m_lampUntil = 0;
		m_movingCount = 1;
		m_entityLights.Purge();
	}

	bool Begin( const Vector &origin, bool fromAbove );

	enum { MAX_MOVING = 33 };
	GmMovingLight m_moving[MAX_MOVING];		// the first one is the flashlight
	int m_movingCount;
	CUtlVector<GmEffectLight> m_entityLights;
	float m_lampUntil;
	bool m_native;							// a map of the native port: only the light is the original's

	const GmMovingLight *Moving( int &count ) const
	{
		const bool lamp = m_lampUntil > gpGlobals->curtime;
		count = lamp ? m_movingCount : m_movingCount - 1;
		return lamp ? m_moving : m_moving + 1;
	}
	static void Styles( int *styles )
	{
		for ( int i = 0; i < 64; i++ )
			styles[i] = (int)( engine->LightStyleValue( i ) * 264.0f + 0.5f );
	}

	CGmLight m_light;
};
static CGmModelLight s_modelLight;

const CGmLight *GM_MapLight() { return s_modelLight.m_light.IsLoaded() && !s_modelLight.m_native ? &s_modelLight.m_light : NULL; }

void GM_LightWalls( int model, const Vector &origin, const Vector &eye, GmLitWall wall, void *data )
{
	int count, styles[64];
	const GmMovingLight *moving = s_modelLight.Moving( count );
	if ( !count || !s_modelLight.m_light.IsLoaded() )
		return;
	GmMovingLight here[CGmModelLight::MAX_MOVING];
	for ( int i = 0; i < count; i++ )
	{
		here[i] = moving[i];
		for ( int k = 0; k < 3; k++ )
			here[i].origin[k] -= origin[k];
	}
	s_modelLight.Styles( styles );
	s_modelLight.m_light.Walls( model, eye.Base(), styles, here, count, wall, data );
}

void GM_Water( int model, const Vector &eye, float height, float up, float wave, GmLitWall wall, void *data )
{
	s_modelLight.m_light.Water( model, eye.Base(), height, up, wave, gpGlobals->curtime, wall, data );
}

// Native maps: any model, with the light of the engine's moving lights as well
bool GN_BeginModelLight( const Vector &origin )
{
	if ( !s_modelLight.m_native || !s_modelLight.m_light.IsLoaded() )
		return false;
	dlight_t *lights[MAX_DLIGHTS];
	const int count = effects->CL_GetActiveDLights( lights );
	s_modelLight.m_movingCount = 1;
	for ( int i = 0; i < count && s_modelLight.m_movingCount < CGmModelLight::MAX_MOVING; i++ )
	{
		GmMovingLight &to = s_modelLight.m_moving[s_modelLight.m_movingCount++];
		to.radius = lights[i]->radius;
		VectorCopy( lights[i]->origin.Base(), to.origin );
		to.color[0] = lights[i]->color.r;
		to.color[1] = lights[i]->color.g;
		to.color[2] = lights[i]->color.b;
	}
	return s_modelLight.Begin( origin, false );
}

bool CGmModelLight::Begin( const Vector &origin, bool fromAbove )
{
	if ( !m_light.IsLoaded() )
		return false;
	int styles[64], movingCount;
	Styles( styles );
	const GmMovingLight *moving = Moving( movingCount );
	float sky[6] = { 0, 0, 0, 0, 0, 0 };
	sscanf( gunman_skylight.GetString(), "%f %f %f %f %f %f", &sky[0], &sky[1], &sky[2], &sky[3], &sky[4], &sky[5] );
	GmModelLight light;
	m_light.Model( origin.Base(), fromAbove, styles, sky, sky + 3, light, moving, movingCount );

	// Exact for surfaces that face along an axis; Source blends between those for the others.
	Vector cube[6];
	for ( int i = 0; i < 6; i++ )
	{
		float normal[3] = { 0, 0, 0 };
		normal[i >> 1] = i & 1 ? -1.0f : 1.0f;
		const float value = light.On( normal );
		for ( int k = 0; k < 3; k++ )
			cube[i][k] = powf( value * light.color[k], 2.2f );
	}
	g_pStudioRender->SetAmbientLightColors( cube );

	// StudioEntityLight (10072AE0): the three that are strongest here
	LightDesc_t local[3];
	float strength[3];
	int count = 0;
	for ( int i = 0; i < m_entityLights.Count(); i++ )
	{
		const GmEffectLight &l = m_entityLights[i];
		const Vector at( l.origin[0], l.origin[1], l.origin[2] );
		const float distance = ( origin - at ).LengthSqr(), reach = l.radius * l.radius, s = distance > reach ? reach / distance : 1;
		if ( s <= 0.004f )
			continue;
		int to = count;
		if ( count == 3 )
		{
			to = -1;
			for ( int k = 0; k < 3; k++ )
				if ( strength[k] < s && ( to < 0 || strength[k] < strength[to] ) )
					to = k;
			if ( to < 0 )
				continue;
		}
		else
			count++;
		strength[to] = s;
		LightDesc_t &d = local[to];
		V_memset( &d, 0, sizeof( d ) );
		d.m_Type = MATERIAL_LIGHT_POINT;
		d.m_Color.Init( powf( l.color[0] / 255.0f, 2.2f ), powf( l.color[1] / 255.0f, 2.2f ), powf( l.color[2] / 255.0f, 2.2f ) );
		d.m_Position = at;
		d.m_Attenuation0 = 1 / s;
		d.m_Flags = LIGHTTYPE_OPTIMIZATIONFLAGS_HAS_ATTENUATION0;
	}
	g_pStudioRender->SetLocalLights( count, local );
	modelrender->SuppressEngineLighting( true );
	return true;
}

// The flashlight. The original puts a light without a direction where the player looks.
void GM_SetLamp( const Vector &origin, float radius, int color )
{
	s_modelLight.m_lampUntil = color ? gpGlobals->curtime + 0.2f : 0;		// 10009188
	for ( int i = 0; i < 3; i++ )
	{
		s_modelLight.m_moving[0].origin[i] = origin[i];
		s_modelLight.m_moving[0].color[i] = color;
	}
	s_modelLight.m_moving[0].radius = radius;
}

void GM_SetModelLights( const GmEffectLight *lights, int count )
{
	s_modelLight.m_movingCount = 1;
	s_modelLight.m_entityLights.RemoveAll();
	for ( int i = 0; i < count; i++ )
	{
		if ( lights[i].slot >= 32 )
		{
			s_modelLight.m_entityLights.AddToTail( lights[i] );
			continue;
		}
		if ( s_modelLight.m_movingCount >= CGmModelLight::MAX_MOVING )
			continue;
		GmMovingLight &to = s_modelLight.m_moving[s_modelLight.m_movingCount++];
		to.radius = lights[i].radius;
		for ( int k = 0; k < 3; k++ )
		{
			to.origin[k] = lights[i].origin[k];
			to.color[k] = lights[i].color[k];
		}
	}
}

// StudioClientEvents (10072DF0): what the client DLL shows at certain frames, for example fire at a gun
void C_GmModel::RunEvents()
{
	const GmClientEngine *client = GM_Client();
	CStudioHdr *hdr = GetModelPtr();
	if ( !client || !hdr || m_doll || m_eventFrame == gpGlobals->framecount || gpGlobals->frametime <= 0
		|| m_now.sequence < 0 || m_now.sequence >= hdr->GetNumSeq() )
		return;
	m_eventFrame = gpGlobals->framecount;
	GmShown shown;
	bool known = false;
	if ( m_inHand )
	{
		GM_ShownPoints( this, shown );
		known = true;
		client->HandLight( shown );
	}
	mstudioseqdesc_t &sequence = hdr->pSeqdesc( m_now.sequence );
	if ( !sequence.numevents )
		return;
	const mstudioanimdesc_t &animation = Animation( hdr, m_now.sequence );
	const float end = Frame( hdr, gpGlobals->curtime );
	float start = end - m_now.framerate * animation.fps * gpGlobals->frametime;
	if ( m_sequenceTime == m_now.animtime && !( sequence.flags & STUDIO_LOOPING ) )
		start = -0.01f;
	for ( int i = 0; i < sequence.numevents; i++ )
	{
		const mstudioevent_t *event = sequence.pEvent( i );
		const float frame = floorf( event->cycle * ( animation.numframes - 1 ) + 0.5f );
		if ( event->event < 5000 || frame <= start || frame > end )
			continue;
		if ( !known )
			GM_ShownPoints( this, shown );
		known = true;
		client->StudioEvent( event->event, event->options, shown );
	}
}

// R_StudioRenderFinal (10072F60) draws the model a second time, with the shell's texture and larger: the amount says by how much
// (1006EBA0). The shader takes it from the blend; that is not a transparency here, the shell is always added in full.
void C_GmModel::DrawShell( int flags )
{
	const CStudioHdr *hdr = GetModelPtr();
	const int skins = hdr ? hdr->numskinfamilies() / 3 : 0, skin = m_nSkin;		// server/gunman/gm_model.cpp
	if ( !skins )
		return;
	const float color[3] = { ( m_shell & 255 ) / 255.0f, ( m_shell >> 8 & 255 ) / 255.0f, ( m_shell >> 16 & 255 ) / 255.0f };
	float oldColor[3];
	const float oldBlend = render->GetBlend();
	render->GetColorModulation( oldColor );
	m_nSkin = skins * 2 + skin % skins;
	render->SetColorModulation( color );
	render->SetBlend( MAX( m_shell >> 24 & 255, 1 ) / 255.0f );
	BaseClass::DrawModel( flags );
	m_nSkin = skin;
	render->SetColorModulation( oldColor );
	render->SetBlend( oldBlend );
}

int C_GmModel::DrawModel( int flags )
{
	if ( flags & STUDIO_RENDER && !m_inHand )
		RunEvents();
	const C_BaseEntity *follow = GetFollowedEntity();
	const bool lit = s_modelLight.Begin( m_doll ? m_doll->Middle() : follow ? follow->GetAbsOrigin() : Glides() ? m_now.origin : GetAbsOrigin(), m_lightFromAbove );
	const int drawn = BaseClass::DrawModel( flags );
	if ( m_transform == 19 && flags & STUDIO_RENDER )
		DrawShell( flags );
	if ( lit )
		modelrender->SuppressEngineLighting( false );
	return drawn;
}

//-----------------------------------------------------------------------------
// The weapon in the hand. Only the client knows it. R_DrawViewModel (1002E890)
//-----------------------------------------------------------------------------
void C_GmModel::ShowInHand( const GmClientView &view )
{
	m_inHand = true;
	V_memset( &m_now, 0, sizeof( m_now ) );					// always from frame 0, no blending from the sequence before
	m_now.sequence = view.sequence;
	m_now.framerate = 1;
	m_now.animtime = view.animtime;
	m_now.origin.Init( view.modelorigin[0], view.modelorigin[1], view.modelorigin[2] );
	m_now.angles.Init( view.modelangles[0], view.modelangles[1], view.modelangles[2] );
	m_before = m_now;
	m_sequenceTime = 0;
	SetSequence( view.sequence );
	m_nBody = view.body;
	m_transform = view.renderfx == 19 ? 19 : 0;					// too hot to fire: ev_hldm.cpp
	m_shell = view.rendercolor[0] | view.rendercolor[1] << 8 | view.rendercolor[2] << 16 | clamp( view.renderamt, 0, 255 ) << 24;
	SetAbsOrigin( m_now.origin );
	SetAbsAngles( m_now.angles );
	InvalidateBoneCache();
}

static CHandle<C_GmModel> s_shown;
C_BaseEntity *GM_ViewModel() { return s_shown; }

void GM_ShowViewModel( const GmClientView &view )
{
	static char s_name[64];
	C_GmModel *model = s_shown;
	if ( model && ( !view.model || Q_strcmp( view.model, s_name ) ) )
	{
		model->Release();
		model = NULL;
	}
	if ( !view.model )
		return;
	if ( !model )
	{
		if ( modelinfo->GetModelIndex( view.model ) < 0 )
			return;
		model = new C_GmModel;
		if ( !model->InitializeAsClientEntity( view.model, RENDER_GROUP_VIEW_MODEL_OPAQUE ) )
		{
			model->Release();
			return;
		}
		Q_strncpy( s_name, view.model, sizeof( s_name ) );
		s_shown = model;
	}
	model->ShowInHand( view );
}

// R_DrawViewModel is there twice in hw.dll: 1002E890 runs only the events, before the world is drawn, and 1002E520 draws the
// weapon after it. So the fire at the muzzle is among the effects of the same picture.
void GM_ViewModelEvents()
{
	if ( s_shown )
		s_shown->RunEvents();
}

//-----------------------------------------------------------------------------
// Shells, gibs and other models that belong to an effect. Only the client knows them.
//-----------------------------------------------------------------------------
void C_GmModel::ShowEffect( const GmEffectModel &from )
{
	V_memset( &m_now, 0, sizeof( m_now ) );
	m_now.sequence = from.sequence;
	m_now.frame = from.frame;
	m_now.animtime = gpGlobals->curtime;
	m_now.origin.Init( from.origin[0], from.origin[1], from.origin[2] );
	m_now.angles.Init( from.angles[0], from.angles[1], from.angles[2] );
	m_before = m_now;
	m_sequenceTime = 0;
	SetSequence( from.sequence );
	m_nBody = from.body;
	m_nSkin = from.skin;
	if ( GetRenderMode() != from.rendermode )
		SetRenderMode( (RenderMode_t)from.rendermode, true );
	SetRenderColorA( from.amount );
	SetAbsOrigin( m_now.origin );
	SetAbsAngles( m_now.angles );
	InvalidateBoneCache();
}

void GM_ShowEffectModels( const GmEffectModel *models, int count )
{
	static struct { CHandle<C_GmModel> model; char name[64]; bool used; } s_pool[GM_EFFECT_MODELS];
	static int s_highest;
	for ( int i = 0; i < s_highest; i++ )
		s_pool[i].used = false;
	for ( int i = 0; i < count; i++ )
	{
		const GmEffectModel &from = models[i];
		if ( from.slot < 0 || from.slot >= GM_EFFECT_MODELS )
			continue;
		C_GmModel *model = s_pool[from.slot].model;
		if ( model && Q_strcmp( s_pool[from.slot].name, from.model ) )
		{
			model->Release();
			model = NULL;
		}
		if ( !model )
		{
			if ( modelinfo->GetModelIndex( from.model ) < 0 )
				continue;
			model = new C_GmModel;
			if ( !model->InitializeAsClientEntity( from.model, RENDER_GROUP_OPAQUE_ENTITY ) )
			{
				model->Release();
				continue;
			}
			Q_strncpy( s_pool[from.slot].name, from.model, sizeof( s_pool[from.slot].name ) );
			s_pool[from.slot].model = model;
		}
		model->ShowEffect( from );
		s_pool[from.slot].used = true;
		s_highest = MAX( s_highest, from.slot + 1 );
	}
	for ( int i = 0; i < s_highest; i++ )
	{
		if ( s_pool[i].used || !s_pool[i].model )
			continue;
		s_pool[i].model->Release();
		s_pool[i].model = NULL;
	}
}
