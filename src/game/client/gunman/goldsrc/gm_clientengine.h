// The engine side of the original client: runs Gunman's own client DLL (HUD, weapon selection, view) and does for it
// what hw.dll did.
//
// gunman_client.dll is built from the original source by tools/client/build_client.py; the retail client.dll fits as
// well. Its panels are the original's vgui.dll. This engine is a DLL of its own (gunman_clientengine.dll), because
// Source's client.dll has classes with the same names (vgui::Panel) that mean something else.
//
// No Source headers here. Everything that is to be seen or heard goes out through GmClientHost, so that
// tools/client/harness can run the same code without the game.
#ifndef GM_CLIENTENGINE_H
#define GM_CLIENTENGINE_H

#define GM_CLIENTENGINE_VERSION 4

struct GmLink;						// shared/gunman/gm_link.h

enum GmBlend
{
	GM_DRAW_SOLID,
	GM_DRAW_HOLES,				// alpha test, then blended by alpha
	GM_DRAW_BLEND,				// blended by alpha
	GM_DRAW_ADD,				// one, one
	GM_DRAW_ADD_ALPHA			// source alpha, one
};

struct GmQuad					// a rectangle on the screen, in pixels from the top left corner
{
	float x0, y0, x1, y1, u0, v0, u1, v1;
	unsigned char color[4];
};

struct GmVertex					// a corner of a triangle in the world
{
	float pos[3], u, v;
	unsigned char color[4];
};

struct GmShown					// where an entity is on the screen now, between the places that the server told
{
	float origin[3], angles[3], attachment[4][3];
};

struct GmEffectModel			// a studio model that belongs to an effect: shells, gibs
{
	int slot;					// 0 to GM_EFFECT_MODELS - 1: the same one has the same number in the next frame
	const char *model;
	float origin[3], angles[3], frame;
	int sequence, body, skin, rendermode, amount;	// amount: 0 to 255
};
const int GM_EFFECT_MODELS = 600;

struct GmEffectLight
{
	int slot;					// 0 to 31 for walls and models, from 32 on for models only: those weaken with the square of the distance
	float origin[3], radius;
	unsigned char color[3];
};

struct GmDrawView				// whose eyes; the tangents of half the angles that they see
{
	float origin[3], forward[3], right[3], up[3], tanx, tany;
};

struct GmClientHost
{
	const char *gamedir;					// whole path: vgui.dll reads pictures from there by itself
	char *( *LoadFile )( const char *path, int *length );				// a file of the original game, ends with a 0 byte
	void ( *FreeFile )( char *data );
	void ( *Print )( const char *text, bool developer );
	void ( *CenterPrint )( const char *text );
	int ( *CheckParm )( const char *parm );								// position on the command line, or 0

	// Drawing. Sizes of textures are powers of two. Texture 0 is plain white.
	int ( *MakeTexture )( const unsigned char *rgba, int wide, int tall, bool smooth );
	void ( *FreeTexture )( int texture );
	void ( *Draw )( int texture, GmBlend blend, const GmQuad *quads, int count );

	void ( *AddCommand )( const char *name );							// run it with GmClientEngine::Command
	void ( *ServerCommand )( const char *line );						// to the game DLL
	void ( *ClientCommand )( const char *line );						// as if typed in the console

	// A setting that the original registers. From then on the host tells its value with CvarChanged.
	void ( *RegisterCvar )( const char *name, const char *value, bool archive );
	void ( *SetCvar )( const char *name, const char *value );
	const char *( *CvarString )( const char *name );					// one that the original did not register, or null

	void ( *PlaySound )( const char *sample, float volume );			// heard by the player only
	const char *( *KeyBinding )( const char *command );				// name of the key, or null
	void ( *GetViewAngles )( float *angles );
	void ( *SetViewAngles )( const float *angles );
	int ( *PointContents )( const float *point );						// CONTENTS_... of the original
	void ( *CalcShake )( void );
	void ( *ApplyShake )( float *origin, float *angles, float factor );

	// Effects
	const GmLink *( *Link )( void );									// null when the server is not here
	bool ( *ShownEntity )( int entity, GmShown &out );					// entity 0: the weapon in the hand. False: not to be seen
	void ( *DrawWorld )( int texture, GmBlend blend, bool behind, const GmVertex *vertices, int count );	// triangles. behind: shines through walls
	void ( *ShowModels )( const GmEffectModel *models, int count );		// all of this frame
	void ( *ShowLights )( const GmEffectLight *lights, int count );		// all of this frame
	void ( *Decal )( const char *name, int entity, const float *origin, bool ofmap );
	void ( *PlaySoundAt )( int entity, const float *origin, int channel, const char *sample, float volume, float attenuation, int flags, int pitch );
	void ( *StopSound )( int entity, int channel, const char *sample );
};

struct GmClientState						// the player, each frame
{
	double time;
	float frametime;
	float origin[3], velocity[3], viewheight[3], punchangle[3];		// origin is the middle of the player
	int health, weapons, waterlevel;
	bool onground, paused, ducked;
	int viewentity;							// 1: his own eyes
	const char *viewmodel;					// "models/v_x.mdl" or ""
	float fov;								// Is set by the client DLL
};

struct GmClientCommand
{
	int buttons, impulse;
	float forwardmove, sidemove, upmove;
};

struct GmClientView
{
	float origin[3], angles[3];				// of the eyes
	const char *model;						// the weapon in the hand, or null
	float modelorigin[3], modelangles[3];
	int sequence, body;
	float animtime;							// when the sequence began
	int sequencecount;						// goes up when a sequence is started, also the same one again
	int renderfx, renderamt;				// 19: a glow shell
	unsigned char rendercolor[3];
};

struct GmClientEngine
{
	int version;
	bool ( *Start )( const GmClientHost *host, const char *clientdll, int width, int height );
	void ( *Stop )( void );
	void ( *LevelStart )( const char *map );
	void ( *Resize )( int width, int height );									// starts the client DLL again and tells it what it knew
	void ( *Message )( int type, const char *name, const void *data, int size );	// from the game DLL, unchanged
	void ( *Command )( int argc, const char **argv );
	void ( *CvarChanged )( const char *name, const char *value );
	void ( *Update )( GmClientState &state );										// each frame, before CreateMove
	void ( *SetState )( const GmClientState &state );								// a newer one, for CalcView
	void ( *CreateMove )( float frametime, bool active, GmClientCommand &out );
	void ( *CalcView )( GmClientView &out );
	void ( *Paint )( void );
	void ( *Effects )( void );														// each frame after CalcView, with the weapon at its place
	void ( *DrawEffects )( const GmDrawView &view );								// in the world, behind everything else that can be seen through
	void ( *StudioEvent )( int event, const char *options, const GmShown &entity );	// an animation of a model has come to it
	void ( *HandLight )( const GmShown &hand );									// each frame after Effects: the light of a shot at the weapon in the hand
};

// The only export of the DLL
typedef const GmClientEngine *( *GmClientEngineFunction )( void );
#define GM_CLIENTENGINE_FUNCTION "GM_GetClientEngine"

#endif
