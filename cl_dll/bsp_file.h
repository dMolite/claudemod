//=============================================================================
//
// Purpose: What we need of the file format of maps (.bsp, version 30)
//
//=============================================================================
#ifndef BSP_FILE_H
#define BSP_FILE_H

#include <string.h>
#include <vector>

#define BSP_VERSION		30

enum { LUMP_ENTITIES = 0, LUMP_PLANES, LUMP_TEXTURES, LUMP_VERTEXES, LUMP_VISIBILITY, LUMP_NODES, LUMP_TEXINFO, LUMP_FACES,
	LUMP_LEAFS = 10, LUMP_MARKSURFACES, LUMP_EDGES, LUMP_SURFEDGES, LUMP_MODELS, NUM_LUMPS };

struct bspplane_t { float normal[3], dist; int type; };
struct bspnode_t { int planenum; short children[2], mins[3], maxs[3]; unsigned short firstface, numfaces; };
struct bsptexinfo_t { float vecs[2][4]; int miptex, flags; };
struct bspface_t { unsigned short planenum, side; int firstedge; unsigned short numedges, texinfo; unsigned char styles[4]; int lightofs; };
struct bspleaf_t { int contents, visofs; short mins[3], maxs[3]; unsigned short firstmark, nummarks; unsigned char ambient[4]; };
struct bspedge_t { unsigned short v[2]; };
struct bspmodel_t { float mins[3], maxs[3], origin[3]; int headnode[4], visleafs, firstface, numfaces; };

inline bool BspFile_IsValid( const unsigned char *pFile, int iLength )
{
	int iVersion = 0;
	if ( !pFile || iLength < 4 + 8 * NUM_LUMPS )
		return false;
	memcpy( &iVersion, pFile, 4 );
	return iVersion == BSP_VERSION;
}

template <class T> bool BspFile_ReadLump( const unsigned char *pFile, int iLength, int iLump, std::vector<T> &out )
{
	int head[2];
	memcpy( head, pFile + 4 + iLump * 8, sizeof( head ) );
	if ( head[0] < 0 || head[1] < 0 || head[0] > iLength || head[1] > iLength - head[0] )
		return false;

	out.resize( head[1] / sizeof( T ) );
	if ( !out.empty() )
		memcpy( &out[0], pFile + head[0], out.size() * sizeof( T ) );
	return true;
}

#endif // BSP_FILE_H
