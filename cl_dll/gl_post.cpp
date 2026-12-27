//=============================================================================
//
// Purpose: Post processing between the 3D view and the HUD
//
// 1. Copy the engine's picture into a texture (resolves MSAA)
// 2. Bloom: keep the bright parts, shrink them step by step, add them up again
// 3. Composite: water waves, hits, death, sharpening, bloom, colour correction and vignette back into the picture
//
//=============================================================================
#ifdef _WIN32

#include <GL/glew.h>

#include "hud.h"
#include "cl_util.h"
#include "gl_core.h"
#include "screen_fx.h"

static cvar_t	*mod_post = NULL;
static cvar_t	*mod_vignette = NULL;
static cvar_t	*mod_vignette_start = NULL;
static cvar_t	*mod_bloom = NULL;
static cvar_t	*mod_bloom_threshold = NULL;
static cvar_t	*mod_brightness = NULL;
static cvar_t	*mod_contrast = NULL;
static cvar_t	*mod_saturation = NULL;
static cvar_t	*mod_temperature = NULL;

struct target_t
{
	GLuint	iTexture;
	GLuint	iFramebuffer;
	int		iWidth;
	int		iHeight;
};

#define MAX_BLOOM_LEVELS 6

static int		s_iGeneration = 0;		// GLCore_Generation the objects belong to
static GLuint	s_iVertexArray = 0;
static GLuint	s_iBright = 0;
static GLuint	s_iDown = 0;
static GLuint	s_iUp = 0;
static GLuint	s_iComposite = 0;

static bool		s_bTargets = false;
static target_t	s_Scene;
static target_t	s_Bloom[MAX_BLOOM_LEVELS];
static int		s_iBloomLevels = 0;

// Shader files, see cl_dll/gl_shaders. The build copies them to the mod folder.
struct program_t
{
	GLuint		&iProgram;
	const char	*pszFragment;
};

static const program_t s_Programs[] =
{
	{ s_iBright,	"gl_shaders/fs_post_bright.frag" },
	{ s_iDown,		"gl_shaders/fs_post_down.frag" },
	{ s_iUp,		"gl_shaders/fs_post_up.frag" },
	{ s_iComposite,	"gl_shaders/fs_post_composite.frag" },
};

static const int NUM_PROGRAMS = sizeof( s_Programs ) / sizeof( s_Programs[0] );

static bool s_bReload = false;
static bool s_bPicture = false;		// s_Scene holds the last frame

// Reloads our shaders at the next frame and those of the engine
static void GLPost_ReloadShaders_f( void )
{
	s_bReload = true;
	GLCore_ReloadShaders();
	gEngfuncs.pfnClientCmd( "gl_reloadshaders\n" );
}

void GLPost_Init( void )
{
	gEngfuncs.pfnAddCommand( "mod_reloadshaders", GLPost_ReloadShaders_f );

	mod_post = CVAR_CREATE( "mod_post", "1", FCVAR_ARCHIVE );
	mod_vignette = CVAR_CREATE( "mod_vignette", "0.4", FCVAR_ARCHIVE );
	mod_vignette_start = CVAR_CREATE( "mod_vignette_start", "0.35", FCVAR_ARCHIVE );
	mod_bloom = CVAR_CREATE( "mod_bloom", "0.7", FCVAR_ARCHIVE );
	mod_bloom_threshold = CVAR_CREATE( "mod_bloom_threshold", "0.6", FCVAR_ARCHIVE );
	mod_brightness = CVAR_CREATE( "mod_brightness", "1", FCVAR_ARCHIVE );
	mod_contrast = CVAR_CREATE( "mod_contrast", "1", FCVAR_ARCHIVE );
	mod_saturation = CVAR_CREATE( "mod_saturation", "1", FCVAR_ARCHIVE );
	mod_temperature = CVAR_CREATE( "mod_temperature", "0", FCVAR_ARCHIVE );
}

void GLPost_VidInit( void )
{
	s_bPicture = false;
}

unsigned int GLPost_LastPicture( void )
{
	return s_bPicture && s_iGeneration == GLCore_Generation() ? s_Scene.iTexture : 0;
}

static float CvarClamped( const cvar_t *pCvar, float flMin, float flMax )
{
	return min( max( pCvar->value, flMin ), flMax );
}

//-----------------------------------------------------------------------------
// Objects. All of this runs inside a CGLStateGuard.
//-----------------------------------------------------------------------------
static bool GLPost_CreateTarget( target_t &target, int iFormat, int iWidth, int iHeight )
{
	target.iWidth = iWidth;
	target.iHeight = iHeight;

	glGenTextures( 1, &target.iTexture );
	glBindTexture( GL_TEXTURE_2D, target.iTexture );
	glTexImage2D( GL_TEXTURE_2D, 0, iFormat, iWidth, iHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );

	glGenFramebuffers( 1, &target.iFramebuffer );
	glBindFramebuffer( GL_DRAW_FRAMEBUFFER, target.iFramebuffer );
	glFramebufferTexture2D( GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target.iTexture, 0 );

	return glCheckFramebufferStatus( GL_DRAW_FRAMEBUFFER ) == GL_FRAMEBUFFER_COMPLETE;
}

