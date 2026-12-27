//=============================================================================
//
// Purpose: Flashlight per pixel, see world_light.h
//
//=============================================================================
#ifdef _WIN32

#include <GL/glew.h>

#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "com_model.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "ref_params.h"
#include "event_api.h"
#include "dlight.h"
#include "r_efx.h"
#include "pm_defs.h"
#include "Exports.h"
#include "gl_core.h"
#include "world_light.h"
#include "fog.h"

// Look of the lamp
#define LAMP_RIGHT		4.0f		// position relative to the eye
#define LAMP_UP			-6.0f
#define LAMP_AIM		400.0f		// distance where the beam meets the crosshair
#define LAMP_COS_OUTER	0.9272f		// 22 degrees, end of the soft edge
#define LAMP_COS_INNER	0.9903f		// 8 degrees, full brightness
#define LAMP_FALLOFF	350.0f		// half as bright at this distance
#define LAMP_REACH		2000.0f		// no light behind this distance
#define LAMP_BRIGHTNESS	2.0f		// at mod_flashlight 1
static const float LAMP_COLOR[3] = { 1.0f, 0.97f, 0.90f };

#define BOUNCE_DISTANCE	250.0f		// a wall this close throws light back at the weapon
#define BOUNCE_AMOUNT	0.35f

#define CHECK_TIME		1.0f		// seconds between two looks for the world shader
#define MAX_PROGRAMS	1024		// highest program number to look at

// Layout of the block ModFlashlight in gl_shaders/fs_world.frag (std140), in eye space
struct lampdata_t
{
	float	pos[3], brightness;		// brightness 0 = off
	float	dir[3], cosOuter;
	float	color[3], cosInner;
	float	falloff, reach, unused[2];
};

static cvar_t	*mod_flashlight = NULL;

static int		s_iGeneration = 0;		// GLCore_Generation the objects belong to
static GLuint	s_iBuffer = 0;
static GLuint	s_iWorldProgram = 0;	// a program of the engine that reads our block
static int		s_iReload = 0;
static float	s_flNextCheck = 0.0f;

static bool		s_bLampOn = false;		// switched on by the player
static float	s_flBrightness = 0.0f;	// this frame, 0 = no light
static vec3_t	s_vecLamp, s_vecLampDir;	// in the world
static float	s_flBounce = 0.0f;

void WorldLight_Init( void )
{
	mod_flashlight = CVAR_CREATE( "mod_flashlight", "1", FCVAR_ARCHIVE );
}

void WorldLight_VidInit( void )
{
	s_bLampOn = false;
	s_flBrightness = 0.0f;
	s_flNextCheck = 0.0f;
}

void WorldLight_PlayerEffects( int iEffects )
{
	s_bLampOn = ( iEffects & EF_DIMLIGHT ) != 0;
}

//-----------------------------------------------------------------------------
// Does the engine use our world shader? Only looks, changes nothing.
//-----------------------------------------------------------------------------
static bool WorldLight_ReadsLamp( GLuint iProgram )
{
	return glIsProgram( iProgram ) && glGetUniformBlockIndex( iProgram, "ModFlashlight" ) != GL_INVALID_INDEX;
}

static bool WorldLight_ShaderActive( void )
{
	if ( !gEngfuncs.pfnGetCvarFloat( "gl_use_shaders" ) || !gEngfuncs.pfnGetCvarFloat( "sv_allow_shaders" ) )
		return false;

	const float flTime = gEngfuncs.GetAbsoluteTime();
	if ( s_iReload != GLCore_ReloadCount() || flTime >= s_flNextCheck || flTime < s_flNextCheck - CHECK_TIME )
	{
		s_iReload = GLCore_ReloadCount();
		s_flNextCheck = flTime + CHECK_TIME;

		if ( !WorldLight_ReadsLamp( s_iWorldProgram ) )
		{
			s_iWorldProgram = 0;
			for ( GLuint i = 1; i <= MAX_PROGRAMS && !s_iWorldProgram; i++ )
			{
				if ( WorldLight_ReadsLamp( i ) )
					s_iWorldProgram = i;
			}
		}
	}

	return s_iWorldProgram != 0;
}

