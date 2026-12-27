//=============================================================================
//
// Purpose: Weapon model feel: sway, landing and recoil, see view_feel.h
//
// Everything hangs on damped springs that pull back to zero. They run in small
// fixed steps, so the feel does not depend on the frame rate.
//
//=============================================================================
#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "ref_params.h"
#include "in_defs.h" // PITCH YAW ROLL
#include "Exports.h"
#include "pm_shared.h"
#include "view_feel.h"

// Leaning around corners
#define LEAN_ROLL			8.0f	// degrees

// Sway while looking around
#define SWAY_AMOUNT			0.22f	// part of the turn the weapon lags behind
#define SWAY_MAX			4.0f	// degrees
#define SWAY_SPEED			12.0f	// spring, higher = stiffer
#define SWAY_DAMPING		0.6f	// 1 = no bounce

// Leaning while moving, at MOVE_FULLSPEED
#define MOVE_FULLSPEED		320.0f
#define MOVE_ROLL			2.0f	// degrees
#define MOVE_OFFSET			0.4f	// units
#define MOVE_SPEED			9.0f
#define MOVE_DAMPING		0.9f

// Jumping and landing
#define JUMP_OFFSET			0.003f	// units per unit/s of vertical speed
#define JUMP_MAX			1.0f	// units
#define LAND_KICK			0.07f	// spring speed per unit/s of falling speed
#define LAND_MAXSPEED		600.0f

// Recoil
#define KICK_SPEED			14.0f	// lower = slower return
#define KICK_DAMPING		0.6f
#define KICK_PEAK			0.5f	// a spring with this damping reaches 0.5 * speed / KICK_SPEED
#define KICK_MAXBACK		6.0f	// units, before mod_recoil
#define KICK_MAXUP			12.0f	// degrees, before mod_recoil
#define KICK_LIMITBACK		9.0f	// units, after mod_recoil: keeps the model in front of the eye
#define KICK_LIMITUP		20.0f	// degrees, after mod_recoil

#define STEP_TIME			0.004f

struct spring_t
{
	float x;	// position
	float v;	// speed

	void Reset( void ) { x = v = 0.0f; }

	void Step( float flTarget, float flSpeed, float flDamping, float dt )
	{
		v += ( ( flTarget - x ) * flSpeed * flSpeed - 2.0f * flDamping * flSpeed * v ) * dt;
		x += v * dt;
	}

	void Limit( float flMax )
	{
		if ( x > flMax || x < -flMax )
		{
			x = x > 0.0f ? flMax : -flMax;
			if ( v * x > 0.0f )
				v = 0.0f;
		}
	}
};

static cvar_t	*mod_sway = NULL;
static cvar_t	*mod_recoil = NULL;

static spring_t	s_SwayPitch, s_SwayYaw;
static spring_t	s_MoveSide, s_MoveForward, s_MoveUp;
static spring_t	s_KickBack, s_KickUp, s_KickSide;

static bool		s_bValid = false;
static float	s_flLastTime = 0;
static float	s_flLastPitch = 0;
static float	s_flLastYaw = 0;
static float	s_flLastFall = 0;
static int		s_iLastOnGround = 0;

static float Clamped( float flValue, float flMin, float flMax )
{
	return flValue < flMin ? flMin : ( flValue > flMax ? flMax : flValue );
}

static float AngleDelta( float flTo, float flFrom )
{
	float d = fmodf( flTo - flFrom, 360.0f );
	if ( d > 180.0f )
		d -= 360.0f;
	else if ( d < -180.0f )
		d += 360.0f;
	return d;
}

void ViewFeel_Init( void )
{
	mod_sway = CVAR_CREATE( "mod_sway", "1", FCVAR_ARCHIVE );
	mod_recoil = CVAR_CREATE( "mod_recoil", "1", FCVAR_ARCHIVE );
}

static void ViewFeel_Reset( void )
{
	s_SwayPitch.Reset();
	s_SwayYaw.Reset();
	s_MoveSide.Reset();
	s_MoveForward.Reset();
	s_MoveUp.Reset();
	s_KickBack.Reset();
	s_KickUp.Reset();
	s_KickSide.Reset();
}

void ViewFeel_Kick( float flBack, float flUp )
{
	const float flImpulse = KICK_SPEED / KICK_PEAK;
	s_KickBack.v += flBack * flImpulse;
	s_KickUp.v += flUp * flImpulse;
	s_KickSide.v += flUp * gEngfuncs.pfnRandomFloat( -0.3f, 0.3f ) * flImpulse;
}

// pm_shared has already moved the eyes sideways, tilt the view and the weapon to match
static void ViewFeel_Lean( struct ref_params_s *pparams, struct cl_entity_s *view )
{
	vec3_t angles, forward, right, up;

	if ( pparams->viewentity > pparams->maxclients )
		return;

	VectorClear( angles );
	angles[YAW] = pparams->cl_viewangles[YAW];
	AngleVectors( angles, forward, right, up );

	const float flSide = pparams->viewheight[0] * right[0] + pparams->viewheight[1] * right[1];
	const float flRoll = Clamped( flSide / PLAYER_LEAN_DISTANCE, -1.0f, 1.0f ) * LEAN_ROLL;

	if ( !CL_IsThirdPerson() )
		pparams->viewangles[ROLL] += flRoll;
	view->angles[ROLL] += flRoll;
}

