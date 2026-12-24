// Levels that are remembered: across level changes, and in saved games. The DLL writes and reads the entities
// (pfnSave, pfnRestore); this keeps the tables around them, as SaveGamestate, LoadGamestate, LoadAdjacentEnts and
// CreateEntityTransitionList did (10042ED0, 100434F0, 100432B0).
#include "gm_internal.h"
#include <string>
#include <map>

struct SavedEntity
{
	int id, location, size, flags;
	std::string classname;
};

struct SavedLevel
{
	std::string map;
	float time;
	std::vector<LEVELLIST> links;
	std::vector<SavedEntity> entities;
	std::vector<std::string> tokens;
	std::vector<char> data;
	char lightstyles[64][64];
};

static const int TOKENS = 0xfff, BUFFER = 8 << 20;
typedef std::map<std::string, SavedLevel> Levels;
static Levels s_levels;
static SavedLevel s_globals;						// only tokens and data are used

static std::string Key( const char *map )
{
	std::string key = map;
	for ( size_t i = 0; i < key.size(); i++ )
		key[i] = (char)tolower( (unsigned char)key[i] );
	return key;
}

void SaveReset() { s_levels.clear(); }

//-----------------------------------------------------------------------------
// The structure the DLL works with
//-----------------------------------------------------------------------------
class SaveData
{
public:
	SaveData()												// for writing
	{
		Init();
		m_tokens.assign( TOKENS, (char *)NULL );
		m_buffer.resize( BUFFER );
		Finish();
	}
	explicit SaveData( SavedLevel &level )					// for reading
	{
		Init();
		m_tokens.assign( level.tokens.size() ? level.tokens.size() : 1, (char *)NULL );
		for ( size_t i = 0; i < level.tokens.size(); i++ )
			m_tokens[i] = level.tokens[i].empty() ? NULL : (char *)level.tokens[i].c_str();
		m_buffer = level.data;
		m_buffer.push_back( 0 );
		m_table.resize( level.entities.size() );
		for ( size_t i = 0; i < m_table.size(); i++ )
		{
			const SavedEntity &e = level.entities[i];
			ENTITYTABLE &t = m_table[i];
			t.id = e.id;
			t.pent = NULL;
			t.location = e.location;
			t.size = e.size;
			t.flags = e.flags;
			t.classname = e.classname.empty() ? 0 : AllocString( e.classname.c_str() );
		}
		data.connectionCount = (int)level.links.size();
		for ( size_t i = 0; i < level.links.size(); i++ )
			data.levelList[i] = level.links[i];
		data.time = level.time;
		strncpy( data.szCurrentMapName, level.map.c_str(), sizeof( data.szCurrentMapName ) - 1 );
		Finish();
	}
	~SaveData() { g_globals.pSaveData = NULL; }

	void AddEntities()
	{
		m_table.resize( sv.count );
		for ( int i = 0; i < sv.count; i++ )
		{
			memset( &m_table[i], 0, sizeof( ENTITYTABLE ) );
			m_table[i].id = i;
			m_table[i].pent = &g_edicts[i];
			if ( i == 1 )
				m_table[i].flags = FENTTABLE_PLAYER;
		}
		Finish();
	}

	void Seek( int entity )
	{
		data.currentIndex = entity;
		data.size = data.pTable[entity].location;
		data.pCurrentData = data.pBaseData + data.size;
	}

	void Store( SavedLevel &level )
	{
		level.time = data.time;
		level.links.assign( data.levelList, data.levelList + data.connectionCount );
		level.tokens.assign( TOKENS, std::string() );
		for ( int i = 0; i < TOKENS; i++ )
		{
			if ( m_tokens[i] )
				level.tokens[i] = m_tokens[i];
		}
		level.data.assign( data.pBaseData, data.pBaseData + data.size );
		level.entities.resize( m_table.size() );
		for ( size_t i = 0; i < m_table.size(); i++ )
		{
			SavedEntity &e = level.entities[i];
			e.id = m_table[i].id;
			e.location = m_table[i].location;
			e.size = m_table[i].size;
			e.flags = m_table[i].flags;
			e.classname = m_table[i].classname ? Str( m_table[i].classname ) : "";
		}
	}

	SAVERESTOREDATA data;

private:
	void Init() { memset( &data, 0, sizeof( data ) ); }
	void Finish()
	{
		data.pBaseData = data.pCurrentData = &m_buffer[0];
		data.bufferSize = (int)m_buffer.size();
		data.pTokens = &m_tokens[0];
		data.tokenCount = (int)m_tokens.size();
		data.pTable = m_table.empty() ? NULL : &m_table[0];
		data.tableCount = (int)m_table.size();
		g_globals.pSaveData = &data;
	}
	std::vector<char *> m_tokens;
	std::vector<char> m_buffer;
	std::vector<ENTITYTABLE> m_table;
};