//-----------------------------------------------------------------------------
// Once per view
//-----------------------------------------------------------------------------
static void WorldLight_PlaceLamp( const struct ref_params_s *pparams )
{
	vec3_t vecEye, vecAngles, forward, right, up;

	if ( CL_IsThirdPerson() || pparams->viewentity > pparams->maxclients )
	{
		// The camera is somewhere else, the lamp stays at the head
		VectorAdd( pparams->simorg, pparams->viewheight, vecEye );
		VectorCopy( pparams->cl_viewangles, vecAngles );
	}
	else
	{
		VectorCopy( pparams->vieworg, vecEye );
		VectorCopy( pparams->viewangles, vecAngles );
	}

	AngleVectors( vecAngles, forward, right, up );
	for ( int i = 0; i < 3; i++ )
	{
		s_vecLamp[i] = vecEye[i] + right[i] * LAMP_RIGHT + up[i] * LAMP_UP;
		s_vecLampDir[i] = vecEye[i] + forward[i] * LAMP_AIM - s_vecLamp[i];
	}
	VectorNormalize( s_vecLampDir );

	// Light thrown back at the weapon
	s_flBounce = 0.0f;
	vec3_t vecEnd;
	VectorMA( vecEye, BOUNCE_DISTANCE, forward, vecEnd );
	pmtrace_t *tr = gEngfuncs.PM_TraceLine( vecEye, vecEnd, PM_TRACELINE_PHYSENTSONLY, 2, -1 );
	if ( tr && !tr->startsolid )
		s_flBounce = BOUNCE_AMOUNT * ( 1.0f - tr->fraction ) * ( 1.0f - tr->fraction );
}

//-----------------------------------------------------------------------------
// The engine makes its own light for the lamp in every frame, no matter what
// HUD_ProcessPlayerState does with EF_DIMLIGHT. It lights walls and whole models.
// Its key is the number of the player: the same key gives the same light again,
// cleared, and we let it end at once.
//-----------------------------------------------------------------------------
static void WorldLight_StopEngineLamp( void )
{
	cl_entity_t *player = gEngfuncs.GetLocalPlayer();
	dlight_t *dl = player ? gEngfuncs.pEfxAPI->CL_AllocDlight( player->index ) : NULL;
	if ( dl )
		dl->die = 0.0f;
}

void WorldLight_Update( const struct ref_params_s *pparams )
{
	s_flBrightness = 0.0f;

	if ( !GLCore_Ready() || !GLEW_VERSION_3_1 )
		return;

	GLint iOldBuffer = 0;
	glGetIntegerv( GL_UNIFORM_BUFFER_BINDING, &iOldBuffer );

	if ( s_iGeneration != GLCore_Generation() )
	{
		s_iGeneration = GLCore_Generation();
		s_iWorldProgram = 0;
		s_flNextCheck = 0.0f;
		glGenBuffers( 1, &s_iBuffer );
	}

	const bool bActive = mod_flashlight->value > 0.0f && WorldLight_ShaderActive();

	// The buffer always stays bound, the shader must never read an empty place
	lampdata_t data;
	memset( &data, 0, sizeof( data ) );

	if ( bActive && s_bLampOn && !pparams->spectator && !g_iUser1 && !pparams->intermission )
	{
		s_flBrightness = LAMP_BRIGHTNESS * min( mod_flashlight->value, 3.0f );
		WorldLight_PlaceLamp( pparams );
		WorldLight_StopEngineLamp();

		// World to eye space of OpenGL: x right, y up, z backwards
		vec3_t forward, right, up, vecLocal;
		AngleVectors( pparams->viewangles, forward, right, up );
		VectorSubtract( s_vecLamp, pparams->vieworg, vecLocal );

		data.pos[0] = DotProduct( vecLocal, right );
		data.pos[1] = DotProduct( vecLocal, up );
		data.pos[2] = -DotProduct( vecLocal, forward );
		data.dir[0] = DotProduct( s_vecLampDir, right );
		data.dir[1] = DotProduct( s_vecLampDir, up );
		data.dir[2] = -DotProduct( s_vecLampDir, forward );
		VectorCopy( LAMP_COLOR, data.color );
		data.brightness = s_flBrightness;
		data.cosOuter = LAMP_COS_OUTER;
		data.cosInner = LAMP_COS_INNER;
		data.falloff = LAMP_FALLOFF;
		data.reach = LAMP_REACH;
	}

	glBindBuffer( GL_UNIFORM_BUFFER, s_iBuffer );
	glBufferData( GL_UNIFORM_BUFFER, sizeof( data ), &data, GL_STREAM_DRAW );
	glBindBufferBase( GL_UNIFORM_BUFFER, WORLD_LIGHT_BINDING, s_iBuffer );
	glBindBuffer( GL_UNIFORM_BUFFER, iOldBuffer );
}

