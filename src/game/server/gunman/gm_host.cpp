// See gm_host.h
#include "cbase.h"
#include "player.h"
#include "usercmd.h"
#include "in_buttons.h"
#include "igamesystem.h"
#include "filesystem.h"
#include "utlbuffer.h"
#include "isaverestore.h"
#include "shake.h"
#include "engine/IEngineSound.h"
#include "tier1/snappy.h"
#include "takedamageinfo.h"
#include "gm_host.h"
#include "gm_caption.h"
#include "gm_message.h"
#include "gm_proxy.h"
#include "gm_model.h"
#include "gm_sprite.h"
#include "gunman/gm_hull.h"
#include "gunman/gm_link.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static const int MAX_PROXIES = 2048;				// as many as the engine layer has entities

static EHANDLE s_proxies[MAX_PROXIES];				// all of them are IGmShown
static CUtlVector<char> s_usable;					// for each model number: 0 not asked yet, 1 there, -1 missing
static CUtlVector<GmSound> s_waiting;				// looping sounds that began before the player was there
static CUtlVector<CUtlString> s_waitingNames;
static CUtlVector<CUtlString> s_sentences;			// names in the order of sentences.txt, as the DLL numbers them
static char s_gamedir[MAX_PATH];
static char s_changeTo[64];							// the map that Source is loading because the original asked for it
static CUtlVector<char> s_loaded;					// a saved game on its way in
static bool s_listening;							// the player is there to see and hear, from the moment he joins
static bool s_changing, s_noclip, s_god, s_notarget;
static int s_viewEntity;

static CBasePlayer *Player() { return UTIL_PlayerByIndex( 1 ); }
static Vector ToVector( const float v[3] ) { return Vector( v[0], v[1], v[2] ); }

// EXPERIMENT: the original's guns on any map, see goldsrc/gm_sandbox.cpp
static ConVar gunman_sandbox( "gunman_sandbox", "1", FCVAR_NONE, "Gunman: its weapons on maps that are not its own" );
static bool s_sandbox;
static EHANDLE s_standFor[GM_STANDINS];				// whom each stand-in stands for
static int s_standIn[GM_STANDINS], s_standIns;

static bool Damageable( CBaseEntity *e )
{
	if ( !e || e->IsPlayer() )
		return false;
	if ( e->IsNPC() )
		return e->IsAlive();
	return e->m_takedamage == DAMAGE_YES && ( FClassnameIs( e, "prop_physics" ) || FClassnameIs( e, "prop_physics_multiplayer" )
		|| FClassnameIs( e, "func_breakable" ) || FClassnameIs( e, "item_item_crate" ) );
}

class CSandboxFilter : public CTraceFilterSimple			// walls and things; creatures are met through their stand-ins
{
public:
	CSandboxFilter() : CTraceFilterSimple( NULL, COLLISION_GROUP_NONE ) {}
	virtual bool ShouldHitEntity( IHandleEntity *handle, int mask )
	{
		CBaseEntity *e = EntityFromEntityHandle( handle );
		if ( e && ( e->IsPlayer() || e->IsNPC() || Damageable( e ) ) )
			return false;
		return CTraceFilterSimple::ShouldHitEntity( handle, mask );
	}
};

static void SandboxTrace( const float *start, const float *mins, const float *maxs, const float *end, GmForeignHit &out )
{
	CSandboxFilter filter;
	trace_t tr;
	UTIL_TraceHull( ToVector( start ), ToVector( end ), ToVector( mins ), ToVector( maxs ), MASK_SOLID & ~CONTENTS_MONSTER, &filter, &tr );
	out.fraction = tr.fraction;
	out.startsolid = tr.startsolid;
	out.allsolid = tr.allsolid;
	for ( int i = 0; i < 3; i++ )
	{
		out.endpos[i] = tr.endpos[i];
		out.normal[i] = tr.plane.normal[i];
	}
	out.dist = tr.plane.dist;
}

static int SandboxContents( const float *point )
{
	const int contents = UTIL_PointContents( ToVector( point ) );
	return contents & CONTENTS_SOLID ? -2 : contents & MASK_WATER ? -3 : -1;
}
static const GmForeignWorld s_foreignWorld = { SandboxTrace, SandboxContents };

static void SandboxStandIns( CBasePlayer *player )
{
	// What the stand-ins took since the last tick goes to those they stand for
	for ( int i = 0; i < s_standIns; i++ )
	{
		const float hurt = GM_TakeStandInDamage( s_standIn[i] );
		CBaseEntity *victim = s_standFor[i].Get();
		if ( hurt <= 0 || !victim )
			continue;
		Vector way = victim->WorldSpaceCenter() - player->EyePosition();
		VectorNormalize( way );
		CTakeDamageInfo info( player, player, hurt, DMG_BULLET );
		info.SetDamagePosition( victim->WorldSpaceCenter() );
		info.SetDamageForce( way * hurt * 400 );
		DevMsg( "Gunman: %s took %g\n", victim->GetClassname(), hurt );
		victim->TakeDamage( info );
	}
	// and each then stands for one of the nearest
	CUtlVector<CBaseEntity *> near;
	for ( CBaseEntity *e = gEntList.FirstEnt(); e; e = gEntList.NextEnt( e ) )
		if ( Damageable( e ) && e->GetAbsOrigin().DistToSqr( player->GetAbsOrigin() ) < Square( 4096.0f ) )
			near.AddToTail( e );
	for ( int i = 0; i < s_standIns; i++ )
	{
		CBaseEntity *victim = NULL;
		float best = FLT_MAX;
		int chosen = -1;
		for ( int k = 0; k < near.Count(); k++ )
		{
			const float distance = near[k]->GetAbsOrigin().DistToSqr( player->GetAbsOrigin() );
			if ( distance < best )
				best = distance, chosen = k;
		}
		if ( chosen >= 0 )
		{
			victim = near[chosen];
			near.FastRemove( chosen );
		}
		s_standFor[i] = victim;
		if ( !victim )
		{
			GM_PlaceStandIn( s_standIn[i], NULL, NULL, NULL );
			continue;
		}
		Vector mins, maxs;
		victim->CollisionProp()->WorldSpaceAABB( &mins, &maxs );
		const Vector middle = ( mins + maxs ) * 0.5f, half = ( maxs - mins ) * 0.5f, low = -half;
		GM_PlaceStandIn( s_standIn[i], middle.Base(), low.Base(), half.Base() );
	}
}


