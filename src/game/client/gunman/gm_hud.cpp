// Runs the original client DLL in Source: messages, commands, settings, input, view. Drawing is in gm_hud_draw.cpp.
#include "cbase.h"
#include "gm_hud.h"
#include "gunman/gm_link.h"
#include "in_buttons.h"
#include "hudelement.h"
#include "iclientmode.h"
#include "igamesystem.h"
#include "filesystem.h"
#include "usermessages.h"
#include "usercmd.h"
#include "ivieweffects.h"
#include "vguicenterprint.h"
#include "engine/IEngineSound.h"
#include "tier0/icommandline.h"

#define WIN32_LEAN_AND_MEAN
#undef PlaySound
#include <windows.h>
#undef PlaySound

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static const GmClientEngine *s_engine;
static char s_gamedir[MAX_PATH], s_dir[MAX_PATH];		// of the mod; of the original's files in it
static float s_fov;										// what the original wants, 0: nothing yet
static struct { int weapons, health, waterlevel; char model[64]; } s_player;		// as the server told it
int GM_WaterLevel() { return s_player.waterlevel; }

const GmClientEngine *GM_Client() { return s_engine; }

// EXPERIMENT hl2-sandbox: 0 a map of the original, 1 one of HL2, 2 the same and HL2 has the hands: gravity gun, vehicle, camera
int GM_SandboxMode()
{
	const GmLink *link = engine->IsInGame() ? GM_Link() : NULL;
	return link ? link->Sandbox() : 0;
}

//-----------------------------------------------------------------------------
// Files and texts
//-----------------------------------------------------------------------------
static char *LoadFile_( const char *path, int *length )
{
	*length = 0;
	char full[MAX_PATH];
	Q_snprintf( full, sizeof( full ), "original/%s", path );
	FileHandle_t file = filesystem->Open( full, "rb", "MOD" );
	if ( !file )
		return NULL;
	*length = filesystem->Size( file );
	char *data = new char[*length + 1];
	*length = filesystem->Read( data, *length, file );
	data[*length] = 0;
	filesystem->Close( file );
	return data;
}
static void FreeFile_( char *data ) { delete[] data; }
static void Print_( const char *text, bool developer )
{
	if ( developer )
		DevMsg( "%s", text );
	else
		Msg( "%s", text );
}
static void CenterPrint_( const char *text )
{
	if ( internalCenterPrint )
		internalCenterPrint->Print( const_cast<char *>( text ) );
}
static int CheckParm_( const char *parm ) { return CommandLine()->FindParm( parm ); }

//-----------------------------------------------------------------------------
// Commands. The original's take the place of Source's with the same names.
//-----------------------------------------------------------------------------
static CUtlVector<ConCommand *> s_old;					// Source's own, of the same number as in s_new
static CUtlVector<ConCommand *> s_new;

static void RunCommand( const CCommand &args )
{
	const char *argv[64];								// CCommand has no more
	for ( int i = 0; i < args.ArgC(); i++ )
		argv[i] = args[i];
	// The bindings of Source's menu have this name for the second button of the mouse; the original has "+custom".
	if ( !Q_stricmp( argv[0], "+attack2" ) )
		argv[0] = "+custom";
	else if ( !Q_stricmp( argv[0], "-attack2" ) )
		argv[0] = "-custom";
	// EXPERIMENT: HL2 has its own use for these. To the original "speed" is walking slowly.
	const bool speed = !Q_stricmp( argv[0] + 1, "speed" ), second = !Q_stricmp( argv[0] + 1, "custom" );
	const int sandbox = speed || second ? GM_SandboxMode() : 0;
	if ( sandbox && ( speed || sandbox == 2 || argv[0][0] == '-' ) )
	{
		for ( int i = 0; i < s_new.Count(); i++ )
			if ( s_old[i] && s_new[i]->GetName()[0] == argv[0][0] && !Q_stricmp( s_new[i]->GetName() + 1, speed ? "speed" : "attack2" ) )
				s_old[i]->Dispatch( args );
		if ( argv[0][0] != '-' )
			return;
	}
	if ( s_engine )
		s_engine->Command( args.ArgC(), argv );
	// Source's mouse asks for this one
	if ( !Q_stricmp( argv[0] + 1, "strafe" ) )
		for ( int i = 0; i < s_new.Count(); i++ )
			if ( s_old[i] && !Q_stricmp( s_new[i]->GetName(), argv[0] ) )
				s_old[i]->Dispatch( args );
}

