//=============================================================================
//
// Purpose: HUD pictures of the game as OpenGL textures.
//
// The sprites are read from the installed game, nothing is copied into the mod.
// Always takes the largest version, so pictures are sharp in every resolution.
//
//=============================================================================
#ifndef HUD_IMAGE_H
#define HUD_IMAGE_H

struct hudimage_t
{
	unsigned int	iTexture;	// brightness in the red channel, 0 = not found
	int				iWidth;
	int				iHeight;
};

// pszList is the name of a file in sprites/ without .txt, pszName the entry in it.
// Loads at the first call, needs a CGLStateGuard. Changes the bound texture then.
const hudimage_t &HudImage_Get( const char *pszList, const char *pszName );

#endif // HUD_IMAGE_H
