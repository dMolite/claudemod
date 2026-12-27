//=============================================================================
//
// Purpose: Finds the places in a .bsp file that are open to the sky
//
// PM_TraceLine would need one call per roof and starts at a point that must be
// known to be outside. Here one line through the whole map gives every place
// below the sky at once. No engine and no OpenGL in here.
//
//=============================================================================
#ifndef SKY_MAP_H
#define SKY_MAP_H

#include <vector>

enum { SKYEND_NOTHING = 0, SKYEND_GROUND, SKYEND_WATER };	// what stops the rain

struct skysection_t
{
	float	flBottom, flTop;	// heights the rain falls through
	int		iEnd;				// SKYEND_...
	float	normal[3];			// of the ground
};

// Path of the rain: x = pos[0] + slope[0] * z, y = pos[1] + slope[1] * z
struct skyline_t { float pos[2], slope[2]; };

struct skymodel_t { float mins[3], maxs[3]; int iHeadNode; };

class CSkyMap
{
public:
	void Clear( void );

	// False if this is not a map we can read
	bool Load( const unsigned char *pFile, int iLength );

	// Open sections along this line from top to bottom, returns how many
	int FindSections( const skyline_t &line, skysection_t *pSections, int iMax ) const;

	// Highest point of a brush entity on this line. pAxes is NULL or its rotation, three vectors.
	bool HitModel( int iModel, const float *origin, const float ( *pAxes )[3], const skyline_t &line, skysection_t &hit ) const;

	std::vector<skymodel_t>	m_Models;		// 0 is the world, 1 is "*1" ...

private:
	struct plane_t { float normal[3], dist; };
	struct node_t { int iPlane, children[2]; };
	struct ray_t { float start[3], dir[3]; };
	struct walk_t;

	bool Walk( walk_t &walk, int iNode, float t0, float t1, int iPlane ) const;

	std::vector<plane_t>	m_Planes;
	std::vector<node_t>		m_Nodes;
	std::vector<int>		m_Leafs;		// contents
};

#endif // SKY_MAP_H
