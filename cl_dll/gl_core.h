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

// Links a program, prints errors to the console. Returns 0 on failure.
unsigned int GLCore_CreateProgram( const char *pszName, const char *pszVertex, const char *pszFragment );

// Saves and restores the engine's OpenGL state around own drawing.
// Not covered: textures, samplers, buffers and framebuffers. Extend this class
// before an effect touches them.
class CGLStateGuard
{
public:
	CGLStateGuard( void );
	~CGLStateGuard( void );

private:
	CGLStateGuard( const CGLStateGuard & );
	CGLStateGuard &operator=( const CGLStateGuard & );

	int m_iProgram;
	int m_iVertexArray;
};

// Post processing, see gl_post.cpp
void GLPost_Init( void );
void GLPost_Draw( void );

#else

inline void GLCore_Init( void ) {}
inline void GLCore_VidInit( void ) {}
inline void GLCore_Probe( const char * ) {}
inline void GLPost_Init( void ) {}
inline void GLPost_Draw( void ) {}

#endif

#endif // GL_CORE_H
