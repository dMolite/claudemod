//=============================================================================
//
// Purpose: Finds the places in a .bsp file that are open to the sky, see sky_map.h
//
//=============================================================================
#include <math.h>

#include "bsp_file.h"
#include "sky_map.h"

// Same as in const.h
#define CONTENTS_EMPTY	-1
#define CONTENTS_SOLID	-2
#define CONTENTS_SKY	-6
#define CONTENTS_TRANSLUCENT	-15

#define MAP_HEIGHT		8192.0f		// the line starts and ends here
#define MIN_SECTION		4.0f		// lower gaps are not worth a drop

struct CSkyMap::walk_t
{
	ray_t			ray;

	// Looking for sections below the sky
	skysection_t	*pSections;		// NULL when looking for the top of a model
	int				iMax, iCount;
	bool			bSky, bOpen;

	// What was hit
	float			t;
	int				iPlane, iContents;
};

void CSkyMap::Clear( void )
{
	m_Models.clear();
	m_Planes.clear();
	m_Nodes.clear();
	m_Leafs.clear();
}

bool CSkyMap::Load( const unsigned char *pFile, int iLength )
{
	Clear();
	if ( !BspFile_IsValid( pFile, iLength ) )
		return false;

	std::vector<bspplane_t> planes;
	std::vector<bspnode_t> nodes;
	std::vector<bspleaf_t> leafs;
	std::vector<bspmodel_t> models;
	if ( !BspFile_ReadLump( pFile, iLength, LUMP_PLANES, planes ) || !BspFile_ReadLump( pFile, iLength, LUMP_NODES, nodes )
		|| !BspFile_ReadLump( pFile, iLength, LUMP_LEAFS, leafs ) || !BspFile_ReadLump( pFile, iLength, LUMP_MODELS, models )
		|| nodes.empty() || leafs.empty() || models.empty() )
		return false;

	for ( size_t i = 0; i < planes.size(); i++ )
	{
		plane_t plane;
		memcpy( plane.normal, planes[i].normal, sizeof( plane.normal ) );
		plane.dist = planes[i].dist;
		m_Planes.push_back( plane );
	}

	for ( size_t i = 0; i < nodes.size(); i++ )
	{
		// Children always come later in the file, so nothing can run in circles
		node_t node = { nodes[i].planenum, { nodes[i].children[0], nodes[i].children[1] } };
		for ( int c = 0; c < 2; c++ )
		{
			const int iChild = node.children[c];
			if ( iChild >= 0 ? ( iChild <= (int)i || iChild >= (int)nodes.size() ) : -1 - iChild >= (int)leafs.size() )
			{
				Clear();
				return false;
			}
		}
		if ( node.iPlane < 0 || node.iPlane >= (int)planes.size() )
		{
			Clear();
			return false;
		}
		m_Nodes.push_back( node );
	}

	for ( size_t i = 0; i < leafs.size(); i++ )
		m_Leafs.push_back( leafs[i].contents );

	for ( size_t i = 0; i < models.size(); i++ )
	{
		skymodel_t model;
		memcpy( model.mins, models[i].mins, sizeof( model.mins ) );
		memcpy( model.maxs, models[i].maxs, sizeof( model.maxs ) );
		model.iHeadNode = models[i].headnode[0];
		if ( model.iHeadNode >= (int)nodes.size() || -1 - model.iHeadNode >= (int)leafs.size() )
			model.iHeadNode = -1;	// leaf 0, solid without a size
		m_Models.push_back( model );
	}
	return true;
}

//-----------------------------------------------------------------------------
// Visits all leafs along the line in order. True = done.
// iPlane is the last plane the line went through, 0 = none, negative = from the front
//-----------------------------------------------------------------------------
bool CSkyMap::Walk( walk_t &walk, int iNode, float t0, float t1, int iPlane ) const
{
	const ray_t &ray = walk.ray;

	while ( iNode >= 0 )
	{
		const node_t &node = m_Nodes[iNode];
		const plane_t &plane = m_Planes[node.iPlane];
		const float d = plane.normal[0] * ray.start[0] + plane.normal[1] * ray.start[1] + plane.normal[2] * ray.start[2] - plane.dist;
		const float v = plane.normal[0] * ray.dir[0] + plane.normal[1] * ray.dir[1] + plane.normal[2] * ray.dir[2];
		const float d0 = d + v * t0, d1 = d + v * t1;

		if ( d0 >= 0.0f && d1 >= 0.0f )
			iNode = node.children[0];
		else if ( d0 < 0.0f && d1 < 0.0f )
			iNode = node.children[1];
		else
		{
			float t = -d / v;
			if ( t < t0 ) t = t0;
			if ( t > t1 ) t = t1;
			const int iNear = d0 >= 0.0f ? 0 : 1;
			if ( Walk( walk, node.children[iNear], t0, t, iPlane ) )
				return true;
			t0 = t;
			iPlane = iNear ? node.iPlane + 1 : -( node.iPlane + 1 );
			iNode = node.children[1 - iNear];
		}
	}

	const int iContents = m_Leafs[-1 - iNode];
	const bool bAir = iContents == CONTENTS_EMPTY || iContents == CONTENTS_TRANSLUCENT;

	if ( !walk.pSections )
	{
		if ( bAir || iContents == CONTENTS_SKY || t1 <= t0 )
			return false;
		walk.t = t0;
		walk.iPlane = iPlane;
		walk.iContents = iContents;
		return true;
	}

	if ( bAir )
	{
		if ( walk.bSky && !walk.bOpen )
		{
			if ( walk.iCount == walk.iMax )
				return true;
			walk.bOpen = true;
			walk.pSections[walk.iCount].flTop = ray.start[2] + ray.dir[2] * t0;
		}
		return false;
	}

	if ( walk.bOpen )
	{
		skysection_t &section = walk.pSections[walk.iCount];
		walk.bOpen = false;
		section.flBottom = ray.start[2] + ray.dir[2] * t0;
		section.iEnd = iContents == CONTENTS_SKY ? SKYEND_NOTHING : iContents == CONTENTS_SOLID ? SKYEND_GROUND : SKYEND_WATER;
		section.normal[0] = section.normal[1] = 0.0f;
		section.normal[2] = 1.0f;
		if ( iPlane && section.iEnd == SKYEND_GROUND )
		{
			// Down through a plane from its front: the normal points up
			const plane_t &plane = m_Planes[( iPlane < 0 ? -iPlane : iPlane ) - 1];
			for ( int i = 0; i < 3; i++ )
				section.normal[i] = iPlane < 0 ? plane.normal[i] : -plane.normal[i];
		}
		if ( section.flTop - section.flBottom >= MIN_SECTION )
			walk.iCount++;
	}
	walk.bSky = iContents == CONTENTS_SKY;
	return false;
}