static void AddCommand_( const char *name )
{
	// The mouse and the camera are Source's
	static const char *const keep[] = { "mlook", "jlook", "klook", "thirdperson", "firstperson", "snapto", "force_centerview" };
	if ( Q_stristr( name, "cam" ) )
		return;
	for ( int i = 0; i < ARRAYSIZE( keep ); i++ )
		if ( !Q_stricmp( name, keep[i] ) || !Q_stricmp( name + 1, keep[i] ) )
			return;
	for ( int i = 0; i < s_new.Count(); i++ )			// known from before the size of the screen was changed
		if ( !Q_stricmp( s_new[i]->GetName(), name ) )
			return;
	ConCommand *old = cvar->FindCommand( name );
	if ( old )
		cvar->UnregisterConCommand( old );
	else if ( cvar->FindVar( name ) )
		return;
	char *copy = new char[Q_strlen( name ) + 1];
	Q_strcpy( copy, name );
	s_old.AddToTail( old );
	s_new.AddToTail( new ConCommand( copy, RunCommand, "Gunman" ) );
	if ( !Q_stricmp( name + 1, "custom" ) )
		AddCommand_( name[0] == '+' ? "+attack2" : "-attack2" );
}

static void ServerCommand_( const char *line ) { engine->ServerCmd( line ); }
static void ClientCommand_( const char *line )
{
	engine->ClientCmd_Unrestricted( !Q_strnicmp( line, "escape", 6 ) ? "gameui_activate" : line );
}

//-----------------------------------------------------------------------------
// Settings. The original reads its own copy; what the player changes in Source is told to it each frame.
//-----------------------------------------------------------------------------
struct GmSetting { ConVar *var; CUtlString value; };
static CUtlVector<GmSetting *> s_settings;

static void RegisterCvar_( const char *name, const char *value, bool archive )
{
	for ( int i = 0; i < s_settings.Count(); i++ )
	{
		if ( !Q_stricmp( s_settings[i]->var->GetName(), name ) )
		{
			s_settings[i]->value = "";
			return;
		}
	}
	ConVar *var = cvar->FindVar( name );
	if ( var )
	{
		// HL2's cheats have their own values (cl_forwardspeed 450, default_fov 75): the original keeps its default
		if ( var->IsFlagSet( FCVAR_CHEAT | FCVAR_HIDDEN | FCVAR_DEVELOPMENTONLY | FCVAR_REPLICATED ) )
			return;
		if ( !archive )
			var->SetValue( value );
	}
	else
	{
		if ( cvar->FindCommandBase( name ) )
			return;
		char *n = new char[Q_strlen( name ) + 1], *v = new char[Q_strlen( value ) + 1];
		Q_strcpy( n, name );
		Q_strcpy( v, value );
		var = new ConVar( n, v, FCVAR_CLIENTDLL | ( archive ? FCVAR_ARCHIVE : 0 ), "Gunman" );
	}
	GmSetting *setting = new GmSetting;
	setting->var = var;
	setting->value = value;
	s_settings.AddToTail( setting );
}

static void TellSettings()
{
	for ( int i = 0; i < s_settings.Count(); i++ )
	{
		GmSetting &s = *s_settings[i];
		if ( Q_strcmp( s.value.Get(), s.var->GetString() ) )
		{
			s.value = s.var->GetString();
			s_engine->CvarChanged( s.var->GetName(), s.value.Get() );
		}
	}
}

static void SetCvar_( const char *name, const char *value )
{
	for ( int i = 0; i < s_settings.Count(); i++ )
		if ( !Q_stricmp( s_settings[i]->var->GetName(), name ) )
			s_settings[i]->var->SetValue( value );
}
static const char *CvarString_( const char *name )
{
	const ConVar *var = cvar->FindVar( name );
	return var ? var->GetString() : NULL;
}

