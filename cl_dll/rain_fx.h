//=============================================================================
//
// Purpose: Draws the rain and the snow of weather.cpp and plays the rain sound
//
// The drops live in the graphics card: a box around the player full of random
// points that fall and start again at the top. A grid around the player says
// for each place where the rain starts and what stops it, so nothing falls
// below a roof. Snowflakes are slow drops of another shape. No particles of
// Particleman are used.
//
//=============================================================================
#ifndef RAIN_FX_H
#define RAIN_FX_H

struct cl_entity_s;

#ifdef _WIN32

// Call from HUD_VidInit, there may be a new map
void RainFX_VidInit( void );

// From HUD_AddEntity: roofs, doors and lifts are entities
void RainFX_AddEntity( struct cl_entity_s *ent, const char *pszModel );

// From HUD_DrawTransparentTriangles
void RainFX_Draw( void );

// Once per frame after the 3D view, also does the sound
void RainFX_EndFrame( void );

#else

inline void RainFX_VidInit( void ) {}
inline void RainFX_AddEntity( struct cl_entity_s *, const char * ) {}
inline void RainFX_Draw( void ) {}
inline void RainFX_EndFrame( void ) {}

#endif

#endif // RAIN_FX_H