//-----------------------------------------------------------------------------
// Files
//-----------------------------------------------------------------------------
static char *ReadWhole( const char *path, const char *pathID, int *length )
{
	FileHandle_t file = filesystem->Open( path, "rb", pathID );
	if ( !file )
		return NULL;
	*length = filesystem->Size( file );
	char *data = new char[*length + 1];
	*length = filesystem->Read( data, *length, file );
	data[*length] = 0;
	filesystem->Close( file );
	return data;
}

// The original's data files live in the folder "original" of the mod, because Source has other files with the same
// names. Only the node graphs that the DLL writes itself are outside of it.
static char *HostLoadFile( const char *path, int *length )
{
	*length = 0;
	char full[MAX_PATH];
	if ( !Q_strnicmp( path, "maps", 4 ) )
	{
		char *data = ReadWhole( path, "MOD", length );
		if ( data )
			return data;
	}
	Q_snprintf( full, sizeof( full ), "original/%s", path );
	return ReadWhole( full, "MOD", length );
}
static void HostFreeFile( char *data ) { delete[] data; }

static void HostPrint( const char *text ) { DevMsg( "%s", text ); }
static double HostSeconds() { return Plat_FloatTime(); }

//-----------------------------------------------------------------------------
// Sounds
//-----------------------------------------------------------------------------
CBaseEntity *GM_ShownEntity( int entity )
{
	if ( entity == 1 )
		return Player();
	return entity > 1 && entity < MAX_PROXIES ? s_proxies[entity].Get() : NULL;
}

// Whether there is a converted file for a model or sprite. Loads it, too.
static bool IsUsable( int model )
{
	const GmModelType kind = GM_ModelKind( model );
	if ( kind != GM_MODEL_STUDIO && kind != GM_MODEL_SPRITE )
		return false;
	while ( s_usable.Count() <= model )
		s_usable.AddToTail( 0 );
	if ( !s_usable[model] )
	{
		char name[MAX_PATH], path[MAX_PATH];
		Q_strncpy( name, GM_ModelName( model ), sizeof( name ) );
		Q_strlower( name );
		Q_FixSlashes( name, '/' );
		Q_strncpy( path, name, sizeof( path ) );
		if ( kind == GM_MODEL_SPRITE )
		{
			Q_snprintf( path, sizeof( path ), "materials/%s", name );
			Q_SetExtension( path, ".vmt", sizeof( path ) );
		}
		// null.mdl is the original's way to show nothing
		const bool there = Q_stricmp( name, "models/null.mdl" ) && filesystem->FileExists( path, "GAME" );
		s_usable[model] = there ? 1 : -1;
		if ( there )
			engine->PrecacheModel( name, true );
		else
			DevMsg( "Gunman: nothing to show for %s\n", name );
	}
	return s_usable[model] > 0;
}

// The entity that shows an original one. It is made when it is first needed, and again when a brush model, a studio
// model and a sprite take each other's place, because Source needs a different class for each.
static CBaseEntity *Proxy( int entity, GmEntityInfo &info )
{
	if ( entity <= 1 || entity >= MAX_PROXIES )
		return NULL;
	if ( info.kind != GM_MODEL_BRUSH && !IsUsable( info.model ) )
		info.kind = GM_MODEL_NONE;
	const GmModelType kind = info.kind;
	CBaseEntity *old = s_proxies[entity];
	if ( old && ( kind == GM_MODEL_NONE || dynamic_cast<IGmShown *>( old )->Kind() == kind ) )
		return old;

	const char *name = kind == GM_MODEL_STUDIO ? "gunman_model" : kind == GM_MODEL_SPRITE ? "gunman_sprite" : "gunman_proxy";
	CBaseEntity *proxy = CBaseEntity::CreateNoSpawn( name, ToVector( info.origin ), QAngle( info.angles[0], info.angles[1], info.angles[2] ) );
	if ( !proxy )
		return NULL;
	proxy->AddEffects( EF_NODRAW );
	DispatchSpawn( proxy );
	s_proxies[entity] = proxy;
	if ( old )
	{
		if ( entity == s_viewEntity && Player() )
			Player()->SetViewEntity( proxy );
		UTIL_Remove( old );
	}
	return proxy;
}

static CBaseEntity *ShowEntity( int entity )
{
	GmEntityInfo info;
	CBaseEntity *proxy = GM_GetEntityInfo( entity, info ) ? Proxy( entity, info ) : NULL;
	if ( proxy )
		dynamic_cast<IGmShown *>( proxy )->Update( info, entity == s_viewEntity );
	return proxy;
}

static CUtlVector<CUtlString> s_missingSounds;
static void HostPrecacheSound( const char *sample )
{
	if ( !sample[0] || sample[0] == '!' )
		return;
	// Some sounds were never in the game. Source would look for the file again each time it is played.
	const char *file = sample + strspn( sample, "*#@><^)}$!?" );
	if ( filesystem->FileExists( UTIL_VarArgs( "sound/%s", file ), "GAME" ) )
		enginesound->PrecacheSound( sample, true );
	else if ( !s_missingSounds.HasElement( sample ) )
	{
		s_missingSounds.AddToTail( sample );
		Msg( "Gunman: no sound %s, as in the original\n", sample );
	}
}

// Sounds without an end that are to be heard now. When the player chooses other speakers, Source starts its sound anew and
// forgets them; the original has no such setting. The client then asks for them with "gunman_loops".
struct GmLoop { GmSound sound; CUtlString sample; };
static CUtlVector<GmLoop *> s_loops;
static bool s_playLoops;

