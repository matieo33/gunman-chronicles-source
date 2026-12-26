// A small HUD for the native trial: numbers, armour, heartbeat and sight with the original's pictures and places (health.cpp,
// battery.cpp, ammo.cpp). A stand-in: the original's panels, menus and messages are not here.
#include "cbase.h"
#include "hudelement.h"
#include "hud_macros.h"
#include "iclientmode.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialvar.h"
#include "c_baseplayer.h"
#include "c_basehlplayer.h"
#include "vgui_controls/Panel.h"
#include "vgui/ISurface.h"
#include "VGuiMatSurface/IMatSystemSurface.h"
#include "gunman/native/gn_native.h"
#include "gn_client.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

struct GnSheet { const char *name; int wide, tall; bool additive; int id; IMaterial *material; };
static GnSheet s_numbers = { "numbers", 256, 32, true, -1 }, s_armor = { "armor", 128, 32, true, -1 }, s_pulse = { "hudpulse", 128, 32, true, -1 },
	s_crosshairs = { "crosshairs", 256, 128, false, -1 };

static int s_armorValue;
static void ArmorMessage( bf_read &message ) { s_armorValue = message.ReadShort(); }	// "Battery", as for HL2's own HUD

class CGnHud : public CHudElement, public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CGnHud, vgui::Panel );
public:
	CGnHud( const char *name ) : CHudElement( name ), BaseClass( NULL, "GnHud" )
	{
		SetParent( g_pClientMode->GetViewport() );
		SetHiddenBits( HIDEHUD_PLAYERDEAD );
	}
	virtual void Init() { usermessages->HookMessage( "Battery", ArmorMessage ); }
	virtual void Reset() { s_armorValue = 0; }
	virtual bool ShouldDraw() { return GN_Native() && CHudElement::ShouldDraw(); }
	virtual void ApplySchemeSettings( vgui::IScheme *scheme )
	{
		BaseClass::ApplySchemeSettings( scheme );
		SetPaintBackgroundEnabled( false );
		SetBounds( 0, 0, ScreenWidth(), ScreenHeight() );
	}
	virtual void Paint()
	{
		C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
		if ( !player )
			return;
		static ConVarRef quickinfo( "hud_quickinfo" ), crosshair( "crosshair" );	// HL2's brackets and its own sight
		if ( quickinfo.GetBool() )
			quickinfo.SetValue( 0 );
		if ( crosshair.GetBool() )
			crosshair.SetValue( 0 );
		static ConVarRef blend( "r_lightinterp" );			// Source lets the light on a model follow slowly, from black when it appears;
		if ( blend.GetFloat() )								// the original takes it anew in each frame (R_StudioDynamicLight)
			blend.SetValue( 0 );
		const int wide = ScreenWidth(), tall = ScreenHeight(), health = MAX( player->GetHealth(), 0 );
		SetSize( wide, tall );

		// GetPainColor: light blue, red from 25 on
		const Color color = health > 25 ? Color( 0, 255, 255, 255 ) : Color( 250, 0, 0, 255 );
		Number( 164, tall - 99, health, color, true );
		Draw( s_pulse, 36, tall - 74, 0, 0, 80, 32, color, health <= 0 ? 4 : health <= 25 ? 3 : health <= 50 ? 2 : health <= 80 ? 1 : 0 );
		Number( 164, tall - 63, s_armorValue, Color( 0, 255, 0, 255 ), true );
		Draw( s_armor, 27, tall - 112, 0, 0, clamp( s_armorValue, 1, 96 ), 25, Color( 255, 255, 255, 255 ) );

		C_BaseCombatWeapon *weapon = player->GetActiveWeapon();
		if ( !weapon )
			return;
		Number( wide - 100, tall - 63, player->GetAmmoCount( weapon->GetPrimaryAmmoType() ), Color( 255, 160, 0, 255 ), false );
		Draw( s_crosshairs, ( wide - 31 ) / 2, ( tall - 31 ) / 2, 1, 1, 31, 31, Color( 255, 255, 255, 255 ) );
	}

private:
	static void Draw( GnSheet &sheet, int x, int y, int left, int top, int wide, int tall, const Color &color, int frame = 0 )
	{
		if ( sheet.id < 0 )
		{
			sheet.id = vgui::surface()->CreateNewTextureID( true );
			sheet.material = GN_Material( sheet.name, sheet.additive, true );
		}
		bool found;
		IMaterialVar *var = sheet.material->FindVar( "$frame", &found, false );
		if ( found )
			var->SetIntValue( frame );
		g_pMatSystemSurface->DrawSetTextureMaterial( sheet.id, sheet.material );
		vgui::surface()->DrawSetColor( color );
		vgui::surface()->DrawTexturedSubRect( x, y, x + wide, y + tall, ( left - 0.5f ) / sheet.wide, ( top - 0.5f ) / sheet.tall,
			( left + wide - 0.5f ) / sheet.wide, ( top + tall - 0.5f ) / sheet.tall );		// the middle of a pixel on the middle of a point
	}
	static void Number( int x, int y, int number, const Color &color, bool two )		// DrawHudNumber
	{
		if ( number >= 100 && two )							// a hundred has its own picture
			return Draw( s_numbers, x - 3, y, 191, 0, 42, 32, color );
		const int digits[] = { number / 100 % 10, number / 10 % 10, number % 10 };
		for ( int i = two; i < 3; i++, x += 19 )
			if ( i == 2 || number >= ( i ? 10 : 100 ) )
				Draw( s_numbers, x, y, digits[i] ? 1 + 18 * digits[i] : 0, 0, digits[i] ? 18 : 19, 32, color );
	}
};
DECLARE_HUDELEMENT( CGnHud );
