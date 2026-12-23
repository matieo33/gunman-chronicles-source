// Compares bone poses: the original model, computed as GoldSrc does, against the converted model, computed by Valve's
// own bone_setup.cpp from the Source SDK. Built by build_pose_check.ps1, run by check_models.py.
//
//   pose_check <list file>     lines of: original.mdl <tab> converted.mdl
//
// Prints per model the largest distance in units between where the two put any vertex, for five kinds of sample:
//   whole    whole frames, one blend, controllers at zero (or as near as their range allows)
//   between  between two frames
//   blend    a mix of the two blends
//   control  controllers and mouth at several values, whole frames
//   all      everything at once
#include "tier0/platform.h"
#include "mathlib/mathlib.h"
#include "studio.h"
#include "bone_setup.h"
#include "datacache/imdlcache.h"
#include <math.h>
#include <stdio.h>
#include <vector>
#include <string>
#include <algorithm>

// --- what Source leaves to each program to define ------------------------------------------------------------------------
const studiohdr_t *studiohdr_t::FindModel( void **, char const * ) const { return NULL; }
virtualmodel_t *studiohdr_t::GetVirtualModel( void ) const { return NULL; }
byte *studiohdr_t::GetAnimBlock( int ) const { return NULL; }
int studiohdr_t::GetAutoplayList( unsigned short **out ) const
{
	static unsigned short list[64];
	*out = list;
	return CopyAutoplaySequences( list, 64 );
}
const studiohdr_t *virtualgroup_t::GetStudioHdr( void ) const { return NULL; }

static std::vector<byte> ReadFile( const char *path )
{
	std::vector<byte> d;
	FILE *f = fopen( path, "rb" );
	if ( !f ) { printf( "cannot read %s\n", path ); exit( 2 ); }
	fseek( f, 0, SEEK_END ); d.resize( ftell( f ) ); fseek( f, 0, SEEK_SET );
	fread( d.data(), 1, d.size(), f ); fclose( f );
	return d;
}

// --- GoldSrc, in double precision, after the published studio renderer ------------------------------------------------------
struct GBone { char name[32]; int parent, flags, ctl[6]; float value[6], scale[6]; };
struct GCtl { int bone, type; float start, end; int rest, index; };
struct GSeq { char label[32]; float fps; int flags, activity, actweight, numevents, eventindex, numframes, numpivots, pivotindex,
	motiontype, motionbone; float linear[3]; int movepos, moveang; float bb[6]; int numblends, animindex, blendtype[2];
	float blendstart[2], blendend[2]; int blendparent, seqgroup, entry, exit, nodeflags, next; };
struct Quat { double v[4]; };
struct Mat { double m[3][4]; };

