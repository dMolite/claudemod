//=============================================================================
//
// Purpose: Which places of the map are outside, so that fog stays out of rooms
//
// Outside is what has the sky straight above. One look through the whole map
// from above when fog is needed for the first time. No OpenGL in here.
//
//=============================================================================
#ifndef FOG_MAP_H
#define FOG_MAP_H

#define FOGMAP_SIZE		512		// cells in each direction, for the whole map

// Two open places above each other are enough, others are very rare
struct fogcell_t { float flBottom[2], flTop[2]; };

class CFogMap
{
public:
	CFogMap( void );

	// Everything outside, that is also what counts if the map cannot be read
	void Clear( void );

	// Returns false if the map cannot be read
	bool Load( const unsigned char *pFile, int iLength );

	// Length of the part of this line that is outside. Same steps as FogPath in the shaders.
	float OutsideLength( const float *from, const float *to ) const;

	bool IsOutside( const float *pos ) const;

	float		m_Mins[2];
	float		m_flCell;				// size of a cell
	fogcell_t	m_Cells[FOGMAP_SIZE * FOGMAP_SIZE];
};

#endif // FOG_MAP_H