//-----------------------------------------------------------------------------
// SaveGamestate
//-----------------------------------------------------------------------------
void GM_StoreLevel()
{
	if ( !sv.running )
		return;
	GmMath math;
	SaveData save;
	save.AddEntities();
	save.data.time = (float)sv.time;
	strncpy( save.data.szCurrentMapName, sv.map, sizeof( save.data.szCurrentMapName ) - 1 );
	g_globals.time = (float)sv.time;
	sv.dll.pfnParmsChangeLevel();
	for ( int i = 0; i < sv.count; i++ )
	{
		save.data.currentIndex = i;
		if ( !g_edicts[i].free && g_edicts[i].pvPrivateData )
			sv.dll.pfnSave( &g_edicts[i], &save.data );
	}
	SavedLevel &level = s_levels[Key( sv.map )];
	level.map = sv.map;
	save.Store( level );
	memcpy( level.lightstyles, sv.lightstyles, sizeof( level.lightstyles ) );
}

static void InitEntity( edict_t *ent, int classname )
{
	ResetEdict( ent );
	ent->v.classname = classname;
	if ( !InitClass( ent, Str( classname ) ) )
		Print( "Can't init %s\n", Str( classname ) );
}

static edict_t *NewEntity( int classname )
{
	edict_t *ent = AllocEdict();
	ent->v.classname = classname;
	if ( InitClass( ent, Str( classname ) ) )
		return ent;
	Print( "Can't create entity: %s\n", Str( classname ) );
	FreeEdict( ent );
	return NULL;
}

// LoadGamestate
bool LoadLevelState( const char *map, bool withPlayer )
{
	Levels::iterator found = s_levels.find( Key( map ) );
	if ( found == s_levels.end() )
		return false;
	SavedLevel &level = found->second;
	SaveData save( level );
	int i;
	sv.time = level.time;
	g_globals.time = level.time;
	for ( i = 0; i < 64; i++ )
	{
		memcpy( sv.lightstyles[i], level.lightstyles[i], 64 );
		if ( sv.lightstyles[i][0] )
			sv.host->LightStyle( i, sv.lightstyles[i] );
	}
	for ( i = 0; i < save.data.tableCount; i++ )
	{
		ENTITYTABLE &t = save.data.pTable[i];
		if ( !t.classname || !t.size || ( t.flags & FENTTABLE_REMOVED ) )
			continue;
		if ( t.id == 0 )
			InitEntity( t.pent = g_edicts, t.classname );
		else if ( t.id == 1 )
		{
			if ( withPlayer )
				InitEntity( t.pent = &g_edicts[1], t.classname );
		}
		else
			t.pent = NewEntity( t.classname );
	}
	save.data.fUseLandmark = 1;							// the offset stays 0
	for ( i = 0; i < save.data.tableCount; i++ )
	{
		edict_t *ent = save.data.pTable[i].pent;
		if ( !ent )
			continue;
		save.Seek( i );
		if ( sv.dll.pfnRestore( ent, &save.data, 0 ) < 0 )
		{
			save.data.pTable[i].pent = NULL;
			FreeEdict( ent );
		}
		else
			LinkEdict( ent, false );
	}
	return true;
}

static bool InSolid( edict_t *ent )						// EntityInSolid
{
	if ( ent->v.movetype == MOVETYPE_FOLLOW && ent->v.aiment && ( ent->v.aiment->v.flags & FL_CLIENT ) )
		return false;
	float center[3];
	for ( int i = 0; i < 3; i++ )
		center[i] = ( ent->v.absmin[i] + ent->v.absmax[i] ) * 0.5f;
	g_groupmask = ent->v.groupinfo;
	return PointContents( center ) == CONTENTS_SOLID;
}

// CreateEntityTransitionList: brings what was near the landmark over from the other level
static void BringEntities( SavedLevel &level, SaveData &save, int wanted )
{
	int i;
	for ( i = 0; i < save.data.tableCount; i++ )
	{
		ENTITYTABLE &t = save.data.pTable[i];
		if ( !t.classname || !t.size || !t.id )
			continue;
		const bool selected = ( t.flags & wanted ) != 0;
		if ( t.id == 1 )
		{
			t.pent = &g_edicts[1];
			if ( selected )
				InitEntity( t.pent, t.classname );
		}
		else if ( selected )
			t.pent = NewEntity( t.classname );
	}
	for ( i = 0; i < save.data.tableCount; i++ )
	{
		ENTITYTABLE &t = save.data.pTable[i];
		edict_t *ent = t.pent;
		if ( !ent || !( t.flags & wanted ) )
			continue;
		save.Seek( i );
		if ( t.flags & FENTTABLE_GLOBAL )
		{
			// goes into the entity of this level with the same global name; the new one was only a vessel
			sv.dll.pfnRestore( ent, &save.data, 1 );
			FreeEdict( ent );
			continue;
		}
		if ( sv.dll.pfnRestore( ent, &save.data, 0 ) < 0 )
		{
			FreeEdict( ent );
			continue;
		}
		LinkEdict( ent, false );
		if ( !( t.flags & FENTTABLE_PLAYER ) && InSolid( ent ) )
		{
			Print( "Suppressing %s\n", Str( ent->v.classname ) );
			FreeEdict( ent );
			continue;
		}
		level.entities[i].flags = FENTTABLE_REMOVED;		// it doesn't live there any more
	}
}

