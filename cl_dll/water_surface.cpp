//=============================================================================
//
// Purpose: Reflections on water, see water_surface.h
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
#include "gl_core.h"
#include "screen_fx.h"
#include "water_map.h"
#include "water_surface.h"
#include "fog.h"

#define MAX_WATER_ENTITIES	64

// Radians per second of the ripples. Long waves are faster.
static const float RIPPLE_SPEED[8] = { 0.9f, 1.2f, 1.5f, 1.9f, 2.4f, 2.9f, 3.5f, 4.1f };

static cvar_t		*mod_water = NULL;

static CWaterMap	s_Map;
static bool			s_bNewMap = true;
static bool			s_bUpload = false;

static int			s_iGeneration = 0;		// GLCore_Generation the objects belong to
static int			s_iReload = 0;
static GLuint		s_iProgram = 0;
static GLuint		s_iVertexArray = 0;
static GLuint		s_iBuffer = 0;

static struct cl_entity_s *s_pEntities[MAX_WATER_ENTITIES];
static int			s_iEntityModels[MAX_WATER_ENTITIES];
static int			s_iEntities = 0;

// The view this frame and the one in the last picture: world to screen
static bool			s_bView = false;
static bool			s_bLastView = false;
static float		s_View[16], s_LastView[16];

void WaterSurface_Init( void )
{
	mod_water = CVAR_CREATE( "mod_water", "1", FCVAR_ARCHIVE );
}

void WaterSurface_VidInit( void )
{
	s_bNewMap = true;
	s_Map.Clear();
	s_iEntities = 0;
	s_bView = s_bLastView = false;
}

void WaterSurface_AddEntity( struct cl_entity_s *ent, const char *pszModel )
{
	if ( !pszModel || pszModel[0] != '*' || s_iEntities >= MAX_WATER_ENTITIES )
		return;

	const int iModel = atoi( pszModel + 1 );
	if ( iModel <= 0 || iModel >= (int)s_Map.m_Models.size() || !s_Map.m_Models[iModel].iCount )
		return;

	s_iEntityModels[s_iEntities] = iModel;
	s_pEntities[s_iEntities++] = ent;
}

//-----------------------------------------------------------------------------
// Setup
//-----------------------------------------------------------------------------
static void WaterSurface_LoadMap( void )
{
	const char *pszLevel = gEngfuncs.pfnGetLevelName();
	if ( !pszLevel || !pszLevel[0] )
		return;

	s_bNewMap = false;
	s_bUpload = true;

	int iLength = 0;
	byte *pFile = gEngfuncs.COM_LoadFile( (char *)pszLevel, 5, &iLength );
	const bool bLoaded = s_Map.Load( pFile, iLength );
	if ( pFile )
		gEngfuncs.COM_FreeFile( pFile );

	if ( !bLoaded )
		gEngfuncs.Con_Printf( "Water: cannot read %s, no reflections\n", pszLevel );
}

static bool WaterSurface_Setup( void )
{
	if ( s_bNewMap )
		WaterSurface_LoadMap();
	if ( s_Map.m_Vertices.empty() )
		return false;

	const bool bNewContext = s_iGeneration != GLCore_Generation();
	if ( bNewContext )
	{
		// Old numbers belong to a dead context, forget them without deleting
		s_iGeneration = GLCore_Generation();
		s_iProgram = 0;
		glGenVertexArrays( 1, &s_iVertexArray );
		glGenBuffers( 1, &s_iBuffer );
		s_bUpload = true;
	}

	// A file with an error keeps the last working version
	if ( bNewContext || s_iReload != GLCore_ReloadCount() )
	{
		s_iReload = GLCore_ReloadCount();
		const GLuint iNew = GLCore_LoadProgram( "gl_shaders/vs_water.vert", "gl_shaders/fs_water.frag" );
		if ( iNew )
		{
			glDeleteProgram( s_iProgram );
			Fog_SetupProgram( iNew );
			s_iProgram = iNew;
		}
	}

	if ( s_bUpload )
	{
		s_bUpload = false;
		GLint iOldBuffer = 0, iOldArray = 0;
		glGetIntegerv( GL_ARRAY_BUFFER_BINDING, &iOldBuffer );
		glGetIntegerv( GL_VERTEX_ARRAY_BINDING, &iOldArray );
		glBindVertexArray( s_iVertexArray );
		glBindBuffer( GL_ARRAY_BUFFER, s_iBuffer );
		glBufferData( GL_ARRAY_BUFFER, s_Map.m_Vertices.size() * sizeof( watervertex_t ), &s_Map.m_Vertices[0], GL_STATIC_DRAW );
		glEnableVertexAttribArray( 0 );
		glVertexAttribPointer( 0, 3, GL_FLOAT, GL_FALSE, sizeof( watervertex_t ), (void *)0 );
		glBindVertexArray( iOldArray );
		glBindBuffer( GL_ARRAY_BUFFER, iOldBuffer );
	}

	return s_iProgram != 0;
}

