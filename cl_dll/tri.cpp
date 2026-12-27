//========= Copyright © 1996-2002, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================

// Triangle rendering, if any

#include "hud.h"
#include "cl_util.h"

// Triangle rendering apis are in gEngfuncs.pTriAPI

#include "const.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "triangleapi.h"
#include "Exports.h"

#include "particleman.h"
#include "tri.h"
#include "gl_core.h"
#include "water_surface.h"
#include "rain_fx.h"
#include "fog.h"
#include "impact_fx.h"
#include "explosion_fx.h"
#include "blood_fx.h"
#include "mod_particle.h"
extern IParticleMan *g_pParticleMan;

/*
=================
HUD_DrawNormalTriangles

Non-transparent triangles-- add them here
=================
*/
void CL_DLLEXPORT HUD_DrawNormalTriangles( void )
{
//	RecClDrawNormalTriangles();

	GLCore_Probe( "HUD_DrawNormalTriangles" );
	Fog_DrawSky();
	WaterSurface_DrawNormal();

	gHUD.m_Spectator.DrawOverview();
}

#if defined( _TFC )
void RunEventList( void );
#endif

/*
=================
HUD_DrawTransparentTriangles

Render any triangles with transparent rendermode needs here
=================
*/
void CL_DLLEXPORT HUD_DrawTransparentTriangles( void )
{
//	RecClDrawTransparentTriangles();

	GLCore_Probe( "HUD_DrawTransparentTriangles" );
	WaterSurface_DrawTransparent();

#if defined( _TFC )
	RunEventList();
#endif

	ImpactFX_DrawQueue();
	ExplosionFX_DrawQueue();
	BloodFX_DrawQueue();

	if ( g_pParticleMan )
	{
		 g_pParticleMan->Update();
		 ModParticle_Updated();
	}

	RainFX_Draw();
	Fog_EndTransparent();
}
