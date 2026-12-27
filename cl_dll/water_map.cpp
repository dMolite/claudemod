//=============================================================================
//
// Purpose: Finds the water surfaces in a .bsp file, see water_map.h
//
//=============================================================================
#include <math.h>
#include <string.h>
#ifdef _WIN32
#define strncasecmp _strnicmp
#else
#include <strings.h>
#endif

#include "bsp_file.h"
#include "water_map.h"

#define SUBDIVIDE		64.0f		// same as the engine, the waves only fit with the same corners
#define MAX_CORNERS		256
#define MIN_LEVEL		0.7f		// steeper surfaces are waterfalls and sides

void CWaterMap::Clear( void )
{
	m_Vertices.clear();
	m_Faces.clear();
	m_Models.clear();
	m_Nodes.clear();
	m_Leafs.clear();
	m_LeafFaces.clear();
	m_Visibility.clear();
	m_iVisibleLeafs = 0;
}

// The names the engine treats as water
static bool IsWater( const std::vector<unsigned char> &textures, int iTexture )
{
	int iCount = 0, iOffset = 0;
	if ( textures.size() < 4 )
		return false;
	memcpy( &iCount, &textures[0], 4 );
	if ( iTexture < 0 || iTexture >= iCount || (size_t)iTexture >= ( textures.size() - 4 ) / 4 )
		return false;
	memcpy( &iOffset, &textures[4 + iTexture * 4], 4 );
	if ( iOffset < 0 || (size_t)iOffset + 16 > textures.size() )
		return false;

	const char *pszName = (const char *)&textures[iOffset];
	return pszName[0] == '!' || !strncasecmp( pszName, "water", 5 );
}

//-----------------------------------------------------------------------------
// Cuts large polygons on a grid like the engine (GL_SubdivideSurface)
//-----------------------------------------------------------------------------
void CWaterMap::AddPolygon( const std::vector<watervertex_t> &polygon )
{
	const size_t iCorners = polygon.size();
	if ( iCorners < 3 || iCorners > MAX_CORNERS )
		return;

	for ( int iAxis = 0; iAxis < 3; iAxis++ )
	{
		float flMin = 99999.0f, flMax = -99999.0f;
		for ( size_t i = 0; i < iCorners; i++ )
		{
			const float v = ( &polygon[i].x )[iAxis];
			if ( v < flMin ) flMin = v;
			if ( v > flMax ) flMax = v;
		}

		const float flCut = SUBDIVIDE * floorf( ( flMin + flMax ) * 0.5f / SUBDIVIDE + 0.5f );
		if ( flMax - flCut < 8.0f || flCut - flMin < 8.0f )
			continue;

		std::vector<watervertex_t> front, back;
		for ( size_t i = 0; i < iCorners; i++ )
		{
			const watervertex_t &a = polygon[i];
			const watervertex_t &b = polygon[( i + 1 ) % iCorners];
			const float da = ( &a.x )[iAxis] - flCut;
			const float db = ( &b.x )[iAxis] - flCut;
			if ( da >= 0.0f ) front.push_back( a );
			if ( da <= 0.0f ) back.push_back( a );
			if ( ( da > 0.0f && db < 0.0f ) || ( da < 0.0f && db > 0.0f ) )
			{
				const float t = da / ( da - db );
				const watervertex_t c = { a.x + t * ( b.x - a.x ), a.y + t * ( b.y - a.y ), a.z + t * ( b.z - a.z ) };
				front.push_back( c );
				back.push_back( c );
			}
		}
		AddPolygon( front );
		AddPolygon( back );
		return;
	}

	for ( size_t i = 2; i < iCorners; i++ )
	{
		m_Vertices.push_back( polygon[0] );
		m_Vertices.push_back( polygon[i - 1] );
		m_Vertices.push_back( polygon[i] );
	}
}

