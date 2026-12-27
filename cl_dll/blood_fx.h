//=============================================================================
//
// Purpose: Blood spray and hits on armor. Drawn with Particleman, visual only.
// The stains on walls are the decals of the game.
//
//=============================================================================
#ifndef BLOOD_FX_H
#define BLOOD_FX_H

// Registers mod_blood
void BloodFX_Init( void );

// Loads the sprites, call for every map
void BloodFX_VidInit( void );

// Draws the hits from the server messages, call once per frame before IParticleMan::Update
void BloodFX_DrawQueue( void );

#endif // BLOOD_FX_H