//-----------------------------------------------------------------------------
// Models per pixel: own shader while the engine draws them
//-----------------------------------------------------------------------------
static GLuint	s_iModelProgram = 0;
static GLint	s_iModelFog = -1;
static int		s_iModelGeneration = 0;
static int		s_iModelReload = 0;
static GLint	s_iEngineProgram = 0;
static bool		s_bModelBound = false;

// Loads again after mod_reloadshaders. A broken file keeps the last working version.
static void WorldLight_LoadModelProgram( void )
{
	const bool bNewContext = s_iModelGeneration != GLCore_Generation();
	if ( !bNewContext && s_iModelReload == GLCore_ReloadCount() )
		return;

	if ( bNewContext )
		s_iModelProgram = 0;
	s_iModelGeneration = GLCore_Generation();
	s_iModelReload = GLCore_ReloadCount();

	const GLuint iNew = GLCore_LoadProgram( "gl_shaders/vs_model.vert", "gl_shaders/fs_model.frag" );
	if ( !iNew )
		return;

	const GLuint iBlock = glGetUniformBlockIndex( iNew, "ModModelLight" );
	if ( iBlock == GL_INVALID_INDEX )
	{
		gEngfuncs.Con_Printf( "Shader gl_shaders/fs_model.frag: block ModModelLight is missing\n" );
		glDeleteProgram( iNew );
		return;
	}
	glUniformBlockBinding( iNew, iBlock, WORLD_LIGHT_BINDING );

	glDeleteProgram( s_iModelProgram );
	s_iModelProgram = iNew;
	Fog_SetupProgram( iNew );
	s_iModelFog = glGetUniformLocation( iNew, "u_FogMode" );	// u_Texture stays 0, the first unit
}

// The weapon is right next to the lamp, the cone would only burn it out.
// Glowing models do not reflect light.
static bool WorldLight_PerPixel( const struct cl_entity_s *entity, int iRenderMode )
{
	if ( ( s_flBrightness <= 0.0f && !Fog_Active() ) || !entity || entity == gEngfuncs.GetViewModel() )
		return false;

	if ( iRenderMode != kRenderNormal && iRenderMode != kRenderTransTexture && iRenderMode != kRenderTransAlpha )
		return false;

	WorldLight_LoadModelProgram();
	return s_iModelProgram != 0;
}

void WorldLight_BeginModel( const struct cl_entity_s *entity, int iRenderMode )
{
	s_bModelBound = WorldLight_PerPixel( entity, iRenderMode );
	if ( !s_bModelBound )
		return;

	int iFog = 0;
	if ( Fog_Active() )
		iFog = 4;	// also for transparent models, there the engine switches its fog off
	else if ( glIsEnabled( GL_FOG ) )
	{
		GLint iMode = GL_LINEAR;
		glGetIntegerv( GL_FOG_MODE, &iMode );
		iFog = ( iMode == GL_EXP ) ? 2 : ( iMode == GL_EXP2 ) ? 3 : 1;
	}

	glGetIntegerv( GL_CURRENT_PROGRAM, &s_iEngineProgram );
	glUseProgram( s_iModelProgram );
	glUniform1i( s_iModelFog, iFog );
}

void WorldLight_EndModel( void )
{
	if ( s_bModelBound )
		glUseProgram( s_iEngineProgram );
	s_bModelBound = false;
}

//-----------------------------------------------------------------------------
// Models as a whole, with one direction and colour: the weapon, and all
// models if the shader for them does not work
//-----------------------------------------------------------------------------

