//=============================================================================
//
// Purpose: Post processing between the 3D view and the HUD
//
//=============================================================================
#ifdef _WIN32

#include <GL/glew.h>

#include "hud.h"
#include "cl_util.h"
#include "gl_core.h"

static cvar_t	*mod_post = NULL;
static cvar_t	*mod_vignette = NULL;
static cvar_t	*mod_vignette_start = NULL;

static int		s_iGeneration = 0;		// GLCore_Generation the objects belong to
static GLuint	s_iProgram = 0;
static GLuint	s_iVertexArray = 0;
static GLint	s_iStrength = -1;
static GLint	s_iStart = -1;

// One triangle that covers the whole viewport, needs no vertex buffer
static const char *VERTEX_SOURCE =
	"#version 130\n"
	"out vec2 v_Pos;\n"
	"void main()\n"
	"{\n"
	"	v_Pos = vec2( gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0 );\n"
	"	gl_Position = vec4( v_Pos, 0.0, 1.0 );\n"
	"}\n";

// v_Pos is 0 in the centre, the distance is 1 in the corners
static const char *FRAGMENT_SOURCE =
	"#version 130\n"
	"uniform float u_Strength;\n"
	"uniform float u_Start;\n"
	"in vec2 v_Pos;\n"
	"out vec4 color;\n"
	"void main()\n"
	"{\n"
	"	float dist = length( v_Pos ) * 0.70710678;\n"
	"	color = vec4( vec3( 1.0 - u_Strength * smoothstep( u_Start, 1.0, dist ) ), 1.0 );\n"
	"}\n";

void GLPost_Init( void )
{
	mod_post = CVAR_CREATE( "mod_post", "1", FCVAR_ARCHIVE );
	mod_vignette = CVAR_CREATE( "mod_vignette", "0.4", FCVAR_ARCHIVE );
	mod_vignette_start = CVAR_CREATE( "mod_vignette_start", "0.35", FCVAR_ARCHIVE );
}

static bool GLPost_Setup( void )
{
	if ( s_iGeneration == GLCore_Generation() )
		return s_iProgram != 0;

	s_iGeneration = GLCore_Generation();
	s_iProgram = GLCore_CreateProgram( "vignette", VERTEX_SOURCE, FRAGMENT_SOURCE );
	if ( !s_iProgram )
		return false;

	s_iStrength = glGetUniformLocation( s_iProgram, "u_Strength" );
	s_iStart = glGetUniformLocation( s_iProgram, "u_Start" );
	glGenVertexArrays( 1, &s_iVertexArray );
	return true;
}

void GLPost_Draw( void )
{
	if ( !mod_post || !mod_post->value || !mod_vignette || !mod_vignette_start )
		return;

	const float flStrength = min( max( mod_vignette->value, 0.0f ), 1.0f );
	if ( flStrength <= 0.0f || !GLCore_Ready() || !GLPost_Setup() )
		return;

	CGLStateGuard guard;

	glDisable( GL_DEPTH_TEST );
	glDisable( GL_STENCIL_TEST );
	glDisable( GL_SCISSOR_TEST );
	glDisable( GL_ALPHA_TEST );
	glDisable( GL_CULL_FACE );
	glPolygonMode( GL_FRONT_AND_BACK, GL_FILL );
	glColorMask( GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE );

	// Multiplies the picture in place. Needs no copy and works with MSAA.
	glEnable( GL_BLEND );
	glBlendEquation( GL_FUNC_ADD );
	glBlendFunc( GL_ZERO, GL_SRC_COLOR );

	glUseProgram( s_iProgram );
	glUniform1f( s_iStrength, flStrength );
	glUniform1f( s_iStart, min( max( mod_vignette_start->value, 0.0f ), 0.95f ) );
	glBindVertexArray( s_iVertexArray );
	glDrawArrays( GL_TRIANGLES, 0, 3 );
}

#endif // _WIN32
