//=============================================================================
//
// Purpose: Reflections on water, drawn on top of the water of the engine
//
// The engine draws water without any shader. Its texture and its waves stay,
// we add what a real surface reflects: little when looking down, a lot at flat
// angles (Fresnel). The reflection is taken from the last picture.
//
//=============================================================================
#ifndef WATER_SURFACE_H
#define WATER_SURFACE_H

struct cl_entity_s;

#ifdef _WIN32

// Registers mod_water, call from HUD_Init
void WaterSurface_Init( void );

// Call from HUD_VidInit, there may be a new map
void WaterSurface_VidInit( void );

// From HUD_AddEntity: collects water that is an entity (func_water)
void WaterSurface_AddEntity( struct cl_entity_s *ent, const char *pszModel );

// From HUD_DrawNormalTriangles and HUD_DrawTransparentTriangles
void WaterSurface_DrawNormal( void );
void WaterSurface_DrawTransparent( void );

// Once per frame after the 3D view
void WaterSurface_EndFrame( void );

#else

inline void WaterSurface_Init( void ) {}
inline void WaterSurface_VidInit( void ) {}
inline void WaterSurface_AddEntity( struct cl_entity_s *, const char * ) {}
inline void WaterSurface_DrawNormal( void ) {}
inline void WaterSurface_DrawTransparent( void ) {}
inline void WaterSurface_EndFrame( void ) {}

#endif

#endif // WATER_SURFACE_H
