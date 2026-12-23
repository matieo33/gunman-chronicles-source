// The original's panels (VGUI 1, vgui.dll): the surface that hw.dll gave them to draw on. Addresses are in the retail hw.dll.
#include <windows.h>
#include <string.h>
#include <map>
#include <VGUI.h>
#include <VGUI_App.h>
#include <VGUI_Cursor.h>
#include <VGUI_Font.h>
#include <VGUI_Panel.h>
#include <VGUI_Scheme.h>
#include <VGUI_SurfaceBase.h>
#include "gm_clientlocal.h"

using namespace vgui;

class GmApp : public App
{
public:
	GmApp() : App( true ) {}
	virtual void main( int, char ** ) {}
	// The panels are laid out from the corner of the window. Gunman's menus have no mouse pointer
	// (TeamFortressViewport::UpdateCursorState is empty), so it only has to be out of the way.
	virtual void setCursorPos( int, int ) {}
	virtual void getCursorPos( int &x, int &y ) { x = y = -1; }
};

struct Picture { int texture, wide, tall; float umax, vmax; };
static std::map<int, Picture> s_pictures;
static int s_nextPicture = 2700;							// 100EC30C

struct Letters												// 10092940: all letters of a font on up to five pictures
{
	int pages[5], page[256];
	float uv[256][4];
};
static std::map<int, Letters> s_fonts;

class GmSurface : public SurfaceBase
{
public:
	GmSurface( Panel *root ) : SurfaceBase( root ), m_font( NULL ), m_picture( 0 ), m_x( 0 ), m_y( 0 ), m_left( 0 ), m_top( 0 )
	{
		memset( m_color, 0, sizeof( m_color ) );
		memset( m_textColor, 0, sizeof( m_textColor ) );
		memset( m_clip, 0, sizeof( m_clip ) );
	}
	virtual void setTitle( const char * ) {}
	virtual bool setFullscreenMode( int, int, int ) { return false; }
	virtual void setWindowedMode() {}
	virtual void setAsTopMost( bool ) {}
	virtual void createPopup( Panel * ) {}
	virtual bool hasFocus() { return true; }
	virtual bool isWithin( int, int ) { return true; }
	virtual int createNewTextureID( void ) { return s_nextPicture++; }

protected:
	virtual void drawSetColor( int r, int g, int b, int a ) { Set( m_color, r, g, b, a ); }
	virtual void drawSetTextColor( int r, int g, int b, int a ) { Set( m_textColor, r, g, b, a ); }
	virtual void drawSetTextPos( int x, int y ) { m_x = x; m_y = y; }
	virtual void drawFilledRect( int x0, int y0, int x1, int y1 ) { Rect( 0, m_color, x0, y0, x1, y1, 0, 0, 1, 1 ); }		// 10094580
	virtual void drawOutlinedRect( int x0, int y0, int x1, int y1 )														// 10094680
	{
		drawFilledRect( x0, y0, x1, y0 + 1 );
		drawFilledRect( x0, y1 - 1, x1, y1 );
		drawFilledRect( x0, y0 + 1, x0 + 1, y1 - 1 );
		drawFilledRect( x1 - 1, y0 + 1, x1, y1 - 1 );
	}
	virtual void drawSetTextFont( Font *font );
	virtual void drawPrintText( const char *text, int length );
	virtual void drawSetTextureRGBA( int id, const char *rgba, int wide, int tall )										// 10094870
	{
		Picture &p = s_pictures[id];
		if ( p.texture )
		{
			G_Flush();
			g_host->FreeTexture( p.texture );
		}
		p.wide = wide;
		p.tall = tall;
		p.texture = G_MakeTexture( (const unsigned char *)rgba, wide, tall, false, p.umax, p.vmax );
	}
	virtual void drawSetTexture( int id ) { m_picture = id; }
	virtual void drawTexturedRect( int x0, int y0, int x1, int y1 )														// 10094A40
	{
		std::map<int, Picture>::iterator p = s_pictures.find( m_picture );
		if ( p != s_pictures.end() )
			Rect( p->second.texture, m_color, x0, y0, x1, y1, 0, 0, p->second.umax, p->second.vmax );
	}
	virtual void invalidate( Panel * ) {}
	virtual void enableMouseCapture( bool ) {}
	virtual void setCursor( Cursor *cursor ) { _currentCursor = cursor; }
	virtual void swapBuffers() {}
	virtual void pushMakeCurrent( Panel *panel, bool useInsets );
	virtual void popMakeCurrent( Panel * ) {}
	virtual void applyChanges() {}

private:
	static void Set( int color[4], int r, int g, int b, int a ) { color[0] = r; color[1] = g; color[2] = b; color[3] = a; }
	void Rect( int texture, const int color[4], int x0, int y0, int x1, int y1, float u0, float v0, float u1, float v1 );

	Font *m_font;
	int m_picture, m_x, m_y, m_left, m_top, m_clip[4], m_color[4], m_textColor[4];
};

static GmSurface *s_surface;
static Panel *s_root;

