//=============================================================================
//
// Purpose: OpenGL access for client side effects, see gl_core.h
//
//=============================================================================
#ifdef _WIN32

#include "winsani_in.h"
#include <windows.h>
#include "winsani_out.h"
#include <GL/glew.h>

#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "com_model.h"
#include "studio.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "r_studioint.h"
#include "gl_core.h"
#include "world_light.h"

extern engine_studio_api_t IEngineStudio;

static HGLRC	s_hContext = NULL;		// context s_bUsable belongs to
static bool		s_bUsable = false;
static bool		s_bCheckContext = false;
static int		s_iGeneration = 0;
static GLuint	s_iMarker = 0;			// program that proves the context is still ours

static const char *MARKER_UNIFORM = "u_ModMarker";

//-----------------------------------------------------------------------------
// mod_glinfo: notes one frame, printed at the next HUD_Redraw
//-----------------------------------------------------------------------------
struct probe_t
{
	const char	*pszWhere;
	GLint		iDrawFbo, iReadFbo, iSamples, iProgram, iVertexArray, iActiveTexture;
	GLint		iRed, iAlpha, iDepth, iStencil;
	GLint		viewport[4];
	GLint		iLightBuffer;
};

#define MAX_PROBES 16
static probe_t	s_Probes[MAX_PROBES];
static int		s_iProbes = 0;
static int		s_iProbeState = 0;		// 0 = off, 1 = wait for frame start, 2 = recording

static void GLCore_Info_f( void )
{
	if ( !GLCore_Ready() )
	{
		gEngfuncs.Con_Printf( "mod_glinfo: OpenGL effects are not available\n" );
		return;
	}

	s_iProbes = 0;
	s_iProbeState = 1;
}

static void GLCore_PrintProbes( void )
{
	GLint iProfile = 0;
	if ( GLEW_VERSION_3_2 )
		glGetIntegerv( GL_CONTEXT_PROFILE_MASK, &iProfile );

	gEngfuncs.Con_Printf( "OpenGL  %s\n", (const char *)glGetString( GL_VERSION ) );
	gEngfuncs.Con_Printf( "Card    %s\n", (const char *)glGetString( GL_RENDERER ) );
	gEngfuncs.Con_Printf( "GLEW    %s, profile %s\n", (const char *)glewGetString( GLEW_VERSION ),
		( iProfile & GL_CONTEXT_CORE_PROFILE_BIT ) ? "core" : "compatibility" );

	for ( int i = 0; i < s_iProbes; i++ )
	{
		const probe_t &p = s_Probes[i];
		gEngfuncs.Con_Printf( "%d %s\n", i + 1, p.pszWhere );
		gEngfuncs.Con_Printf( "    fbo draw %d read %d, msaa %d, view %d %d %d %d\n",
			p.iDrawFbo, p.iReadFbo, p.iSamples, p.viewport[0], p.viewport[1], p.viewport[2], p.viewport[3] );
		gEngfuncs.Con_Printf( "    bits r%d a%d depth %d stencil %d, program %d, vao %d, unit %d, light buffer %d\n",
			p.iRed, p.iAlpha, p.iDepth, p.iStencil, p.iProgram, p.iVertexArray, p.iActiveTexture - GL_TEXTURE0, p.iLightBuffer );
	}
}

void GLCore_Probe( const char *pszWhere )
{
	if ( !s_iProbeState || !GLCore_Ready() )
		return;

	// Start with a full frame, the command may run in the middle of one
	const bool bFrameEnd = !strcmp( pszWhere, "HUD_Redraw" );
	if ( s_iProbeState == 1 )
	{
		if ( bFrameEnd )
			s_iProbeState = 2;
		return;
	}

	if ( s_iProbes < MAX_PROBES )
	{
		probe_t &p = s_Probes[s_iProbes++];
		p.pszWhere = pszWhere;
		glGetIntegerv( GL_DRAW_FRAMEBUFFER_BINDING, &p.iDrawFbo );
		glGetIntegerv( GL_READ_FRAMEBUFFER_BINDING, &p.iReadFbo );
		glGetIntegerv( GL_SAMPLES, &p.iSamples );
		glGetIntegerv( GL_CURRENT_PROGRAM, &p.iProgram );
		glGetIntegerv( GL_VERTEX_ARRAY_BINDING, &p.iVertexArray );
		glGetIntegerv( GL_ACTIVE_TEXTURE, &p.iActiveTexture );
		glGetIntegerv( GL_RED_BITS, &p.iRed );
		glGetIntegerv( GL_ALPHA_BITS, &p.iAlpha );
		glGetIntegerv( GL_DEPTH_BITS, &p.iDepth );
		glGetIntegerv( GL_STENCIL_BITS, &p.iStencil );
		glGetIntegerv( GL_VIEWPORT, p.viewport );
		p.iLightBuffer = 0;
		if ( GLEW_VERSION_3_1 )
			glGetIntegeri_v( GL_UNIFORM_BUFFER_BINDING, WORLD_LIGHT_BINDING, &p.iLightBuffer );
	}

	if ( bFrameEnd )
	{
		s_iProbeState = 0;
		GLCore_PrintProbes();
	}
}

