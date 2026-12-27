//=============================================================================
//
// Purpose: Flashlight of the local player as a cone of light per pixel
//
// The world gets it from the world shader (gl_shaders/fs_world.frag). The data
// is in a uniform buffer on a fixed binding point, the engine does not use
// uniform buffers. Models are lit as a whole, see WorldLight_Model.
// Without OpenGL or without our world shader the flashlight of the engine stays.
//
//=============================================================================
#ifndef WORLD_LIGHT_H
#define WORLD_LIGHT_H

struct ref_params_s;
struct cl_entity_s;
struct alight_s;

// Same number as in gl_shaders/fs_world.frag
#define WORLD_LIGHT_BINDING 12

#ifdef _WIN32

// Registers mod_flashlight, call from HUD_Init
void WorldLight_Init( void );

// Call from HUD_VidInit, a new map starts with the flashlight off
void WorldLight_VidInit( void );

// Notes the flashlight of the local player. Returns the effects for the engine,
// without EF_DIMLIGHT if we draw the light.
int WorldLight_PlayerEffects( int iEffects );

// Call at the end of V_CalcRefdef, before the engine draws the world
void WorldLight_Update( const struct ref_params_s *pparams );

// Adds the flashlight to the light of a model, call after StudioDynamicLight
void WorldLight_Model( const struct cl_entity_s *entity, struct alight_s *plight );

#else

inline void WorldLight_Init( void ) {}
inline void WorldLight_VidInit( void ) {}
inline int WorldLight_PlayerEffects( int iEffects ) { return iEffects; }
inline void WorldLight_Update( const struct ref_params_s * ) {}
inline void WorldLight_Model( const struct cl_entity_s *, struct alight_s * ) {}

#endif

#endif // WORLD_LIGHT_H
