// Where the bones, attachments and hit boxes of a model are: the server's bone setup of hw.dll (1006DA50).
// The numbers below are offsets in the model file (studio.h, version 10).
#include "gm_internal.h"

typedef float Matrix[3][4];
static const double DEG = 3.14159265358979323846 / 180;

static int Int( const char *p, int offset ) { return *(const int *)( p + offset ); }
static float Float( const char *p, int offset ) { return *(const float *)( p + offset ); }

// 10046EF0
static void AngleMatrix( const float *angles, Matrix m )
{
	const double sp = sin( angles[0] * DEG ), cp = cos( angles[0] * DEG ), sy = sin( angles[1] * DEG ), cy = cos( angles[1] * DEG ),
		sr = sin( angles[2] * DEG ), cr = cos( angles[2] * DEG );
	m[0][0] = (float)( cp * cy );
	m[1][0] = (float)( cp * sy );
	m[2][0] = (float)-sp;
	m[0][1] = (float)( sr * sp * cy - cr * sy );
	m[1][1] = (float)( sr * sp * sy + cr * cy );
	m[2][1] = (float)( sr * cp );
	m[0][2] = (float)( cr * sp * cy + sr * sy );
	m[1][2] = (float)( cr * sp * sy - sr * cy );
	m[2][2] = (float)( cr * cp );
}

// 1006CE00, radians
static void AngleQuaternion( const float *a, float *q )
{
	const double sr = sin( a[0] * 0.5 ), cr = cos( a[0] * 0.5 ), sp = sin( a[1] * 0.5 ), cp = cos( a[1] * 0.5 ),
		sy = sin( a[2] * 0.5 ), cy = cos( a[2] * 0.5 );
	q[0] = (float)( sr * cp * cy - cr * sp * sy );
	q[1] = (float)( cr * sp * cy + sr * cp * sy );
	q[2] = (float)( cr * cp * sy - sr * sp * cy );
	q[3] = (float)( cr * cp * cy + sr * sp * sy );
}

// 1006CF40
static void Slerp( const float *p, float *q, double t, float *out )
{
	double a = 0, b = 0, cosom = 0;
	for ( int i = 0; i < 4; i++ )
	{
		a += ( p[i] - q[i] ) * ( p[i] - q[i] );
		b += ( p[i] + q[i] ) * ( p[i] + q[i] );
	}
	for ( int i = 0; i < 4; i++ )
	{
		if ( a > b )
			q[i] = -q[i];
		cosom += p[i] * q[i];
	}
	double sp = 1 - t, sq = t;
	if ( 1 + cosom > 0.000001 )
	{
		if ( 1 - cosom > 0.000001 )
		{
			const double omega = acos( cosom ), sinom = sin( omega );
			sp = sin( ( 1 - t ) * omega ) / sinom;
			sq = sin( t * omega ) / sinom;
		}
		for ( int i = 0; i < 4; i++ )
			out[i] = (float)( sp * p[i] + sq * q[i] );
		return;
	}
	const float side[4] = { -q[1], q[0], -q[3], q[2] };
	sp = sin( ( 1 - t ) * 0.5 * 3.14159265358979323846 );
	sq = sin( t * 0.5 * 3.14159265358979323846 );
	for ( int i = 0; i < 3; i++ )
		out[i] = (float)( sp * p[i] + sq * side[i] );
	out[3] = side[3];
}

// One track of an animation at a frame and the next: runs of (values stored, frames covered) with the values behind
static void Values( const char *track, int frame, bool position, short &now, short &next )
{
	int valid = (unsigned char)track[0], total = (unsigned char)track[1], k = total < valid ? 0 : frame;
	while ( total <= k )
	{
		k -= total;
		track += ( valid + 1 ) * 2;
		valid = (unsigned char)track[0];
		total = (unsigned char)track[1];
		if ( total < valid )
			k = 0;
		if ( !total )
			break;							// a damaged file; the original hangs
	}
	const short *value = (const short *)track + 1;
	if ( valid > k )
	{
		now = value[k];
		next = valid > k + 1 ? value[k + 1] : total > k + 1 || position ? now : value[valid + 1];	// 1006D7CA
	}
	else
	{
		now = value[valid - 1];
		next = total > k + 1 ? now : value[valid + 1];
	}
}