//-----------------------------------------------------------------------------
// Setup
//-----------------------------------------------------------------------------
static GLuint GLCore_CompileShader( const char *pszName, GLenum iType, const char *pszSource, int iLength )
{
	GLuint iShader = glCreateShader( iType );
	glShaderSource( iShader, 1, &pszSource, &iLength );
	glCompileShader( iShader );

	GLint bOk = GL_FALSE;
	glGetShaderiv( iShader, GL_COMPILE_STATUS, &bOk );
	if ( !bOk )
	{
		char szLog[512] = "";
		glGetShaderInfoLog( iShader, sizeof( szLog ), NULL, szLog );
		gEngfuncs.Con_Printf( "Shader %s: %s\n", pszName, szLog );
		glDeleteShader( iShader );
		return 0;
	}

	return iShader;
}

static GLuint GLCore_LoadShader( const char *pszFile, GLenum iType )
{
	int iLength = 0;
	byte *pFile = gEngfuncs.COM_LoadFile( (char *)pszFile, 5, &iLength );
	if ( !pFile )
	{
		gEngfuncs.Con_Printf( "Shader %s: file not found\n", pszFile );
		return 0;
	}

	// Editors may add a UTF-8 mark, GLSL does not accept it
	const char *pszSource = (const char *)pFile;
	if ( iLength >= 3 && !memcmp( pszSource, "\xEF\xBB\xBF", 3 ) )
	{
		pszSource += 3;
		iLength -= 3;
	}

	GLuint iShader = GLCore_CompileShader( pszFile, iType, pszSource, iLength );
	gEngfuncs.COM_FreeFile( pFile );
	return iShader;
}

// Takes ownership of the shaders, 0 is allowed
static GLuint GLCore_LinkProgram( const char *pszName, GLuint iVertex, GLuint iFragment )
{
	GLuint iProgram = 0;

	if ( iVertex && iFragment )
	{
		iProgram = glCreateProgram();
		glAttachShader( iProgram, iVertex );
		glAttachShader( iProgram, iFragment );
		glLinkProgram( iProgram );

		GLint bOk = GL_FALSE;
		glGetProgramiv( iProgram, GL_LINK_STATUS, &bOk );
		if ( !bOk )
		{
			char szLog[512] = "";
			glGetProgramInfoLog( iProgram, sizeof( szLog ), NULL, szLog );
			gEngfuncs.Con_Printf( "Shader %s (link): %s\n", pszName, szLog );
			glDeleteProgram( iProgram );
			iProgram = 0;
		}
	}

	// Attached shaders live on until the program is deleted. 0 is ignored.
	glDeleteShader( iVertex );
	glDeleteShader( iFragment );
	return iProgram;
}

unsigned int GLCore_LoadProgram( const char *pszVertexFile, const char *pszFragmentFile )
{
	const GLuint iVertex = GLCore_LoadShader( pszVertexFile, GL_VERTEX_SHADER );
	const GLuint iFragment = GLCore_LoadShader( pszFragmentFile, GL_FRAGMENT_SHADER );
	return GLCore_LinkProgram( pszFragmentFile, iVertex, iFragment );
}

static bool GLCore_Setup( void )
{
	const GLenum iError = glewInit();
	if ( iError != GLEW_OK )
	{
		gEngfuncs.Con_Printf( "OpenGL effects off: %s\n", (const char *)glewGetErrorString( iError ) );
		return false;
	}

	if ( !GLEW_VERSION_3_0 )
	{
		gEngfuncs.Con_Printf( "OpenGL effects off: OpenGL 3.0 needed, found %s\n", (const char *)glGetString( GL_VERSION ) );
		return false;
	}

	// Not an effect, stays in the code: must work even without any shader file
	static const char *pszVertex =
		"#version 130\n"
		"uniform float u_ModMarker;\n"
		"void main() { gl_Position = vec4( u_ModMarker ); }\n";
	static const char *pszFragment =
		"#version 130\n"
		"out vec4 color;\n"
		"void main() { color = vec4( 1.0 ); }\n";

	s_iMarker = GLCore_LinkProgram( "marker",
		GLCore_CompileShader( "marker", GL_VERTEX_SHADER, pszVertex, (int)strlen( pszVertex ) ),
		GLCore_CompileShader( "marker", GL_FRAGMENT_SHADER, pszFragment, (int)strlen( pszFragment ) ) );

	return s_iMarker != 0;
}

