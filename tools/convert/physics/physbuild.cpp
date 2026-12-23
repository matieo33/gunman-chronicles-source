// Turns convex solids into Source collision data with Valve's own vphysics.dll (32-bit, from the SDK Base).
//   physbuild.exe <SDK Base bin folder> <input> <output>
// Input:  repeated { int convexes; repeated { int points; float xyz[points]; } }
// Output: repeated { int size; int rejected; byte data[size]; }
#include <windows.h>
#include <cstdio>
#include <vector>

struct Vec { float x, y, z; };

// First 19 virtual functions of IPhysicsCollision ("VPhysicsCollision007"), see public/vphysics_interface.h.
struct Collision
{
	virtual ~Collision() {}
	virtual void *ConvexFromVerts( Vec **verts, int count ) = 0;
	virtual void Skip2() = 0; virtual void Skip3() = 0; virtual void Skip4() = 0;
	virtual void SetConvexGameData( void *convex, unsigned data ) = 0;
	virtual void Skip6() = 0; virtual void Skip7() = 0; virtual void Skip8() = 0; virtual void Skip9() = 0;
	virtual void Skip10() = 0; virtual void Skip11() = 0; virtual void Skip12() = 0; virtual void Skip13() = 0;
	virtual void *ConvertConvexToCollide( void **convex, int count ) = 0;
	virtual void Skip15() = 0;
	virtual void DestroyCollide( void *collide ) = 0;
	virtual int CollideSize( void *collide ) = 0;
	virtual int CollideWrite( char *dest, void *collide, bool swap ) = 0;
};

int main( int argc, char **argv )
{
	if ( argc != 4 ) { fprintf( stderr, "usage: physbuild <bin folder> <input> <output>\n" ); return 2; }
	SetDllDirectoryA( argv[1] );
	HMODULE dll = LoadLibraryA( "vphysics.dll" );
	if ( !dll ) { fprintf( stderr, "cannot load vphysics.dll: error %lu\n", GetLastError() ); return 1; }
	typedef void *( *Factory )( const char *, int * );
	Factory create = (Factory)GetProcAddress( dll, "CreateInterface" );
	Collision *phys = create ? (Collision *)create( "VPhysicsCollision007", nullptr ) : nullptr;
	if ( !phys ) { fprintf( stderr, "vphysics.dll has no VPhysicsCollision007\n" ); return 1; }

	FILE *in = fopen( argv[2], "rb" ), *out = fopen( argv[3], "wb" );
	if ( !in || !out ) { fprintf( stderr, "cannot open input or output\n" ); return 1; }
	int convexes;
	while ( fread( &convexes, 4, 1, in ) == 1 )
	{
		std::vector<void *> list;
		int rejected = 0;
		for ( int i = 0; i < convexes; i++ )
		{
			int count = 0;
			if ( fread( &count, 4, 1, in ) != 1 || count < 0 || count > 4096 ) { fprintf( stderr, "bad input\n" ); return 1; }
			std::vector<Vec> verts( count );
			if ( fread( verts.data(), sizeof( Vec ), count, in ) != (size_t)count ) { fprintf( stderr, "bad input\n" ); return 1; }
			std::vector<Vec *> ptrs;
			for ( Vec &v : verts ) ptrs.push_back( &v );
			void *convex = count >= 4 ? phys->ConvexFromVerts( ptrs.data(), count ) : nullptr;
			if ( convex ) list.push_back( convex ); else rejected++;
		}
		std::vector<char> data;
		if ( !list.empty() )
		{
			void *collide = phys->ConvertConvexToCollide( list.data(), (int)list.size() );
			if ( !collide ) { fprintf( stderr, "collision build failed\n" ); return 1; }
			data.resize( phys->CollideSize( collide ) );
			phys->CollideWrite( data.data(), collide, false );
			phys->DestroyCollide( collide );
		}
		int size = (int)data.size();
		fwrite( &size, 4, 1, out ); fwrite( &rejected, 4, 1, out ); fwrite( data.data(), 1, size, out );
	}
	fclose( out );
	return 0;
}
