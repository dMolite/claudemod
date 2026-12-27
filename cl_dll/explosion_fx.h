//=============================================================================
//
// Purpose: Explosions and smoke: fireball, flash, sparks, dust, debris.
// Drawn with Particleman, visual only. The server sends the messages
// "Explosion" and "SmokePuff" (dlls/weapons.cpp) instead of TE_EXPLOSION and
// TE_SMOKE, and "SmokeTrail" for rockets. With mod_explosions 0 the client plays the effects of the engine.
//
//=============================================================================
#ifndef EXPLOSION_FX_H
#define EXPLOSION_FX_H

// Registers mod_explosions and the messages
void ExplosionFX_Init( void );

// Loads the sprites, call for every map
void ExplosionFX_VidInit( void );

// Draws what the messages asked for, call once per frame before IParticleMan::Update
void ExplosionFX_DrawQueue( void );

// Smoke behind flying debris, drawn in the next frame. Called by the particles.
void ExplosionFX_Trail( const float *pos, float flSize );

#endif // EXPLOSION_FX_H
