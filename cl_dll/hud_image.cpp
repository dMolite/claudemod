//=============================================================================
//
// Purpose: HUD pictures of the game as OpenGL textures, see hud_image.h
//
//=============================================================================
#ifdef _WIN32

#include "winsani_in.h"
#include <windows.h>
#include "winsani_out.h"
#include <GL/glew.h>
#include <stdio.h>
#include <math.h>
#include <string.h>

#include "hud.h"
#include "cl_util.h"
#include "gl_core.h"
#include "hud_image.h"

#define MAX_HUD_IMAGES	64
#define BLACK_LEVEL		44	// the pictures have faint stripes in the background

struct cacheentry_t
{
	char		szList[32];
	char		szName[32];
	hudimage_t	image;
};

static cacheentry_t	s_Cache[MAX_HUD_IMAGES];
static int			s_iCount = 0;
static int			s_iGeneration = 0;

struct spriteentry_t
{
	char	szSprite[64];
	int		iRes;
	int		x, y, w, h;
};

// Finds the entry with the highest resolution
static bool FindEntry( const char *pszList, const char *pszName, spriteentry_t &best )
{
	char szPath[128];
	_snprintf( szPath, sizeof( szPath ) - 1, "sprites/%s.txt", pszList );
	szPath[sizeof( szPath ) - 1] = 0;

	int iLength = 0;
	char *pFile = (char *)gEngfuncs.COM_LoadFile( szPath, 5, &iLength );
	if ( !pFile )
		return false;

	best.iRes = 0;
	int iPos = 0;
	while ( iPos < iLength )
	{
		char szLine[256];
		int iLine = 0;
		while ( iPos < iLength && pFile[iPos] != '\n' )
		{
			if ( iLine < (int)sizeof( szLine ) - 1 )
				szLine[iLine++] = pFile[iPos];
			iPos++;
		}
		iPos++;
		szLine[iLine] = 0;

		char szEntry[64];
		spriteentry_t entry;
		if ( sscanf( szLine, "%63s %d %63s %d %d %d %d", szEntry, &entry.iRes, entry.szSprite, &entry.x, &entry.y, &entry.w, &entry.h ) == 7
			&& !_stricmp( szEntry, pszName ) && entry.iRes > best.iRes )
		{
			best = entry;
		}
	}
	gEngfuncs.COM_FreeFile( pFile );
	return best.iRes > 0;
}

static int ReadInt( const byte *p )
{
	int i;
	memcpy( &i, p, sizeof( i ) );
	return i;
}