static void GLPost_DeleteTarget( target_t &target )
{
	glDeleteFramebuffers( 1, &target.iFramebuffer );
	glDeleteTextures( 1, &target.iTexture );
	memset( &target, 0, sizeof( target ) );
}

static void GLPost_DeleteTargets( void )
{
	GLPost_DeleteTarget( s_Scene );
	for ( int i = 0; i < MAX_BLOOM_LEVELS; i++ )
		GLPost_DeleteTarget( s_Bloom[i] );
	s_iBloomLevels = 0;
}

static bool GLPost_SetupTargets( int iWidth, int iHeight )
{
	// Same size: keep them, also if creating them has failed
	if ( s_Scene.iWidth == iWidth && s_Scene.iHeight == iHeight )
		return s_bTargets;

	GLPost_DeleteTargets();
	s_bTargets = GLPost_CreateTarget( s_Scene, GL_RGBA8, iWidth, iHeight );

	int w = iWidth / 2, h = iHeight / 2;
	while ( s_bTargets && s_iBloomLevels < MAX_BLOOM_LEVELS && w >= 8 && h >= 8 )
	{
		s_bTargets = GLPost_CreateTarget( s_Bloom[s_iBloomLevels++], GL_RGBA16F, w, h );
		w /= 2;
		h /= 2;
	}

	if ( !s_bTargets )
	{
		gEngfuncs.Con_Printf( "Post processing off: cannot create a %dx%d framebuffer\n", iWidth, iHeight );
		GLPost_DeleteTargets();
		s_Scene.iWidth = iWidth;
		s_Scene.iHeight = iHeight;
	}

	return s_bTargets;
}

// A file with an error keeps the last working version
static void GLPost_LoadPrograms( void )
{
	int iLoaded = 0;
	for ( int i = 0; i < NUM_PROGRAMS; i++ )
	{
		const GLuint iNew = GLCore_LoadProgram( "gl_shaders/vs_post.vert", s_Programs[i].pszFragment );
		if ( !iNew )
			continue;

		glDeleteProgram( s_Programs[i].iProgram );
		s_Programs[i].iProgram = iNew;
		iLoaded++;
	}

	if ( s_bReload || iLoaded != NUM_PROGRAMS )
		gEngfuncs.Con_Printf( "Post processing: %d of %d shaders loaded\n", iLoaded, NUM_PROGRAMS );
	s_bReload = false;
}

static bool GLPost_SetupPrograms( void )
{
	if ( s_iGeneration != GLCore_Generation() )
	{
		// Old numbers belong to a dead context, forget them without deleting
		s_iGeneration = GLCore_Generation();
		memset( &s_Scene, 0, sizeof( s_Scene ) );
		memset( s_Bloom, 0, sizeof( s_Bloom ) );
		s_iBloomLevels = 0;
		s_bTargets = false;

		s_iBright = s_iDown = s_iUp = s_iComposite = 0;
		GLPost_LoadPrograms();
		glGenVertexArrays( 1, &s_iVertexArray );
	}
	else if ( s_bReload )
	{
		GLPost_LoadPrograms();
	}

	return s_iBright && s_iDown && s_iUp && s_iComposite;
}

//-----------------------------------------------------------------------------
// Drawing
//-----------------------------------------------------------------------------
static void GLPost_BindTexture( int iUnit, GLuint iTexture )
{
	glActiveTexture( GL_TEXTURE0 + iUnit );
	glBindTexture( GL_TEXTURE_2D, iTexture );
}

// Draws one bloom step from source into target
static void GLPost_Pass( GLuint iProgram, const target_t &source, const target_t &target )
{
	glBindFramebuffer( GL_DRAW_FRAMEBUFFER, target.iFramebuffer );
	glViewport( 0, 0, target.iWidth, target.iHeight );

	glUseProgram( iProgram );
	glUniform1i( glGetUniformLocation( iProgram, "u_Source" ), 0 );
	glUniform2f( glGetUniformLocation( iProgram, "u_Texel" ), 1.0f / source.iWidth, 1.0f / source.iHeight );
	GLPost_BindTexture( 0, source.iTexture );
	glDrawArrays( GL_TRIANGLES, 0, 3 );
}