// LoadAdjacentEnts
void LoadAdjacentEntities( const char *oldmap, const char *landmark )
{
	SAVERESTOREDATA here;
	memset( &here, 0, sizeof( here ) );
	g_globals.pSaveData = &here;
	sv.dll.pfnParmsChangeLevel();
	const std::string old = Key( oldmap ), current = Key( sv.map );
	bool foundOld = false;
	for ( int i = 0; i < here.connectionCount; i++ )
	{
		const std::string name = Key( here.levelList[i].mapName );
		int k;
		for ( k = 0; k < i && Key( here.levelList[k].mapName ) != name; k++ )
			;
		foundOld |= name == old;
		Levels::iterator found = s_levels.find( name );
		if ( k < i || found == s_levels.end() )
			continue;
		SavedLevel &level = found->second;
		SaveData save( level );
		save.data.time = (float)sv.time;
		save.data.fUseLandmark = 1;

		float there[3] = { 0, 0, 0 }, mine[3] = { 0, 0, 0 };
		for ( k = 0; k < here.connectionCount; k++ )
		{
			if ( !strcmp( here.levelList[k].landmarkName, landmark ) )
			{
				Copy( here.levelList[k].vecLandmarkOrigin, mine );
				break;
			}
		}
		int wanted = name == old ? FENTTABLE_PLAYER : 0;
		for ( k = 0; k < save.data.connectionCount; k++ )
		{
			if ( !strcmp( save.data.levelList[k].landmarkName, landmark ) )
			{
				Copy( save.data.levelList[k].vecLandmarkOrigin, there );
				break;
			}
		}
		for ( k = 0; k < save.data.connectionCount; k++ )
		{
			if ( Key( save.data.levelList[k].mapName ) == current )
				wanted |= 1 << k;
		}
		Sub( mine, there, save.data.vecLandmarkOffset );
		if ( wanted )
			BringEntities( level, save, wanted );
	}
	g_globals.pSaveData = NULL;
	if ( !foundOld )
		Print( "Level transition ERROR: can't find a connection back to %s\n", oldmap );
}

//-----------------------------------------------------------------------------
// Saved games: the state of all levels as one block
//-----------------------------------------------------------------------------
class Writer
{
public:
	explicit Writer( std::vector<char> &out ) : m_out( out ) {}
	void Bytes( const void *p, size_t n ) { m_out.insert( m_out.end(), (const char *)p, (const char *)p + n ); }
	void Int( int v ) { Bytes( &v, 4 ); }
	void Text( const std::string &s ) { Int( (int)s.size() ); Bytes( s.data(), s.size() ); }
private:
	std::vector<char> &m_out;
};

class Reader
{
public:
	Reader( const char *p, int size ) : m_p( p ), m_left( size ), m_ok( true ) {}
	void Bytes( void *out, size_t n )
	{
		if ( n > (size_t)m_left )
			m_ok = false;
		if ( !m_ok )
		{
			memset( out, 0, n );
			return;
		}
		memcpy( out, m_p, n );
		m_p += n;
		m_left -= (int)n;
	}
	int Int() { int v; Bytes( &v, 4 ); return v; }
	int Count() { int v = Int(); if ( v < 0 || v > m_left ) m_ok = false; return m_ok ? v : 0; }	// at least a byte each
	std::string Text() { std::string s( Count(), 0 ); if ( !s.empty() ) Bytes( &s[0], s.size() ); return s; }
	bool Ok() const { return m_ok; }
private:
	const char *m_p;
	int m_left;
	bool m_ok;
};

