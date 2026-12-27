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
#include "screenfade.h"
#include "screen_fx.h"

#define TWO_PI			6.2831853f
#define WATER_IN		0.35f		// seconds
#define WATER_OUT		0.6f
#define TINT_TIME		0.5f		// from one liquid to another
#define MAX_STEP		0.5f		// a longer frame is a jump in time

// Hits. Rises softly and fades slowly, so that fast hits become one steady effect and never flash.
#define PAIN_RISE		0.07f		// time constants in seconds
#define PAIN_FADE		0.45f
#define PAIN_DAMAGE		50.0f		// health lost for the full effect
#define PAIN_MIN		0.25f		// smallest hit
#define PAIN_SLOW_MAX	0.35f		// poison, radiation, drowning
#define ARMOR_DAMAGE	60.0f		// lost armor for the full shift of colours
#define ARMOR_MAX		0.5f

#define WEAK_HEALTH		30.0f		// starts here, full at WEAK_FULL
#define WEAK_FULL		5.0f
#define WEAK_TIME		1.5f
#define DEATH_TIME		4.0f

// Not too strong, the fog of the engine already has the colour of the liquid
static const float TINT_WATER[3] = { 0.70f, 1.00f, 1.08f };
static const float TINT_SLIME[3] = { 0.88f, 1.06f, 0.60f };
static const float TINT_LAVA[3] = { 1.15f, 0.72f, 0.55f };

// Radians per second. Different, so that the pattern does not repeat.
static const float WAVE_SPEED[4] = { 1.1f, 1.7f, 0.9f, 1.4f };

static cvar_t		*mod_underwater = NULL;
static cvar_t		*mod_sharpen = NULL;
static cvar_t		*mod_painfx = NULL;
static cvar_t		*mod_deathfx = NULL;

static screenfx_t	s_Frame;
static float		s_flLastTime = 0.0f;
static bool			s_bSnap = true;				// no fades, the game was just loaded
static bool			s_bNewView = true;			// the inset window of spectators comes second
static int			s_iContents = CONTENTS_EMPTY;	// at the eyes
static float		s_flWaterFade = 0.0f;

static bool			s_bOwnEyes = false;			// not a camera, not another player
static int			s_iHealth = 100;
static float		s_flPain = 0.0f, s_flPainGoal = 0.0f;
static float		s_flShift = 0.0f, s_flShiftGoal = 0.0f;
static float		s_flWeak = 0.0f;
static float		s_flDeath = 0.0f;

void ScreenFX_Init( void )
{
	mod_underwater = CVAR_CREATE( "mod_underwater", "1", FCVAR_ARCHIVE );
	mod_sharpen = CVAR_CREATE( "mod_sharpen", "0.4", FCVAR_ARCHIVE );
	mod_painfx = CVAR_CREATE( "mod_painfx", "1", FCVAR_ARCHIVE );
	mod_deathfx = CVAR_CREATE( "mod_deathfx", "1", FCVAR_ARCHIVE );
	memset( &s_Frame, 0, sizeof( s_Frame ) );
}

void ScreenFX_VidInit( void )
{
	s_iContents = CONTENTS_EMPTY;
	s_bSnap = true;
	s_bNewView = true;

	// The server sends the health again after loading
	s_iHealth = 100;
	s_bOwnEyes = false;
	s_flPain = s_flPainGoal = s_flShift = s_flShiftGoal = s_flWeak = s_flDeath = 0.0f;
}

void ScreenFX_View( const struct ref_params_s *pparams )
{
	// While paused the view is not calculated again
	if ( pparams->paused || !s_bNewView )
		return;
	s_bNewView = false;
	s_bOwnEyes = !pparams->intermission && !g_iUser1 && pparams->viewentity <= pparams->maxclients;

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

//-----------------------------------------------------------------------------
// Damage and health
//-----------------------------------------------------------------------------
static void AddHit( float &flGoal, float flHit, float flMax )
{
	// Many hits get close to the limit, but never above it
	if ( flGoal < flMax )
		flGoal += min( flHit, flMax ) * ( 1.0f - flGoal / flMax );
}

void ScreenFX_Damage( int iArmor, int iHealth, long bitsDamage )
{
	if ( iArmor <= 0 && iHealth <= 0 )
		return;

	// The engine already covers the screen with a colour
	float flScale = 1.0f;
	screenfade_t fade;
	memset( &fade, 0, sizeof( fade ) );
	gEngfuncs.pfnGetScreenFade( &fade );
	if ( fade.fadealpha > 0 && max( fade.fadeEnd, fade.fadeReset ) > gEngfuncs.GetClientTime() )
		flScale = 0.5f;

	if ( iHealth > 0 )
	{
		// The flags of slow damage stay set while it lasts, a bullet may come on top
		const bool bSlow = ( bitsDamage & DMG_TIMEBASED ) && iHealth <= 10 && iArmor <= 0;
		const float flHit = PAIN_MIN + ( 1.0f - PAIN_MIN ) * min( iHealth / PAIN_DAMAGE, 1.0f );
		AddHit( s_flPainGoal, flHit * flScale, bSlow ? PAIN_SLOW_MAX : 1.0f );
		if ( !bSlow )
			AddHit( s_flShiftGoal, flHit * flScale, 1.0f );
	}
	if ( iArmor > 0 )
		AddHit( s_flShiftGoal, ( 0.15f + iArmor / ARMOR_DAMAGE ) * flScale, ARMOR_MAX );
}

void ScreenFX_Health( int iHealth )
{
	s_iHealth = iHealth;
}

// Same curve at every frame rate: flGoal falls, flValue follows it
static void FollowHit( float &flValue, float &flGoal, float flStep )
{
	const float flFall = expf( -flStep / PAIN_FADE );
	const float flFollow = expf( -flStep / PAIN_RISE );

	// Exact solution of both movements at once
	const float k = PAIN_FADE / ( PAIN_FADE - PAIN_RISE );
	flValue = flValue * flFollow + flGoal * k * ( flFall - flFollow );
	flGoal *= flFall;

	// Less than a colour step: really off
	if ( flValue < 0.002f && flGoal < 0.002f )
		flValue = flGoal = 0.0f;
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

static void ScreenFX_Body( float flStep )
{
	FollowHit( s_flPain, s_flPainGoal, flStep );
	FollowHit( s_flShift, s_flShiftGoal, flStep );

	const bool bDead = s_iHealth <= 0;
	const float flWeak = bDead || !s_bOwnEyes ? 0.0f : min( max( ( WEAK_HEALTH - s_iHealth ) / ( WEAK_HEALTH - WEAK_FULL ), 0.0f ), 1.0f );
	s_flWeak = Approach( s_flWeak, flWeak, flStep / WEAK_TIME );

	// Alive again: over at once
	s_flDeath = bDead ? Approach( s_flDeath, 1.0f, flStep / DEATH_TIME ) : 0.0f;

	const float flPainFX = s_bOwnEyes ? min( max( mod_painfx->value, 0.0f ), 2.0f ) : 0.0f;
	const float flDeathFX = s_bOwnEyes ? min( max( mod_deathfx->value, 0.0f ), 2.0f ) : 0.0f;
	s_Frame.flPain = s_flPain * flPainFX;
	s_Frame.flShift = s_flShift * flPainFX;
	s_Frame.flWeak = s_flWeak * flPainFX;
	s_Frame.flDeath = s_flDeath * s_flDeath * ( 3.0f - 2.0f * s_flDeath ) * flDeathFX;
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
	ScreenFX_Body( flStep );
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
