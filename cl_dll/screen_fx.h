//=============================================================================
//
// Purpose: Decides how strong the image effects are that depend on the game
// (eyes under water). Knows nothing about OpenGL, gl_post.cpp draws them.
//
//=============================================================================
#ifndef SCREEN_FX_H
#define SCREEN_FX_H

struct ref_params_s;

struct screenfx_t
{
	float	flWater;		// 0 = off, 1 = normal strength, soft while diving in and out
	float	vecTint[3];		// colour of the liquid
	float	flPhase[4];		// of the waves, 0 to 2 pi
	float	flSharpen;		// 0 = off to 1
};

void ScreenFX_Init( void );
void ScreenFX_VidInit( void );

// From V_CalcRefdef: where are the eyes?
void ScreenFX_View( const struct ref_params_s *pparams );

// Once per frame, before the picture is drawn
void ScreenFX_Update( float flTime );

const screenfx_t &ScreenFX_Get( void );

// The eyes are in a liquid
bool ScreenFX_InWater( void );

#endif // SCREEN_FX_H