// 1006D500 and 1006D700
static void BonePose( const char *bone, const char *anim, int frame, float s, const float *adjust, float *pos, float *q )
{
	const unsigned short *offset = (const unsigned short *)anim;
	float a[3], b[3];
	for ( int i = 0; i < 6; i++ )
	{
		const float base = Float( bone, 64 + i * 4 ), scale = Float( bone, 88 + i * 4 );
		short now = 0, next = 0;
		if ( offset[i] )
			Values( anim + offset[i], frame, i < 3, now, next );
		const int controller = Int( bone, 40 + i * 4 );
		const float extra = controller == -1 ? 0 : adjust[controller];
		if ( i < 3 )
			pos[i] = (float)( base + ( now * ( 1.0 - s ) + next * (double)s ) * scale + extra );
		else
		{
			a[i - 3] = base + now * scale + extra;
			b[i - 3] = base + next * scale + extra;
		}
	}
	AngleQuaternion( a, q );
	if ( a[0] != b[0] || a[1] != b[1] || a[2] != b[2] )
	{
		float q1[4], q2[4];
		Copy( q, q1 );
		q1[3] = q[3];
		AngleQuaternion( b, q2 );
		Slerp( q1, q2, s, q );
	}
}

// 1006D270, for controllers that stand still
static void Controllers( const char *model, const unsigned char *controller, float *adjust )
{
	const char *c = model + Int( model, 152 );
	for ( int i = 0; i < Int( model, 148 ) && i < 8; i++, c += 24 )
	{
		const int type = Int( c, 4 ), index = Int( c, 20 );
		const float start = Float( c, 8 ), end = Float( c, 12 );
		double value;
		if ( index > 3 )
			value = start;						// the mouth, closed
		else if ( type & 0x8000 )
			value = controller[index] * ( 360.0 / 256.0 ) + start;
		else
		{
			const double part = controller[index] / 255.0;
			value = ( 1 - part ) * start + part * end;
		}
		adjust[i] = (float)( type & 0x38 ? value * DEG : value );
	}
}

struct Pose
{
	int sequence;
	float frame, origin[3], angles[3];
	unsigned char controller[4], blend;
	Pose( const entvars_t &v ) : sequence( v.sequence ), frame( v.frame ), blend( v.blending[0] )
	{
		Copy( v.origin, origin );
		Copy( v.angles, angles );
		memcpy( controller, v.controller, sizeof( controller ) );
	}
};

static const char *Sequence( const char *model, int number )
{
	const int count = Int( model, 164 );
	return count < 1 ? NULL : model + Int( model, 168 ) + ( number >= 0 && number < count ? number : 0 ) * 176;
}