static bool IsLoop( const char *sample )			// has a cue point
{
	static CUtlDict<bool, int> s_known;
	const int found = s_known.Find( sample );
	if ( found != s_known.InvalidIndex() )
		return s_known[found];
	CUtlBuffer file;
	bool loop = false;
	if ( filesystem->ReadFile( UTIL_VarArgs( "sound/%s", sample ), "GAME", file ) && file.TellPut() > 12 )
	{
		const char *data = (const char *)file.Base();
		for ( unsigned at = 12, size = file.TellPut(); at + 8 <= size && !loop; )
		{
			unsigned length;
			V_memcpy( &length, data + at + 4, 4 );
			loop = !V_memcmp( data + at, "cue ", 4 );
			if ( length > size )
				break;
			at += 8 + ( length + 1 & ~1u );
		}
	}
	s_known.Insert( sample, loop );
	return loop;
}

enum { ORIGINAL_STOP = 1 << 5, ORIGINAL_VOLUME = 1 << 6, ORIGINAL_PITCH = 1 << 7 };				// flags of the original engine

static void RememberLoop( const GmSound &s )
{
	int at = 0;
	while ( at < s_loops.Count() && !( s_loops[at]->sound.entity == s.entity && s_loops[at]->sound.ambient == s.ambient
		&& ( s.ambient ? !Q_stricmp( s_loops[at]->sample, s.sample ) : s_loops[at]->sound.channel == s.channel ) ) )
		at++;
	const bool known = at < s_loops.Count();
	if ( known && s.flags & ( ORIGINAL_VOLUME | ORIGINAL_PITCH ) && !( s.flags & ORIGINAL_STOP ) && !Q_stricmp( s_loops[at]->sample, s.sample ) )
	{
		if ( s.flags & ORIGINAL_VOLUME )
			s_loops[at]->sound.volume = s.volume;
		if ( s.flags & ORIGINAL_PITCH )
			s_loops[at]->sound.pitch = s.pitch;
		return;
	}
	if ( known )
	{
		delete s_loops[at];
		s_loops.Remove( at );
	}
	if ( s.flags & ORIGINAL_STOP || s.sample[0] == '!' || !IsLoop( s.sample ) )
		return;
	GmLoop *loop = new GmLoop;
	loop->sound = s;
	loop->sound.flags = 0;
	loop->sample = s.sample;
	s_loops.AddToTail( loop );
}

static void Play( const GmSound &s )
{
	if ( s_missingSounds.HasElement( s.sample ) )
		return;
	RememberLoop( s );
	// In the menu the original stands still with all its sounds
	const int flags = SND_SHOULDPAUSE | ( s.flags & ORIGINAL_STOP ? SND_STOP : 0 ) | ( s.flags & ORIGINAL_VOLUME ? SND_CHANGE_VOL : 0 ) | ( s.flags & ORIGINAL_PITCH ? SND_CHANGE_PITCH : 0 );
	const float volume = clamp( s.volume, 0.0f, 1.0f );
	const soundlevel_t level = ATTN_TO_SNDLVL( s.attenuation );
	const Vector origin = ToVector( s.origin );

	// The original's sounds get weaker evenly until they are gone 1000 units away, divided by the attenuation
	float loudness = volume;
	if ( CBasePlayer *player = s.entity == 1 ? NULL : Player() )
	{
		const CBaseEntity *camera = player->GetViewEntity();	// in a film scene one hears from there
		loudness *= 1 - ( origin - ( camera && camera != player ? camera->GetAbsOrigin() : player->EyePosition() ) ).Length() * s.attenuation / 1000;
	}
	const int sentence = s.sample[0] == '!' ? Q_atoi( s.sample + 1 ) : -1;
	const char *spoken = s_sentences.IsValidIndex( sentence ) ? UTIL_VarArgs( "!%s", s_sentences[sentence].Get() ) : s.sample;
	if ( !( s.flags & ( ORIGINAL_VOLUME | ORIGINAL_PITCH ) ) )
		GM_CaptionSound( spoken, s.entity, s.channel, ( s.flags & ORIGINAL_STOP ) != 0, loudness, clamp( s.pitch, 1, 255 ) / 100.0f );

	// Sounds of one entity and channel replace each other, so every entity that makes a sound needs its own number.
	int entity = 0;
	if ( s.entity == 1 )
		entity = 1;
	else if ( CBaseEntity *proxy = ShowEntity( s.entity ) )
		entity = proxy->entindex();

	if ( s.ambient )
	{
		engine->EmitAmbientSound( entity, origin, s.sample, volume, level, flags, s.pitch );
		return;
	}
	CPASFilter near_( origin );
	CReliableBroadcastRecipientFilter all;
	CRecipientFilter &filter = s.channel == CHAN_STATIC || ( s.flags & ORIGINAL_STOP ) ? (CRecipientFilter &)all : (CRecipientFilter &)near_;
	if ( s.sample[0] == '!' )
	{
		const int number = Q_atoi( s.sample + 1 );
		const int index = number >= 0 && number < s_sentences.Count() ? engine->SentenceIndexFromName( s_sentences[number] ) : -1;
		if ( index < 0 )
			DevWarning( "Gunman: no sentence %s\n", s.sample );
		else
			enginesound->EmitSentenceByIndex( filter, entity, s.channel, index, volume, level, flags, s.pitch, 0, &origin );
	}
	else
		enginesound->EmitSound( filter, entity, s.channel, s.sample, volume, level, flags, s.pitch, 0, &origin );
}

static void HostPlaySound( const GmSound &s )
{
	if ( s_listening )
		Play( s );
	else if ( s.ambient )							// the original engine tells these to everyone who joins later
	{
		s_waiting.AddToTail( s );
		s_waitingNames.AddToTail( CUtlString( s.sample ) );
	}
}

CON_COMMAND_F( gunman_loops, "Gunman: starts the sounds without an end again", FCVAR_HIDDEN ) { s_playLoops = true; }

static void PlayLoops()
{
	if ( !s_playLoops || engine->IsPaused() )
		return;
	s_playLoops = false;
	CUtlVector<GmLoop *> old;
	old.Swap( s_loops );
	for ( int i = 0; i < old.Count(); i++ )
	{
		GmEntityInfo info;
		GmSound s = old[i]->sound;
		s.sample = old[i]->sample;
		if ( s.entity == 0 || GM_GetEntityInfo( s.entity, info ) )
			Play( s );
	}
	old.PurgeAndDeleteElements();
}

