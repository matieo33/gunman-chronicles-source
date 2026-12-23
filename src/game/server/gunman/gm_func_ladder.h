// func_ladder: a brush the player can climb. It blocks nothing; the movement code looks for it.
#ifndef GM_FUNC_LADDER_H
#define GM_FUNC_LADDER_H

class CGmFuncLadder : public CBaseEntity
{
	DECLARE_CLASS( CGmFuncLadder, CBaseEntity );
public:
	CGmFuncLadder() { AutoList().AddToTail( this ); }
	~CGmFuncLadder() { AutoList().FindAndRemove( this ); }
	void Spawn();
	int ObjectCaps() { return BaseClass::ObjectCaps() & ~FCAP_ACROSS_TRANSITION; }
	static CUtlVector<CGmFuncLadder *> &AutoList();
};

#endif
