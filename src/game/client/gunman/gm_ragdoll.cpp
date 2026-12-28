// Bodies as ragdolls, by the owner's wish and only when chosen in the launcher. It is a matter of the picture alone: for the
// original's code the body lies where its animation ends, and is hit and torn to pieces there.
//
// The original's models have no physics, but they have a hit box for each part of the body, tied to a bone. Those are the parts
// here. How far a joint turns is measured in the model's own animations.
#include "cbase.h"
#include "c_baseanimating.h"
#include "bone_setup.h"
#include "igamesystem.h"
#include "physics.h"
#include "vphysics/constraints.h"
#include "vphysics_interface.h"
#include "vcollide_parse.h"
#include "engine/ivmodelinfo.h"
#include "gm_proxy.h"
#include "gm_ragdoll.h"
#include "model_types.h"
#include "gunman/native/gn_native.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static CUtlVector<CGmRagdoll *> s_dolls;

//-----------------------------------------------------------------------------
// The parts and joints of a model, found once
//-----------------------------------------------------------------------------
struct GmDollPart { int bone, parent; Vector mins, maxs; matrix3x4_t toParent; float low[3], high[3]; };
struct GmDollModel { char name[MAX_PATH]; CUtlVector<GmDollPart> parts; };
static CUtlVector<GmDollModel *> s_models;

static bool IsBody( const char *name )						// what is not: machines, and what is fixed to the ground
{
	static const char *const machines[] = { "sentry", "small_sentry", "missleturret", "chopper", "dropship", "hollowdropship", "grande",
		"grande_tank", "westcrane", "tentacles", "tube", "tubequeen", "tubryo", "sack", "aiwallplug", "dockpipes", "cin_mouseship_jets",
		"battbot", "rustbit", "rustbot", "rustflyer_dent", "gunmanwalker", "aigunner", "gunner", "endboss" };
	char base[64];
	Q_FileBase( name, base, sizeof( base ) );
	for ( int i = 0; i < ARRAYSIZE( machines ); i++ )
		if ( !Q_stricmp( base, machines[i] ) )
			return false;
	return true;
}

static float Volume( const GmDollPart &p ) { const Vector size = p.maxs - p.mins; return size.x * size.y * size.z; }

static int PartOf( const CUtlVector<GmDollPart> &parts, CStudioHdr *hdr, int bone )	// the nearest one up the skeleton
{
	for ( ; bone >= 0; bone = hdr->boneParent( bone ) )
		for ( int i = 0; i < parts.Count(); i++ )
			if ( parts[i].bone == bone )
				return i;
	return -1;
}

static void FindParts( CStudioHdr *hdr, CUtlVector<GmDollPart> &parts, int most )
{
	const mstudiohitboxset_t *set = hdr->pHitboxSet( 0 );
	for ( int bone = 0; set && bone < hdr->numbones(); bone++ )		// a parent comes before its children
	{
		GmDollPart p;
		V_memset( &p, 0, sizeof( p ) );
		p.bone = bone;
		ClearBounds( p.mins, p.maxs );
		bool any = false;
		for ( int i = 0; i < set->numhitboxes; i++ )
		{
			const mstudiobbox_t *box = set->pHitbox( i );
			if ( box->bone != bone )
				continue;
			AddPointToBounds( box->bbmin, p.mins, p.maxs );
			AddPointToBounds( box->bbmax, p.mins, p.maxs );
			any = true;
		}
		if ( !any )
			continue;
		for ( int k = 0; k < 3; k++ )								// nothing too thin for the physics
		{
			const float more = 1 - ( p.maxs[k] - p.mins[k] ) / 2;
			if ( more > 0 )
			{
				p.mins[k] -= more;
				p.maxs[k] += more;
			}
		}
		parts.AddToTail( p );
	}
	while ( parts.Count() > most )									// fingers and the like go with what they hang on
	{
		int least = -1;
		for ( int i = 0; i < parts.Count(); i++ )
		{
			bool carries = false;
			for ( int k = i + 1; k < parts.Count(); k++ )
				carries |= PartOf( parts, hdr, hdr->boneParent( parts[k].bone ) ) == i;
			if ( !carries && ( least < 0 || Volume( parts[i] ) < Volume( parts[least] ) ) )
				least = i;
		}
		parts.Remove( least );
	}
	for ( int i = 0; i < parts.Count(); i++ )
	{
		parts[i].parent = PartOf( parts, hdr, hdr->boneParent( parts[i].bone ) );
		if ( i && parts[i].parent < 0 )								// a loose piece: tied to the first one
			parts[i].parent = 0;
	}
}