// Alpha is the other way round: 0 hides what is behind, 255 is not drawn at all.
void GmSurface::Rect( int texture, const int color[4], int x0, int y0, int x1, int y1, float u0, float v0, float u1, float v1 )
{
	if ( color[3] == 255 )
		return;
	const int l = max( x0, m_clip[0] ), t = max( y0, m_clip[1] ), r = min( x1, m_clip[2] ), b = min( y1, m_clip[3] );		// 10094410
	if ( l >= r || t >= b )
		return;
	const float du = ( u1 - u0 ) / ( x1 - x0 ), dv = ( v1 - v0 ) / ( y1 - y0 );
	GmQuad q = { (float)( l + m_left ), (float)( t + m_top ), (float)( r + m_left ), (float)( b + m_top ),
		u0 + ( l - x0 ) * du, v0 + ( t - y0 ) * dv, u0 + ( r - x0 ) * du, v0 + ( b - y0 ) * dv };
	for ( int i = 0; i < 3; i++ )
		q.color[i] = (unsigned char)color[i];
	q.color[3] = (unsigned char)( 255 - color[3] );
	G_Draw( texture, GM_DRAW_BLEND, q );
}

void GmSurface::pushMakeCurrent( Panel *panel, bool useInsets )			// 10094BB0
{
	int inset[4] = { 0, 0, 0, 0 }, extents[4], clip[4];
	if ( useInsets )
		panel->getInset( inset[0], inset[1], inset[2], inset[3] );
	panel->getAbsExtents( extents[0], extents[1], extents[2], extents[3] );
	panel->getClipRect( clip[0], clip[1], clip[2], clip[3] );
	m_left = extents[0] + inset[0];
	m_top = extents[1] + inset[1];
	m_clip[0] = clip[0] - m_left;
	m_clip[1] = clip[1] - m_top;
	m_clip[2] = clip[2] - m_left;
	m_clip[3] = clip[3] - m_top;
}

void GmSurface::drawSetTextFont( Font *font )							// 10092940
{
	m_font = font;
	if ( !font || s_fonts.count( font->getId() ) )
		return;
	Letters &letters = s_fonts[font->getId()];
	memset( &letters, 0, sizeof( letters ) );
	static uchar rgba[256 * 256 * 4];
	memset( rgba, 0, sizeof( rgba ) );
	int x = 0, y = 0, page = 0;
	float umax, vmax;
	const int tall = font->getTall();
	for ( int c = 0; c < 256; c++ )
	{
		int a, wide, after;
		font->getCharABCwide( c, a, wide, after );
		if ( x + wide + 1 > 256 )
		{
			x = 0;
			y += tall + 1;
		}
		if ( y + tall + 1 > 256 )
		{
			letters.pages[page] = G_MakeTexture( rgba, 256, 256, false, umax, vmax );
			memset( rgba, 0, sizeof( rgba ) );
			x = y = 0;
			if ( page == 4 )
				break;
			page++;
		}
		font->getCharRGBA( c, x, y, 256, 256, rgba );
		letters.page[c] = page;
		letters.uv[c][0] = x / 256.0f;
		letters.uv[c][1] = y / 256.0f;
		letters.uv[c][2] = ( x + wide ) / 256.0f;
		letters.uv[c][3] = ( y + tall ) / 256.0f;
		x += wide + 1;
	}
	if ( !letters.pages[page] )
		letters.pages[page] = G_MakeTexture( rgba, 256, 256, false, umax, vmax );
}

void GmSurface::drawPrintText( const char *text, int length )			// 10092D30
{
	if ( !text || !m_font )
		return;
	const Letters &letters = s_fonts[m_font->getId()];
	const int tall = m_font->getTall();
	for ( int i = 0; i < length; i++ )
	{
		const int c = (unsigned char)text[i];
		int before, wide, after;
		m_font->getCharABCwide( c, before, wide, after );
		m_x += before;
		const float *uv = letters.uv[c];
		if ( wide > 0 )
			Rect( letters.pages[letters.page[c]], m_textColor, m_x, m_y, m_x + wide, m_y + tall, uv[0], uv[1], uv[2], uv[3] );
		m_x += wide + after;
	}
}

void *V_Root() { return s_root; }

void V_Start()															// 10096260
{
	static App *app = NULL;
	if ( !app )
	{
		app = new GmApp;
		app->reset();
	}
	// After a new start these are new ones. The old ones are left alone: their code is gone.
	s_root = new Panel( 0, 0, 320, 240 );
	s_root->setPaintBorderEnabled( false );
	s_root->setPaintBackgroundEnabled( false );
	s_root->setPaintEnabled( false );
	s_root->setCursor( app->getScheme()->getCursor( Scheme::scu_none ) );
	s_surface = new GmSurface( s_root );
	s_root->setBounds( 0, 0, g_width, g_height );
}

void V_Paint()															// 10096490
{
	s_root->setBounds( 0, 0, g_width, g_height );
	s_root->repaint();
	App::getInstance()->externalTick();
	s_root->paintTraverse();
}

void V_ViewportPaintBackground( int [4] )								// 10094E20: the world, then the HUD
{
	E_HudRedraw();
}