static void PlayWaiting()
{
	for ( int i = 0; i < s_waiting.Count(); i++ )
	{
		GmSound s = s_waiting[i];
		s.sample = s_waitingNames[i];
		Play( s );
	}
	s_waiting.Purge();
	s_waitingNames.Purge();
}

static void LoadSentenceNames()						// as SENTENCEG_Init in dlls/sound.cpp counts them
{
	int length;
	s_sentences.Purge();
	char *text = HostLoadFile( "sound/sentences.txt", &length );
	for ( char *p = text; p && *p; )
	{
		char *end = p + strcspn( p, "\n" );
		const bool more = *end != 0;
		*end = 0;
		while ( *p && *p <= ' ' )
			p++;
		if ( V_isalpha( *p ) )
		{
			char *name = p;
			while ( *p && *p != ' ' )
				p++;
			if ( *p )
			{
				*p = 0;
				s_sentences.AddToTail( CUtlString( name ) );
			}
		}
		p = more ? end + 1 : end;
	}
	HostFreeFile( text );
}

//-----------------------------------------------------------------------------
// Messages for the original client
//-----------------------------------------------------------------------------
class CGmReader
{
public:
	CGmReader( const GmMessage &m ) : m_data( m.data ), m_size( m.size ), m_at( 0 ) {}
	int Byte() { return m_at < m_size ? m_data[m_at++] : 0; }
	int Short() { int low = Byte(); return (short)( low | Byte() << 8 ); }
	int Word() { return Short() & 0xffff; }

private:
	const unsigned char *m_data;
	int m_size, m_at;
};

static void HostMessage( const GmMessage &m )
{
	enum { TEMPENTITY = 23, INTERMISSION = 30, FINALE = 31, CUTSCENE = 34, WEAPONANIM = 35, ROOMTYPE = 37, CROSSHAIRANGLE = 47 };
	CBasePlayer *player = Player();
	if ( !player || !s_listening || m.entity > 1 )
		return;
	CSingleUserRecipientFilter filter( player );
	filter.MakeReliable();
	CGmReader r( m );

	if ( m.type == ROOMTYPE )
		enginesound->SetRoomType( filter, r.Short() );
	else if ( !Q_strcmp( m.name, "ScreenFade" ) )
	{
		const int duration = r.Word(), hold = r.Word(), flags = r.Word();
		int source = ( flags & 1 ? FFADE_OUT : FFADE_IN ) | FFADE_PURGE;		// the original knows one fade at a time
		if ( flags & 2 )
			source |= FFADE_MODULATE;
		if ( flags & 4 )
			source |= FFADE_STAYOUT;
		UserMessageBegin( filter, "Fade" );
			WRITE_SHORT( duration >> ( 12 - SCREENFADE_FRACBITS ) );
			WRITE_SHORT( hold >> ( 12 - SCREENFADE_FRACBITS ) );
			WRITE_SHORT( source );
			for ( int i = 0; i < 4; i++ )
				WRITE_BYTE( r.Byte() );
		MessageEnd();
	}
	else if ( !Q_strcmp( m.name, "ScreenShake" ) )
	{
		const float amplitude = r.Word() / 4096.0f, duration = r.Word() / 4096.0f, frequency = r.Word() / 256.0f;
		UserMessageBegin( filter, "Shake" );
			WRITE_BYTE( SHAKE_START );
			WRITE_FLOAT( amplitude );
			WRITE_FLOAT( frequency );
			WRITE_FLOAT( duration );
		MessageEnd();
	}
	else if ( m.type >= 64 || m.type == WEAPONANIM || m.type == CROSSHAIRANGLE || m.type == INTERMISSION || m.type == FINALE || m.type == CUTSCENE
		|| m.type == TEMPENTITY || m.type == GM_EVENT || m.type == GM_PARTICLE )
		GM_SendMessage( player, m );					// for the original client DLL
}

static void HostLightStyle( int style, const char *pattern )
{
	engine->LightStyle( style, pattern );
}

// The decals that belong to the map. The client draws them like all the others; the first ones come before the player does.
struct GmMapDecal { char name[17]; float origin[3]; int entity; };
static CUtlVector<GmMapDecal> s_mapDecals;

static void SendMapDecal( const GmMapDecal &d )
{
	unsigned char data[14];
	V_memcpy( data, d.origin, 12 );
	data[12] = d.entity & 255;
	data[13] = d.entity >> 8;
	GmMessage m = { 0, GM_MESSAGE_DECAL, d.name, NULL, 0, data, sizeof( data ), true };
	GM_SendMessage( Player(), m );
}

static void HostDecal( const char *name, const float *origin, int entity, int )
{
	GmMapDecal d;
	Q_strncpy( d.name, name, sizeof( d.name ) );
	V_memcpy( d.origin, origin, sizeof( d.origin ) );
	d.entity = entity;
	if ( s_listening && Player() )
		SendMapDecal( d );
	else
		s_mapDecals.AddToTail( d );
}

// Names of decals.wad, as tools/convert/decals_to_source.py makes them into names of materials
static void PrecacheDecals()
{
	int size = 0;
	char *wad = HostLoadFile( "decals.wad", &size );
	if ( !wad )
		return;
	const int count = size > 12 ? ( (int *)wad )[1] : 0, offset = size > 12 ? ( (int *)wad )[2] : 0;
	for ( int i = 0; i < count && offset > 0 && offset + ( i + 1 ) * 32 <= size; i++ )
	{
		char name[17], path[64];
		Q_strncpy( name, wad + offset + i * 32 + 16, sizeof( name ) );
		Q_snprintf( path, sizeof( path ), "decals/gunman/%s", name[0] == '{' ? name + 1 : name );
		Q_strlower( path );
		engine->PrecacheDecal( path, true );
	}
	HostFreeFile( wad );
}