//-----------------------------------------------------------------------------
// The rest
//-----------------------------------------------------------------------------
static void PlaySound_( const char *sample, float volume ) { enginesound->EmitAmbientSound( sample, volume ); }
static const char *KeyBinding_( const char *command ) { return engine->Key_LookupBinding( command ); }
static void GetViewAngles_( float *angles )
{
	QAngle a;
	engine->GetViewAngles( a );
	for ( int i = 0; i < 3; i++ )
		angles[i] = a[i];
}
static void SetViewAngles_( const float *angles )
{
	QAngle a( angles[0], angles[1], angles[2] ), now;
	engine->GetViewAngles( now );
	if ( a != now )
		engine->SetViewAngles( a );
}
static int PointContents_( const float *point )
{
	const int contents = enginetrace->GetPointContents( Vector( point[0], point[1], point[2] ) );
	return contents & CONTENTS_WATER ? -3 : contents & CONTENTS_SLIME ? -4 : contents & CONTENTS_SOLID ? -2 : -1;
}
static void CalcShake_() {}								// Source does it in CalcPlayerView,
static void ApplyShake_( float *origin, float *angles, float factor )
{
	if ( factor == 1.0f )								// and also shakes the eyes there; only the weapon is left
		return;
	Vector o( origin[0], origin[1], origin[2] );
	QAngle a( angles[0], angles[1], angles[2] );
	vieweffects->ApplyShake( o, a, factor );
	for ( int i = 0; i < 3; i++ )
	{
		origin[i] = o[i];
		angles[i] = a[i];
	}
}

static GmClientHost s_host = { s_dir, LoadFile_, FreeFile_, Print_, CenterPrint_, CheckParm_, GM_HudMakeTexture, GM_HudFreeTexture,
	GM_HudDraw, AddCommand_, ServerCommand_, ClientCommand_, RegisterCvar_, SetCvar_, CvarString_, PlaySound_, KeyBinding_, GetViewAngles_,
	SetViewAngles_, PointContents_, CalcShake_, ApplyShake_ };

static void MessageForClient( bf_read &msg )
{
	char name[64];
	unsigned char data[256];
	const int type = msg.ReadByte();
	msg.ReadString( name, sizeof( name ) );
	const int size = msg.GetNumBytesLeft();
	msg.ReadBytes( data, size );
	if ( type == 0 && size >= 7 )						// GM_MESSAGE_STATE, server/gunman/gm_message.cpp
	{
		s_player.weapons = *(int *)data;
		s_player.health = *(short *)( data + 4 );
		s_player.waterlevel = data[6];
		Q_strncpy( s_player.model, name, sizeof( s_player.model ) );
	}
	else if ( type == 1 && size >= 17 )					// GM_MESSAGE_LAMP
	{
		float value[4];									// radius, place
		V_memcpy( value, data + 1, sizeof( value ) );
		GM_SetLamp( Vector( value[1], value[2], value[3] ), value[0], data[0] );
	}
	else if ( type == 2 && size >= 14 )					// GM_MESSAGE_DECAL
	{
		float at[3];
		V_memcpy( at, data, sizeof( at ) );
		GM_Decal( name, data[12] | data[13] << 8, at, true );
	}
	else if ( s_engine )
		s_engine->Message( type, name, data, size );
}

static void State( C_BasePlayer *player, GmClientState &s )
{
	V_memset( &s, 0, sizeof( s ) );
	const float half = player->GetFlags() & FL_DUCKING ? 18 : 36;		// the original's origin is the middle of the player
	const Vector origin = player->GetAbsOrigin(), velocity = player->GetAbsVelocity();
	s.time = gpGlobals->curtime;
	s.frametime = gpGlobals->frametime;
	for ( int i = 0; i < 3; i++ )
	{
		s.origin[i] = origin[i];
		s.velocity[i] = velocity[i];
		s.punchangle[i] = player->m_Local.m_vecPunchAngle[i];
	}
	s.origin[2] += half;
	s.viewheight[2] = player->GetViewOffset().z - half;
	s.health = s_player.health;
	s.weapons = s_player.weapons;
	s.waterlevel = s_player.waterlevel;
	s.onground = player->GetGroundEntity() != NULL;
	s.paused = engine->IsPaused();
	s.ducked = ( player->GetFlags() & FL_DUCKING ) != 0;
	s.viewentity = 1;									// Source does not draw a weapon when he looks through something else
	s.viewmodel = s_player.model;
	s.fov = s_fov ? s_fov : 90;
}

class CGmHud : public CAutoGameSystemPerFrame
{
public:
	CGmHud() : CAutoGameSystemPerFrame( "GunmanHud" ), m_frame( -1 ), m_wide( 0 ), m_tall( 0 ) {}
	virtual bool Init();
	virtual void Shutdown();
	virtual void LevelInitPostEntity();
	virtual void Update( float );
	void Tell();

private:
	int m_frame, m_wide, m_tall;
};
static CGmHud s_hud;