// For each part how it stands to its parent, over all animations: the middle, and how far it turns from it but for the rarest poses
static int __cdecl Less( const float *a, const float *b ) { return *a < *b ? -1 : *a > *b; }
static void FindJoints( CStudioHdr *hdr, CUtlVector<GmDollPart> &parts )
{
	float pose[MAXSTUDIOPOSEPARAM];
	for ( int i = 0; i < MAXSTUDIOPOSEPARAM; i++ )
		pose[i] = 0.5f;
	CUtlVector<Quaternion> turns;
	CUtlVector<Vector> places;
	const int count = parts.Count();
	int samples = 0;
	for ( int s = 0; s < hdr->GetNumSeq(); s++ )
	{
		const mstudioanimdesc_t &animation = hdr->pAnimdesc( hdr->iRelativeAnim( s, hdr->pSeqdesc( s ).anim( 0, 0 ) ) );
		const int steps = clamp( animation.numframes / 8, 1, 12 );
		for ( int f = 0; f < steps; f++ )
		{
			Vector pos[MAXSTUDIOBONES];
			Quaternion q[MAXSTUDIOBONES];
			matrix3x4_t bones[MAXSTUDIOBONES];
			IBoneSetup setup( hdr, BONE_USED_BY_ANYTHING, pose );
			setup.InitPose( pos, q );
			setup.AccumulatePose( pos, q, s, f / (float)steps, 1.0f, 0, NULL );
			for ( int i = 0; i < hdr->numbones(); i++ )
			{
				matrix3x4_t local;
				QuaternionMatrix( q[i], pos[i], local );
				if ( hdr->boneParent( i ) < 0 )
					bones[i] = local;
				else
					ConcatTransforms( bones[hdr->boneParent( i )], local, bones[i] );
			}
			for ( int i = 0; i < count; i++ )
			{
				matrix3x4_t back, relative;
				MatrixInvert( bones[parts[MAX( parts[i].parent, 0 )].bone], back );
				ConcatTransforms( back, bones[parts[i].bone], relative );
				Quaternion turn;
				Vector place;
				MatrixAngles( relative, turn, place );
				turns.AddToTail( turn );
				places.AddToTail( place );
			}
			samples++;
		}
	}
	for ( int i = 0; i < count && samples; i++ )
	{
		Quaternion middle( 0, 0, 0, 0 );
		Vector place( 0, 0, 0 );
		for ( int s = 0; s < samples; s++ )
		{
			Quaternion turn;
			QuaternionAlign( turns[i], turns[s * count + i], turn );
			for ( int k = 0; k < 4; k++ )
				middle[k] += turn[k];
			place += places[s * count + i];
		}
		QuaternionNormalize( middle );
		QuaternionMatrix( middle, place / samples, parts[i].toParent );
		Quaternion back;
		QuaternionConjugate( middle, back );
		CUtlVector<float> values[3];
		for ( int s = 0; s < samples; s++ )
		{
			Quaternion turn;
			QuaternionMult( back, turns[s * count + i], turn );
			Vector axis;
			float angle;
			QuaternionAxisAngle( turn, axis, angle );
			for ( int k = 0; k < 3; k++ )
				values[k].AddToTail( axis[k] * angle );
		}
		for ( int k = 0; k < 3; k++ )
		{
			values[k].Sort( Less );
			const int rare = samples / 30;
			parts[i].low[k] = clamp( values[k][rare] - 5, -110.0f, -8.0f );
			parts[i].high[k] = clamp( values[k][samples - 1 - rare] + 5, 8.0f, 110.0f );
		}
	}
}