// For the client's engine layer, see gm_link.h
extern "C" __declspec( dllexport ) int GM_ShownIndex( int entity )
{
	CBaseEntity *shown = GM_ShownEntity( entity );
	return shown ? shown->entindex() : 0;
}

static void HostEntityFreed( int entity )
{
	if ( entity > 1 && entity < MAX_PROXIES && s_proxies[entity] )
	{
		UTIL_Remove( s_proxies[entity] );
		s_proxies[entity] = NULL;
	}
}

static void HostServerCommand( const char *line )
{
	DevMsg( "Gunman: server command %s\n", line );
	engine->ServerCommand( UTIL_VarArgs( "%s\n", line ) );
}
static void HostClientCommand( const char *line )
{
	if ( Player() )											// "cd play 3": client/gunman/gm_music.cpp
		engine->ClientCommand( Player()->edict(), "%s", line );
}
static void HostCvarChanged( const char *, const char * ) {}

static const GmEngineHost s_host = { s_gamedir, HostLoadFile, HostFreeFile, HostPrint, HostSeconds, HostPrecacheSound, HostPlaySound,
	HostMessage, HostLightStyle, HostDecal, HostEntityFreed, HostServerCommand, HostClientCommand, HostCvarChanged };

//-----------------------------------------------------------------------------
// The player
//-----------------------------------------------------------------------------
class CGunmanPlayer									// a friend of CBasePlayer
{
public:
	static void Join( CBasePlayer *player );
	static void Command( CBasePlayer *player, CUserCmd *cmd );
	static void Show( CBasePlayer *player );
};

void CGunmanPlayer::Join( CBasePlayer *player )
{
	float angles[3];
	s_listening = true;
	GM_ForgetPlayerState();
	if ( GM_TakeDarkStart() )						// hw.dll 10097530: black for 5 seconds, then clear within 5
	{
		CSingleUserRecipientFilter filter( player );
		filter.MakeReliable();
		UserMessageBegin( filter, "Fade" );
			WRITE_SHORT( 5 << SCREENFADE_FRACBITS );
			WRITE_SHORT( 5 << SCREENFADE_FRACBITS );
			WRITE_SHORT( FFADE_IN | FFADE_PURGE );
			WRITE_BYTE( 0 );
			WRITE_BYTE( 0 );
			WRITE_BYTE( 0 );
			WRITE_BYTE( 255 );
		MessageEnd();
	}
	PlayWaiting();
	for ( int i = 0; i < s_mapDecals.Count(); i++ )
	{
		ShowEntity( s_mapDecals[i].entity );
		SendMapDecal( s_mapDecals[i] );
	}
	s_mapDecals.Purge();
	GM_PlayerJoin( player->GetPlayerName(), angles );
	if ( s_sandbox )							// he stays HL2's own player, and gets the whole arsenal
	{
		s_viewEntity = 1;
		return;
	}
	player->SnapEyeAngles( QAngle( angles[0], angles[1], angles[2] ) );
	player->VPhysicsDestroyObject();				// a body in Source's physics would push back
	player->m_takedamage = DAMAGE_NO;
	player->AddSolidFlags( FSOLID_NOT_SOLID );
	player->m_Local.m_iHideHUD |= HIDEHUD_CROSSHAIR;	// HL2's; the original's own HUD comes later
	// The original keeps the cheats in the player, who goes along into the next level and into saved games. Source's player is new
	s_noclip = GM_GetCheat( GM_CHEAT_NOCLIP );
	s_god = GM_GetCheat( GM_CHEAT_GOD );
	s_notarget = GM_GetCheat( GM_CHEAT_NOTARGET );
	if ( s_noclip != ( player->GetMoveType() == MOVETYPE_NOCLIP ) )
		player->SetMoveType( s_noclip ? MOVETYPE_NOCLIP : MOVETYPE_WALK );
	if ( s_god != ( ( player->GetFlags() & FL_GODMODE ) != 0 ) )
		player->ToggleFlag( FL_GODMODE );
	if ( s_notarget != ( ( player->GetFlags() & FL_NOTARGET ) != 0 ) )
		player->ToggleFlag( FL_NOTARGET );
	s_viewEntity = 1;
	Show( player );
}

static void MirrorCheat( GmCheat cheat, bool now, bool &before )
{
	if ( now != before )
		GM_SetCheat( cheat, now );
	before = now;
}

void CGunmanPlayer::Command( CBasePlayer *player, CUserCmd *cmd )
{
	// Source's own console commands only change Source's player
	MirrorCheat( GM_CHEAT_NOCLIP, player->GetMoveType() == MOVETYPE_NOCLIP, s_noclip );
	MirrorCheat( GM_CHEAT_GOD, ( player->GetFlags() & FL_GODMODE ) != 0, s_god );
	MirrorCheat( GM_CHEAT_NOTARGET, ( player->GetFlags() & FL_NOTARGET ) != 0, s_notarget );

	// While the client hasn't heard yet of a turn that the game made, his angles are old.
	QAngle angles = cmd->viewangles;
	if ( player->pl.fixangle == FIXANGLE_ABSOLUTE )
		angles = player->pl.v_angle;
	else if ( player->pl.fixangle == FIXANGLE_RELATIVE )
		angles += player->pl.anglechange;
	if ( !angles.IsValid() || !IsEntityQAngleReasonable( angles ) )
		angles = vec3_angle;
	player->pl.v_angle = angles;

	GmCommand c;
	V_memset( &c, 0, sizeof( c ) );
	c.msec = (int)( TICK_INTERVAL * 1000.0f + 0.5f );
	c.buttons = cmd->buttons & 0x7fff;				// the same bits in both engines up to IN_ALT1
	c.impulse = cmd->impulse;
	c.forwardmove = cmd->forwardmove;
	c.sidemove = cmd->sidemove;
	c.upmove = cmd->upmove;
	for ( int i = 0; i < 3; i++ )
		c.viewangles[i] = angles[i];
	GM_PlayerCommand( c );

	player->m_nButtons = cmd->buttons;
	player->m_Local.m_nOldButtons = cmd->buttons;
	player->m_nTickBase++;
}

