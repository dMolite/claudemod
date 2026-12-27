//=============================================================================
//
// Purpose: Flashlight of the local player as a cone of light per pixel
//
// The world gets it from the world shader (gl_shaders/fs_world.frag). The data
// is in a uniform buffer on a fixed binding point, the engine does not use
// uniform buffers. Models get it from gl_shaders/fs_model.frag, the weapon as a whole.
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

// Notes whether the flashlight of the local player is on
void WorldLight_PlayerEffects( int iEffects );

// Call at the end of V_CalcRefdef, before the engine draws the world
void WorldLight_Update( const struct ref_params_s *pparams );

// Adds the flashlight to the light of a whole model where the shader does not do it.
// Call after StudioDynamicLight
void WorldLight_Model( const struct cl_entity_s *entity, struct alight_s *plight );

// Around StudioDrawPoints: adds the cone of light with our own shader
void WorldLight_BeginModel( const struct cl_entity_s *entity, int iRenderMode );
void WorldLight_EndModel( void );

#else

inline void WorldLight_Init( void ) {}
inline void WorldLight_VidInit( void ) {}
inline void WorldLight_PlayerEffects( int ) {}
inline void WorldLight_Update( const struct ref_params_s * ) {}
inline void WorldLight_Model( const struct cl_entity_s *, struct alight_s * ) {}
inline void WorldLight_BeginModel( const struct cl_entity_s *, int ) {}
inline void WorldLight_EndModel( void ) {}

#endif

#endif // WORLD_LIGHT_H