//-----------------------------------------------------------------------------
// Drawing
//-----------------------------------------------------------------------------
static std::vector<GLint>	s_First[2];		// seen from below, from above
static std::vector<GLsizei>	s_Count[2];

static void WaterSurface_Collect( int iModel, const float *eye, const std::vector<bool> *pVisible )
{
	for ( int i = 0; i < 2; i++ )
	{
		s_First[i].clear();
		s_Count[i].clear();
	}

	const watermodel_t &model = s_Map.m_Models[iModel];
	for ( int i = model.iFirst; i < model.iFirst + model.iCount; i++ )
	{
		const waterface_t &face = s_Map.m_Faces[i];
		if ( ( pVisible && !( *pVisible )[i] ) || DotProduct( face.normal, eye ) - face.dist <= 0.0f )
			continue;
		s_First[face.bUp].push_back( face.iFirst );
		s_Count[face.bUp].push_back( face.iCount );
	}
}

static void WaterSurface_DrawModel( int iModel, const float *origin, float flScale, const float *eye, const std::vector<bool> *pVisible )
{
	vec3_t vecLocal;
	VectorSubtract( eye, origin, vecLocal );
	WaterSurface_Collect( iModel, vecLocal, pVisible );
	glUniform3fv( glGetUniformLocation( s_iProgram, "u_Origin" ), 1, origin );

	for ( int i = 0; i < 2; i++ )
	{
		if ( s_First[i].empty() )
			continue;
		// The engine turns the waves around when they are seen from below
		glUniform1f( glGetUniformLocation( s_iProgram, "u_WaveScale" ), i ? flScale : -flScale );
		glUniform1f( glGetUniformLocation( s_iProgram, "u_Side" ), i ? 1.0f : -1.0f );
		glMultiDrawArrays( GL_TRIANGLES, &s_First[i][0], &s_Count[i][0], (GLsizei)s_First[i].size() );
	}
}

static bool WaterSurface_Wanted( bool bTransparent )
{
	if ( !bTransparent && s_Map.m_Models[0].iCount )
		return true;
	for ( int i = 0; i < s_iEntities; i++ )
	{
		if ( ( s_pEntities[i]->curstate.rendermode != kRenderNormal ) == bTransparent )
			return true;
	}
	return false;
}