static const GmDollModel *Model( CStudioHdr *hdr, int most )
{
	for ( int i = 0; i < s_models.Count(); i++ )
		if ( !Q_stricmp( s_models[i]->name, hdr->pszName() ) )
			return s_models[i];
	GmDollModel *model = new GmDollModel;
	Q_strncpy( model->name, hdr->pszName(), sizeof( model->name ) );
	if ( IsBody( model->name ) && hdr->numhitboxsets() > 0 )
	{
		FindParts( hdr, model->parts, most );
		if ( model->parts.Count() < 5 )
			model->parts.Purge();
		else
			FindJoints( hdr, model->parts );
	}
	s_models.AddToTail( model );
	return model;
}

//-----------------------------------------------------------------------------
// One body
//-----------------------------------------------------------------------------
CGmRagdoll *CGmRagdoll::Create( C_BaseAnimating *entity, CStudioHdr *hdr, const matrix3x4_t *bones, const Vector &velocity )
{
	if ( !physenv || !physcollision )
		return NULL;
	const GmDollModel *model = Model( hdr, MOST );
	const int count = model->parts.Count();
	if ( !count )
		return NULL;

	CGmRagdoll *doll = new CGmRagdoll;
	doll->m_bones = hdr->numbones();
	doll->m_model = model;
	float all = 0;
	for ( int i = 0; i < count; i++ )
		all += Volume( model->parts[i] );
	constraint_groupparams_t group;
	group.Defaults();
	doll->m_group = physenv->CreateConstraintGroup( group );
	for ( int i = 0; i < count; i++ )
	{
		const GmDollPart &p = model->parts[i];
		objectparams_t params = g_PhysDefaultObjectParams;
		params.mass = clamp( 85 * Volume( p ) / all, 2.0f, 40.0f );
		params.rotInertiaLimit = 0.1f;
		params.damping = 0.1f;
		params.rotdamping = 2.0f;
		params.pGameData = entity;
		params.pName = model->name;
		CPhysCollide *box = physcollision->BBoxToCollide( p.mins, p.maxs );
		QAngle angles;
		Vector origin;
		MatrixAngles( bones[p.bone], angles, origin );
		IPhysicsObject *part = physenv->CreatePolyObject( box, MAX( physprops->GetSurfaceIndex( "flesh" ), 0 ), origin, angles, &params );
		part->SetGameFlags( FVPHYSICS_PART_OF_RAGDOLL | FVPHYSICS_MULTIOBJECT_ENTITY | FVPHYSICS_NO_SELF_COLLISIONS );
		part->SetGameIndex( i );
		part->SetCallbackFlags( 0 );							// no sounds of Source
		doll->m_parts[i] = part;
		doll->m_joints[i] = NULL;
		doll->m_count++;
	}
	for ( int i = 1; i < count; i++ )
	{
		const GmDollPart &p = model->parts[i];
		constraint_ragdollparams_t joint;
		joint.Defaults();
		joint.childIndex = i;
		joint.parentIndex = p.parent;
		joint.constraintToAttached = p.toParent;
		for ( int k = 0; k < 3; k++ )
			joint.axes[k].SetAxisFriction( -p.high[k], -p.low[k], 2.0f );	// it counts the other way (measured)
		doll->m_joints[i] = physenv->CreateRagdollConstraint( doll->m_parts[i], doll->m_parts[p.parent], doll->m_group, joint );
	}
	for ( int i = 0; i < doll->m_bones; i++ )
	{
		const int part = MAX( PartOf( model->parts, hdr, i ), 0 );	// what is above the first part goes with it
		matrix3x4_t back;
		MatrixInvert( bones[model->parts[part].bone], back );
		doll->m_part[i] = part;
		ConcatTransforms( back, bones[i], doll->m_offset[i] );
	}

	// The original does not push a body. A shot of the player gives it a little here, or it would only sink down.
	int hit = -1;
	Vector forward( 0, 0, 0 );
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	if ( player )
	{
		QAngle view;
		engine->GetViewAngles( view );
		AngleVectors( view, &forward );
		float nearest = 40;
		for ( int i = 0; i < count; i++ )
		{
			Vector middle;
			VectorTransform( ( model->parts[i].mins + model->parts[i].maxs ) / 2, bones[model->parts[i].bone], middle );
			const float distance = CalcDistanceToLine( middle, player->EyePosition(), player->EyePosition() + forward * 4096 );
			if ( DotProduct( middle - player->EyePosition(), forward ) > 0 && distance < nearest )
			{
				nearest = distance;
				hit = i;
			}
		}
	}
	for ( int i = 0; i < count; i++ )
	{
		Vector speed = velocity;
		if ( hit >= 0 )
			speed += forward * ( i == hit ? 250 : 70 );
		doll->m_parts[i]->EnableCollisions( true );
		doll->m_parts[i]->Wake();
		doll->m_parts[i]->AddVelocity( &speed, NULL );
	}
	doll->m_group->Activate();
	s_dolls.AddToTail( doll );
	return doll;
}

