// What decorates the maps: CDecore of the original (decore.cpp), and pictures and beams that hang on a model
#ifndef GN_DECORE_H
#define GN_DECORE_H

#include "beam_shared.h"
#include "Sprite.h"
#include "gn_explosive.h"
#include "gn_monster.h"

// CSprite::SpriteCreate with SetAttachment; rate 0 stands still
CSprite *GN_AttachSprite( CBaseAnimating *to, int attachment, const char *sprite, float scale, float rate, int mode = kRenderTransAdd, int fx = kRenderFxNoDissipation );
CBeam *GN_AttachBeam( CBaseEntity *to, int from, int end, const char *sprite, int width, int noise, int r, int g, int b, int light, int speed );	// between two attachments of one model; tenths of a unit
void GN_PlaySequence( CBaseAnimating *model, const char *name );	// SetSequenceByName
bool GN_DropToFloor( CBaseEntity *entity );						// or it is removed

CBaseAnimating *GN_ShowModelAt( CBaseEntity *where, const char *name );	// a model that only stands there and moves

// Stands in place, animates and notices players that touch it. It has no FL_MONSTER: without health it stays until it is gibbed.
class CGnDecore : public CGnMonster
{
	DECLARE_CLASS( CGnDecore, CGnMonster );
public:
	virtual int ObjectCaps() { return FCAP_ACROSS_TRANSITION; }
	virtual void Think()
	{
		StudioFrameAdvance();
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	virtual void Touch( CBaseEntity *other )
	{
		if ( other->IsPlayer() && !IsMarkedForDeletion() )
			PlayerTouch( other );
	}
	virtual int OnTakeDamage( const CTakeDamageInfo &info )
	{
		if ( m_takedamage == DAMAGE_NO || IsMarkedForDeletion() )
			return 0;
		m_iHealth -= info.GetDamage();
		if ( m_iHealth <= 0 && ShouldGib( info ) )
		{
			m_takedamage = DAMAGE_NO;
			CorpseGib( info );
			UTIL_Remove( this );
		}
		return 1;
	}
protected:
	virtual void PlayerTouch( CBaseEntity * ) {}
	void Stand( const char *model, const Vector &mins = Vector( -16, -16, 0 ), const Vector &maxs = Vector( 16, 16, 16 ) );	// DecoreInit
};

#endif