void CGunmanPlayer::Show( CBasePlayer *player )
{
	GmPlayerInfo p;
	GM_GetPlayerInfo( p );

	// GoldSrc's origin is the middle of the player, Source's is between the feet.
	const float half = p.ducked ? 18 : 36;
	const Vector origin = ToVector( p.origin ) - Vector( 0, 0, half ), velocity = ToVector( p.velocity );
	if ( ( origin - player->GetAbsOrigin() ).Length() > 64 + velocity.Length() * TICK_INTERVAL * 2 )
		player->IncrementInterpolationFrame();		// a teleport
	player->SetAbsOrigin( origin );
	player->SetAbsVelocity( velocity );
	player->SetLocalAngles( QAngle( 0, player->pl.v_angle.y, 0 ) );
	player->SetViewOffset( Vector( 0, 0, p.viewheight + half ) );
	if ( player->GetDefaultFOV() != 90 )				// default_fov, cl_dll/hud.cpp; HL2 has 75
		player->SetDefaultFOV( 90 );
	player->m_Local.m_vecPunchAngle = QAngle( p.punchangle[0], p.punchangle[1], p.punchangle[2] );
	player->m_Local.m_vecPunchAngleVel = vec3_angle;
	player->m_Local.m_bDucked = p.ducked;
	if ( p.ducked )
		player->AddFlag( FL_DUCKING );
	else
		player->RemoveFlag( FL_DUCKING );
	player->SetHealth( MAX( (int)p.health, 1 ) );	// the original player can be dead, Source's stays alive
	player->pl.deadflag = p.health <= 0;			// but then the engine saves no game, as hw.dll 10041AC8

	CBaseEntity *ground = NULL;
	if ( p.ground >= 0 )
	{
		ground = p.ground < MAX_PROXIES ? s_proxies[p.ground].Get() : NULL;
		if ( !ground )
			ground = GetContainingEntity( INDEXENT( 0 ) );
	}
	if ( ground != player->GetGroundEntity() )
		player->SetGroundEntity( ground );

	const GmPlayerView view = GM_TakePlayerView();
	if ( view.fixangle == 2 )
	{
		if ( player->pl.fixangle == FIXANGLE_ABSOLUTE )
			player->pl.v_angle.y += view.angles[1];
		else
		{
			if ( player->pl.fixangle == FIXANGLE_NONE )
				player->pl.anglechange.Init();
			player->pl.fixangle = FIXANGLE_RELATIVE;
			player->pl.anglechange.y += view.angles[1];
		}
	}
	else if ( view.fixangle )
		player->SnapEyeAngles( QAngle( view.angles[0], view.angles[1], view.angles[2] ) );

	if ( view.viewentity != s_viewEntity )
	{
		const int old = s_viewEntity;
		s_viewEntity = view.viewentity;
		player->SetViewEntity( ShowEntity( s_viewEntity ) );	// NULL: his own eyes
		if ( old > 1 && old < MAX_PROXIES && s_proxies[old] )
			ShowEntity( old );
	}
}

bool GM_RunPlayerCommand( CBasePlayer *player, CUserCmd *cmd )
{
	if ( !GM_LevelRunning() )
		return false;
	// The open console pauses the game. "impulse 101" typed there arrives before the pause ends; the original's console does not
	// stop the commands of the player.
	static int s_impulse;
	if ( s_changing || player != Player() )
		return true;
	if ( engine->IsPaused() )
	{
		if ( cmd->impulse )
			s_impulse = cmd->impulse;
		return true;
	}
	if ( !cmd->impulse )
		cmd->impulse = s_impulse;
	s_impulse = 0;
	if ( !GM_PlayerJoined() )
	{
		CGunmanPlayer::Join( player );
		if ( s_sandbox )
			cmd->impulse = 101;
	}
	if ( !s_sandbox )
	{
		CGunmanPlayer::Command( player, cmd );
		return true;
	}
	const bool ducked = ( player->GetFlags() & FL_DUCKING ) != 0;
	const Vector middle = player->GetAbsOrigin() + Vector( 0, 0, ducked ? 18 : 36 ), velocity = player->GetAbsVelocity();
	GM_SandboxPlayer( middle.Base(), velocity.Base(), player->GetGroundEntity() != NULL, player->GetHealth(), player->ArmorValue() );
	GmCommand c;
	V_memset( &c, 0, sizeof( c ) );
	c.msec = (int)( TICK_INTERVAL * 1000.0f + 0.5f );
	c.buttons = cmd->buttons & 0x7fff;
	c.impulse = cmd->impulse;
	for ( int i = 0; i < 3; i++ )
		c.viewangles[i] = cmd->viewangles[i];
	GM_PlayerCommand( c );
	cmd->buttons &= ~( IN_ATTACK | IN_ATTACK2 | IN_RELOAD );		// those are for the gun in the original's hand
	cmd->impulse = 0;
	return false;													// HL2 moves him
}

bool GM_ClientCommand( const CCommand &args )
{
	if ( !GM_PlayerJoined() )
		return false;
	GM_PlayerConsole( args.GetCommandString() );
	return true;
}

bool GM_KillPlayer()
{
	if ( !GM_PlayerJoined() || s_sandbox )
		return false;
	GM_PlayerKill();
	return true;
}

//-----------------------------------------------------------------------------
// Levels and frames
//-----------------------------------------------------------------------------
class CGunmanHost : public CAutoGameSystemPerFrame, public ISaveRestoreBlockHandler
{
public:
	CGunmanHost() : CAutoGameSystemPerFrame( "GunmanHost" ) {}

	virtual bool Init()
	{
		g_pGameSaveRestoreBlockSet->AddBlockHandler( this );
		return true;
	}
	virtual void Shutdown()
	{
		GM_LevelEnd();
		g_pGameSaveRestoreBlockSet->RemoveBlockHandler( this );
	}
	virtual void LevelInitPostEntity();
	virtual void LevelShutdownPreEntity();
	virtual void FrameUpdatePostEntityThink();