static void Write( Writer &w, const SavedLevel &level )
{
	size_t i;
	int used = 0;
	w.Text( level.map );
	w.Bytes( &level.time, 4 );
	w.Int( (int)level.links.size() );
	for ( i = 0; i < level.links.size(); i++ )
		w.Bytes( &level.links[i], sizeof( LEVELLIST ) );
	w.Int( (int)level.entities.size() );
	for ( i = 0; i < level.entities.size(); i++ )
	{
		const SavedEntity &e = level.entities[i];
		w.Bytes( &e.id, 16 );							// id, location, size, flags
		w.Text( e.classname );
	}
	for ( i = 0; i < level.tokens.size(); i++ )
		used += !level.tokens[i].empty();
	w.Int( (int)level.tokens.size() );
	w.Int( used );
	for ( i = 0; i < level.tokens.size(); i++ )
	{
		if ( !level.tokens[i].empty() )
		{
			w.Int( (int)i );
			w.Text( level.tokens[i] );
		}
	}
	w.Int( (int)level.data.size() );
	if ( !level.data.empty() )
		w.Bytes( &level.data[0], level.data.size() );
	w.Bytes( level.lightstyles, sizeof( level.lightstyles ) );
}

static void Read( Reader &r, SavedLevel &level )
{
	int i, n;
	level.map = r.Text();
	r.Bytes( &level.time, 4 );
	n = r.Count();
	level.links.resize( n < MAX_LEVEL_CONNECTIONS ? n : MAX_LEVEL_CONNECTIONS );
	for ( i = 0; i < (int)level.links.size(); i++ )
	{
		r.Bytes( &level.links[i], sizeof( LEVELLIST ) );
		level.links[i].pentLandmark = NULL;
	}
	level.entities.resize( r.Count() );
	for ( i = 0; i < (int)level.entities.size(); i++ )
	{
		r.Bytes( &level.entities[i].id, 16 );
		level.entities[i].classname = r.Text();
	}
	n = r.Int();
	level.tokens.assign( n > 0 && n <= TOKENS ? n : 0, std::string() );
	for ( n = r.Count(); n > 0 && r.Ok(); n-- )
	{
		i = r.Int();
		std::string text = r.Text();
		if ( i >= 0 && i < (int)level.tokens.size() )
			level.tokens[i] = text;
	}
	level.data.resize( r.Count() );
	if ( !level.data.empty() )
		r.Bytes( &level.data[0], level.data.size() );
	r.Bytes( level.lightstyles, sizeof( level.lightstyles ) );
	for ( i = 0; i < (int)level.entities.size(); i++ )
	{
		SavedEntity &e = level.entities[i];
		if ( e.size < 0 || e.location < 0 || e.location > (int)level.data.size() - e.size )
			e.size = 0;
	}
}

static const int SAVE_MAGIC = 'G' | 'M' << 8 | 'S' << 16 | 1 << 24;

void GM_SaveGame( std::vector<char> &out )
{
	GmMath math;
	out.clear();
	if ( !sv.running )
		return;
	GM_StoreLevel();
	SavedLevel globals;
	memset( globals.lightstyles, 0, sizeof( globals.lightstyles ) );
	{
		SaveData save;
		save.data.time = (float)sv.time;
		sv.dll.pfnSaveGlobalState( &save.data );
		save.Store( globals );
	}
	Writer w( out );
	w.Int( SAVE_MAGIC );
	w.Text( sv.map );
	Write( w, globals );
	w.Int( (int)s_levels.size() );
	for ( Levels::const_iterator i = s_levels.begin(); i != s_levels.end(); ++i )
		Write( w, i->second );
}

bool GM_LoadGame( const char *data, int size )
{
	Reader r( data, size );
	SaveReset();
	if ( r.Int() != SAVE_MAGIC )
		return false;
	r.Text();				// the current map, for anyone who looks at the file
	Read( r, s_globals );
	for ( int n = r.Count(); n > 0 && r.Ok(); n-- )
	{
		SavedLevel level;
		Read( r, level );
		s_levels[Key( level.map.c_str() )] = level;
	}
	if ( !r.Ok() )
		SaveReset();
	return r.Ok();
}

// EXPERIMENT, gm_sandbox.cpp: into the next map of HL2 go the player, what he carries and the empty world. What is marked
// as removed is not made again, and pointers to it become null.
void GM_SandboxForget()
{
	for ( Levels::iterator l = s_levels.begin(); l != s_levels.end(); ++l )
		for ( size_t i = 0; i < l->second.entities.size(); i++ )
		{
			SavedEntity &e = l->second.entities[i];
			if ( e.id > 1 && e.classname.compare( 0, 7, "weapon_" ) && e.classname.compare( 0, 5, "cust_" ) && e.classname != "monster_sandbox" )
				e.flags |= FENTTABLE_REMOVED;
		}
}

void RestoreGlobals()
{
	sv.dll.pfnResetGlobalState();
	SaveData save( s_globals );
	sv.dll.pfnRestoreGlobalState( &save.data );
}
