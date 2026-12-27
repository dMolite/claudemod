//=============================================================================
//
// Purpose: Fog of the weather, see fog.h
//
//=============================================================================
#ifdef _WIN32
#include <GL/glew.h>
#endif

#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "ref_params.h"
#include "com_model.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "triangleapi.h"
#include "pm_shared.h"
#include "gl_core.h"
#include "weather.h"
#include "fog_map.h"
#include "fog.h"

#define FOG_HIDDEN		2.0f	// exp( -2 * 2 ) = 2 % are left at the end, same number in the shaders
#define MAX_FADED		512

#define FOG_BINDING		13		// of the block ModFog, same number in fs_world.frag
#define FOG_TEXTURE		15		// texture unit of modFogMap, the engine uses only the first ones

struct faded_t
{
	cl_entity_t	*ent;
	int			iAmount;	// before
	int			iFaded;
};

static cvar_t	*gl_fog = NULL;
static bool		s_bActive = false;
static float	s_flStart = 0.0f, s_flEnd = 1.0f;
static float	s_Color[3];			// 0 to 1
static vec3_t	s_vecEye, s_vecForward;

static CFogMap	s_Map;
static bool		s_bNewMap = true, s_bUpload = true;

static faded_t	s_Faded[MAX_FADED];
static int		s_iFaded = 0;

void Fog_VidInit( void )
{
	// The list may point to entities of the old map
	s_iFaded = 0;
	s_bNewMap = true;
}

bool Fog_Active( void )
{
	return s_bActive;
}

//-----------------------------------------------------------------------------
// Values for this frame
//-----------------------------------------------------------------------------
static void Fog_SetState( const float *color )
{
#ifdef _WIN32
	// The engine sets the same, but only after the world
	const float flColor[4] = { color[0], color[1], color[2], 1.0f };
	glFogfv( GL_FOG_COLOR, flColor );
	glFogf( GL_FOG_START, s_flStart );
	glFogf( GL_FOG_END, s_flEnd );
	glFogf( GL_FOG_DENSITY, FOG_HIDDEN / s_flEnd );
#endif
}

static void Fog_LoadMap( void )
{
	const char *pszLevel = gEngfuncs.pfnGetLevelName();
	if ( !pszLevel || !pszLevel[0] )
		return;
	s_bNewMap = false;
	s_bUpload = true;

	int iLength = 0;
	byte *pFile = gEngfuncs.COM_LoadFile( (char *)pszLevel, 5, &iLength );
	if ( !s_Map.Load( pFile, iLength ) )
		gEngfuncs.Con_Printf( "Fog: cannot read %s, fog is also in rooms\n", pszLevel );
	if ( pFile )
		gEngfuncs.COM_FreeFile( pFile );
}

#ifdef _WIN32

// Layout of the block ModFog in the shaders (std140)
struct fogdata_t
{
	float	toWorld[3][4];
	float	grid[4];
};

static GLuint	s_iMapTexture = 0, s_iBuffer = 0;
static int		s_iMapGeneration = 0;

// The map and the place of the eye for the shaders. Both stay bound, the engine
// draws the world with them.
static void Fog_SendMap( struct ref_params_s *pparams )
{
	if ( !GLCore_Ready() || !GLEW_VERSION_3_1 )
		return;

	GLint iOldBuffer = 0, iOldUnit = GL_TEXTURE0;
	glGetIntegerv( GL_UNIFORM_BUFFER_BINDING, &iOldBuffer );
	glGetIntegerv( GL_ACTIVE_TEXTURE, &iOldUnit );

	if ( s_iMapGeneration != GLCore_Generation() )
	{
		s_iMapGeneration = GLCore_Generation();
		glGenTextures( 1, &s_iMapTexture );
		glGenBuffers( 1, &s_iBuffer );
		s_bUpload = true;
	}

	glActiveTexture( GL_TEXTURE0 + FOG_TEXTURE );
	glBindTexture( GL_TEXTURE_2D, s_iMapTexture );
	if ( s_bUpload )
	{
		s_bUpload = false;
		GLint iOldUnpack = 0, iOldAlignment = 4;
		glGetIntegerv( GL_PIXEL_UNPACK_BUFFER_BINDING, &iOldUnpack );
		glGetIntegerv( GL_UNPACK_ALIGNMENT, &iOldAlignment );
		glBindBuffer( GL_PIXEL_UNPACK_BUFFER, 0 );
		glPixelStorei( GL_UNPACK_ALIGNMENT, 4 );
		glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
		glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
		glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0 );
		glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA32F, FOGMAP_SIZE, FOGMAP_SIZE, 0, GL_RGBA, GL_FLOAT, s_Map.m_Cells );
		glPixelStorei( GL_UNPACK_ALIGNMENT, iOldAlignment );
		glBindBuffer( GL_PIXEL_UNPACK_BUFFER, iOldUnpack );
	}
	glActiveTexture( iOldUnit );

	// Eye space of OpenGL: x right, y up, z backwards
	vec3_t forward, right, up;
	AngleVectors( pparams->viewangles, forward, right, up );
	fogdata_t data;
	for ( int i = 0; i < 3; i++ )
	{
		data.toWorld[i][0] = right[i];
		data.toWorld[i][1] = up[i];
		data.toWorld[i][2] = -forward[i];
		data.toWorld[i][3] = s_vecEye[i];
	}
	data.grid[0] = s_Map.m_Mins[0];
	data.grid[1] = s_Map.m_Mins[1];
	data.grid[2] = 1.0f / s_Map.m_flCell;
	data.grid[3] = 0.0f;

	glBindBuffer( GL_UNIFORM_BUFFER, s_iBuffer );
	glBufferData( GL_UNIFORM_BUFFER, sizeof( data ), &data, GL_STREAM_DRAW );
	glBindBufferBase( GL_UNIFORM_BUFFER, FOG_BINDING, s_iBuffer );
	glBindBuffer( GL_UNIFORM_BUFFER, iOldBuffer );
}

