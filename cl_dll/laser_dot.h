//=============================================================================
//
// Purpose: New look for the laser dot of the rocket launcher (mod_crosshair).
//
//=============================================================================
#ifndef LASER_DOT_H
#define LASER_DOT_H

struct cl_entity_s;

void LaserDot_VidInit( void );

// Call for every entity in HUD_AddEntity, changes only the laser dot
void LaserDot_AddEntity( cl_entity_s *pEntity, const char *pszModel );

#endif // LASER_DOT_H
