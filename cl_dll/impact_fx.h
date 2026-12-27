//=============================================================================
//
// Purpose: Bullet impacts by material: dust, chips, splinters, sparks.
// Drawn with Particleman, visual only.
//
//=============================================================================
#ifndef IMPACT_FX_H
#define IMPACT_FX_H

// Registers mod_impacts
void ImpactFX_Init( void );

// Loads the sprites, call for every map
void ImpactFX_VidInit( void );

// Tells Particleman the size of our particles, call right after its SetUp
void ImpactFX_RegisterParticles( void );

// Call after every IParticleMan::Update
void ImpactFX_ParticlesUpdated( void );

// Returns false if nothing was drawn, the caller then uses the engine effect.
// chTexture: CHAR_TEX_* from pm_materials.h, flScale: 1 = pistol bullet,
// flThin: part of the particles to draw, their size stays
bool ImpactFX_Bullet( const float *pos, const float *normal, char chTexture, float flScale, float flThin = 1.0f );

// Remembers an impact from a server message until the next ImpactFX_DrawQueue. Far or very many
// impacts get fewer particles. bEngineEffect: use the engine effect if ours can't be drawn
void ImpactFX_Queue( const float *pos, const float *normal, char chTexture, float flScale, bool bEngineEffect );

// Draws the remembered impacts, call once per frame before IParticleMan::Update
void ImpactFX_DrawQueue( void );

#endif // IMPACT_FX_H
