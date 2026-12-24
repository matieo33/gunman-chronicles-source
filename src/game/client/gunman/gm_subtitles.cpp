// Subtitles: Source's own display (hud_closecaption.cpp) shows what src/game/server/gunman/gm_caption.cpp sends. The launcher
// switches them on, as subtitles or as closed captions. HL2's HUD, where that display belongs, is hidden here, so it gets another parent and is placed by hand.
#include "cbase.h"
#include "gm_hud.h"
#include "gm_launch.h"
#include "igamesystem.h"
#include "hud_closecaption.h"
#include "ienginevgui.h"
#include "vgui/IScheme.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

class CGmSubtitles : public CAutoGameSystemPerFrame
{
public:
	CGmSubtitles() : CAutoGameSystemPerFrame( "GunmanSubtitles" ), m_on( false ) {}
	virtual void PostInit()
	{
		const bool captions = GM_LaunchChoice( "captions", 0 ) != 0;
		m_on = captions || GM_LaunchChoice( "subtitles", 0 );
		ConVarRef closecaption( "closecaption" ), subtitles( "cc_subtitles" ), language( "cc_lang" );
		closecaption.SetValue( m_on );
		if ( !m_on )
			return;
		subtitles.SetValue( !captions );					// leaves out what is no speech, "*laughter*"
		language.SetValue( "english" );						// the only one there is, whatever language Steam has
	}
	virtual void Update( float )
	{
		CHudCloseCaption *hud = m_on && GM_HasHud() && !GM_SandboxMode() ? GET_HUDELEMENT( CHudCloseCaption ) : NULL;
		if ( !hud )
			return;
		const vgui::VPANEL parent = enginevgui->GetPanel( PANEL_CLIENTDLL );
		if ( hud->GetVParent() != parent )
		{
			const vgui::HScheme scheme = hud->GetScheme();
			hud->SetParent( parent );
			hud->SetScheme( scheme );
		}
		int wide, tall, x, y, w, h;
		engine->GetScreenSize( wide, tall );
		hud->GetBounds( x, y, w, h );
		// scripts/HudLayout.res of HL2, in 480ths of the height
		const int nx = wide / 2 - 250 * tall / 480, ny = 276 * tall / 480, nw = 500 * tall / 480, nh = 136 * tall / 480;
		if ( x != nx || y != ny || w != nw || h != nh )
			hud->SetBounds( nx, ny, nw, nh );
	}

private:
	bool m_on;
};
static CGmSubtitles s_subtitles;