// Other speakers: the engine starts its sound anew and has forgotten the sounds without an end. The server knows them.
static void SettingChanged( IConVar *var, const char *, float )
{
	if ( ( !Q_stricmp( var->GetName(), "snd_surround_speakers" ) || !Q_stricmp( var->GetName(), "snd_legacy_surround" ) ) && engine->IsInGame() )
		engine->ClientCmd_Unrestricted( "gunman_loops" );
}

bool CGmHud::Init()
{
	cvar->InstallGlobalChangeCallback( SettingChanged );
	usermessages->HookMessage( "Gunman", MessageForClient );
	Q_strncpy( s_gamedir, engine->GetGameDirectory(), sizeof( s_gamedir ) );
	Q_snprintf( s_dir, sizeof( s_dir ), "%s/original", s_gamedir );
	Q_FixSlashes( s_dir, '/' );

	char path[MAX_PATH];
	Q_snprintf( path, sizeof( path ), "%s\\bin\\vgui.dll", s_gamedir );			// the client DLL finds it by its name
	HMODULE module = LoadLibraryA( path );
	if ( module )
	{
		Q_snprintf( path, sizeof( path ), "%s\\bin\\gunman_clientengine.dll", s_gamedir );
		module = LoadLibraryA( path );
	}
	GmClientEngineFunction function = module ? (GmClientEngineFunction)GetProcAddress( module, GM_CLIENTENGINE_FUNCTION ) : NULL;
	const GmClientEngine *found = function ? function() : NULL;
	if ( !found || found->version != GM_CLIENTENGINE_VERSION )
	{
		Warning( "Gunman: no HUD, %s cannot be used\n", path );
		return true;
	}
	GM_HudDrawInit();
	GM_FillEffectHost( s_host );
	engine->GetScreenSize( m_wide, m_tall );
	if ( m_wide < 320 )
	{
		m_wide = 640;
		m_tall = 480;
	}
	Q_snprintf( path, sizeof( path ), "%s\\bin\\gunman_client.dll", s_gamedir );
	if ( found->Start( &s_host, path, m_wide, m_tall ) )
		s_engine = found;
	return true;
}

void CGmHud::Shutdown()
{
	cvar->RemoveGlobalChangeCallback( SettingChanged );
	if ( s_engine )
		s_engine->Stop();
	s_engine = NULL;
	GM_HudDrawShutdown();
}

void CGmHud::LevelInitPostEntity()
{
	s_fov = 0;
	if ( !s_engine )
		return;
	GM_HudDrawLevel();
	int wide, tall;
	engine->GetScreenSize( wide, tall );
	if ( ( wide != m_wide || tall != m_tall ) && wide >= 320 )		// 0 x 0 while switched away from full screen
		s_engine->Resize( m_wide = wide, m_tall = tall );
	s_engine->LevelStart( engine->GetLevelName() );
}

void CGmHud::Tell()										// HUD_UpdateClientData
{
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	if ( !player )
		return;
	TellSettings();
	GmClientState state;
	State( player, state );
	s_engine->Update( state );
	s_fov = state.fov;
	m_frame = gpGlobals->framecount;
}

void CGmHud::Update( float )
{
	if ( !s_engine || !engine->IsInGame() )
		return;
	int wide, tall;
	engine->GetScreenSize( wide, tall );
	if ( ( wide != m_wide || tall != m_tall ) && wide >= 320 )
		s_engine->Resize( m_wide = wide, m_tall = tall );
	if ( m_frame != gpGlobals->framecount )
		Tell();

	// EXPERIMENT: on HL2's maps its HUD is there too, without what the original's shows itself
	static int s_mode = -1;
	const int mode = GM_SandboxMode();
	if ( mode != s_mode )
	{
		static const struct { const char *name; int bits; } parts[] = {
			{ "CHudHealth", HIDEHUD_HEALTH | HIDEHUD_PLAYERDEAD | HIDEHUD_NEEDSUIT }, { "CHudBattery", HIDEHUD_HEALTH | HIDEHUD_NEEDSUIT },
			{ "CHudAmmo", HIDEHUD_HEALTH | HIDEHUD_PLAYERDEAD | HIDEHUD_NEEDSUIT | HIDEHUD_WEAPONSELECTION },
			{ "CHudSecondaryAmmo", HIDEHUD_HEALTH | HIDEHUD_WEAPONSELECTION | HIDEHUD_PLAYERDEAD | HIDEHUD_NEEDSUIT },
			{ "CHudWeaponSelection", HIDEHUD_WEAPONSELECTION | HIDEHUD_NEEDSUIT | HIDEHUD_PLAYERDEAD | HIDEHUD_INVEHICLE },
			{ "CHudCrosshair", HIDEHUD_PLAYERDEAD | HIDEHUD_CROSSHAIR }, { "CHUDQuickInfo", HIDEHUD_CROSSHAIR } };
		for ( int i = 0; i < ARRAYSIZE( parts ); i++ )
			if ( CHudElement *part = gHUD.FindElement( parts[i].name ) )
				part->SetHiddenBits( mode == 1 || ( mode == 2 && i < 5 ) ? ~0 : parts[i].bits );
		s_mode = mode;
	}
	// In a vehicle or behind a camera nobody asks for the view, and the gun would hang in the air
	Vector eye;
	if ( mode == 2 && C_BasePlayer::GetLocalPlayer() )
		GM_ClientView( C_BasePlayer::GetLocalPlayer(), eye, NULL );
}