int CSkyMap::FindSections( const skyline_t &line, skysection_t *pSections, int iMax ) const
{
	if ( m_Models.empty() )
		return 0;

	walk_t walk;
	memset( &walk, 0, sizeof( walk ) );
	walk.pSections = pSections;
	walk.iMax = iMax;
	for ( int i = 0; i < 2; i++ )
	{
		walk.ray.start[i] = line.pos[i] + line.slope[i] * MAP_HEIGHT;
		walk.ray.dir[i] = -line.slope[i];
	}
	walk.ray.start[2] = MAP_HEIGHT;
	walk.ray.dir[2] = -1.0f;
	Walk( walk, m_Models[0].iHeadNode, 0.0f, MAP_HEIGHT * 2.0f, 0 );
	return walk.iCount;
}

bool CSkyMap::HitModel( int iModel, const float *origin, const float ( *pAxes )[3], const skyline_t &line, skysection_t &hit ) const
{
	const skymodel_t &model = m_Models[iModel];

	// Start in the height of the entity, then into its own space
	float start[3], dir[3];
	for ( int i = 0; i < 2; i++ )
	{
		start[i] = line.pos[i] + line.slope[i] * origin[2] - origin[i];
		dir[i] = -line.slope[i];
	}
	start[2] = 0.0f;
	dir[2] = -1.0f;

	walk_t walk;
	memset( &walk, 0, sizeof( walk ) );
	for ( int i = 0; i < 3; i++ )
	{
		walk.ray.start[i] = pAxes ? start[0] * pAxes[i][0] + start[1] * pAxes[i][1] + start[2] * pAxes[i][2] : start[i];
		walk.ray.dir[i] = pAxes ? dir[0] * pAxes[i][0] + dir[1] * pAxes[i][1] + dir[2] * pAxes[i][2] : dir[i];
	}

	// Only the part inside the box, the space around a model may be anything
	float t0 = -MAP_HEIGHT * 2.0f, t1 = MAP_HEIGHT * 2.0f;
	for ( int i = 0; i < 3; i++ )
	{
		const float s = walk.ray.start[i], v = walk.ray.dir[i];
		if ( fabsf( v ) < 1.0e-6f )
		{
			if ( s < model.mins[i] || s > model.maxs[i] )
				return false;
			continue;
		}
		const float a = ( model.mins[i] - s ) / v, b = ( model.maxs[i] - s ) / v;
		if ( ( a < b ? a : b ) > t0 ) t0 = a < b ? a : b;
		if ( ( a < b ? b : a ) < t1 ) t1 = a < b ? b : a;
	}
	if ( t0 >= t1 || !Walk( walk, model.iHeadNode, t0, t1, 0 ) )
		return false;

	hit.flTop = hit.flBottom = origin[2] - walk.t;
	hit.iEnd = walk.iContents == CONTENTS_SOLID ? SKYEND_GROUND : SKYEND_WATER;
	hit.normal[0] = hit.normal[1] = 0.0f;
	hit.normal[2] = 1.0f;
	if ( walk.iPlane && hit.iEnd == SKYEND_GROUND )
	{
		const plane_t &plane = m_Planes[( walk.iPlane < 0 ? -walk.iPlane : walk.iPlane ) - 1];
		float normal[3];
		for ( int i = 0; i < 3; i++ )
			normal[i] = walk.iPlane < 0 ? plane.normal[i] : -plane.normal[i];
		for ( int i = 0; i < 3; i++ )
			hit.normal[i] = pAxes ? normal[0] * pAxes[0][i] + normal[1] * pAxes[1][i] + normal[2] * pAxes[2][i] : normal[i];
	}
	return true;
}
