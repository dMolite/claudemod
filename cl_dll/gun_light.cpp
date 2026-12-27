//=============================================================================
//
// Purpose: Gunfire lights, see gun_light.h
//
//=============================================================================
#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "event_args.h"
#include "eventscripts.h"
#include "pm_defs.h"
#include "r_efx.h"
#include "gun_light.h"

#define FLASH_TIME		0.1f	// seconds
#define FLASH_SHRINK	0.7f	// part of the radius lost in that time
#define WALL_DISTANCE	4.0f	// keeps the light out of walls

// One light per shooter, away from the keys the engine uses for entities
#define KEY_GUN			0x10000
#define KEY_BEAM		0x20000
#define KEY_BEAMEND		0x30000

static cvar_t *mod_gunlight = NULL;

void GunLight_Init( void )
{
	mod_gunlight = CVAR_CREATE( "mod_gunlight", "1", FCVAR_ARCHIVE );
}

static bool GunLight_Enabled( void )
{
	return mod_gunlight && mod_gunlight->value > 0.0f;
}

static void AddLight( int key, const float *pos, float flRadius, float flTime, float flShrink, int r, int g, int b )
{
	dlight_t *dl = gEngfuncs.pEfxAPI->CL_AllocDlight( key );
	if ( !dl )
		return;

	// Below 1 the light gets darker, above it reaches farther
	const float flAmount = min( mod_gunlight->value, 3.0f );
	const float flColor = min( flAmount, 1.0f );
	flRadius *= 0.5f + 0.5f * flAmount;

	dl->origin[0] = pos[0];
	dl->origin[1] = pos[1];
	dl->origin[2] = pos[2];
	dl->radius = flRadius;
	dl->decay = flRadius * flShrink / flTime;
	dl->die = gEngfuncs.GetClientTime() + flTime;
	dl->color.r = (byte)( r * flColor );
	dl->color.g = (byte)( g * flColor );
	dl->color.b = (byte)( b * flColor );
}

void GunLight_Shot( struct event_args_s *args, float flRadius, int r, int g, int b )
{
	if ( !GunLight_Enabled() )
		return;

	vec3_t vecOrigin, vecSrc, vecPos, forward, right, up;
	VectorCopy( args->origin, vecOrigin );
	EV_GetGunPosition( args, vecSrc, vecOrigin );
	AngleVectors( args->angles, forward, right, up );

	for ( int i = 0; i < 3; i++ )
		vecPos[i] = vecSrc[i] + forward[i] * 28.0f + right[i] * 5.0f - up[i] * 4.0f;

	// Close to a wall: stay on this side of it
	pmtrace_t *tr = gEngfuncs.PM_TraceLine( vecSrc, vecPos, PM_TRACELINE_PHYSENTSONLY, 2, -1 );
	if ( tr && tr->fraction < 1.0f )
		VectorMA( tr->endpos, WALL_DISTANCE, tr->plane.normal, vecPos );

	// No two shots look the same
	AddLight( KEY_GUN + args->entindex, vecPos, flRadius * gEngfuncs.pfnRandomFloat( 0.85f, 1.1f ), FLASH_TIME, FLASH_SHRINK, r, g, b );
}

void GunLight_Monster( const struct cl_entity_s *entity, int iAttachment )
{
	if ( !GunLight_Enabled() || !entity )
		return;

	if ( entity == gEngfuncs.GetViewModel() || entity->player || entity->index <= gEngfuncs.GetMaxClients() )
		return;

	AddLight( KEY_GUN + entity->index, entity->attachment[iAttachment], 200.0f * gEngfuncs.pfnRandomFloat( 0.85f, 1.1f ), FLASH_TIME, FLASH_SHRINK, 255, 190, 110 );
}

void GunLight_Beam( int iPlayer, const float *muzzle, const float *end )
{
	if ( !GunLight_Enabled() )
		return;

	// Renewed every frame, the time only bridges slow frames
	AddLight( KEY_BEAM + iPlayer, muzzle, 170.0f * gEngfuncs.pfnRandomFloat( 0.9f, 1.1f ), FLASH_TIME, FLASH_SHRINK, 90, 130, 255 );
	AddLight( KEY_BEAMEND + iPlayer, end, 220.0f * gEngfuncs.pfnRandomFloat( 0.85f, 1.15f ), FLASH_TIME, FLASH_SHRINK, 90, 130, 255 );
}