// Sprite file: 40 bytes header, colour count, 256 colours, then the first frame
static bool LoadSpriteFile( const spriteentry_t &entry, hudimage_t &image )
{
	const int HEADER = 40, PALETTE = HEADER + 2, FRAME = PALETTE + 256 * 3, PIXELS = FRAME + 20;

	char szPath[128];
	_snprintf( szPath, sizeof( szPath ) - 1, "sprites/%s.spr", entry.szSprite );
	szPath[sizeof( szPath ) - 1] = 0;

	int iLength = 0;
	byte *pFile = gEngfuncs.COM_LoadFile( szPath, 5, &iLength );
	if ( !pFile )
		return false;

	bool bOk = false;
	if ( iLength > PIXELS && !memcmp( pFile, "IDSP", 4 ) && ReadInt( pFile + 4 ) == 2 && ReadInt( pFile + FRAME ) == 0
		&& pFile[HEADER] == 0 && pFile[HEADER + 1] == 1 )
	{
		const int iWidth = ReadInt( pFile + FRAME + 12 );
		const int iHeight = ReadInt( pFile + FRAME + 16 );
		if ( iWidth > 0 && iWidth <= 4096 && iHeight > 0 && iHeight <= 4096 && iWidth * iHeight <= iLength - PIXELS
			&& entry.x >= 0 && entry.y >= 0 && entry.w > 0 && entry.h > 0
			&& entry.w <= iWidth - entry.x && entry.h <= iHeight - entry.y )
		{
			byte brightness[256];
			for ( int i = 0; i < 256; i++ )
			{
				const byte *pColor = pFile + PALETTE + i * 3;
				const int iMax = max( pColor[0], max( pColor[1], pColor[2] ) );
				// Lifts the dark parts, the drawings are thin
				brightness[i] = (byte)( 255.0f * powf( max( iMax - BLACK_LEVEL, 0 ) / (float)( 255 - BLACK_LEVEL ), 0.7f ) );
			}

			// Cut off the empty border, so the picture can be centred
			int iLeft = entry.w, iRight = -1, iTop = entry.h, iBottom = -1;
			for ( int y = 0; y < entry.h; y++ )
			{
				const byte *pLine = pFile + PIXELS + ( entry.y + y ) * iWidth + entry.x;
				for ( int x = 0; x < entry.w; x++ )
				{
					if ( brightness[pLine[x]] > 60 )
					{
						iLeft = min( iLeft, x );
						iRight = max( iRight, x );
						iTop = min( iTop, y );
						iBottom = y;
					}
				}
			}
			if ( iRight < iLeft )
			{
				gEngfuncs.COM_FreeFile( pFile );
				return false;
			}

			// One dark pixel around it for smooth edges
			const int iImageWidth = iRight - iLeft + 3;
			const int iImageHeight = iBottom - iTop + 3;
			byte *pPixels = new byte[iImageWidth * iImageHeight];
			memset( pPixels, 0, iImageWidth * iImageHeight );
			for ( int y = iTop; y <= iBottom; y++ )
			{
				const byte *pLine = pFile + PIXELS + ( entry.y + y ) * iWidth + entry.x;
				for ( int x = iLeft; x <= iRight; x++ )
					pPixels[( y - iTop + 1 ) * iImageWidth + x - iLeft + 1] = brightness[pLine[x]];
			}

			glGenTextures( 1, &image.iTexture );
			glBindTexture( GL_TEXTURE_2D, image.iTexture );
			glPushClientAttrib( GL_CLIENT_PIXEL_STORE_BIT );
			glPixelStorei( GL_UNPACK_SWAP_BYTES, GL_FALSE );
			glPixelStorei( GL_UNPACK_ROW_LENGTH, 0 );
			glPixelStorei( GL_UNPACK_SKIP_ROWS, 0 );
			glPixelStorei( GL_UNPACK_SKIP_PIXELS, 0 );
			glPixelStorei( GL_UNPACK_ALIGNMENT, 1 );
			glTexImage2D( GL_TEXTURE_2D, 0, GL_R8, iImageWidth, iImageHeight, 0, GL_RED, GL_UNSIGNED_BYTE, pPixels );
			glPopClientAttrib();
			glGenerateMipmap( GL_TEXTURE_2D );
			glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR );
			glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
			glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
			glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
			delete[] pPixels;

			image.iWidth = iImageWidth;
			image.iHeight = iImageHeight;
			bOk = true;
		}
	}
	gEngfuncs.COM_FreeFile( pFile );
	return bOk;
}

const hudimage_t &HudImage_Get( const char *pszList, const char *pszName )
{
	static const hudimage_t none = { 0, 0, 0 };

	if ( s_iGeneration != GLCore_Generation() )
	{
		// The old textures died with their context
		s_iGeneration = GLCore_Generation();
		s_iCount = 0;
	}

	for ( int i = 0; i < s_iCount; i++ )
	{
		if ( !strcmp( s_Cache[i].szList, pszList ) && !strcmp( s_Cache[i].szName, pszName ) )
			return s_Cache[i].image;
	}

	if ( s_iCount >= MAX_HUD_IMAGES || strlen( pszList ) >= sizeof( s_Cache[0].szList ) || strlen( pszName ) >= sizeof( s_Cache[0].szName ) )
		return none;

	// Missing pictures stay in the list too, so they are not searched every frame
	cacheentry_t &cache = s_Cache[s_iCount++];
	memset( &cache, 0, sizeof( cache ) );
	strcpy( cache.szList, pszList );
	strcpy( cache.szName, pszName );

	spriteentry_t entry;
	if ( !FindEntry( pszList, pszName, entry ) || !LoadSpriteFile( entry, cache.image ) )
		gEngfuncs.Con_DPrintf( "HUD: no picture for %s in sprites/%s.txt\n", pszName, pszList );
	return cache.image;
}

#endif // _WIN32
