//=============================================================================
//
// Purpose: Fog of weather.cpp
//
// Colour, beginning and end come from the weather, the shaders of the mod for
// world, models, water and rain calculate it. The fog of the engine is only the
// switch: it tells the world shader when to draw fog (not on things that glow).
// Sky, sprites, particles and everything that glows get none from the engine,
// that happens here. Only the part of the view that is outside counts, rooms
// stay clear (fog_map.cpp).
//
//=============================================================================
#ifndef FOG_H
#define FOG_H

struct ref_params_s;
struct cl_entity_s;

// Call from HUD_VidInit, there may be a new map
void Fog_VidInit( void );

// From V_CalcRefdef, before the engine draws the world
void Fog_Update( struct ref_params_s *pparams );

// Is there fog in this frame? Never under water, there the engine has its own.
bool Fog_Active( void );

// How much is left of the colour of this place: 1 = no fog
float Fog_At( const float *pos );

// Sprites and glowing things fade out instead. From HUD_AddEntity, also for
// temporary entities.
void Fog_AddEntity( struct cl_entity_s *ent );

// For own shaders that use modFogMap and ModFog as in fs_model.frag, once after loading
void Fog_SetupProgram( unsigned int iProgram );

// Fog in front of the sky, from HUD_DrawNormalTriangles
void Fog_DrawSky( void );

// After the last own drawing in HUD_DrawTransparentTriangles
void Fog_EndTransparent( void );

// Once per frame after the 3D view
void Fog_EndFrame( void );

#endif // FOG_H
