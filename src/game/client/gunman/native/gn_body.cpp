// Ragdolls on native maps (a choice in the launcher, not the original's behaviour): the bodies of gm_ragdoll.cpp for Source's own monsters.
// As in the normal port they are a matter of the picture alone. The body that is hit and torn to pieces lies where its animation ends.
#include "cbase.h"
#include "bone_setup.h"
#include "c_ai_basenpc.h"
#include "igamesystem.h"
#include "clientleafsystem.h"
#include "gunman/gm_ragdoll.h"
#include "gunman/native/gn_native.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

extern ConVar gunman_ragdolls;								// gm_model.cpp, from the launcher

struct GnBody
{
	C_BaseEntity *entity;
	CHandle<C_AI_BaseNPC> npc;
	CGmRagdoll *doll;
	Vector before;											// where it was, and when
	float at;
	Vector velocity;
	bool lives;
};
static CUtlVector<GnBody> s_bodies;

static CGmRagdoll *Doll( C_BaseAnimating *model )
{
	for ( int i = 0; i < s_bodies.Count(); i++ )
		if ( s_bodies[i].doll && s_bodies[i].npc.Get() == model )
			return s_bodies[i].doll;
	return NULL;
}

// From C_BaseAnimating: the bones after they are set up, how large it is, and where the light is taken
void GN_BodyBones( C_BaseAnimating *model, CStudioHdr *hdr, int mask )
{
	const CGmRagdoll *doll = s_bodies.Count() ? Doll( model ) : NULL;
	if ( !doll )
		return;
	for ( int i = 0; i < hdr->numbones(); i++ )
		if ( hdr->boneFlags( i ) & mask )
			doll->Bone( i, model->GetBoneForWrite( i ) );
}

bool GN_BodyBounds( C_BaseAnimating *model, Vector &mins, Vector &maxs )
{
	const CGmRagdoll *doll = s_bodies.Count() ? Doll( model ) : NULL;
	if ( !doll )
		return false;
	const float radius = doll->Radius( model->GetRenderOrigin() );	// however it is turned
	mins.Init( -radius, -radius, -radius );
	maxs.Init( radius, radius, radius );
	return true;
}

Vector GN_BodyMiddle( C_BaseAnimating *model )
{
	const CGmRagdoll *doll = s_bodies.Count() ? Doll( model ) : NULL;
	return doll ? doll->Middle() : model->GetAbsOrigin();
}

class CGnBodies : public CAutoGameSystemPerFrame, public IClientEntityListener
{
public:
	CGnBodies() : CAutoGameSystemPerFrame( "GunmanBodies" ) {}
	virtual bool Init()
	{
		ClientEntityList().AddListenerEntity( this );
		return true;
	}
	virtual void Shutdown() { ClientEntityList().RemoveListenerEntity( this ); }
	virtual void OnEntityDeleted( C_BaseEntity *entity )			// its parts in the physics point to it
	{
		for ( int i = s_bodies.Count() - 1; i >= 0; i-- )
			if ( s_bodies[i].entity == entity )
			{
				delete s_bodies[i].doll;
				s_bodies.Remove( i );
			}
	}
	virtual void LevelInitPostEntity() { Clear(); }
	virtual void LevelShutdownPreEntity() { Clear(); }
	virtual void Update( float )
	{
		if ( !engine->IsInGame() )
			return;
		if ( !GN_Native() || !gunman_ragdolls.GetBool() )
			return;
		for ( C_BaseEntity *entity = ClientEntityList().FirstBaseEntity(); entity; entity = ClientEntityList().NextBaseEntity( entity ) )
			if ( C_AI_BaseNPC *npc = entity->IsNPC() ? dynamic_cast<C_AI_BaseNPC *>( entity ) : NULL )
				Watch( npc );
		for ( int i = s_bodies.Count() - 1; i >= 0; i-- )
		{
			C_AI_BaseNPC *npc = s_bodies[i].npc;
			if ( npc && !npc->IsEffectActive( EF_NODRAW ) )
			{
				if ( s_bodies[i].doll )
					Moved( npc );
				continue;
			}
			delete s_bodies[i].doll;
			s_bodies.Remove( i );
		}
	}

private:
	static void Clear()
	{
		for ( int i = 0; i < s_bodies.Count(); i++ )
			delete s_bodies[i].doll;
		s_bodies.Purge();
	}
	static void Moved( C_AI_BaseNPC *npc )						// what it looks like
	{
		npc->InvalidateBoneCache();
		if ( npc->GetRenderHandle() != INVALID_CLIENT_RENDER_HANDLE )
			ClientLeafSystem()->RenderableChanged( npc->GetRenderHandle() );
	}
	static void Watch( C_AI_BaseNPC *npc )
	{
		int i = 0;
		while ( i < s_bodies.Count() && s_bodies[i].npc.Get() != npc )
			i++;
		const bool lives = npc->m_lifeState == LIFE_ALIVE;
		if ( i == s_bodies.Count() )
		{
			if ( npc->IsEffectActive( EF_NODRAW ) )
				return;
			const GnBody body = { npc, npc, NULL, npc->GetAbsOrigin(), gpGlobals->curtime, vec3_origin, lives };	// one that lies there already stays as it lies
			s_bodies.AddToTail( body );
			return;
		}
		GnBody &body = s_bodies[i];
		const float time = gpGlobals->curtime - body.at;
		if ( time >= 0.05f )
		{
			body.velocity = time < 0.5f ? ( npc->GetAbsOrigin() - body.before ) / time : vec3_origin;
			body.before = npc->GetAbsOrigin();
			body.at = gpGlobals->curtime;
		}
		if ( lives == body.lives )
			return;
		body.lives = lives;
		CStudioHdr *hdr = lives || npc->IsDormant() || npc->IsEffectActive( EF_NODRAW ) || npc->GetMoveParent() ? NULL : npc->GetModelPtr();
		matrix3x4_t bones[MAXSTUDIOBONES];
		if ( !hdr || !npc->SetupBones( bones, MAXSTUDIOBONES, BONE_USED_BY_ANYTHING, gpGlobals->curtime ) )
			return;
		CGmRagdoll *doll = CGmRagdoll::Create( npc, hdr, bones, body.velocity.Length() > 1000 ? vec3_origin : body.velocity );
		body.doll = doll;
		if ( doll )
			Moved( npc );
	}
};
static CGnBodies s_system;