struct Gold
{
	std::vector<byte> d; int nb; GBone *bones; int nc; GCtl *ctl; int ns; GSeq *seq;
	explicit Gold( const char *path ) : d( ReadFile( path ) )
	{
		int *h = (int *)d.data();
		nb = h[35]; bones = (GBone *)&d[h[36]]; nc = h[37]; ctl = (GCtl *)&d[h[38]]; ns = h[41]; seq = (GSeq *)&d[h[42]];
	}
	static void Value( const byte *p, int frame, double &a, double &b )
	{
		int k = frame;
		while ( p[1] <= k ) { k -= p[1]; p += 2 + 2 * p[0]; }
		const short *s = (const short *)p;
		int valid = p[0], total = p[1];
		if ( valid > k )
		{
			a = s[k + 1];
			b = valid > k + 1 ? s[k + 2] : total > k + 1 ? a : s[valid + 2];
		}
		else
		{
			a = s[valid];
			b = total > k + 1 ? a : s[valid + 2];
		}
	}
	static Quat FromAngles( const double *a )
	{
		double sr = sin( a[0] / 2 ), cr = cos( a[0] / 2 ), sp = sin( a[1] / 2 ), cp = cos( a[1] / 2 ), sy = sin( a[2] / 2 ), cy = cos( a[2] / 2 );
		Quat q = { { sr * cp * cy - cr * sp * sy, cr * sp * cy + sr * cp * sy, cr * cp * sy - sr * sp * cy, cr * cp * cy + sr * sp * sy } };
		return q;
	}
	static Quat Slerp( Quat p, Quat q, double t )
	{
		double a = 0, b = 0, c = 0;
		for ( int i = 0; i < 4; i++ ) { a += ( p.v[i] - q.v[i] ) * ( p.v[i] - q.v[i] ); b += ( p.v[i] + q.v[i] ) * ( p.v[i] + q.v[i] ); }
		if ( a > b ) for ( int i = 0; i < 4; i++ ) q.v[i] = -q.v[i];
		for ( int i = 0; i < 4; i++ ) c += p.v[i] * q.v[i];
		double sp = 1 - t, sq = t;
		if ( 1 - c > 1e-12 ) { double o = acos( c ); sp = sin( ( 1 - t ) * o ) / sin( o ); sq = sin( t * o ) / sin( o ); }
		Quat r;
		for ( int i = 0; i < 4; i++ ) r.v[i] = sp * p.v[i] + sq * q.v[i];
		return r;
	}
	// adj: the value of each controller, in degrees or units
	void Rotations( const GSeq &s, int blend, double f, const double *adj, Quat *q, double ( *pos )[3] ) const
	{
		int frame = (int)f; double t = f - frame;
		const int *h = (const int *)d.data();
		int base = *(const int *)&d[h[44] + 100];
		const unsigned short *a = (const unsigned short *)&d[base + s.animindex] + 6 * nb * blend;
		for ( int i = 0; i < nb; i++, a += 6 )
		{
			double x[6], y[6];
			for ( int j = 0; j < 6; j++ )
			{
				x[j] = y[j] = 0;
				if ( a[j] ) Value( (const byte *)a + a[j], frame, x[j], y[j] );
				double add = bones[i].ctl[j] < 0 ? 0 : adj[bones[i].ctl[j]] * ( j > 2 ? M_PI / 180 : 1 );
				x[j] = bones[i].value[j] + x[j] * bones[i].scale[j] + add;
				y[j] = bones[i].value[j] + y[j] * bones[i].scale[j] + add;
			}
			q[i] = t > 0 ? Slerp( FromAngles( x + 3 ), FromAngles( y + 3 ), t ) : FromAngles( x + 3 );
			for ( int j = 0; j < 3; j++ ) pos[i][j] = x[j] * ( 1 - t ) + ( t > 0 ? y[j] * t : 0 );
		}
		for ( int j = 0; j < 3; j++ ) if ( s.motiontype & ( 1 << j ) ) pos[s.motionbone][j] = 0;
	}
	void Pose( int iseq, double f, const double *blending, const double *adj, Mat *out ) const
	{
		const GSeq &s = seq[iseq];
		static Quat q[128], q2[128]; static double p[128][3], p2[128][3];
		Rotations( s, 0, f, adj, q, p );
		if ( s.numblends > 1 )
		{
			Rotations( s, 1, f, adj, q2, p2 );
			for ( int i = 0; i < nb; i++ )
			{
				q[i] = Slerp( q[i], q2[i], blending[0] );
				for ( int j = 0; j < 3; j++ ) p[i][j] = p[i][j] * ( 1 - blending[0] ) + p2[i][j] * blending[0];
			}
		}
		for ( int i = 0; i < nb; i++ )
		{
			double x = q[i].v[0], y = q[i].v[1], z = q[i].v[2], w = q[i].v[3];
			Mat l = { { { 1 - 2 * y * y - 2 * z * z, 2 * x * y - 2 * w * z, 2 * x * z + 2 * w * y, p[i][0] },
				{ 2 * x * y + 2 * w * z, 1 - 2 * x * x - 2 * z * z, 2 * y * z - 2 * w * x, p[i][1] },
				{ 2 * x * z - 2 * w * y, 2 * y * z + 2 * w * x, 1 - 2 * x * x - 2 * y * y, p[i][2] } } };
			if ( bones[i].parent < 0 ) { out[i] = l; continue; }
			const Mat &a = out[bones[i].parent];
			for ( int r = 0; r < 3; r++ ) for ( int c = 0; c < 4; c++ )
				out[i].m[r][c] = a.m[r][0] * l.m[0][c] + a.m[r][1] * l.m[1][c] + a.m[r][2] * l.m[2][c] + ( c == 3 ? a.m[r][3] : 0 );
		}
	}
};

// --- comparison ------------------------------------------------------------------------------------------------------------
struct Point { int bone; Vector at; };

