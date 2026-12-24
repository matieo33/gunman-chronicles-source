// The main menu of the original: the pages of its launcher, gunman.exe, drawn into a picture of 640 x 480 with the original's
// art. No Source code here, so that tools/client/menutest can compare it with photographs of the original.
#ifndef GM_MENU_H
#define GM_MENU_H

struct GmMenuHost
{
	const char *original;							// folder with the original's gfx/shell and media
	const char *saves;								// folder with the saved games
	const char *readme;
	bool console, movie;							// started with -console; the opening movie is there
	bool ( *InGame )();
	void ( *Sound )( const char *name );			// file in media
	void ( *Command )( const char *line );			// for the engine
	void ( *Resume )();								// closes the menu
	void ( *Options )();							// the settings, which are Source's own
	void ( *Minimize )();
	const char *( *KeyFor )( const char *command );	// null: none
	bool ( *Film )( const char *name, int number );	// plays media/<name>.bik; then GM_MenuFilmOver. False: not there
	float ( *Volume )();							// 0 to 1, for the film with the maker's sign
};

enum { GM_MENU_WIDE = 640, GM_MENU_TALL = 480, GM_MENU_WIDEST = 1920 };
enum GmMenuPage { GM_PAGE_MAIN, GM_PAGE_NEWGAME, GM_PAGE_CONFIG, GM_PAGE_LOAD, GM_PAGE_SAVE, GM_PAGE_SAVELOAD, GM_PAGE_README };

bool GM_MenuStart( const GmMenuHost &host );		// false: the art is not there
void GM_MenuStop();
bool GM_MenuSize( int wide );						// of the picture, for wide screens. True: it is another one now
int GM_MenuLeft();									// where the original's 640 begin in it
void GM_MenuFilms();								// what the original shows when it starts
void GM_MenuFilmOver( int number );
bool GM_MenuInFilm();
void GM_MenuSkip();
void GM_MenuShow( GmMenuPage page );				// at once, without the movement between two pages
bool GM_MenuFrame( double time );					// true: the picture has changed
const unsigned char *GM_MenuPicture();				// blue, green, red and nothing for each pixel, from the top
void GM_MenuMouse( int x, int y );
void GM_MenuButton( bool down );
void GM_MenuDoubleClick();
void GM_MenuWheel( int lines );
void GM_MenuEscape();

#endif