void CGmRagdoll::Release()
{
	s_dolls.FindAndRemove( this );
	if ( !physenv )
		m_count = 0;
	for ( int i = 0; i < m_count; i++ )
		if ( m_joints[i] )
			physenv->DestroyConstraint( m_joints[i] );
	for ( int i = 0; i < m_count; i++ )
		physenv->DestroyObject( m_parts[i] );
	if ( m_group && physenv )
		physenv->DestroyConstraintGroup( m_group );
	m_count = 0;
	m_group = NULL;
}

void CGmRagdoll::Report() const
{
	const Vector middle = Middle();
	Msg( "%s: %d parts, at %.0f %.0f %.0f\n", m_model->name, m_count, middle.x, middle.y, middle.z );
	for ( int i = 1; i < m_count; i++ )
	{
		const GmDollPart &p = m_model->parts[i];
		matrix3x4_t child, parent, back, relative, rest, turn;
		m_parts[i]->GetPositionMatrix( &child );
		m_parts[p.parent]->GetPositionMatrix( &parent );
		MatrixInvert( parent, back );
		ConcatTransforms( back, child, relative );
		MatrixInvert( p.toParent, rest );
		ConcatTransforms( rest, relative, turn );
		Quaternion q;
		Vector apart, axis;
		float angle;
		MatrixAngles( turn, q, apart );
		QuaternionAxisAngle( q, axis, angle );
		Msg( "  part %2d on %2d, apart %5.2f:", i, p.parent, apart.Length() );
		for ( int k = 0; k < 3; k++ )
			Msg( "  %4.0f (%4.0f to %4.0f)", axis[k] * angle, p.low[k], p.high[k] );
		Msg( "\n" );
	}
}
CON_COMMAND_F( gunman_dolls, "Gunman: the joints of the ragdolls and how far they may turn", FCVAR_CLIENTDLL | FCVAR_HIDDEN )
{
	for ( int i = 0; i < s_dolls.Count(); i++ )
		s_dolls[i]->Report();
}

bool CGmRagdoll::Bone( int bone, matrix3x4_t &out ) const
{
	if ( !m_count || bone < 0 || bone >= m_bones )
		return false;
	matrix3x4_t part;
	m_parts[m_part[bone]]->GetPositionMatrix( &part );
	ConcatTransforms( part, m_offset[bone], out );
	return true;
}

Vector CGmRagdoll::Middle() const
{
	Vector sum( 0, 0, 0 ), at;
	for ( int i = 0; i < m_count; i++ )
	{
		m_parts[i]->GetPosition( &at, NULL );
		sum += at;
	}
	return sum / MAX( m_count, 1 );
}

float CGmRagdoll::Radius( const Vector &from ) const
{
	float most = 0;
	for ( int i = 0; i < m_count; i++ )
	{
		Vector at;
		m_parts[i]->GetPosition( &at, NULL );
		most = MAX( most, ( at - from ).Length() );
	}
	return most + 40;
}