// A new context can get the handle of the old one, and its programs the same
// numbers. The uniform tells our program from one of the engine.
static bool GLCore_ObjectsAlive( void )
{
	return glIsProgram( s_iMarker ) && glGetUniformLocation( s_iMarker, MARKER_UNIFORM ) != -1;
}

bool GLCore_Ready( void )
{
	// 0 = software, 1 = OpenGL, 2 = Direct3D
	if ( !IEngineStudio.IsHardware || IEngineStudio.IsHardware() != 1 )
		return false;

	const HGLRC hContext = wglGetCurrentContext();
	if ( !hContext )
		return false;

	const bool bCheck = s_bCheckContext;
	s_bCheckContext = false;

	if ( hContext == s_hContext && !( bCheck && s_bUsable && !GLCore_ObjectsAlive() ) )
		return s_bUsable;

	// New context: old object numbers are worthless and must not be deleted
	s_hContext = hContext;
	s_iGeneration++;
	s_bUsable = GLCore_Setup();
	return s_bUsable;
}

int GLCore_Generation( void )
{
	return s_iGeneration;
}

void GLCore_VidInit( void )
{
	s_bCheckContext = true;
}

void GLCore_Init( void )
{
	gEngfuncs.pfnAddCommand( "mod_glinfo", GLCore_Info_f );
}

//-----------------------------------------------------------------------------
// CGLStateGuard
//-----------------------------------------------------------------------------
static int s_iReloadCount = 0;

void GLCore_ReloadShaders( void )
{
	s_iReloadCount++;
}

int GLCore_ReloadCount( void )
{
	return s_iReloadCount;
}

CGLStateGuard::CGLStateGuard( void )
{
	// All enables, blending, colour mask, depth, stencil, polygon mode, viewport
	glPushAttrib( GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT | GL_POLYGON_BIT | GL_VIEWPORT_BIT );

	// Not part of glPushAttrib
	glGetIntegerv( GL_CURRENT_PROGRAM, &m_iProgram );
	glGetIntegerv( GL_VERTEX_ARRAY_BINDING, &m_iVertexArray );
	glGetIntegerv( GL_DRAW_FRAMEBUFFER_BINDING, &m_iDrawFramebuffer );
	glGetIntegerv( GL_READ_FRAMEBUFFER_BINDING, &m_iReadFramebuffer );
	glGetIntegerv( GL_PIXEL_UNPACK_BUFFER_BINDING, &m_iUnpackBuffer );
	glGetIntegerv( GL_ACTIVE_TEXTURE, &m_iActiveTexture );

	for ( int i = 0; i < GLSTATE_TEXTURE_UNITS; i++ )
	{
		glActiveTexture( GL_TEXTURE0 + i );
		glGetIntegerv( GL_TEXTURE_BINDING_2D, &m_iTextures[i] );

		// A sampler of the engine would override our filter settings
		m_iSamplers[i] = 0;
		if ( GLEW_VERSION_3_3 )
		{
			glGetIntegerv( GL_SAMPLER_BINDING, &m_iSamplers[i] );
			glBindSampler( i, 0 );
		}
	}

	// Otherwise glTexImage2D would read from the engine's buffer
	glBindBuffer( GL_PIXEL_UNPACK_BUFFER, 0 );
}

CGLStateGuard::~CGLStateGuard( void )
{
	for ( int i = 0; i < GLSTATE_TEXTURE_UNITS; i++ )
	{
		glActiveTexture( GL_TEXTURE0 + i );
		glBindTexture( GL_TEXTURE_2D, m_iTextures[i] );
		if ( GLEW_VERSION_3_3 )
			glBindSampler( i, m_iSamplers[i] );
	}
	glActiveTexture( m_iActiveTexture );

	glBindBuffer( GL_PIXEL_UNPACK_BUFFER, m_iUnpackBuffer );
	glBindFramebuffer( GL_DRAW_FRAMEBUFFER, m_iDrawFramebuffer );
	glBindFramebuffer( GL_READ_FRAMEBUFFER, m_iReadFramebuffer );
	glBindVertexArray( m_iVertexArray );
	glUseProgram( m_iProgram );
	glPopAttrib();
}

#endif // _WIN32
