//=============================================================================
//
// Purpose: Finds the water surfaces in a .bsp file
//
// The file is read again because the structures of the hardware engine differ
// from common/com_model.h. No engine and no OpenGL in here.
//
//=============================================================================
#ifndef WATER_MAP_H
#define WATER_MAP_H

#include <vector>

struct watervertex_t { float x, y, z; };

struct waterface_t
{
	int		iFirst, iCount;		// triangles in m_Vertices
	bool	bUp;				// side it is seen from
	float	normal[3], dist;	// plane, normal points to that side
};

struct watermodel_t { int iFirst, iCount; };	// faces, 0 is the world, 1 is "*1" ...

class CWaterMap
{
public:
	void Clear( void );

	// False if this is not a map we can read
	bool Load( const unsigned char *pFile, int iLength );

	// Marks the faces of the world that may be visible from here
	void FindVisible( const float *eye, std::vector<bool> &visible ) const;

	std::vector<watervertex_t>	m_Vertices;
	std::vector<waterface_t>	m_Faces;
	std::vector<watermodel_t>	m_Models;

private:
	struct node_t { float normal[3], dist; int children[2]; };
	struct leaf_t { int iVisibility, iFirst, iCount; };		// water faces in m_LeafFaces

	void AddPolygon( const std::vector<watervertex_t> &polygon );

	std::vector<node_t>			m_Nodes;
	std::vector<leaf_t>			m_Leafs;
	std::vector<int>			m_LeafFaces;
	std::vector<unsigned char>	m_Visibility;
	int							m_iVisibleLeafs;
};

#endif // WATER_MAP_H