//-----------------------------------------------------------------------------
// Input: hooks in in_main.cpp, CInput::CreateMove
//-----------------------------------------------------------------------------
static GmClientCommand s_move;

void GM_BeginMove( float frametime, bool active )		// the arrow keys turn the view, so this comes before Source's mouse
{
	V_memset( &s_move, 0, sizeof( s_move ) );
	if ( !s_engine || !C_BasePlayer::GetLocalPlayer() )
		return;
	s_hud.Tell();										// choosing a weapon with the attack key takes the key away here
	s_engine->CreateMove( frametime, active, s_move );
}

void GM_EndMove( CUserCmd *cmd )
{
	if ( !s_engine )
		return;
	const int sandbox = GM_SandboxMode(), hl2 = sandbox ? cmd->buttons & ( IN_SPEED | IN_WALK | IN_ZOOM | IN_ALT1 | ( sandbox == 2 ? IN_ATTACK2 : 0 ) ) : 0;
	cmd->buttons = s_move.buttons | hl2;
	cmd->impulse = s_move.impulse || !sandbox ? s_move.impulse : cmd->impulse;
	cmd->forwardmove = s_move.forwardmove + cmd->forwardmove;		// Source's own are from a mouse or a joystick
	cmd->sidemove = s_move.sidemove + cmd->sidemove;
	cmd->upmove = s_move.upmove;
}

//-----------------------------------------------------------------------------
// View
//-----------------------------------------------------------------------------
bool GM_HasHud() { return s_engine != NULL; }			// then HL2's own stays away: clientmode_shared.cpp
bool GM_HidesHud() { return GM_HasHud() && !GM_SandboxMode(); }
float GM_HandFOV( float eyes, float hl2 )				// view.cpp
{
	return GM_SandboxMode() == 2 ? hl2 : eyes;
}
bool GM_GetFOV( float &fov )							// C_BasePlayer::GetFOV
{
	if ( !s_engine || !s_fov )
		return false;
	if ( const int sandbox = GM_SandboxMode() )			// only the sniper's sight; HL2 has its own cameras
		if ( sandbox == 2 || s_fov == 90 )
			return false;
	fov = s_fov;
	return true;
}

bool GM_ClientView( C_BasePlayer *player, Vector &eye, QAngle *angles )
{
	static int frame = -1;
	static float time;
	static GmClientView view;
	if ( !s_engine || !player->IsLocalPlayer() )
		return false;
	if ( frame != gpGlobals->framecount || time != gpGlobals->curtime )		// asked more than once in a frame, bobs once
	{
		frame = gpGlobals->framecount;
		time = gpGlobals->curtime;
		// Where the player is shown now, a little after Update
		GmClientState state;
		State( player, state );
		s_engine->SetState( state );
		s_engine->CalcView( view );
		if ( GM_SandboxMode() == 2 )
			view.model = NULL;
		GM_ShowViewModel( view );
		s_engine->Effects();
		GM_ViewModelEvents();
	}
	if ( GM_SandboxMode() == 2 )
		return false;
	eye.Init( view.origin[0], view.origin[1], view.origin[2] );
	if ( angles )
		angles->Init( view.angles[0], view.angles[1], view.angles[2] );
	return true;
}
