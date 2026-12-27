//=============================================================================
//
// Purpose: Flame, glow and sparks at the muzzle. Drawn with Particleman,
// visual only.
//
//=============================================================================
#ifndef MUZZLE_FX_H
#define MUZZLE_FX_H

struct cl_entity_s;

// Registers mod_muzzleflash
void MuzzleFX_Init( void );

// Loads the sprites, call for every map
void MuzzleFX_VidInit( void );

// Call for muzzle flash model events, for the view model, players and monsters.
// iType: options of the event, type + 10 * size.
// Returns false if nothing was drawn, the caller then uses the engine effect.
bool MuzzleFX_Flash( const struct cl_entity_s *entity, int iAttachment, int iType );

#endif // MUZZLE_FX_H