static void WaterSurface_Draw( bool bTransparent )
{
	if ( !mod_water || mod_water->value <= 0.0f || g_iUser1 || !GLCore_Ready() )
		return;

	const GLuint iPicture = GLPost_LastPicture();
	if ( !iPicture || !s_bLastView || !WaterSurface_Setup() || !WaterSurface_Wanted( bTransparent ) )
		return;

	// Where the eye is. The axes of the view matrix have the length 1.
	float m[16], eye[3];
	glGetFloatv( GL_MODELVIEW_MATRIX, m );
	for ( int i = 0; i < 3; i++ )
		eye[i] = -( m[i * 4] * m[12] + m[i * 4 + 1] * m[13] + m[i * 4 + 2] * m[14] );

	// Under water the engine draws fog, but switches it off for us
	GLint iFogMode = GL_LINEAR;
	const bool bFog = glIsEnabled( GL_FOG ) || ScreenFX_InWater();
	glGetIntegerv( GL_FOG_MODE, &iFogMode );

	CGLStateGuard guard;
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
	glBindVertexArray( s_iVertexArray );

	glUseProgram( s_iProgram );
	glActiveTexture( GL_TEXTURE0 );
	glBindTexture( GL_TEXTURE_2D, iPicture );
	glUniform1i( glGetUniformLocation( s_iProgram, "u_Picture" ), 0 );
	glUniform1f( glGetUniformLocation( s_iProgram, "u_Strength" ), min( mod_water->value, 2.0f ) );
	glUniform3fv( glGetUniformLocation( s_iProgram, "u_Eye" ), 1, eye );
	glUniformMatrix4fv( glGetUniformLocation( s_iProgram, "u_LastView" ), 1, GL_FALSE, s_LastView );
	glUniform1i( glGetUniformLocation( s_iProgram, "u_FogMode" ),
		Fog_Active() ? 4 : !bFog ? 0 : ( iFogMode == GL_EXP ) ? 2 : ( iFogMode == GL_EXP2 ) ? 3 : 1 );

	const double flTime = gEngfuncs.GetClientTime();
	float flRipples[8];
	for ( int i = 0; i < 8; i++ )
		flRipples[i] = (float)fmod( flTime * RIPPLE_SPEED[i], 6.283185307179586 );
	glUniform1fv( glGetUniformLocation( s_iProgram, "u_Ripples" ), 8, flRipples );
	glUniform2f( glGetUniformLocation( s_iProgram, "u_WaveTime" ),
		(float)fmod( flTime * 171.0, 256.0 ), (float)fmod( flTime * 160.0, 256.0 ) );

	if ( !bTransparent && s_Map.m_Models[0].iCount )
	{
		static std::vector<bool> visible;
		s_Map.FindVisible( eye, visible );
		cl_entity_t *pWorld = gEngfuncs.GetEntityByIndex( 0 );
		WaterSurface_DrawModel( 0, vec3_origin, pWorld ? pWorld->curstate.scale : 0.0f, eye, &visible );
	}

	for ( int i = 0; i < s_iEntities; i++ )
	{
		const cl_entity_t *ent = s_pEntities[i];
		const int iMode = ent->curstate.rendermode;
		if ( ( iMode != kRenderNormal ) != bTransparent || ( ent->curstate.effects & EF_NODRAW ) )
			continue;
		// Made invisible by the author of the map, or turned: not our kind of water
		if ( ( iMode != kRenderNormal && ent->curstate.renderamt <= 0 ) || ent->angles[0] || ent->angles[1] || ent->angles[2] )
			continue;
		WaterSurface_DrawModel( s_iEntityModels[i], ent->origin, ent->curstate.scale, eye, NULL );
	}
}

// Remembers world to screen for the next frame
static void WaterSurface_KeepView( void )
{
	float m[16], p[16];
	glGetFloatv( GL_MODELVIEW_MATRIX, m );
	glGetFloatv( GL_PROJECTION_MATRIX, p );
	for ( int c = 0; c < 4; c++ )
	{
		for ( int r = 0; r < 4; r++ )
			s_View[c * 4 + r] = p[r] * m[c * 4] + p[4 + r] * m[c * 4 + 1] + p[8 + r] * m[c * 4 + 2] + p[12 + r] * m[c * 4 + 3];
	}
	s_bView = true;
}

void WaterSurface_DrawNormal( void )
{
	if ( GLCore_Ready() )
		WaterSurface_KeepView();
	WaterSurface_Draw( false );
}

void WaterSurface_DrawTransparent( void )
{
	WaterSurface_Draw( true );
}

void WaterSurface_EndFrame( void )
{
	s_iEntities = 0;
	memcpy( s_LastView, s_View, sizeof( s_LastView ) );
	s_bLastView = s_bView;
	s_bView = false;
}

#endif // _WIN32