int main( int argc, char **argv )
{
	MathLib_Init( 2.2f, 2.2f, 0, 2.0f, false, false, false, false );
	FILE *list = fopen( argc > 1 ? argv[1] : "", "r" );
	if ( !list ) return 2;
	char line[2048];
	while ( fgets( line, sizeof( line ), list ) )
	{
		char *tab = strchr( line, '\t' ), *nl = strchr( line, '\n' );
		if ( !tab ) continue;
		*tab = 0; if ( nl ) *nl = 0;
		Gold gold( line );
		std::vector<byte> mdl = ReadFile( tab + 1 );
		std::string vvdpath( tab + 1 ); vvdpath.replace( vvdpath.size() - 3, 3, "vvd" );
		std::vector<byte> vvd = ReadFile( vvdpath.c_str() );
		studiohdr_t *raw = (studiohdr_t *)mdl.data();
		CStudioHdr hdr( raw );

		// vertices in the space of their bone, through the converted file's own matrices
		std::vector<Point> points;
		const vertexFileHeader_t *vh = (const vertexFileHeader_t *)vvd.data();
		for ( int i = 0; i < vh->numLODVertexes[0]; i++ )
		{
			const mstudiovertex_t &v = vh->GetVertexData()[i];
			Point p; p.bone = v.m_BoneWeights.bone[0];
			VectorTransform( v.m_vecPosition, raw->pBone( p.bone )->poseToBone, p.at );
			points.push_back( p );
		}
		for ( int i = 0; i < gold.nb; i++ ) { Point p; p.bone = i; p.at.Init(); points.push_back( p ); }

		double worst[5] = { 0 }; std::string where[5]; int samples = 0;
		static Vector pos[MAXSTUDIOBONES]; static Quaternion q[MAXSTUDIOBONES]; static matrix3x4_t src[MAXSTUDIOBONES];
		static Mat ref[MAXSTUDIOBONES];
		for ( int s = 0; s < gold.ns; s++ )
		{
			const GSeq &seq = gold.seq[s];
			int stride = MAX( 1, ( seq.numframes - 1 ) / 24 );      // up to about 25 frames of each sequence
			for ( int kind = 0; kind < 5; kind++ )
			{
				if ( kind == 2 && seq.numblends < 2 ) continue;
				if ( ( kind == 1 || kind == 4 ) && seq.numframes < 2 ) continue;
				if ( kind == 3 && !gold.nc ) continue;
				for ( int frame = 0; frame < seq.numframes; frame += stride )
				for ( int step = 0; step < ( kind == 0 ? ( seq.numblends > 1 ? 2 : 1 ) : 4 ); step++ )
				{
					double f = frame, blend[2] = { 0, 0 }, adj[8] = { 0 }, value[5] = { 0 };
					if ( kind == 0 ) blend[0] = step;
					if ( kind == 1 || kind == 4 ) f += 0.2 + 0.2 * step;
					if ( f > seq.numframes - 1 ) continue;
					if ( kind == 2 || kind == 4 ) blend[0] = 0.2 + 0.2 * step;
					for ( int c = 0; c < gold.nc; c++ )
					{
						const GCtl &g = gold.ctl[c];
						bool loop = ( g.type & 0x8000 ) != 0;
						double end = loop ? g.start + 360 : g.end;
						double t = clamp( -g.start / ( end - g.start ), 0.0, 1.0 );     // the value nearest to zero
						if ( kind >= 3 ) t = fmod( 0.13 + 0.29 * step + 0.17 * g.index, 1.0 );
						adj[c] = g.start + ( end - g.start ) * t;
						value[g.index] = adj[c];
					}
					gold.Pose( s, f, blend, adj, ref );

					float params[MAXSTUDIOPOSEPARAM] = { 0 };
					for ( int p = 0; p < raw->numlocalposeparameters; p++ )
					{
						const char *n = raw->pLocalPoseParameter( p )->pszName();
						double v = !strcmp( n, "blend0" ) ? blend[0] : !strcmp( n, "blend1" ) ? blend[1] : !strcmp( n, "mouth" ) ? value[4] : value[n[10] - '0'];
						Studio_SetPoseParameter( &hdr, p, v, params[p] );
					}
					float cycle = seq.numframes > 1 ? f / ( seq.numframes - 1 ) : 0;
					// Cycle 1 of a looping sequence is cycle 0; the last frame itself is then never shown exactly.
					if ( cycle >= 1 && ( seq.flags & 1 ) ) continue;
					IBoneSetup setup( &hdr, BONE_USED_BY_ANYTHING, params );
					setup.InitPose( pos, q );
					setup.AccumulatePose( pos, q, s, cycle, 1.0, 0, NULL );
					setup.CalcAutoplaySequences( pos, q, 0, NULL );
					Studio_BuildMatrices( &hdr, vec3_angle, vec3_origin, pos, q, -1, 1.0f, src, BONE_USED_BY_ANYTHING );
					samples++;
					for ( size_t i = 0; i < points.size(); i++ )
					{
						const Point &p = points[i]; Vector a; double e = 0;
						VectorTransform( p.at, src[p.bone], a );
						for ( int r = 0; r < 3; r++ )
						{
							const double *m = ref[p.bone].m[r];
							double g = m[0] * p.at.x + m[1] * p.at.y + m[2] * p.at.z + m[3];
							e += ( g - a[r] ) * ( g - a[r] );
						}
						e = sqrt( e );
						if ( !( e <= worst[kind] ) )
						{
							worst[kind] = e;
							char t[128]; sprintf( t, "%s frame %.2f %s", seq.label, f, raw->pBone( p.bone )->pszName() );
							where[kind] = t;
						}
					}
				}
			}
		}
		printf( "%s\t%d", tab + 1, samples );
		for ( int k = 0; k < 5; k++ ) printf( "\t%.6f\t%s", worst[k], where[k].c_str() );
		printf( "\n" );
	}
	return 0;
}
