//=============================================================================
//
// Purpose: OpenGL access for client side effects.
//
// The client shares the engine's OpenGL context. Nothing is hooked: GLEW only
// looks up function addresses. Everything here is a no-op in software mode, on
// old drivers and on Linux.
//
//=============================================================================
#ifndef GL_CORE_H
#define GL_CORE_H

#ifdef _WIN32

// Registers cvars and commands, call from HUD_Init
void GLCore_Init( void );

// Call from HUD_VidInit, the engine may have created a new context
void GLCore_VidInit( void );

// True if OpenGL 3.0+ is usable right now. Sets GLEW up on first use.
bool GLCore_Ready( void );

// Increased whenever all OpenGL objects were lost and have to be created again
int GLCore_Generation( void );

// Notes the OpenGL state for the command mod_glinfo
void GLCore_Probe( const char *pszWhere );

// Increased by mod_reloadshaders, users of GLCore_LoadProgram then load again
void GLCore_ReloadShaders( void );
int GLCore_ReloadCount( void );

// Links a program from two files, for example "gl_shaders/vs_post.vert".
// Prints errors to the console. Returns 0 on failure.
unsigned int GLCore_LoadProgram( const char *pszVertexFile, const char *pszFragmentFile );

// Saves and restores the engine's OpenGL state around own drawing.
// Covers 2D textures and samplers of the first GLSTATE_TEXTURE_UNITS units.
// Not covered: buffers, matrices and other texture types. Extend this class
// before an effect touches them.
#define GLSTATE_TEXTURE_UNITS 2

class CGLStateGuard
{
public:
	CGLStateGuard( void );
	~CGLStateGuard( void );

	// Framebuffer the engine draws to, may be multisampled
	unsigned int EngineFramebuffer( void ) const { return m_iDrawFramebuffer; }

private:
	CGLStateGuard( const CGLStateGuard & );
	CGLStateGuard &operator=( const CGLStateGuard & );

	int m_iProgram;
	int m_iVertexArray;
	int m_iDrawFramebuffer;
	int m_iReadFramebuffer;
	int m_iUnpackBuffer;
	int m_iActiveTexture;
	int m_iTextures[GLSTATE_TEXTURE_UNITS];
	int m_iSamplers[GLSTATE_TEXTURE_UNITS];
};

// Post processing, see gl_post.cpp
void GLPost_Init( void );
void GLPost_VidInit( void );
void GLPost_Draw( void );

// The 3D view of the last frame before the effects, 0 if there is none
unsigned int GLPost_LastPicture( void );

#else

inline void GLCore_Init( void ) {}
inline void GLCore_VidInit( void ) {}
inline void GLCore_Probe( const char * ) {}
inline void GLPost_Init( void ) {}
inline void GLPost_VidInit( void ) {}
inline void GLPost_Draw( void ) {}

#endif

#endif // GL_CORE_H