//-----------------------------------------------------------------------------
// Doors, lifts and walls that are entities: Source's physics only know the map itself
//-----------------------------------------------------------------------------
class CGmRagdolls : public CAutoGameSystemPerFrame, public IClientEntityListener
{
public:
	CGmRagdolls() : CAutoGameSystemPerFrame( "GunmanRagdolls" ) {}
	virtual void Update( float frametime );
	virtual void LevelShutdownPreEntity() { Clear(); }
	virtual bool Init()
	{
		ClientEntityList().AddListenerEntity( this );
		return true;
	}
	// A wall that breaks takes its body along at once: Source's physics call the entity that a moving object belongs to
	virtual void OnEntityDeleted( C_BaseEntity *entity )
	{
		for ( int i = m_walls.Count() - 1; i >= 0; i-- )
			if ( m_walls[i].entity == entity )
				Remove( i );
	}
	virtual void Shutdown()
	{
		ClientEntityList().RemoveListenerEntity( this );
		s_models.PurgeAndDeleteElements();
	}

private:
	static void FindBrushes( CUtlVector<C_BaseEntity *> &brushes, CUtlVector<bool> &solid );
	struct Wall { C_BaseEntity *entity; CHandle<C_BaseEntity> brush; IPhysicsObject *object; Vector origin; QAngle angles; bool on; };
	CUtlVector<Wall> m_walls;
	void Clear();
	void Remove( int wall )
	{
		if ( physenv )
			physenv->DestroyObject( m_walls[wall].object );
		m_walls.Remove( wall );
	}
};
static CGmRagdolls s_ragdolls;

void CGmRagdolls::Clear()
{
	while ( s_dolls.Count() )									// before the physics go
		s_dolls[0]->Release();
	for ( int i = 0; physenv && i < m_walls.Count(); i++ )
		physenv->DestroyObject( m_walls[i].object );
	m_walls.Purge();
}

void CGmRagdolls::FindBrushes( CUtlVector<C_BaseEntity *> &brushes, CUtlVector<bool> &solid )
{
	if ( !GN_Native() )
	{
		for ( int i = 0; i < GM_BrushCount(); i++ )
		{
			C_GmProxy *brush = GM_Brush( i );
			brushes.AddToTail( brush );
			solid.AddToTail( brush->m_solid && !brush->IsDormant() );
		}
		return;
	}
	for ( C_BaseEntity *entity = ClientEntityList().FirstBaseEntity(); entity; entity = ClientEntityList().NextBaseEntity( entity ) )
	{
		if ( entity->entindex() < 1 || !entity->GetModel() || modelinfo->GetModelType( entity->GetModel() ) != mod_brush )
			continue;
		brushes.AddToTail( entity );
		solid.AddToTail( entity->IsSolid() && !entity->IsDormant() );
	}
}

void CGmRagdolls::Update( float frametime )
{
	if ( !physenv )
		return;
	for ( int i = m_walls.Count() - 1; i >= 0; i-- )
		if ( !m_walls[i].brush || !s_dolls.Count() )				// nobody left who could lie on it
			Remove( i );
	if ( !s_dolls.Count() )
		return;
	CUtlVector<C_BaseEntity *> brushes;
	CUtlVector<bool> solids;
	FindBrushes( brushes, solids );
	for ( int i = 0; i < brushes.Count(); i++ )
	{
		C_BaseEntity *brush = brushes[i];
		int at = 0;
		while ( at < m_walls.Count() && m_walls[at].brush != brush )
			at++;
		const bool solid = solids[i];
		if ( at == m_walls.Count() )
		{
			vcollide_t *collide = solid && brush->GetModel() ? modelinfo->GetVCollide( brush->GetModelIndex() ) : NULL;
			if ( !collide || !collide->solidCount )
				continue;
			objectparams_t params = g_PhysDefaultObjectParams;
			params.mass = 1000;
			params.pGameData = brush;
			params.pName = "gunman wall";
			Wall wall = { brush, brush, NULL, brush->GetAbsOrigin(), brush->GetAbsAngles(), true };
			wall.object = physenv->CreatePolyObject( collide->solids[0], 0, wall.origin, wall.angles, &params );
			if ( !wall.object )
				continue;
			wall.object->EnableGravity( false );
			wall.object->SetCallbackFlags( 0 );
			wall.object->SetShadow( 1e4f, 1e4f, false, false );
			wall.object->UpdateShadow( wall.origin, wall.angles, false, 0 );
			m_walls.AddToTail( wall );
			continue;
		}
		Wall &wall = m_walls[at];
		if ( wall.on != solid )
			wall.object->EnableCollisions( wall.on = solid );
		if ( solid && ( wall.origin != brush->GetAbsOrigin() || wall.angles != brush->GetAbsAngles() ) )
		{
			wall.origin = brush->GetAbsOrigin();
			wall.angles = brush->GetAbsAngles();
			wall.object->UpdateShadow( wall.origin, wall.angles, false, MAX( frametime, 0.001f ) );
		}
	}
}