	// Saved games: one block with everything the original writes into its own
	virtual const char *GetBlockName() { return "Gunman"; }
	virtual void PreSave( CSaveRestoreData * ) {}
	virtual void Save( ISave *save );
	virtual void WriteSaveHeaders( ISave * ) {}
	virtual void PostSave() {}
	virtual void PreRestore() { s_loaded.Purge(); }
	virtual void ReadRestoreHeaders( IRestore * ) {}
	virtual void Restore( IRestore *restore, bool );
	virtual void PostRestore() {}

private:
	bool StartEngine();
	void SyncCvars();
};
static CGunmanHost s_gunmanHost;

bool CGunmanHost::StartEngine()
{
	if ( GM_EngineReady() )
		return true;
	engine->GetGameDir( s_gamedir, sizeof( s_gamedir ) );
	CSysModule *module = Sys_LoadModule( CUtlString( UTIL_VarArgs( "%s\\bin\\gunman_logic.dll", s_gamedir ) ) );
	if ( !module )
	{
		Warning( "Gunman: cannot load %s\\bin\\gunman_logic.dll\n", s_gamedir );
		return false;
	}
	LoadSentenceNames();
	if ( GM_EngineInit( &s_host, module ) )
		return true;
	Warning( "Gunman: the game DLL did not start\n" );
	return false;
}

// Color and direction of the sun, for the light on models. The entity light_environment sets them.
static ConVar gunman_skylight( "gunman_skylight", "0 0 0 0 0 0", FCVAR_REPLICATED | FCVAR_DONTRECORD | FCVAR_HIDDEN );

// The pages of the original's menu set these
static ConVar sv_aim( "sv_aim", "1", FCVAR_ARCHIVE, "Gunman: the game helps to aim" );
static ConVar gunman_contentlock( "gunman_contentlock", "", FCVAR_ARCHIVE | FCVAR_HIDDEN, "Gunman: content control is on, and what is left of its password" );

void CGunmanHost::SyncCvars()						// what the player can set in Source's menus and console
{
	static ConVarRef suit( "suitvolume" );
	if ( Q_strcmp( GM_EngineCvar( "sv_aim" ), sv_aim.GetString() ) )
		GM_SetEngineCvar( "sv_aim", sv_aim.GetString() );
	if ( Q_strcmp( GM_EngineCvar( "suitvolume" ), suit.GetString() ) )
		GM_SetEngineCvar( "suitvolume", suit.GetString() );
	const char *blood = gunman_contentlock.GetString()[0] ? "0" : "1";
	static const char *const violence[] = { "violence_hblood", "violence_ablood", "violence_hgibs", "violence_agibs" };
	for ( int i = 0; i < ARRAYSIZE( violence ); i++ )
		if ( Q_strcmp( GM_EngineCvar( violence[i] ), blood ) )
			GM_SetEngineCvar( violence[i], blood );
	static ConVarRef cheats( "sv_cheats" ), dev( "developer" );
	if ( !s_sandbox && Q_atoi( GM_EngineCvar( "sv_cheats" ) ) != cheats.GetInt() )
		GM_SetEngineCvar( "sv_cheats", cheats.GetString() );
	if ( Q_atoi( GM_EngineCvar( "developer" ) ) != dev.GetInt() )
		GM_SetEngineCvar( "developer", dev.GetString() );

	char sky[256];
	Q_snprintf( sky, sizeof( sky ), "%g %g %g %g %g %g", Q_atof( GM_EngineCvar( "sv_skycolor_r" ) ), Q_atof( GM_EngineCvar( "sv_skycolor_g" ) ),
		Q_atof( GM_EngineCvar( "sv_skycolor_b" ) ), Q_atof( GM_EngineCvar( "sv_skyvec_x" ) ), Q_atof( GM_EngineCvar( "sv_skyvec_y" ) ),
		Q_atof( GM_EngineCvar( "sv_skyvec_z" ) ) );
	if ( Q_strcmp( sky, gunman_skylight.GetString() ) )
		gunman_skylight.SetValue( sky );
}

void CGunmanHost::LevelInitPostEntity()
{
	GM_CaptionLoad();
	char map[64], path[MAX_PATH];
	int size = 0, mapSize = 0;
	Q_strncpy( map, STRING( gpGlobals->mapname ), sizeof( map ) );
	Q_snprintf( path, sizeof( path ), "maps/%s.bsp", map );

	GmStart how = GM_START_NEW;
	if ( gpGlobals->eLoadType == MapLoad_LoadGame && s_loaded.Count() )
		how = GM_START_LOAD;
	else if ( s_changeTo[0] && !Q_stricmp( s_changeTo, map ) )
	{
		how = GM_START_CHANGE;
		Q_strncpy( map, s_changeTo, sizeof( map ) );	// spelled as the game spells it
	}
	s_changeTo[0] = 0;
	s_changing = s_listening = false;
	s_viewEntity = 1;
	s_waiting.Purge();
	s_waitingNames.Purge();
	s_loops.PurgeAndDeleteElements();
	s_playLoops = false;
	s_mapDecals.Purge();
	for ( int i = 0; i < MAX_PROXIES; i++ )
		s_proxies[i] = NULL;
	s_usable.Purge();

	char *file = ReadWhole( path, "GAME", &size );
	const void *original = file ? GM_FindMap( file, size, mapSize ) : NULL;
	s_sandbox = !original && gunman_sandbox.GetBool() && !engine->IsInCommentaryMode() && Q_strnicmp( map, "background", 10 );
	s_standIns = 0;
	if ( s_sandbox )
	{
		original = GM_SandboxMap( mapSize );
		how = GM_START_NEW;
		Warning( "Gunman: sandbox, its guns on %s\n", map );
	}
	GM_SetForeignWorld( s_sandbox ? &s_foreignWorld : NULL );
	if ( !original )
		Warning( "%s has no Gunman data: running HL2's game code\n", path );
	else if ( StartEngine() )
	{
		static ConVarRef skill( "skill" );
		SyncCvars();
		GM_SetEngineCvar( "skill", skill.GetString() );		// both engines keep it in their saved games
		if ( how == GM_START_LOAD && !GM_LoadGame( s_loaded.Base(), s_loaded.Count() ) )
		{
			Warning( "Gunman: the saved game is damaged, starting the map again\n" );
			how = GM_START_NEW;
		}
		if ( s_sandbox )
			GM_SetEngineCvar( "sv_cheats", "1" );					// read when a map starts; for impulse 101
		if ( !GM_LevelStart( map, original, mapSize, how ) )
			Warning( "Gunman: %s did not start\n", map );
		if ( s_sandbox )
		{
			s_standIns = GM_StandInEntities( s_standIn );
			for ( int i = 0; i < s_standIns; i++ )
				GM_PlaceStandIn( s_standIn[i], NULL, NULL, NULL );
		}
		PrecacheDecals();
		for ( int i = 1; GM_ModelName( i )[0]; i++ )		// load everything now and not in the middle of the game
			IsUsable( i );
	}
	delete[] file;
	s_loaded.Purge();
}