void ViewFeel_Apply( struct ref_params_s *pparams, struct cl_entity_s *view )
{
	if ( view )
		ViewFeel_Lean( pparams, view );

	if ( !view || !mod_sway || !mod_recoil )
		return;

	const float flPitch = pparams->cl_viewangles[PITCH];
	const float flYaw = pparams->cl_viewangles[YAW];
	const float flTurnPitch = AngleDelta( flPitch, s_flLastPitch );
	const float flTurnYaw = AngleDelta( flYaw, s_flLastYaw );
	const float flSide = DotProduct( pparams->simvel, pparams->right ) / MOVE_FULLSPEED;
	const float flForward = DotProduct( pparams->simvel, pparams->forward ) / MOVE_FULLSPEED;
	float dt = pparams->time - s_flLastTime;

	// New map, loaded game or teleport: start calm
	if ( !s_bValid || dt < 0.0f || dt > 0.5f || fabs( flTurnPitch ) > 60.0f || fabs( flTurnYaw ) > 60.0f )
	{
		ViewFeel_Reset();
		s_bValid = true;
		dt = 0.0f;
	}
	else
	{
		// The weapon stays behind the turn. Its pitch counts the other way round.
		s_SwayYaw.x -= flTurnYaw * SWAY_AMOUNT;
		s_SwayPitch.x += flTurnPitch * SWAY_AMOUNT;

		if ( pparams->onground && !s_iLastOnGround && s_flLastFall < 0.0f )
			s_MoveUp.v += max( s_flLastFall, -LAND_MAXSPEED ) * LAND_KICK;
	}

	s_flLastTime = pparams->time;
	s_flLastPitch = flPitch;
	s_flLastYaw = flYaw;
	s_flLastFall = pparams->simvel[2];
	s_iLastOnGround = pparams->onground;

	const float flUpTarget = pparams->onground ? 0.0f : Clamped( -pparams->simvel[2] * JUMP_OFFSET, -JUMP_MAX, JUMP_MAX );

	while ( dt > 0.0f )
	{
		const float flStep = min( dt, STEP_TIME );
		dt -= flStep;

		s_SwayPitch.Limit( SWAY_MAX );
		s_SwayYaw.Limit( SWAY_MAX );
		s_SwayPitch.Step( 0.0f, SWAY_SPEED, SWAY_DAMPING, flStep );
		s_SwayYaw.Step( 0.0f, SWAY_SPEED, SWAY_DAMPING, flStep );

		s_MoveSide.Step( Clamped( flSide, -1.0f, 1.0f ), MOVE_SPEED, MOVE_DAMPING, flStep );
		s_MoveForward.Step( Clamped( flForward, -1.0f, 1.0f ), MOVE_SPEED, MOVE_DAMPING, flStep );
		s_MoveUp.Step( flUpTarget, SWAY_SPEED, SWAY_DAMPING, flStep );

		s_KickBack.Step( 0.0f, KICK_SPEED, KICK_DAMPING, flStep );
		s_KickUp.Step( 0.0f, KICK_SPEED, KICK_DAMPING, flStep );
		s_KickSide.Step( 0.0f, KICK_SPEED, KICK_DAMPING, flStep );
		s_KickBack.Limit( KICK_MAXBACK );
		s_KickUp.Limit( KICK_MAXUP );
		s_KickSide.Limit( KICK_MAXUP );
	}

	const float flSway = Clamped( mod_sway->value, 0.0f, 3.0f );
	const float flRecoil = Clamped( mod_recoil->value, 0.0f, 3.0f );

	const float flKickBack = Clamped( s_KickBack.x * flRecoil, -KICK_LIMITBACK, KICK_LIMITBACK );
	const float flKickUp = Clamped( s_KickUp.x * flRecoil, -KICK_LIMITUP, KICK_LIMITUP );

	view->angles[PITCH] += s_SwayPitch.x * flSway + flKickUp;
	view->angles[YAW] += s_SwayYaw.x * flSway + s_KickSide.x * flRecoil;
	view->angles[ROLL] += s_MoveSide.x * MOVE_ROLL * flSway;

	const float flOffsetForward = -s_MoveForward.x * MOVE_OFFSET * flSway - flKickBack;
	const float flOffsetRight = -s_MoveSide.x * MOVE_OFFSET * flSway;
	const float flOffsetUp = s_MoveUp.x * flSway;

	for ( int i = 0; i < 3; i++ )
	{
		view->origin[i] += pparams->forward[i] * flOffsetForward
			+ pparams->right[i] * flOffsetRight
			+ pparams->up[i] * flOffsetUp;
	}
}
