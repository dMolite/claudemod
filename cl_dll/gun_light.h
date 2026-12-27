//=============================================================================
//
// Purpose: Gunfire lights up walls and models. Uses the dynamic lights of the
// engine, visual only.
//
//=============================================================================
#ifndef GUN_LIGHT_H
#define GUN_LIGHT_H

struct event_args_s;
struct cl_entity_s;

// Registers mod_gunlight
void GunLight_Init( void );

// Short flash in front of a player, call from fire events
void GunLight_Shot( struct event_args_s *args, float flRadius, int r, int g, int b );

// Short flash at the gun of a monster, call for muzzle flash model events.
// Players and the view model are skipped, they use GunLight_Shot.
void GunLight_Monster( const struct cl_entity_s *entity, int iAttachment );

// Light of the egon beam, call every frame while it fires
void GunLight_Beam( int iPlayer, const float *muzzle, const float *end );

#endif // GUN_LIGHT_H