static void GLPost_DrawBloom( void )
{
	glUseProgram( s_iBright );
	glUniform1f( glGetUniformLocation( s_iBright, "u_Threshold" ), CvarClamped( mod_bloom_threshold, 0.0f, 0.95f ) );
	GLPost_Pass( s_iBright, s_Scene, s_Bloom[0] );

	for ( int i = 1; i < s_iBloomLevels; i++ )
		GLPost_Pass( s_iDown, s_Bloom[i - 1], s_Bloom[i] );

	// Add every level to the next bigger one
	glEnable( GL_BLEND );
	glBlendEquation( GL_FUNC_ADD );
	glBlendFunc( GL_ONE, GL_ONE );
	for ( int i = s_iBloomLevels - 1; i > 0; i-- )
		GLPost_Pass( s_iUp, s_Bloom[i], s_Bloom[i - 1] );
	glDisable( GL_BLEND );
}

void GLPost_Draw( void )
{
	s_bPicture = false;
	if ( !mod_post || !mod_post->value || !GLCore_Ready() )
		return;

	CGLStateGuard guard;

	GLint viewport[4];
	glGetIntegerv( GL_VIEWPORT, viewport );
	if ( viewport[2] <= 0 || viewport[3] <= 0 )
		return;

	if ( !GLPost_SetupPrograms() || !GLPost_SetupTargets( viewport[2], viewport[3] ) )
		return;

	glDisable( GL_DEPTH_TEST );
	glDisable( GL_STENCIL_TEST );
	glDisable( GL_SCISSOR_TEST );
	glDisable( GL_ALPHA_TEST );
	glDisable( GL_CULL_FACE );
	glDisable( GL_BLEND );
	glDisable( GL_SAMPLE_ALPHA_TO_COVERAGE );
	glDisable( GL_FRAMEBUFFER_SRGB );
	glPolygonMode( GL_FRONT_AND_BACK, GL_FILL );
	glColorMask( GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE );
	glBindVertexArray( s_iVertexArray );

	// The engine leaves another framebuffer bound for reading
	glBindFramebuffer( GL_READ_FRAMEBUFFER, guard.EngineFramebuffer() );
	glBindFramebuffer( GL_DRAW_FRAMEBUFFER, s_Scene.iFramebuffer );
	glBlitFramebuffer( viewport[0], viewport[1], viewport[0] + viewport[2], viewport[1] + viewport[3],
		0, 0, viewport[2], viewport[3], GL_COLOR_BUFFER_BIT, GL_NEAREST );
	s_bPicture = true;

	float flBloom = CvarClamped( mod_bloom, 0.0f, 2.0f );
	if ( s_iBloomLevels == 0 )
		flBloom = 0.0f;
	if ( flBloom > 0.0f )
	{
		GLPost_DrawBloom();
		flBloom /= s_iBloomLevels;
	}

	glBindFramebuffer( GL_DRAW_FRAMEBUFFER, guard.EngineFramebuffer() );
	glViewport( viewport[0], viewport[1], viewport[2], viewport[3] );
	glColorMask( GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE );

	glUseProgram( s_iComposite );
	glUniform1i( glGetUniformLocation( s_iComposite, "u_Scene" ), 0 );
	glUniform1i( glGetUniformLocation( s_iComposite, "u_Bloom" ), 1 );
	glUniform1f( glGetUniformLocation( s_iComposite, "u_BloomAmount" ), flBloom );
	glUniform4f( glGetUniformLocation( s_iComposite, "u_Grade" ),
		CvarClamped( mod_brightness, 0.0f, 4.0f ), CvarClamped( mod_contrast, 0.0f, 4.0f ),
		CvarClamped( mod_saturation, 0.0f, 4.0f ), CvarClamped( mod_temperature, -1.0f, 1.0f ) );
	glUniform2f( glGetUniformLocation( s_iComposite, "u_Vignette" ),
		CvarClamped( mod_vignette, 0.0f, 1.0f ), CvarClamped( mod_vignette_start, 0.0f, 0.95f ) );

	const screenfx_t &fx = ScreenFX_Get();
	glUniform2f( glGetUniformLocation( s_iComposite, "u_Texel" ), 1.0f / s_Scene.iWidth, 1.0f / s_Scene.iHeight );
	glUniform1f( glGetUniformLocation( s_iComposite, "u_Sharpen" ), fx.flSharpen );
	glUniform4f( glGetUniformLocation( s_iComposite, "u_Body" ), fx.flPain, fx.flShift, fx.flWeak, fx.flDeath );
	glUniform1f( glGetUniformLocation( s_iComposite, "u_Water" ), fx.flWater );
	glUniform3fv( glGetUniformLocation( s_iComposite, "u_WaterTint" ), 1, fx.vecTint );
	glUniform4fv( glGetUniformLocation( s_iComposite, "u_WavePhase" ), 1, fx.flPhase );

	GLPost_BindTexture( 0, s_Scene.iTexture );
	GLPost_BindTexture( 1, s_iBloomLevels ? s_Bloom[0].iTexture : 0 );
	glDrawArrays( GL_TRIANGLES, 0, 3 );
}

#endif // _WIN32