void Fog_SetupProgram( unsigned int iProgram )
{
	const GLuint iBlock = glGetUniformBlockIndex( iProgram, "ModFog" );
	if ( iBlock != GL_INVALID_INDEX )
		glUniformBlockBinding( iProgram, iBlock, FOG_BINDING );

	GLint iOldProgram = 0;
	glGetIntegerv( GL_CURRENT_PROGRAM, &iOldProgram );
	glUseProgram( iProgram );
	glUniform1i( glGetUniformLocation( iProgram, "modFogMap" ), FOG_TEXTURE );
	glUseProgram( iOldProgram );
}

#else

static void Fog_SendMap( struct ref_params_s * ) {}
void Fog_SetupProgram( unsigned int ) {}

#endif

void Fog_Update( struct ref_params_s *pparams )
{
	if ( !gl_fog )
		gl_fog = gEngfuncs.pfnGetCvarPointer( "gl_fog" );

	const weather_t &weather = Weather_Get();
	const bool bWas = s_bActive;
	s_bActive = weather.flFogEnd > 0.0f && pparams->waterlevel <= 2 && g_iUser1 < OBS_MAP_FREE && ( !gl_fog || gl_fog->value > 0.0f );

	VectorCopy( pparams->vieworg, s_vecEye );
	vec3_t right, up;
	AngleVectors( pparams->viewangles, s_vecForward, right, up );

	if ( !s_bActive )
	{
		// Maps without fog never touch the engine
		if ( bWas )
		{
			float flNone[3] = { 0.0f, 0.0f, 0.0f };
			gEngfuncs.pTriAPI->Fog( flNone, 0.0f, 0.0f, 0 );
		}
		return;
	}

	if ( s_bNewMap )
		Fog_LoadMap();
	Fog_SendMap( pparams );

	s_flStart = weather.flFogStart;
	s_flEnd = weather.flFogEnd;
	float flColor[3];
	for ( int i = 0; i < 3; i++ )
	{
		flColor[i] = weather.fogColor[i];
		s_Color[i] = flColor[i] / 255.0f;
	}

	// The engine only knows this density. It counts for the few things without
	// one of our shaders. We do the sky ourselves, if we can.
#ifdef _WIN32
	const int iSky = !GLCore_Ready() || !GLEW_VERSION_3_1;
#else
	const int iSky = 1;
#endif
	gEngfuncs.pTriAPI->FogParams( FOG_HIDDEN / s_flEnd, iSky );
	gEngfuncs.pTriAPI->Fog( flColor, s_flStart, s_flEnd, 1 );
	Fog_SetState( s_Color );
}

float Fog_At( const float *pos )
{
	if ( !s_bActive )
		return 1.0f;

	const float d = FOG_HIDDEN * max( s_Map.OutsideLength( s_vecEye, pos ) - s_flStart, 0.0f ) / ( s_flEnd - s_flStart );
	return expf( -d * d );
}

