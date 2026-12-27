//=============================================================================
//
// Purpose: Smoke at the muzzle, see gun_smoke.h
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
#include "gun_smoke.h"

#include "mod_particle.h" // last, removes the min and max macros

#define GUNSMOKE_MAXAMOUNT	2.0f	// limit of mod_gunsmoke
#define GUNSMOKE_FAR		1500.0f	// nothing to see behind this
#define GUNSMOKE_COOL		3.0f	// shots forgotten per second
#define GUNSMOKE_MAXHEAT	12.0f	// no smoke for shots above this
#define GUNSMOKE_MINLIGHT	0.3f

extern vec3_t v_origin; // last view

static cvar_t	*mod_gunsmoke = NULL;
static model_s	*s_pSmoke = NULL;
static float	s_flHeat = 0.0f;	// recent shots of everybody
static float	s_flHeatTime = 0.0f;

void GunSmoke_Init( void )
{
	mod_gunsmoke = CVAR_CREATE( "mod_gunsmoke", "1", FCVAR_ARCHIVE );
}

void GunSmoke_VidInit( void )
{
	s_pSmoke = ModParticle_LoadSprite( "sprites/mod_smoke.spr" );
	s_flHeat = 0.0f;
}

static bool GunSmoke_Enabled( void )
{
	return ModParticle_Ready() && s_pSmoke && mod_gunsmoke && mod_gunsmoke->value > 0.0f;
}

static void DrawSmoke( const Vector &org, const Vector &forward, const Vector &carry, float flScale )
{
	if ( ( org - v_origin ).Length() > GUNSMOKE_FAR )
		return;

	Vector vecPos = org;
	if ( gEngfuncs.PM_PointContents( vecPos, NULL ) == CONTENTS_WATER )
		return;

	// The longer the burst, the thinner the smoke, it must not cover the target
	const float flNow = gEngfuncs.GetClientTime();
	const float dt = flNow - s_flHeatTime;
	s_flHeatTime = flNow;
	s_flHeat = dt < 0.0f ? 0.0f : s_flHeat - dt * GUNSMOKE_COOL;
	if ( s_flHeat < 0.0f )
		s_flHeat = 0.0f;
	if ( s_flHeat > GUNSMOKE_MAXHEAT )
		return;
	const float flThin = 1.0f / ( 1.0f + 0.35f * s_flHeat );
	s_flHeat += flScale;

	const float flAmount = mod_gunsmoke->value > GUNSMOKE_MAXAMOUNT ? GUNSMOKE_MAXAMOUNT : mod_gunsmoke->value;
	const float flSize = sqrtf( flScale );
	const Vector vecLight = ModParticle_Light( org, GUNSMOKE_MINLIGHT );

	for ( int i = (int)( ( 1.0f + 2.0f * flScale ) * flAmount + ModParticle_Random( 0.0f, 0.99f ) ); i > 0; i-- )
	{
		const Vector vel = ModParticle_Scatter( forward, 0.25f ) * ( ModParticle_Random( 15, 95 ) * flSize ) + carry * 0.7f;
		CModParticle *p = ModParticle_New( "gunsmoke", s_pSmoke, org, vel, 1.5f, ModParticle_Random( 8, 14 ) * flSize, ModParticle_Random( 80, 115 ) * flThin, ModParticle_Random( 0.4f, 0.8f ), 0.1f );
		if ( !p )
			return;

		p->m_vColor = vecLight * ModParticle_Random( 165, 195 );
		p->m_flDrag = 5.0f;
		p->m_flRise = ModParticle_Random( 8, 16 );
		p->m_flFadeIn = 0.06f;
		p->m_flPull = 0.2f;
		p->m_iFrame = gEngfuncs.pfnRandomLong( 0, 3 );
		p->m_vAngles.z = ModParticle_Random( 0, 360 );
		p->SetRenderFlag( RENDER_FACEPLAYER_ROTATEZ );
	}
}

void GunSmoke_Shot( struct event_args_s *args, float flScale )
{
	if ( !GunSmoke_Enabled() )
		return;

	vec3_t vecOrigin, vecSrc, forward, right, up;
	VectorCopy( args->origin, vecOrigin );
	EV_GetGunPosition( args, vecSrc, vecOrigin );
	AngleVectors( args->angles, forward, right, up );

	Vector org = vecSrc + forward * 28.0f + right * 5.0f - up * 5.0f;

	// The view model knows its muzzle, but only while it is drawn
	if ( EV_IsLocal( args->entindex ) )
	{
		cl_entity_t *pView = gEngfuncs.GetViewModel();
		if ( pView && pView->model )
		{
			const Vector vecMuzzle( pView->attachment[0][0], pView->attachment[0][1], pView->attachment[0][2] );
			const float flDist = ( vecMuzzle - vecSrc ).Length();
			if ( flDist > 8.0f && flDist < 60.0f && DotProduct( vecMuzzle - vecSrc, forward ) > 5.0f )
				org = vecMuzzle;
		}
	}

	// Close to a wall: stay on this side of it
	pmtrace_t *tr = gEngfuncs.PM_TraceLine( vecSrc, org, PM_TRACELINE_PHYSENTSONLY, 2, -1 );
	if ( tr && tr->fraction < 1.0f )
		org = Vector( tr->endpos[0], tr->endpos[1], tr->endpos[2] ) - forward * 3.0f;

	DrawSmoke( org, forward, Vector( args->velocity[0], args->velocity[1], args->velocity[2] ), flScale );
}

void GunSmoke_Monster( const struct cl_entity_s *entity, int iAttachment )
{
	if ( !GunSmoke_Enabled() || !entity )
		return;

	if ( entity == gEngfuncs.GetViewModel() || entity->player || entity->index <= gEngfuncs.GetMaxClients() )
		return;

	vec3_t angles, forward, right, up;
	VectorCopy( entity->angles, angles );
	AngleVectors( angles, forward, right, up );
	DrawSmoke( Vector( entity->attachment[iAttachment][0], entity->attachment[iAttachment][1], entity->attachment[iAttachment][2] ), forward, Vector( 0, 0, 0 ), 0.7f );
}