void CGunmanHost::LevelShutdownPreEntity()
{
	s_listening = false;
	GM_LevelEnd();
}

void CGunmanHost::FrameUpdatePostEntityThink()
{
	CBasePlayer *player = Player();
	// The original doesn't run a level before the player is in it.
	if ( !player || !GM_PlayerJoined() || s_changing || engine->IsPaused() )
		return;
	PlayLoops();
	GM_CaptionFrame();
	SyncCvars();
	GM_Frame( TICK_INTERVAL );

	const int count = MIN( GM_EntityCount(), MAX_PROXIES );
	for ( int i = 2; i < count; i++ )
	{
		GmEntityInfo info;
		if ( s_proxies[i] || ( GM_GetEntityInfo( i, info ) && !info.nodraw && !info.beam
			&& ( info.submodel > 0 || IsUsable( info.model ) ) ) )
			ShowEntity( i );
	}
	if ( s_sandbox )
	{
		SandboxStandIns( player );
		GmPlayerInfo p;
		GM_GetPlayerInfo( p );
		player->m_Local.m_vecPunchAngle = QAngle( p.punchangle[0], p.punchangle[1], p.punchangle[2] );
		player->m_Local.m_vecPunchAngleVel = vec3_angle;
		const GmPlayerView view = GM_TakePlayerView();
		(void)view;
	}
	else
		CGunmanPlayer::Show( player );
	GM_SendPlayerState( player );
	GM_SendLamp( player );
	GM_FrameShown();

	const char *map, *landmark;
	if ( !GM_ChangePending( &map, &landmark ) )
		return;
	if ( !engine->IsMapValid( map ) )
	{
		Warning( "Gunman: level change to %s, but there is no such map\n", map );
		GM_CancelChange();
		return;
	}
	Q_strncpy( s_changeTo, map, sizeof( s_changeTo ) );
	s_changing = true;
	GM_StoreLevel();
	engine->ChangeLevel( s_changeTo, NULL );
}

void CGunmanHost::Save( ISave *save )
{
	std::vector<char> data;
	if ( GM_PlayerJoined() )
		GM_SaveGame( data );
	int size = (int)data.size(), packed = 0;
	CUtlVector<char> buffer;
	if ( size )
	{
		size_t length = 0;
		buffer.SetCount( snappy::MaxCompressedLength( size ) );
		snappy::RawCompress( &data[0], size, buffer.Base(), &length );
		packed = (int)length;
	}
	save->WriteInt( &size );
	save->WriteInt( &packed );
	if ( packed )
		save->WriteData( buffer.Base(), packed );
	DevMsg( "Gunman: saved %d bytes in %d\n", size, packed );
}

void CGunmanHost::Restore( IRestore *restore, bool )
{
	const int size = restore->ReadInt();
	const int packed = restore->ReadInt();
	s_loaded.Purge();
	if ( size <= 0 || packed <= 0 || size > 64 * 1024 * 1024 || packed > size * 2 )
		return;
	CUtlVector<char> data;
	data.SetCount( packed );
	restore->ReadData( data.Base(), packed, packed );
	size_t length = 0;
	if ( !snappy::GetUncompressedLength( data.Base(), packed, &length ) || (int)length != size )
	{
		Warning( "Gunman: the saved game is damaged\n" );
		return;
	}
	s_loaded.SetCount( size );
	if ( !snappy::RawUncompress( data.Base(), packed, s_loaded.Base() ) )
	{
		Warning( "Gunman: cannot unpack the saved game\n" );
		s_loaded.Purge();
	}
}

//-----------------------------------------------------------------------------
// For testing
//-----------------------------------------------------------------------------
CON_COMMAND_F( gunman, "Give the original game code a console command, for example: gunman give weapon_shotgun", FCVAR_CHEAT )
{
	if ( GM_PlayerJoined() )
		GM_PlayerConsole( args.ArgS() );
}

CON_COMMAND_F( gunman_fire, "Trigger every entity with this name, as the map itself does: gunman_fire <target name>", FCVAR_CHEAT )
{
	if ( args.ArgC() == 2 && GM_PlayerJoined() )
		Msg( "%d triggered\n", GM_FireTargets( args[1] ) );
}

CON_COMMAND_F( gunman_setpos, "Move the player: gunman_setpos x y z, the middle of the player", FCVAR_CHEAT )
{
	const float origin[3] = { (float)atof( args[1] ), (float)atof( args[2] ), (float)atof( args[3] ) };
	if ( args.ArgC() == 4 )
		GM_MovePlayer( origin );
}

CON_COMMAND_F( gunman_ents, "List the entities of the original game code: gunman_ents [part of a class or target name]", FCVAR_CHEAT )
{
	for ( int i = 0; i < GM_EntityCount(); i++ )
	{
		GmEntityInfo info;
		char line[256];
		if ( !GM_GetEntityInfo( i, info ) )
			continue;
		GM_DescribeEntity( i, line, sizeof( line ) );
		if ( args.ArgC() < 2 || Q_stristr( line, args[1] ) )
			Msg( "%4d %s at %.0f %.0f %.0f\n", i, line, info.origin[0], info.origin[1], info.origin[2] );
	}
}
