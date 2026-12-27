//=============================================================================
//
// Purpose: Which places of the map are outside, see fog_map.h
//
//=============================================================================
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>

#include "bsp_file.h"
#include "sky_map.h"
#include "fog_map.h"

#define EVERYWHERE		99999.0f
#define NOWHERE			-99999.0f

// Same numbers in the shaders
#define FOG_STEPS		24
#define FOG_REFINE		5

#define MAX_SECTIONS	4
#define MAX_JOINED		( MAX_SECTIONS * 9 )

struct section_t { float flBottom, flTop; };
struct roof_t { int iModel; float origin[3]; };

CFogMap::CFogMap( void )
{
	Clear();
}

void CFogMap::Clear( void )
{
	m_Mins[0] = m_Mins[1] = -4096.0f;
	m_flCell = 8192.0f / FOGMAP_SIZE;
	for ( int i = 0; i < FOGMAP_SIZE * FOGMAP_SIZE; i++ )
	{
		m_Cells[i].flBottom[0] = NOWHERE;
		m_Cells[i].flTop[0] = EVERYWHERE;
		m_Cells[i].flBottom[1] = EVERYWHERE;
		m_Cells[i].flTop[1] = NOWHERE;
	}
}

//-----------------------------------------------------------------------------
// Roofs can also be brush entities that never move
//-----------------------------------------------------------------------------
static std::string FogMap_Value( const std::string &entity, const char *pszKey )
{
	const std::string key = std::string( "\"" ) + pszKey + "\" \"";
	size_t iStart = entity.find( key );
	if ( iStart == std::string::npos )
		return std::string();
	iStart += key.size();
	const size_t iEnd = entity.find( '"', iStart );
	return iEnd == std::string::npos ? std::string() : entity.substr( iStart, iEnd - iStart );
}

static void FogMap_FindRoofs( const std::vector<char> &entities, int iModels, std::vector<roof_t> &roofs )
{
	const std::string text( entities.begin(), entities.end() );
	for ( size_t i = text.find( '{' ); i != std::string::npos; i = text.find( '{', i + 1 ) )
	{
		const size_t iEnd = text.find( '}', i );
		if ( iEnd == std::string::npos )
			return;
		const std::string entity = text.substr( i, iEnd - i );
		const std::string name = FogMap_Value( entity, "classname" );
		const std::string model = FogMap_Value( entity, "model" );
		if ( ( name != "func_wall" && name != "func_breakable" ) || model.size() < 2 || model[0] != '*' )
			continue;

		// Fences and light effects are no roof, glass is one
		const int iMode = atoi( FogMap_Value( entity, "rendermode" ).c_str() );
		if ( iMode != 0 && iMode != 2 )
			continue;

		roof_t roof = { atoi( model.c_str() + 1 ), { 0.0f, 0.0f, 0.0f } };
		if ( roof.iModel <= 0 || roof.iModel >= iModels )
			continue;
		sscanf( FogMap_Value( entity, "origin" ).c_str(), "%f %f %f", &roof.origin[0], &roof.origin[1], &roof.origin[2] );
		roofs.push_back( roof );
	}
}