// 1006DA50. Fills out[bone] and those it hangs from, or all with bone -1.
enum { MAX_BONES = 128 };
static bool Bones( const char *model, const Pose &pose, int bone, Matrix *out )
{
	const int bones = Int( model, 140 );
	const char *seq = Sequence( model, pose.sequence ), *boneData = model + Int( model, 144 );
	if ( bones < 1 || bones > MAX_BONES || !seq )
		return false;
	if ( Int( seq, 156 ) != 0 )					// in a file of its own; no model of the game has that
		return false;
	const char *anim = model + Int( model + Int( model, 176 ), 100 ) + Int( seq, 124 );

	const int frames = Int( seq, 56 );
	const float f = frames > 1 ? (float)( ( frames - 1 ) * (double)pose.frame / 256.0 ) : 0;
	const int frame = (int)f;
	const float s = f - frame;
	float adjust[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	Controllers( model, pose.controller, adjust );

	int chain[MAX_BONES], count = 0;
	if ( bone == -1 )
	{
		while ( count < bones )
		{
			chain[count] = bones - 1 - count;	// a bone comes after the one it hangs from
			count++;
		}
	}
	else
	{
		for ( int i = bone; i >= 0 && i < bones && count < MAX_BONES; i = Int( boneData + i * 112, 32 ) )
			chain[count++] = i;
	}

	Matrix place;
	AngleMatrix( pose.angles, place );
	for ( int i = 0; i < 3; i++ )
		place[i][3] = pose.origin[i];
	while ( count-- > 0 )
	{
		const int i = chain[count];
		float pos[3], q[4];
		BonePose( boneData + i * 112, anim + i * 12, frame, s, adjust, pos, q );
		if ( Int( seq, 120 ) > 1 )				// two poses mixed, for aiming up and down
		{
			float pos2[3], q1[4] = { q[0], q[1], q[2], q[3] }, q2[4];
			BonePose( boneData + i * 112, anim + ( bones + i ) * 12, frame, s, adjust, pos2, q2 );
			const double part = pose.blend / 255.0;
			Slerp( q1, q2, part, q );
			for ( int k = 0; k < 3; k++ )
				pos[k] = (float)( pos[k] * ( 1 - part ) + pos2[k] * part );
		}
		const float x = q[0], y = q[1], z = q[2], w = q[3];		// 1006D160
		const Matrix m = {
			{ 1 - 2 * y * y - 2 * z * z, 2 * x * y - 2 * w * z, 2 * x * z + 2 * w * y, pos[0] },
			{ 2 * x * y + 2 * w * z, 1 - 2 * x * x - 2 * z * z, 2 * y * z - 2 * w * x, pos[1] },
			{ 2 * x * z - 2 * w * y, 2 * y * z + 2 * w * x, 1 - 2 * x * x - 2 * y * y, pos[2] } };
		const int above = Int( boneData + i * 112, 32 );
		const Matrix &parent = above >= 0 && above < i ? out[above] : place;
		for ( int r = 0; r < 3; r++ )
			for ( int c = 0; c < 4; c++ )
				out[i][r][c] = parent[r][0] * m[0][c] + parent[r][1] * m[1][c] + parent[r][2] * m[2][c] + ( c == 3 ? parent[r][3] : 0 );
	}
	return true;
}

static bool BoneMatrix( const char *model, const Pose &pose, int bone, Matrix out )
{
	static Matrix all[MAX_BONES];
	if ( bone < 0 || bone >= Int( model, 140 ) )
		bone = 0;
	if ( !Bones( model, pose, bone, all ) )
		return false;
	memcpy( out, all[bone], sizeof( Matrix ) );
	return true;
}

// 1006E690. The original leaves the angles alone, here and below.
void BonePosition( const char *model, const edict_t *ent, int bone, float *origin )
{
	Matrix m;
	const bool found = model && BoneMatrix( model, Pose( ent->v ), bone, m );
	for ( int i = 0; i < 3; i++ )
		origin[i] = found ? m[i][3] : ent->v.origin[i];
}

// 1006E720. Here up and down are the other way round, as when the model is drawn.
void AttachmentPosition( const char *model, const edict_t *ent, int attachment, float *origin )
{
	Matrix m;
	Pose pose( ent->v );
	pose.angles[0] = -pose.angles[0];
	Copy( ent->v.origin, origin );
	if ( !model || attachment < 0 || attachment >= Int( model, 212 ) )	// the original reads whatever lies behind the last one
		return;
	const char *a = model + Int( model, 216 ) + attachment * 88;
	if ( !BoneMatrix( model, pose, Int( a, 36 ), m ) )
		return;
	for ( int i = 0; i < 3; i++ )
		origin[i] = Dot( (const float *)( a + 40 ), m[i] ) + m[i][3];
}

//-----------------------------------------------------------------------------
// Hit boxes
//-----------------------------------------------------------------------------

// R_StudioPlayerBlend (1006E370): how far the player's model aims up or down; what the animation covers goes out of the pitch
static unsigned char PlayerBlend( const char *seq, float &pitch )
{
	const float start = Float( seq, 136 ), end = Float( seq, 144 );
	const int turn = (int)( pitch * 3.0 );
	if ( turn < start )
	{
		pitch = (float)( pitch - start / 3.0 );
		return 0;
	}
	if ( turn > end )
	{
		pitch = (float)( pitch - end / 3.0 );
		return 255;
	}
	pitch = 0;
	const float range = end - start;
	return range < 0.1 ? 127 : (unsigned char)(int)( ( turn - start ) * 255.0 / range );
}

// SV_HullForStudioModel (1006E450) and R_StudioHull (1006DED0). A trace without width meets the boxes on the bones, one
// with width the entity's box: then this is false. trace_flags is what the DLL sets for the plain box. The retail game
// has no model with the flag 0x200, which makes wide traces meet the bones' boxes too.
bool HitBoxes( const char *model, const edict_t *ent, const float *mins, const float *maxs, GmHitBoxes &out )
{
	static GmBoxHull box;						// for its nodes
	static Matrix bones[MAX_BONES];
	float size[3];
	double scale = 0.5;
	Sub( maxs, mins, size );
	const bool player = ( ent->v.flags & FL_CLIENT ) != 0;
	bool bybone = IsZero( size ) && !( g_globals.trace_flags & 1 );		// FTRACE_SIMPLEBOX
	if ( bybone && player )
	{
		const float wider = CvarFloat( "sv_clienttrace" );
		if ( wider == 0 )
			bybone = false;
		else
		{
			size[0] = size[1] = size[2] = 1;
			scale = (float)( wider * 0.5 );
		}
	}
	if ( !model || ( !bybone && !( Int( model, 136 ) & 0x200 ) ) )
		return false;
	for ( int i = 0; i < 3; i++ )
		size[i] = (float)( size[i] * scale );

	Pose pose( ent->v );
	const char *seq = Sequence( model, pose.sequence );
	if ( player && seq )
	{
		pose.blend = PlayerBlend( seq, pose.angles[0] );
		memset( pose.controller, 127, sizeof( pose.controller ) );
	}
	pose.angles[0] = -pose.angles[0];
	const int count = Int( model, 156 ), boneCount = Int( model, 140 );
	if ( count > GmHitBoxes::MAX || ( count > 0 && !Bones( model, pose, -1, bones ) ) )
		return false;

	if ( !box.hull.nodes )
		box.Set( g_origin, g_origin );
	out.count = count;
	out.hull = box.hull;
	const char *b = model + Int( model, 160 );
	for ( int i = 0; i < count; i++, b += 32 )
	{
		const int bone = Int( b, 0 );
		const Matrix &m = bones[bone >= 0 && bone < boneCount ? bone : 0];
		out.groups[i] = Int( b, 4 );
		for ( int k = 0; k < 6; k++ )			// 1006DE50: the box's greatest and least x, y and z
		{
			GmPlane &plane = out.planes[i][k];
			const int axis = k >> 1;
			float *n = plane.normal;
			for ( int j = 0; j < 3; j++ )
				n[j] = m[j][axis];
			plane.type = 5;
			plane.signbits = 0;
			plane.dist = (float)( (double)n[2] * m[2][3] + (double)n[1] * m[1][3] + (double)n[0] * m[0][3] + Float( b, ( k & 1 ? 8 : 20 ) + axis * 4 ) );
			const double wider = fabs( (double)n[2] * size[2] ) + fabs( (double)n[1] * size[1] ) + fabs( (double)n[0] * size[0] );
			plane.dist = (float)( k & 1 ? plane.dist - wider : plane.dist + wider );
		}
	}
	return true;
}
