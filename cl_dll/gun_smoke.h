//=============================================================================
//
// Purpose: Thin smoke at the muzzle after a shot. Drawn with Particleman,
// visual only.
//
//=============================================================================
#ifndef GUN_SMOKE_H
#define GUN_SMOKE_H

struct event_args_s;
struct cl_entity_s;

// Registers mod_gunsmoke
void GunSmoke_Init( void );

// Loads the sprite, call for every map
void GunSmoke_VidInit( void );

// Call from fire events, flScale: 1 = 357
void GunSmoke_Shot( struct event_args_s *args, float flScale );

// Call for muzzle flash model events. Players and the view model are skipped,
// they use GunSmoke_Shot.
void GunSmoke_Monster( const struct cl_entity_s *entity, int iAttachment );

#endif // GUN_SMOKE_H
