// Bodies as ragdolls of the Source engine: a choice in the launcher, not the original's behaviour. See gm_ragdoll.cpp.
#ifndef GM_RAGDOLL_H
#define GM_RAGDOLL_H

class CGmRagdoll
{
public:
	// "bones": where they are now. Null when the model is no body or too simple.
	static CGmRagdoll *Create( C_BaseAnimating *entity, CStudioHdr *hdr, const matrix3x4_t *bones, const Vector &velocity );
	~CGmRagdoll() { Release(); }
	bool Bone( int bone, matrix3x4_t &out ) const;
	Vector Middle() const;
	float Radius( const Vector &from ) const;				// that contains all parts
	void Report() const;									// how its joints stand, for gunman_dolls
	void Release();											// from the physics; then the model moves it again

private:
	CGmRagdoll() : m_count( 0 ), m_group( NULL ) {}
	enum { MOST = 32 };
	int m_count, m_bones;
	const struct GmDollModel *m_model;
	IPhysicsObject *m_parts[MOST];
	IPhysicsConstraint *m_joints[MOST];
	IPhysicsConstraintGroup *m_group;
	signed char m_part[MAXSTUDIOBONES];						// which part moves this bone
	matrix3x4_t m_offset[MAXSTUDIOBONES];					// and where the bone is on it
};

#endif
