//=============================================================================
//
// Purpose: Strength of the image effects, see screen_fx.h
//
// Under water the engine itself only draws fog in the colour of the liquid.
//
//=============================================================================
#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "com_model.h"
#include "cl_entity.h"
#include "ref_params.h"
#include "screen_fx.h"

#define TWO_PI			6.2831853f
#define WATER_IN		0.35f		// seconds
#define WATER_OUT		0.6f
#define TINT_TIME		0.5f		// from one liquid to another
#define MAX_STEP		0.5f		// a longer frame is a jump in time

// Not too strong, the fog of the engine already has the colour of the liquid
static const float TINT_WATER[3] = { 0.70f, 1.00f, 1.08f };
static const float TINT_SLIME[3] = { 0.88f, 1.06f, 0.60f };
static const float TINT_LAVA[3] = { 1.15f, 0.72f, 0.55f };

// Radians per second. Different, so that the pattern does not repeat.
static const float WAVE_SPEED[4] = { 1.1f, 1.7f, 0.9f, 1.4f };

static cvar_t		*mod_underwater = NULL;
static cvar_t		*mod_sharpen = NULL;

static screenfx_t	s_Frame;
static float		s_flLastTime = 0.0f;
static bool			s_bSnap = true;				// no fades, the game was just loaded
static bool			s_bNewView = true;			// the inset window of spectators comes second
static int			s_iContents = CONTENTS_EMPTY;	// at the eyes
static float		s_flWaterFade = 0.0f;

void ScreenFX_Init( void )
{
	mod_underwater = CVAR_CREATE( "mod_underwater", "1", FCVAR_ARCHIVE );
	mod_sharpen = CVAR_CREATE( "mod_sharpen", "0.4", FCVAR_ARCHIVE );
	memset( &s_Frame, 0, sizeof( s_Frame ) );
}

void ScreenFX_VidInit( void )
{
	s_iContents = CONTENTS_EMPTY;
	s_bSnap = true;
	s_bNewView = true;
}

void ScreenFX_View( const struct ref_params_s *pparams )
{
	// While paused the view is not calculated again
	if ( pparams->paused || !s_bNewView )
		return;
	s_bNewView = false;

	if ( pparams->onlyClientDraw )	// overview map
	{
		s_iContents = CONTENTS_EMPTY;
		return;
	}

	vec3_t vecEye;
	VectorCopy( pparams->vieworg, vecEye );

	// trigger_camera: the engine moves the view after us
	if ( pparams->viewentity > pparams->maxclients )
	{
		cl_entity_t *pCamera = gEngfuncs.GetEntityByIndex( pparams->viewentity );
		if ( pCamera )
			VectorCopy( pCamera->origin, vecEye );
	}

	s_iContents = gEngfuncs.PM_PointContents( vecEye, NULL );
}

static float Approach( float flValue, float flTarget, float flStep )
{
	if ( flValue < flTarget )
		return min( flValue + flStep, flTarget );
	return max( flValue - flStep, flTarget );
}

static void ScreenFX_Water( float flStep )
{
	const float *pTint = NULL;
	if ( s_iContents == CONTENTS_SLIME )
		pTint = TINT_SLIME;
	else if ( s_iContents == CONTENTS_LAVA )
		pTint = TINT_LAVA;
	else if ( s_iContents == CONTENTS_WATER )
		pTint = TINT_WATER;

	// Coming from the air there is no old colour to fade from
	if ( pTint )
	{
		const bool bNew = s_bSnap || s_flWaterFade <= 0.0f;
		for ( int i = 0; i < 3; i++ )
			s_Frame.vecTint[i] = bNew ? pTint[i] : Approach( s_Frame.vecTint[i], pTint[i], 0.5f * flStep / TINT_TIME );
	}

	const float flTarget = pTint ? 1.0f : 0.0f;
	if ( s_bSnap )
		s_flWaterFade = flTarget;
	else
		s_flWaterFade = Approach( s_flWaterFade, flTarget, flStep / ( pTint ? WATER_IN : WATER_OUT ) );

	const float flSoft = s_flWaterFade * s_flWaterFade * ( 3.0f - 2.0f * s_flWaterFade );
	s_Frame.flWater = flSoft * min( max( mod_underwater->value, 0.0f ), 2.0f );

	for ( int i = 0; i < 4; i++ )
		s_Frame.flPhase[i] = fmodf( s_Frame.flPhase[i] + WAVE_SPEED[i] * flStep, TWO_PI );
}

void ScreenFX_Update( float flTime )
{
	float flStep = flTime - s_flLastTime;
	s_flLastTime = flTime;
	s_bNewView = true;

	if ( flStep < 0.0f || flStep > MAX_STEP )
	{
		flStep = 0.0f;
		s_bSnap = true;
	}

	ScreenFX_Water( flStep );
	s_Frame.flSharpen = min( max( mod_sharpen->value, 0.0f ), 1.0f );
	s_bSnap = false;
}

bool ScreenFX_InWater( void )
{
	return s_iContents <= CONTENTS_WATER && s_iContents >= CONTENTS_LAVA;
}

const screenfx_t &ScreenFX_Get( void )
{
	return s_Frame;
}
