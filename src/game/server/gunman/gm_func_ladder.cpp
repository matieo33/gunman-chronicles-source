#include "cbase.h"
#include "gm_func_ladder.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

LINK_ENTITY_TO_CLASS( func_ladder, CGmFuncLadder );

CUtlVector<CGmFuncLadder *> &CGmFuncLadder::AutoList()
{
	static CUtlVector<CGmFuncLadder *> s_ladders;
	return s_ladders;
}

void CGmFuncLadder::Spawn()
{
	SetModel( STRING( GetModelName() ) );
	SetMoveType( MOVETYPE_PUSH );
	SetSolid( SOLID_NONE );
	AddEffects( EF_NODRAW );		// the original draws it with no opacity
}