// Same formula as in gl_shaders/fs_world.frag. flRadius makes the cone wider,
// so that a model gets light as soon as the beam touches it.
static float WorldLight_At( const float *point, float flRadius )
{
	vec3_t vecDelta;
	VectorSubtract( point, s_vecLamp, vecDelta );

	const float flDistance = max( Length( vecDelta ), 1.0f );
	if ( flDistance >= LAMP_REACH )
		return 0.0f;

	const float flAlong = DotProduct( vecDelta, s_vecLampDir );
	const float flAside = max( sqrtf( max( flDistance * flDistance - flAlong * flAlong, 0.0f ) ) - flRadius, 0.0f );
	if ( flAlong <= 0.0f )
		return 0.0f;

	const float flCos = flAlong / sqrtf( flAlong * flAlong + flAside * flAside );
	float t = min( max( ( flCos - LAMP_COS_OUTER ) / ( LAMP_COS_INNER - LAMP_COS_OUTER ), 0.0f ), 1.0f );
	t = t * t * ( 3.0f - 2.0f * t );

	const float d = flDistance / LAMP_FALLOFF;
	const float r = flDistance / LAMP_REACH;
	const float flFade = 1.0f - r * r * r * r;
	return t * flFade * flFade / ( 1.0f + d * d );
}

void WorldLight_Model( const struct cl_entity_s *entity, struct alight_s *plight )
{
	if ( s_flBrightness <= 0.0f || !entity || WorldLight_PerPixel( entity, entity->curstate.rendermode ) )
		return;

	float flLight = 0.0f;
	vec3_t vecDir;		// the way the light flies

	if ( entity == gEngfuncs.GetViewModel() )
	{
		flLight = s_flBounce;
		VectorScale( s_vecLampDir, -1.0f, vecDir );
	}
	else
	{
		// Several heights, the origin of a monster is at its feet
		const int NUM_POINTS = 5;
		const float flBottom = entity->curstate.mins[2];
		const float flHeight = entity->curstate.maxs[2] - flBottom;
		const float flRadius = max( ( entity->curstate.maxs[0] - entity->curstate.mins[0] ) * 0.5f, 4.0f );
		float flBest = 0.0f, flSum = 0.0f;
		vec3_t vecPoint;

		for ( int i = 0; i < NUM_POINTS; i++ )
		{
			VectorCopy( entity->origin, vecPoint );
			vecPoint[2] += flBottom + flHeight * ( i + 0.5f ) / NUM_POINTS;
			const float flPoint = WorldLight_At( vecPoint, flRadius );
			flBest = max( flBest, flPoint );
			flSum += flPoint;
		}
		flLight = 0.5f * ( flBest + flSum / NUM_POINTS );

		VectorCopy( entity->origin, vecPoint );
		vecPoint[2] += flBottom + flHeight * 0.5f;
		VectorSubtract( vecPoint, s_vecLamp, vecDir );
		if ( VectorNormalize( vecDir ) == 0.0f )
			VectorCopy( s_vecLampDir, vecDir );
	}

	flLight = min( flLight * s_flBrightness, 1.0f ) * 255.0f;
	if ( flLight < 1.0f )
		return;

	// Add both lights: opposite directions cancel out and become ambient light
	const float flOld = (float)( plight->ambientlight + plight->shadelight );
	vec3_t vecSum;
	for ( int i = 0; i < 3; i++ )
	{
		vecSum[i] = plight->plightvec[i] * plight->shadelight + vecDir[i] * flLight;
		plight->color[i] = ( plight->color[i] * flOld + LAMP_COLOR[i] * flLight ) / ( flOld + flLight );
	}

	const float flShade = VectorNormalize( vecSum );
	const float flAmbient = plight->ambientlight + ( plight->shadelight + flLight - flShade ) * 0.5f;
	if ( flShade > 0.0f )
		VectorCopy( vecSum, plight->plightvec );

	// Limits of the engine
	plight->ambientlight = (int)min( flAmbient, 128.0f );
	plight->shadelight = (int)min( flShade, 255.0f - plight->ambientlight );
}

#endif // _WIN32