bool CFogMap::Load( const unsigned char *pFile, int iLength )
{
	Clear();

	CSkyMap map;
	std::vector<char> entities;
	std::vector<roof_t> roofs;
	if ( !map.Load( pFile, iLength ) )
		return false;
	if ( BspFile_ReadLump( pFile, iLength, LUMP_ENTITIES, entities ) )
		FogMap_FindRoofs( entities, (int)map.m_Models.size(), roofs );

	const skymodel_t &world = map.m_Models[0];
	const float flWidth = world.maxs[0] - world.mins[0], flDepth = world.maxs[1] - world.mins[1];
	m_Mins[0] = world.mins[0];
	m_Mins[1] = world.mins[1];
	m_flCell = ( flWidth > flDepth ? flWidth : flDepth ) / FOGMAP_SIZE;
	if ( !( m_flCell > 0.0f ) )
	{
		Clear();
		return false;
	}

	int x, y, i;
	std::vector<section_t> sections( FOGMAP_SIZE * FOGMAP_SIZE * MAX_SECTIONS );
	std::vector<unsigned char> counts( FOGMAP_SIZE * FOGMAP_SIZE );
	for ( y = 0; y < FOGMAP_SIZE; y++ )
	{
		for ( x = 0; x < FOGMAP_SIZE; x++ )
		{
			const skyline_t line = { { m_Mins[0] + ( x + 0.5f ) * m_flCell, m_Mins[1] + ( y + 0.5f ) * m_flCell }, { 0.0f, 0.0f } };
			skysection_t found[MAX_SECTIONS], roof;
			const int iCell = y * FOGMAP_SIZE + x;
			const int iCount = map.FindSections( line, found, MAX_SECTIONS );
			counts[iCell] = (unsigned char)iCount;
			for ( i = 0; i < iCount; i++ )
			{
				sections[iCell * MAX_SECTIONS + i].flBottom = found[i].flBottom;
				sections[iCell * MAX_SECTIONS + i].flTop = found[i].flTop;
			}
			if ( !iCount )
				continue;

			for ( size_t r = 0; r < roofs.size(); r++ )
			{
				const skymodel_t &model = map.m_Models[roofs[r].iModel];
				const float dx = line.pos[0] - roofs[r].origin[0], dy = line.pos[1] - roofs[r].origin[1];
				if ( dx < model.mins[0] || dx > model.maxs[0] || dy < model.mins[1] || dy > model.maxs[1]
					|| !map.HitModel( roofs[r].iModel, roofs[r].origin, NULL, line, roof ) || roof.iEnd != SKYEND_GROUND )
					continue;
				for ( i = 0; i < iCount; i++ )
				{
					section_t &section = sections[iCell * MAX_SECTIONS + i];
					if ( roof.flTop > section.flBottom && roof.flTop < section.flTop )
						section.flBottom = roof.flTop;
				}
			}
		}
	}

	// Each place also gets what its neighbours have. Otherwise fog would end in steps on
	// slopes and along walls. It only reaches into the walls of a house.
	for ( y = 0; y < FOGMAP_SIZE; y++ )
	{
		for ( x = 0; x < FOGMAP_SIZE; x++ )
		{
			section_t joined[MAX_JOINED];
			int iJoined = 0;
			for ( int ny = y - 1; ny <= y + 1; ny++ )
			{
				for ( int nx = x - 1; nx <= x + 1; nx++ )
				{
					if ( nx < 0 || ny < 0 || nx >= FOGMAP_SIZE || ny >= FOGMAP_SIZE )
						continue;
					const int iCell = ny * FOGMAP_SIZE + nx;
					for ( int s = 0; s < counts[iCell]; s++ )
					{
						section_t add = sections[iCell * MAX_SECTIONS + s];
						for ( i = 0; i < iJoined; )
						{
							if ( add.flBottom > joined[i].flTop || add.flTop < joined[i].flBottom )
							{
								i++;
								continue;
							}
							add.flBottom = add.flBottom < joined[i].flBottom ? add.flBottom : joined[i].flBottom;
							add.flTop = add.flTop > joined[i].flTop ? add.flTop : joined[i].flTop;
							joined[i] = joined[--iJoined];
							i = 0;
						}
						joined[iJoined++] = add;
					}
				}
			}

			fogcell_t &cell = m_Cells[y * FOGMAP_SIZE + x];
			for ( int k = 0; k < 2; k++ )
			{
				int iBest = -1;
				for ( i = 0; i < iJoined; i++ )
				{
					if ( iBest < 0 || joined[i].flTop - joined[i].flBottom > joined[iBest].flTop - joined[iBest].flBottom )
						iBest = i;
				}
				cell.flBottom[k] = iBest < 0 ? EVERYWHERE : joined[iBest].flBottom;
				cell.flTop[k] = iBest < 0 ? NOWHERE : joined[iBest].flTop;
				if ( iBest >= 0 )
					joined[iBest] = joined[--iJoined];
			}
		}
	}
	return true;
}

bool CFogMap::IsOutside( const float *pos ) const
{
	int c[2];
	for ( int i = 0; i < 2; i++ )
	{
		const float f = ( pos[i] - m_Mins[i] ) / m_flCell;
		c[i] = f <= 0.0f ? 0 : f >= FOGMAP_SIZE - 1 ? FOGMAP_SIZE - 1 : (int)f;
	}
	const fogcell_t &cell = m_Cells[c[1] * FOGMAP_SIZE + c[0]];
	return ( pos[2] >= cell.flBottom[0] && pos[2] <= cell.flTop[0] ) || ( pos[2] >= cell.flBottom[1] && pos[2] <= cell.flTop[1] );
}

float CFogMap::OutsideLength( const float *from, const float *to ) const
{
	float dir[3], pos[3], flSum = 0.0f;
	int i;
	for ( i = 0; i < 3; i++ )
		dir[i] = to[i] - from[i];

	bool bWas = IsOutside( from );
	for ( int s = 0; s < FOG_STEPS; s++ )
	{
		float a = s / (float)FOG_STEPS, b = ( s + 1 ) / (float)FOG_STEPS;
		const float flFirst = a, flLast = b;
		for ( i = 0; i < 3; i++ )
			pos[i] = from[i] + dir[i] * b;
		const bool bNow = IsOutside( pos );
		if ( bNow == bWas )
		{
			flSum += bNow ? b - a : 0.0f;
			continue;
		}

		// Somewhere in between is the door
		for ( int r = 0; r < FOG_REFINE; r++ )
		{
			const float m = ( a + b ) * 0.5f;
			for ( i = 0; i < 3; i++ )
				pos[i] = from[i] + dir[i] * m;
			if ( IsOutside( pos ) == bWas )
				a = m;
			else
				b = m;
		}
		flSum += bWas ? ( a + b ) * 0.5f - flFirst : flLast - ( a + b ) * 0.5f;
		bWas = bNow;
	}
	return flSum * sqrtf( dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2] );
}