//-----------------------------------------------------------------------------
// Things the engine draws without fog
//-----------------------------------------------------------------------------
void Fog_AddEntity( struct cl_entity_s *ent )
{
	if ( !s_bActive || !ent->model || s_iFaded >= MAX_FADED )
		return;

	const int iMode = ent->curstate.rendermode;
	if ( iMode == kRenderNormal || ent->curstate.renderamt <= 0 )
		return;

	// Models and brushes have fog in the shader, but added light would add the fog as well
	const bool bGlows = iMode == kRenderTransAdd || iMode == kRenderGlow;
	if ( !bGlows && ent->model->type != mod_sprite )
		return;

	for ( int i = 0; i < s_iFaded; i++ )
	{
		if ( s_Faded[i].ent == ent )
			return;
	}

	vec3_t vecPos;
	VectorCopy( ent->origin, vecPos );
	if ( ent->model->type == mod_brush )
	{
		for ( int i = 0; i < 3; i++ )
			vecPos[i] += ( ent->model->mins[i] + ent->model->maxs[i] ) * 0.5f;
	}

	faded_t &faded = s_Faded[s_iFaded++];
	faded.ent = ent;
	faded.iAmount = ent->curstate.renderamt;
	faded.iFaded = (int)( faded.iAmount * Fog_At( vecPos ) + 0.5f );
	ent->curstate.renderamt = faded.iFaded;
}

void Fog_EndTransparent( void )
{
	// Now come beams and tracers. They are added to the picture, so the fog may
	// only make them darker. In a room they are mostly in the same room.
	if ( s_bActive )
	{
		const float flBlack[3] = { 0.0f, 0.0f, 0.0f };
		Fog_SetState( flBlack );
#ifdef _WIN32
		if ( !s_Map.IsOutside( s_vecEye ) )
			glFogf( GL_FOG_DENSITY, 0.0f );
#endif
	}
}

void Fog_EndFrame( void )
{
	// Somebody may have changed the value in the meantime, keep that
	for ( int i = 0; i < s_iFaded; i++ )
		s_Faded[i].ent->curstate.renderamt += s_Faded[i].iAmount - s_Faded[i].iFaded;
	s_iFaded = 0;
}

//-----------------------------------------------------------------------------
// The sky is a box around the eye. A slightly smaller one in front of it.
//-----------------------------------------------------------------------------
#ifdef _WIN32

static GLuint	s_iProgram = 0, s_iVertexArray = 0;
static int		s_iGeneration = 0, s_iReload = 0;

static bool Fog_Setup( void )
{
	const bool bNewContext = s_iGeneration != GLCore_Generation();
	if ( bNewContext )
	{
		// Old numbers belong to a dead context, forget them without deleting
		s_iGeneration = GLCore_Generation();
		s_iProgram = 0;
		glGenVertexArrays( 1, &s_iVertexArray );
	}
	if ( bNewContext || s_iReload != GLCore_ReloadCount() )
	{
		s_iReload = GLCore_ReloadCount();
		const GLuint iNew = GLCore_LoadProgram( "gl_shaders/vs_fogsky.vert", "gl_shaders/fs_fogsky.frag" );
		if ( iNew )
		{
			glDeleteProgram( s_iProgram );
			s_iProgram = iNew;
		}
	}
	return s_iProgram != 0;
}

void Fog_DrawSky( void )
{
	if ( !s_bActive || !GLCore_Ready() || !GLEW_VERSION_3_1 )
		return;

	// The box of the engine has the corners at the end of the view
	float m[16], p[16], eye[3];
	glGetFloatv( GL_MODELVIEW_MATRIX, m );
	glGetFloatv( GL_PROJECTION_MATRIX, p );
	for ( int i = 0; i < 3; i++ )
		eye[i] = -( m[i * 4] * m[12] + m[i * 4 + 1] * m[13] + m[i * 4 + 2] * m[14] );
	if ( fabsf( p[10] + 1.0f ) < 1.0e-7f )
		return;
	const float flBox = p[14] / ( p[10] + 1.0f ) * 0.57735f * 0.97f;
	if ( flBox <= 0.0f )
		return;

	CGLStateGuard guard;
	if ( !Fog_Setup() )
		return;

	glDisable( GL_ALPHA_TEST );
	glDisable( GL_CULL_FACE );
	glDisable( GL_STENCIL_TEST );
	glEnable( GL_DEPTH_TEST );
	glDepthFunc( GL_LEQUAL );
	glDepthMask( GL_FALSE );
	glEnable( GL_BLEND );
	glBlendEquation( GL_FUNC_ADD );
	glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
	glPolygonMode( GL_FRONT_AND_BACK, GL_FILL );
	glColorMask( GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE );

	glUseProgram( s_iProgram );
	glBindVertexArray( s_iVertexArray );
	glUniform3fv( glGetUniformLocation( s_iProgram, "u_Eye" ), 1, eye );
	glUniform1f( glGetUniformLocation( s_iProgram, "u_Box" ), flBox );
	glUniform3fv( glGetUniformLocation( s_iProgram, "u_Color" ), 1, s_Color );
	glUniform2f( glGetUniformLocation( s_iProgram, "u_Fog" ), s_flStart, s_flEnd );
	glDrawArrays( GL_TRIANGLES, 0, 36 );
}

#else

void Fog_DrawSky( void ) {}

#endif