bool CWaterMap::Load( const unsigned char *pFile, int iLength )
{
	Clear();

	if ( !BspFile_IsValid( pFile, iLength ) )
		return false;

	std::vector<bspplane_t> planes;
	std::vector<unsigned char> textures;
	std::vector<watervertex_t> vertexes;
	std::vector<bspnode_t> nodes;
	std::vector<bsptexinfo_t> texinfo;
	std::vector<bspface_t> faces;
	std::vector<bspleaf_t> leafs;
	std::vector<unsigned short> marks;
	std::vector<bspedge_t> edges;
	std::vector<int> surfedges;
	std::vector<bspmodel_t> models;
	if ( !BspFile_ReadLump( pFile, iLength, LUMP_PLANES, planes ) || !BspFile_ReadLump( pFile, iLength, LUMP_TEXTURES, textures )
		|| !BspFile_ReadLump( pFile, iLength, LUMP_VERTEXES, vertexes ) || !BspFile_ReadLump( pFile, iLength, LUMP_VISIBILITY, m_Visibility )
		|| !BspFile_ReadLump( pFile, iLength, LUMP_NODES, nodes ) || !BspFile_ReadLump( pFile, iLength, LUMP_TEXINFO, texinfo )
		|| !BspFile_ReadLump( pFile, iLength, LUMP_FACES, faces ) || !BspFile_ReadLump( pFile, iLength, LUMP_LEAFS, leafs )
		|| !BspFile_ReadLump( pFile, iLength, LUMP_MARKSURFACES, marks ) || !BspFile_ReadLump( pFile, iLength, LUMP_EDGES, edges )
		|| !BspFile_ReadLump( pFile, iLength, LUMP_SURFEDGES, surfedges ) || !BspFile_ReadLump( pFile, iLength, LUMP_MODELS, models )
		|| models.empty() || leafs.empty() )
	{
		Clear();
		return false;
	}

	std::vector<int> faceIndex( faces.size(), -1 );		// face in the file to m_Faces
	std::vector<watervertex_t> polygon;

	for ( size_t m = 0; m < models.size(); m++ )
	{
		watermodel_t model = { (int)m_Faces.size(), 0 };
		for ( int n = 0; n < models[m].numfaces; n++ )
		{
			const int f = models[m].firstface + n;
			if ( f < 0 || (size_t)f >= faces.size() )
				break;

			const bspface_t &face = faces[f];
			if ( face.texinfo >= texinfo.size() || face.planenum >= planes.size() || !IsWater( textures, texinfo[face.texinfo].miptex ) )
				continue;

			const bspplane_t &plane = planes[face.planenum];
			if ( fabsf( plane.normal[2] ) < MIN_LEVEL )
				continue;

			// The engine does not draw the bottom of water that is an entity
			if ( m > 0 && plane.dist <= models[m].mins[2] + 1.0f )
				continue;

			polygon.clear();
			for ( int e = 0; e < face.numedges; e++ )
			{
				const size_t iSurfEdge = (size_t)( face.firstedge + e );
				if ( iSurfEdge >= surfedges.size() )
					break;
				const int iEdge = surfedges[iSurfEdge];
				const size_t iAbs = (size_t)( iEdge < 0 ? -iEdge : iEdge );
				if ( iAbs >= edges.size() )
					break;
				const unsigned short v = edges[iAbs].v[iEdge < 0 ? 1 : 0];
				if ( v >= vertexes.size() )
					break;
				polygon.push_back( vertexes[v] );
			}

			waterface_t water;
			const float flSide = face.side ? -1.0f : 1.0f;
			for ( int i = 0; i < 3; i++ )
				water.normal[i] = plane.normal[i] * flSide;
			water.dist = plane.dist * flSide;
			water.bUp = water.normal[2] > 0.0f;
			water.iFirst = (int)m_Vertices.size();
			AddPolygon( polygon );
			water.iCount = (int)m_Vertices.size() - water.iFirst;
			if ( !water.iCount )
				continue;

			faceIndex[f] = (int)m_Faces.size();
			m_Faces.push_back( water );
			model.iCount++;
		}
		m_Models.push_back( model );
	}

	// What is needed to find the visible faces
	for ( size_t i = 0; i < nodes.size(); i++ )
	{
		node_t node;
		memset( &node, 0, sizeof( node ) );
		if ( (size_t)nodes[i].planenum < planes.size() )
		{
			memcpy( node.normal, planes[nodes[i].planenum].normal, sizeof( node.normal ) );
			node.dist = planes[nodes[i].planenum].dist;
		}
		node.children[0] = nodes[i].children[0];
		node.children[1] = nodes[i].children[1];
		m_Nodes.push_back( node );
	}

	for ( size_t i = 0; i < leafs.size(); i++ )
	{
		leaf_t leaf = { leafs[i].visofs, (int)m_LeafFaces.size(), 0 };
		for ( int n = 0; n < leafs[i].nummarks; n++ )
		{
			const size_t iMark = (size_t)leafs[i].firstmark + n;
			if ( iMark < marks.size() && marks[iMark] < faceIndex.size() && faceIndex[marks[iMark]] >= 0 )
				m_LeafFaces.push_back( faceIndex[marks[iMark]] );
		}
		leaf.iCount = (int)m_LeafFaces.size() - leaf.iFirst;
		m_Leafs.push_back( leaf );
	}
	m_iVisibleLeafs = models[0].visleafs;
	return true;
}

void CWaterMap::FindVisible( const float *eye, std::vector<bool> &visible ) const
{
	visible.assign( m_Faces.size(), false );

	int iNode = m_Nodes.empty() ? -1 : 0;
	for ( size_t iSteps = 0; iNode >= 0 && (size_t)iNode < m_Nodes.size() && iSteps < m_Nodes.size(); iSteps++ )
	{
		const node_t &node = m_Nodes[iNode];
		const float d = node.normal[0] * eye[0] + node.normal[1] * eye[1] + node.normal[2] * eye[2] - node.dist;
		iNode = node.children[d > 0.0f ? 0 : 1];
	}

	const int iLeaf = -1 - iNode;
	const int iOffset = iLeaf > 0 && iLeaf < (int)m_Leafs.size() ? m_Leafs[iLeaf].iVisibility : -1;
	if ( iOffset < 0 || (size_t)iOffset >= m_Visibility.size() )
	{
		// Outside of the map or without data everything is drawn
		visible.assign( m_Faces.size(), true );
		return;
	}

	// One bit per leaf, starting with leaf 1. A zero is followed by the number of zeros.
	size_t iPos = (size_t)iOffset;
	for ( int iBit = 0; iBit < m_iVisibleLeafs && iPos < m_Visibility.size(); )
	{
		const unsigned char bits = m_Visibility[iPos++];
		if ( !bits )
		{
			if ( iPos >= m_Visibility.size() || !m_Visibility[iPos] )
				break;
			iBit += 8 * m_Visibility[iPos++];
			continue;
		}
		for ( int b = 0; b < 8; b++, iBit++ )
		{
			if ( !( bits & ( 1 << b ) ) || iBit + 1 >= (int)m_Leafs.size() )
				continue;
			const leaf_t &leaf = m_Leafs[iBit + 1];
			for ( int i = 0; i < leaf.iCount; i++ )
				visible[m_LeafFaces[leaf.iFirst + i]] = true;
		}
	}
}
