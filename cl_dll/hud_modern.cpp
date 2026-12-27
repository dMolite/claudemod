//=============================================================================
//
// Purpose: New look for health, armor, ammo, weapon menu, pickups, damage, flashlight, crosshair,
// train and messages, see hud_modern.h
//
// All sizes are for a screen height of 1080 and scaled to the real one.
//
//=============================================================================
#ifdef _WIN32

#include "winsani_in.h"
#include <windows.h>
#include "winsani_out.h"
#include <GL/glew.h>

#include "hud.h"
#include "cl_util.h"
#include "gl_core.h"
#include "hud_image.h"
#include "parsemsg.h"
#include "hud_modern.h"

// Clip size and ammo symbol of a weapon, see hl_weapons.cpp
int HUD_GetWeaponMaxClip( int iId );
int HUD_GetWeaponAmmoIcon( int iId );
int HUD_GetWeaponCrosshair( int iId, bool bZoomed );

#define MARGIN_X		48.0f
#define MARGIN_Y		34.0f
#define DIGITS_BIG		42.0f	// height of the numbers
#define DIGITS_SMALL	24.0f
#define BAR_HEIGHT		6.0f
#define BAR_GAP			10.0f	// between number and bar
#define HEALTH_BAR		210.0f
#define ARMOR_BAR		130.0f
#define AMMO_BAR		210.0f
#define MAX_ROUNDS		20		// clips up to this size show every round

#define MENU_X			32.0f
#define MENU_Y			28.0f
#define TAB_WIDTH		44.0f	// a closed slot
#define CARD_WIDTH		256.0f	// a weapon in the open slot
#define CARD_HEIGHT		72.0f
#define MENU_GAP		6.0f
#define MENU_SLOTS		5
#define MAX_MENU_WEAPONS	32

#define PICKUP_BOTTOM	132.0f	// above the ammo
#define PICKUP_ROW		56.0f
#define PICKUP_FADE		0.6f	// seconds
#define MAX_PICKUPS		16

#define DAMAGE_BOTTOM	136.0f	// above health
#define DAMAGE_SIZE		46.0f
#define DAMAGE_ROW		62.0f

#define PAIN_RADIUS		150.0f
#define PAIN_TIME		1.0f	// seconds
#define PAIN_NEAR		50.0f	// from everywhere if closer, like the old display
#define MAX_PAINS		8

#define FLASHLIGHT_BAR	110.0f
#define FLASHLIGHT_LOW	20		// percent

#define TRAIN_X			492.0f	// not further left, the armor is there
#define TRAIN_OFFSET	54.0f	// centre, right of the first third like the old one
#define TRAIN_WIDTH		50.0f
#define TRAIN_ROW		19.0f

#define TEXT_SIZE		32.0f	// of the font
#define TEXT_LINE		40.0f
#define TITLE_SIZE		44.0f	// chapter names
#define TITLE_LINE		54.0f
#define MAX_TEXTS		16
#define LOGO_WIDTH		860.0f
#define MAX_TEXT_COLORS	8192

#define LOW_HEALTH		25
#define LOW_CLIP		0.25f	// part of the clip

// Shapes in fs_hud.frag
enum { SHAPE_TEXT = 0, SHAPE_BOX, SHAPE_CROSS, SHAPE_SHIELD, SHAPE_AMMO, // SHAPE_AMMO + ammoicon_t
	SHAPE_DAMAGE = 20, SHAPE_ARC = 30, SHAPE_FLASHLIGHT, SHAPE_FLASHLIGHT_ON, SHAPE_HITMARK, SHAPE_TRAIN };

// Bits of the HitMark message, same in dlls/weapons.h
#define HITMARK_HIT		(1 << 0)
#define HITMARK_HEAD	(1 << 1)
#define HITMARK_KILL	(1 << 2)

#define HITMARK_TIME		0.25f	// seconds
#define HITMARK_TIME_KILL	0.55f

struct color_t { float r, g, b; };
static const color_t COLOR_NORMAL	= { 1.00f, 0.69f, 0.16f };
static const color_t COLOR_LOW		= { 1.00f, 0.20f, 0.13f };
static const color_t COLOR_LOSS		= { 1.00f, 0.93f, 0.82f };
static const color_t COLOR_SHADOW	= { 0.03f, 0.03f, 0.04f };

// Digits rendered from a Windows font into a texture
struct digits_t
{
	GLuint	iTexture;
	int		iWidth;			// of the texture
	int		iHeight;
	int		iCell;			// width of one digit
	int		iWantedHeight;	// 0 = has to be created
};

// All characters of a Windows font in a texture, 16 in a row
struct font_t
{
	GLuint	iTexture;
	int		iWidth, iHeight;	// of the texture
	int		iCellWidth, iCellHeight;
	int		iPad;				// empty space left and right in the cell
	int		iWantedHeight;		// 0 = has to be created
	int		iAdvance[256];
};

// A value that is shown as a bar. Lost parts stay visible for a moment.
struct bar_t
{
	int		iValue;
	bool	bValid;
	float	flTrail;		// 0-1
	float	flTrailTime;	// the trail waits until then
	float	flFlash;		// 1 = just changed, fades to 0

	void Update( int iNew, float flFraction, float flTime, float dt )
	{
		if ( !bValid )
		{
			bValid = true;
			iValue = iNew;
			flTrail = flFraction;
			flFlash = 0.0f;
			flTrailTime = 0.0f;
		}

		if ( iNew != iValue )
		{
			if ( iNew < iValue )
				flTrailTime = flTime + 0.35f;
			iValue = iNew;
			flFlash = 1.0f;
		}

		flFlash = max( 0.0f, flFlash - dt * 3.0f );
		if ( flTrailTime > flTime + 1.0f )
			flTrailTime = flTime;	// the clock was reset
		if ( flTime >= flTrailTime )
			flTrail -= dt * 0.8f;
		flTrail = max( flTrail, flFraction );
	}
};

static cvar_t	*mod_hud = NULL;
static cvar_t	*mod_hud_scale = NULL;
static cvar_t	*mod_hitmark = NULL;
static cvar_t	*mod_crosshair = NULL;
static cvar_t	*crosshair = NULL;	// of the engine

static int		s_iGeneration = 0;
static int		s_iReload = 0;
static GLuint	s_iProgram = 0;
static GLuint	s_iVertexArray = 0;
static digits_t	s_Big, s_Small;
static font_t	s_TextFont, s_TitleFont;

static float	s_flScale = 1.0f;
static float	s_flTime = 0.0f;
static float	s_flLastTime = 0.0f;

// Values of this frame
static bool		s_bHealth, s_bArmor, s_bAmmo;
static int		s_iHealth, s_iArmor;
static int		s_iWeaponId, s_iClip, s_iReserve, s_iSecondary;

static bool		s_bMenu;
static int		s_iActiveSlot;
static hudweapon_t	s_Weapons[MAX_MENU_WEAPONS];
static int		s_iNumWeapons;
static float	s_flMenuOpen = 0.0f;	// 0-1, fades in
static hudpickup_t	s_Pickups[MAX_PICKUPS];
static int		s_iNumPickups;

static int		s_iNumDamage;
static struct { int iType, iRow; float flAlpha; } s_Damage[MODERNHUD_DAMAGE_TYPES];

static bool		s_bPain;
static struct { float vecFrom[3]; float flLeft; } s_Pains[MAX_PAINS];

static bool		s_bFlashlight, s_bFlashlightOn;
static int		s_iBattery;
static float	s_flFlashlight = 0.0f;	// 0-1, hidden while it is off and full

static int		s_iTrain = 0;			// 0 = not on a train
static int		s_iLastTrain = 0;
static float	s_flTrainFlash = 0.0f;

static struct { const char *pszText; float x, y; bool bTitle; int iFirstColor; } s_Texts[MAX_TEXTS];
static int		s_iNumTexts = 0;
static struct { float r, g, b, a; } s_TextColors[MAX_TEXT_COLORS];
static int		s_iNumTextColors = 0;

static bool		s_bLogo = false;
static struct { float x, y, flWrite, flAlpha; } s_Logo;

static bool		s_bCrosshair, s_bCrosshairTarget;
static int		s_iCrosshair;

static int		s_bitsHitMark = 0;
static float	s_flHitMark = 0.0f;		// 1 = new, 0 = gone

static bar_t	s_HealthBar, s_ArmorBar, s_ClipBar;
static int		s_iLastWeapon = -1;
static int		s_iSeenClip = 0;	// largest clip seen, if the weapon does not tell

static int MsgFunc_HitMark( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	const int bits = READ_BYTE();

	// A normal hit on someone else does not hide a kill that was just shown
	if ( !( s_bitsHitMark & HITMARK_KILL ) || ( bits & HITMARK_KILL ) || s_flHitMark < 0.5f )
	{
		s_bitsHitMark = bits;
		s_flHitMark = 1.0f;
	}
	return 1;
}

void ModernHud_Init( void )
{
	mod_crosshair = CVAR_CREATE( "mod_crosshair", "1", FCVAR_ARCHIVE );
	mod_hitmark = CVAR_CREATE( "mod_hitmark", "1", FCVAR_ARCHIVE );
	gEngfuncs.pfnHookUserMsg( "HitMark", MsgFunc_HitMark );
	mod_hud = CVAR_CREATE( "mod_hud", "1", FCVAR_ARCHIVE );
	mod_hud_scale = CVAR_CREATE( "mod_hud_scale", "1", FCVAR_ARCHIVE );
}

void ModernHud_VidInit( void )
{
	s_HealthBar.bValid = s_ArmorBar.bValid = s_ClipBar.bValid = false;
	s_bHealth = s_bArmor = s_bAmmo = false;
	s_bMenu = s_bPain = s_bFlashlight = false;
	s_iNumWeapons = s_iNumPickups = s_iNumDamage = 0;
	s_flFlashlight = 0.0f;
	ModernHud_ClearPain();
	s_flHitMark = 0.0f;
	s_iTrain = s_iLastTrain = 0;
	s_iNumTexts = s_iNumTextColors = 0;
	s_bLogo = false;
	s_iLastWeapon = -1;
}

bool ModernHud_Active( void )
{
	if ( !mod_hud || !mod_hud->value || !GLCore_Ready() )
		return false;

	if ( s_iGeneration != GLCore_Generation() )
	{
		// Old numbers belong to a dead context, forget them without deleting
		s_iGeneration = GLCore_Generation();
		s_iReload = GLCore_ReloadCount();
		memset( &s_Big, 0, sizeof( s_Big ) );
		memset( &s_Small, 0, sizeof( s_Small ) );
		memset( &s_TextFont, 0, sizeof( s_TextFont ) );
		memset( &s_TitleFont, 0, sizeof( s_TitleFont ) );
		glGenVertexArrays( 1, &s_iVertexArray );
		s_iProgram = GLCore_LoadProgram( "gl_shaders/vs_hud.vert", "gl_shaders/fs_hud.frag" );
	}
	else if ( s_iReload != GLCore_ReloadCount() )
	{
		// A file with an error keeps the last working version
		s_iReload = GLCore_ReloadCount();
		const GLuint iNew = GLCore_LoadProgram( "gl_shaders/vs_hud.vert", "gl_shaders/fs_hud.frag" );
		if ( iNew )
		{
			glDeleteProgram( s_iProgram );
			s_iProgram = iNew;
		}
	}

	return s_iProgram != 0;
}

void ModernHud_SetHealth( int iHealth )
{
	s_bHealth = true;
	s_iHealth = max( iHealth, 0 );
}

void ModernHud_SetArmor( int iArmor )
{
	s_bArmor = true;
	s_iArmor = max( iArmor, 0 );
}

void ModernHud_SetAmmo( int iWeaponId, int iClip, int iReserve, int iSecondary )
{
	s_bAmmo = true;
	s_iWeaponId = iWeaponId;
	s_iClip = iClip;
	s_iReserve = iReserve;
	s_iSecondary = iSecondary;
}

void ModernHud_SetWeaponMenu( int iActiveSlot )
{
	s_bMenu = true;
	s_iActiveSlot = iActiveSlot;
	s_iNumWeapons = 0;
}

void ModernHud_AddWeapon( const hudweapon_t &weapon )
{
	if ( s_iNumWeapons < MAX_MENU_WEAPONS && weapon.iSlot >= 0 && weapon.iSlot < MENU_SLOTS )
		s_Weapons[s_iNumWeapons++] = weapon;
}

void ModernHud_AddPickup( const hudpickup_t &pickup )
{
	if ( s_iNumPickups < MAX_PICKUPS )
		s_Pickups[s_iNumPickups++] = pickup;
}

void ModernHud_AddDamage( int iType, int iRow, float flAlpha )
{
	if ( iType < 0 || iType >= MODERNHUD_DAMAGE_TYPES || s_iNumDamage >= MODERNHUD_DAMAGE_TYPES )
		return;
	s_Damage[s_iNumDamage].iType = iType;
	s_Damage[s_iNumDamage].iRow = iRow;
	s_Damage[s_iNumDamage].flAlpha = flAlpha;
	s_iNumDamage++;
}

void ModernHud_AddPain( const float *vecFrom )
{
	// The same attacker again, a free place or the oldest one
	int iBest = 0;
	for ( int i = 0; i < MAX_PAINS; i++ )
	{
		const float dx = s_Pains[i].vecFrom[0] - vecFrom[0], dy = s_Pains[i].vecFrom[1] - vecFrom[1];
		if ( s_Pains[i].flLeft > 0.0f && dx * dx + dy * dy < 64.0f * 64.0f )
		{
			iBest = i;
			break;
		}
		if ( s_Pains[i].flLeft < s_Pains[iBest].flLeft )
			iBest = i;
	}
	for ( int j = 0; j < 3; j++ )
		s_Pains[iBest].vecFrom[j] = vecFrom[j];
	s_Pains[iBest].flLeft = PAIN_TIME;
}

void ModernHud_ClearPain( void )
{
	memset( s_Pains, 0, sizeof( s_Pains ) );
}

void ModernHud_ShowPain( void )
{
	s_bPain = true;
}

void ModernHud_SetFlashlight( bool bOn, int iBattery )
{
	s_bFlashlight = true;
	s_bFlashlightOn = bOn;
	s_iBattery = iBattery;
}

void ModernHud_AddText( const char *pszText, float x, float y, bool bTitle )
{
	if ( s_iNumTexts >= MAX_TEXTS )
		return;
	s_Texts[s_iNumTexts].pszText = pszText;
	s_Texts[s_iNumTexts].x = x;
	s_Texts[s_iNumTexts].y = y;
	s_Texts[s_iNumTexts].bTitle = bTitle;
	s_Texts[s_iNumTexts].iFirstColor = s_iNumTextColors;
	s_iNumTexts++;
}

void ModernHud_AddTextColor( float r, float g, float b, float flAlpha )
{
	if ( s_iNumTextColors >= MAX_TEXT_COLORS )
		return;
	s_TextColors[s_iNumTextColors].r = r;
	s_TextColors[s_iNumTextColors].g = g;
	s_TextColors[s_iNumTextColors].b = b;
	s_TextColors[s_iNumTextColors].a = flAlpha;
	s_iNumTextColors++;
}

void ModernHud_SetLogo( float x, float y, float flWrite, float flAlpha )
{
	s_bLogo = true;
	s_Logo.x = x;
	s_Logo.y = y;
	s_Logo.flWrite = flWrite;
	s_Logo.flAlpha = flAlpha;
}

void ModernHud_SetTrain( int iPosition )
{
	s_iTrain = iPosition;
}

bool ModernHud_CrosshairActive( void )
{
	return mod_crosshair && mod_crosshair->value && ModernHud_Active();
}

void ModernHud_SetCrosshair( int iWeaponId, bool bZoomed, bool bOnTarget )
{
	if ( !crosshair )
		crosshair = gEngfuncs.pfnGetCvarPointer( "crosshair" );
	s_bCrosshair = !crosshair || crosshair->value;
	s_iCrosshair = HUD_GetWeaponCrosshair( iWeaponId, bZoomed );
	s_bCrosshairTarget = bOnTarget;
}

//-----------------------------------------------------------------------------
// Digits. The font is only used at runtime, nothing of it is shipped.
//-----------------------------------------------------------------------------

// Draws 0-9 side by side. Returns the first and last line with ink.
static bool DrawDigits( HDC hDC, int iFontHeight, int iCell, int iWidth, int iHeight, const DWORD *pBits, int &iTop, int &iBottom )
{
	HFONT hFont = CreateFontA( -iFontHeight, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, ANSI_CHARSET, OUT_TT_PRECIS,
		CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, "Bahnschrift" );
	if ( !hFont )
		return false;

	HGDIOBJ hOldFont = SelectObject( hDC, hFont );
	RECT rc = { 0, 0, iWidth, iHeight };
	FillRect( hDC, &rc, (HBRUSH)GetStockObject( BLACK_BRUSH ) );
	SetTextColor( hDC, RGB( 255, 255, 255 ) );
	SetBkMode( hDC, TRANSPARENT );
	SetTextAlign( hDC, TA_CENTER | TA_TOP );
	for ( int i = 0; i < 10; i++ )
	{
		const char ch = (char)( '0' + i );
		TextOutA( hDC, i * iCell + iCell / 2, 0, &ch, 1 );
	}
	GdiFlush();
	SelectObject( hDC, hOldFont );
	DeleteObject( hFont );

	iTop = iHeight;
	iBottom = -1;
	for ( int y = 0; y < iHeight; y++ )
	{
		for ( int x = 0; x < iWidth; x++ )
		{
			if ( ( pBits[y * iWidth + x] & 0xFF ) > 100 )
			{
				iTop = min( iTop, y );
				iBottom = y;
				break;
			}
		}
	}
	return iBottom >= iTop;
}

static void CreateDigits( digits_t &digits, int iWantedHeight )
{
	glDeleteTextures( 1, &digits.iTexture );
	memset( &digits, 0, sizeof( digits ) );
	digits.iWantedHeight = iWantedHeight;	// also if it fails, do not try every frame

	const int iCell = iWantedHeight;		// wide enough for every digit
	const int iWidth = iCell * 10;
	const int iHeight = iWantedHeight * 2;

	BITMAPINFO bmi;
	memset( &bmi, 0, sizeof( bmi ) );
	bmi.bmiHeader.biSize = sizeof( bmi.bmiHeader );
	bmi.bmiHeader.biWidth = iWidth;
	bmi.bmiHeader.biHeight = -iHeight;
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 32;

	HDC hDC = CreateCompatibleDC( NULL );
	DWORD *pBits = NULL;
	HBITMAP hBitmap = hDC ? CreateDIBSection( hDC, &bmi, DIB_RGB_COLORS, (void **)&pBits, NULL, 0 ) : NULL;
	if ( hBitmap && pBits )
	{
		HGDIOBJ hOldBitmap = SelectObject( hDC, hBitmap );

		// Fonts differ: measure once, then hit the wanted height exactly
		int iTop, iBottom;
		int iFontHeight = iWantedHeight * 4 / 3;
		bool bOk = DrawDigits( hDC, iFontHeight, iCell, iWidth, iHeight, pBits, iTop, iBottom );
		for ( int i = 0; bOk && i < 4 && iBottom - iTop + 1 != iWantedHeight; i++ )
		{
			iFontHeight = max( 4, iFontHeight * iWantedHeight / ( iBottom - iTop + 1 ) );
			bOk = DrawDigits( hDC, iFontHeight, iCell, iWidth, iHeight, pBits, iTop, iBottom );
		}

		if ( bOk )
		{
			// Widest digit decides the distance, so numbers do not jump
			int iInk = 0;
			for ( int i = 0; i < 10; i++ )
			{
				int iLeft = iCell, iRight = -1;
				for ( int y = iTop; y <= iBottom; y++ )
				{
					for ( int x = 0; x < iCell; x++ )
					{
						if ( ( pBits[y * iWidth + i * iCell + x] & 0xFF ) > 60 )
						{
							iLeft = min( iLeft, x );
							iRight = max( iRight, x );
						}
					}
				}
				iInk = max( iInk, iRight - iLeft + 1 );
			}

			glGenTextures( 1, &digits.iTexture );
			glBindTexture( GL_TEXTURE_2D, digits.iTexture );
			glPushClientAttrib( GL_CLIENT_PIXEL_STORE_BIT );
			glPixelStorei( GL_UNPACK_SWAP_BYTES, GL_FALSE );
			glPixelStorei( GL_UNPACK_ROW_LENGTH, 0 );
			glPixelStorei( GL_UNPACK_SKIP_ROWS, 0 );
			glPixelStorei( GL_UNPACK_SKIP_PIXELS, 0 );
			glPixelStorei( GL_UNPACK_ALIGNMENT, 4 );
			const int iRows = iBottom - iTop + 1;
			glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA8, iWidth, iRows, 0, GL_BGRA, GL_UNSIGNED_BYTE, pBits + iTop * iWidth );
			glPopClientAttrib();
			glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
			glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
			glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
			glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );

			digits.iWidth = iWidth;
			digits.iHeight = iRows;
			digits.iCell = min( iCell, iInk + max( 1, iWantedHeight / 16 ) );
		}
		SelectObject( hDC, hOldBitmap );
	}
	if ( hBitmap )
		DeleteObject( hBitmap );
	if ( hDC )
		DeleteDC( hDC );
}

static void CreateTextFont( font_t &font, int iWantedHeight )
{
	glDeleteTextures( 1, &font.iTexture );
	memset( &font, 0, sizeof( font ) );
	font.iWantedHeight = iWantedHeight;	// also if it fails, do not try every frame

	HDC hDC = CreateCompatibleDC( NULL );
	// The default charset fits to the language of Windows
	HFONT hFont = CreateFontA( -iWantedHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
		CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, "Bahnschrift" );
	if ( hDC && hFont )
	{
		HGDIOBJ hOldFont = SelectObject( hDC, hFont );
		TEXTMETRICA tm;
		memset( &tm, 0, sizeof( tm ) );
		GetTextMetricsA( hDC, &tm );

		int iWidest = 1;
		for ( int i = 32; i < 256; i++ )
		{
			const char ch = (char)i;
			SIZE size;
			if ( GetTextExtentPoint32A( hDC, &ch, 1, &size ) )
				font.iAdvance[i] = size.cx;
			iWidest = max( iWidest, font.iAdvance[i] );
		}
		font.iPad = max( 1, iWantedHeight / 8 );
		font.iCellWidth = iWidest + font.iPad * 2;
		font.iCellHeight = max( 1, (int)tm.tmHeight ) + 2;
		font.iWidth = font.iCellWidth * 16;
		font.iHeight = font.iCellHeight * 14;

		BITMAPINFO bmi;
		memset( &bmi, 0, sizeof( bmi ) );
		bmi.bmiHeader.biSize = sizeof( bmi.bmiHeader );
		bmi.bmiHeader.biWidth = font.iWidth;
		bmi.bmiHeader.biHeight = -font.iHeight;
		bmi.bmiHeader.biPlanes = 1;
		bmi.bmiHeader.biBitCount = 32;
		DWORD *pBits = NULL;
		HBITMAP hBitmap = CreateDIBSection( hDC, &bmi, DIB_RGB_COLORS, (void **)&pBits, NULL, 0 );
		if ( hBitmap && pBits )
		{
			HGDIOBJ hOldBitmap = SelectObject( hDC, hBitmap );
			SetTextColor( hDC, RGB( 255, 255, 255 ) );
			SetBkMode( hDC, TRANSPARENT );
			for ( int i = 32; i < 256; i++ )
			{
				const char ch = (char)i;
				TextOutA( hDC, ( i % 16 ) * font.iCellWidth + font.iPad, ( i / 16 - 2 ) * font.iCellHeight + 1, &ch, 1 );
			}
			GdiFlush();

			glGenTextures( 1, &font.iTexture );
			glBindTexture( GL_TEXTURE_2D, font.iTexture );
			glPushClientAttrib( GL_CLIENT_PIXEL_STORE_BIT );
			glPixelStorei( GL_UNPACK_SWAP_BYTES, GL_FALSE );
			glPixelStorei( GL_UNPACK_ROW_LENGTH, 0 );
			glPixelStorei( GL_UNPACK_SKIP_ROWS, 0 );
			glPixelStorei( GL_UNPACK_SKIP_PIXELS, 0 );
			glPixelStorei( GL_UNPACK_ALIGNMENT, 4 );
			glTexImage2D( GL_TEXTURE_2D, 0, GL_R8, font.iWidth, font.iHeight, 0, GL_BGRA, GL_UNSIGNED_BYTE, pBits );
			glPopClientAttrib();
			glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
			glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
			glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
			glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
			SelectObject( hDC, hOldBitmap );
		}
		if ( hBitmap )
			DeleteObject( hBitmap );
		SelectObject( hDC, hOldFont );
	}
	if ( hFont )
		DeleteObject( hFont );
	if ( hDC )
		DeleteDC( hDC );
}

//-----------------------------------------------------------------------------
// Drawing, all values in real pixels
//-----------------------------------------------------------------------------
static float S( float flSize )
{
	return floorf( flSize * s_flScale + 0.5f );
}

static void DrawShape( int iShape, float x, float y, float w, float h, const color_t &color, float flAlpha, float flRadius = 0.0f, float flSoft = 1.0f )
{
	if ( w <= 0.0f || h <= 0.0f )
		return;

	glUniform1i( glGetUniformLocation( s_iProgram, "u_Shape" ), iShape );
	glUniform4f( glGetUniformLocation( s_iProgram, "u_Rect" ), x, y, w, h );
	glUniform4f( glGetUniformLocation( s_iProgram, "u_Color" ), color.r, color.g, color.b, min( flAlpha, 1.0f ) );
	glUniform1f( glGetUniformLocation( s_iProgram, "u_Radius" ), min( flRadius, min( w, h ) * 0.5f ) );
	glUniform1f( glGetUniformLocation( s_iProgram, "u_Soft" ), flSoft );
	glUniform1f( glGetUniformLocation( s_iProgram, "u_Grow" ), iShape == SHAPE_TEXT ? 0.0f : flSoft );
	glDrawArrays( GL_TRIANGLE_STRIP, 0, 4 );
}

static int NumDigits( int iNumber )
{
	return iNumber >= 1000 ? 4 : iNumber >= 100 ? 3 : iNumber >= 10 ? 2 : 1;
}

static float NumberWidth( const digits_t &digits, int iNumber )
{
	return (float)( NumDigits( iNumber ) * digits.iCell );
}

// y is the top of the digits
static void DrawNumber( const digits_t &digits, float x, float y, int iNumber, const color_t &color, float flAlpha )
{
	if ( !digits.iTexture )
		return;

	iNumber = min( iNumber, 9999 );
	glBindTexture( GL_TEXTURE_2D, digits.iTexture );
	const float flCell = digits.iWidth / 10.0f;
	const float flBorder = ( flCell - digits.iCell ) * 0.5f;

	for ( int i = NumDigits( iNumber ) - 1; i >= 0; i-- )
	{
		const int iDigit = iNumber % 10;
		iNumber /= 10;

		const float flLeft = floorf( iDigit * flCell + flBorder );
		glUniform4f( glGetUniformLocation( s_iProgram, "u_TexRect" ), flLeft / digits.iWidth, 0.0f, ( flLeft + digits.iCell ) / digits.iWidth, 1.0f );

		// Shadow first, keeps the number readable on bright walls
		const float flShadow = max( 1.0f, S( 2 ) );
		DrawShape( SHAPE_TEXT, x + i * digits.iCell + flShadow, y + flShadow, (float)digits.iCell, (float)digits.iHeight, COLOR_SHADOW, flAlpha * 0.55f );
		DrawShape( SHAPE_TEXT, x + i * digits.iCell, y, (float)digits.iCell, (float)digits.iHeight, color, flAlpha );
	}
}

// Empty part of a bar: dark on bright walls, faintly coloured in the dark
static void DrawTrack( float x, float y, float w, float h, const color_t &color, float flRadius )
{
	DrawShape( SHAPE_BOX, x, y, w, h, COLOR_SHADOW, 0.55f, flRadius );
	DrawShape( SHAPE_BOX, x, y, w, h, color, 0.16f, flRadius );
}

static void DrawBar( float x, float y, float w, float flFraction, float flTrail, const color_t &color, float flAlpha )
{
	const float h = S( BAR_HEIGHT ), r = h * 0.5f;
	DrawTrack( x, y, w, h, color, r );
	if ( flTrail > flFraction )
		DrawShape( SHAPE_BOX, x, y, max( h, w * flTrail ), h, COLOR_LOSS, 0.8f, r );
	if ( flFraction > 0.0f )
		DrawShape( SHAPE_BOX, x, y, max( h, w * flFraction ), h, color, flAlpha, r );
}

// Soft dark cloud behind a group
static void DrawBackdrop( float x, float y, float w, float h )
{
	const float flSoft = S( 70 );
	DrawShape( SHAPE_BOX, x, y, w, h, COLOR_SHADOW, 0.42f, S( 24 ), flSoft );
}

static color_t Blend( const color_t &a, const color_t &b, float t )
{
	color_t c = { a.r + ( b.r - a.r ) * t, a.g + ( b.g - a.g ) * t, a.b + ( b.b - a.b ) * t };
	return c;
}

// Colour and brightness of a value: red and pulsing if low, bright after a change
static void GetStyle( bool bLow, float flFlash, color_t &color, float &flAlpha )
{
	color = bLow ? COLOR_LOW : COLOR_NORMAL;
	flAlpha = 0.88f;
	if ( bLow )
		flAlpha = 0.8f + 0.2f * sinf( s_flTime * 7.0f );
	color = Blend( color, COLOR_LOSS, flFlash * 0.6f );
	flAlpha += ( 1.0f - flAlpha ) * flFlash;
}

static void DrawHealthAndArmor( float flBottom, float dt )
{
	const float flBarY = flBottom - S( BAR_HEIGHT );
	const float flNumberBottom = flBarY - S( BAR_GAP );
	const float flTop = flNumberBottom - S( DIGITS_BIG );
	float x = S( MARGIN_X );
	color_t color;
	float flAlpha;

	DrawBackdrop( x - S( 8 ), flTop, S( HEALTH_BAR ) + ( s_bArmor ? S( 44 + ARMOR_BAR ) : 0.0f ) + S( 16 ), flBottom - flTop );

	if ( s_bHealth )
	{
		const float flFraction = min( s_iHealth / 100.0f, 1.0f );
		s_HealthBar.Update( s_iHealth, flFraction, s_flTime, dt );
		GetStyle( s_iHealth <= LOW_HEALTH, s_HealthBar.flFlash, color, flAlpha );

		const float flIcon = S( 32 );
		DrawShape( SHAPE_CROSS, x, flNumberBottom - S( DIGITS_BIG * 0.5f ) - flIcon * 0.5f, flIcon, flIcon, color, flAlpha, S( 2 ) );
		DrawNumber( s_Big, x + flIcon + S( 14 ), flTop, s_iHealth, color, flAlpha );
		DrawBar( x, flBarY, S( HEALTH_BAR ), flFraction, s_HealthBar.flTrail, color, flAlpha );
	}
	x += S( HEALTH_BAR + 44 );

	if ( s_bArmor )
	{
		const float flFraction = min( s_iArmor / 100.0f, 1.0f );
		s_ArmorBar.Update( s_iArmor, flFraction, s_flTime, dt );
		GetStyle( false, s_ArmorBar.flFlash, color, flAlpha );
		if ( s_iArmor == 0 )
			flAlpha *= 0.45f;

		const float flIcon = S( 24 );
		DrawShape( SHAPE_SHIELD, x, flNumberBottom - S( DIGITS_SMALL * 0.5f ) - S( 13 ), flIcon, S( 26 ), color, flAlpha );
		DrawNumber( s_Small, x + flIcon + S( 10 ), flNumberBottom - S( DIGITS_SMALL ), s_iArmor, color, flAlpha );
		DrawBar( x, flBarY, S( ARMOR_BAR ), flFraction, s_ArmorBar.flTrail, color, flAlpha );
	}
}

static void DrawTrain( float flScreenWidth, float flBottom, float dt )
{
	if ( s_iTrain != s_iLastTrain )
	{
		s_iLastTrain = s_iTrain;
		s_flTrainFlash = 1.0f;
	}
	s_flTrainFlash = max( 0.0f, s_flTrainFlash - dt * 3.0f );

	const float w = S( TRAIN_WIDTH ), h = S( 17 ), flRow = S( TRAIN_ROW );
	const float x = max( S( TRAIN_X ), floorf( flScreenWidth / 3.0f + S( TRAIN_OFFSET ) - w * 0.5f ) );
	DrawBackdrop( x, flBottom - flRow * 5.0f, w, flRow * 5.0f );

	color_t color;
	float flAlpha;
	GetStyle( false, s_flTrainFlash, color, flAlpha );

	// From the bottom: back, stop, three steps forward
	for ( int i = 0; i < 5; i++ )
	{
		const bool bStop = i == 1;
		const bool bLit = i == 0 ? s_iTrain == 5 : bStop ? s_iTrain == 1 : s_iTrain < 5 && s_iTrain >= i;
		const float y = flBottom - ( i + 1 ) * flRow;
		const float flThick = max( 1.0f, S( 5 ) * 0.5f );

		glUniform2f( glGetUniformLocation( s_iProgram, "u_Arc" ), i == 0 ? -1.0f : 1.0f, 0.0f );
		for ( int iLayer = 0; iLayer < 2; iLayer++ )
		{
			const color_t &c = iLayer ? ( bLit ? color : COLOR_NORMAL ) : COLOR_SHADOW;
			const float a = iLayer ? ( bLit ? flAlpha : 0.18f ) : 0.5f;
			if ( bStop )
				DrawShape( SHAPE_BOX, x, y + floorf( ( h - S( 6 ) ) * 0.5f ), w, S( 6 ), c, a, S( 3 ) );
			else
				DrawShape( SHAPE_TRAIN, x, y, w, h, c, a, flThick );
		}
	}
}

static void DrawAmmo( float flRight, float flBottom, float dt )
{
	const float flBarY = flBottom - S( BAR_HEIGHT );
	const float flNumberBottom = flBarY - S( BAR_GAP );
	const float flTop = flNumberBottom - S( DIGITS_BIG );
	const float flBarX = flRight - S( AMMO_BAR );
	const bool bClip = s_iClip >= 0;
	color_t color;
	float flAlpha;

	if ( s_iWeaponId != s_iLastWeapon )
	{
		s_iLastWeapon = s_iWeaponId;
		s_iSeenClip = 0;
		s_ClipBar.bValid = false;
	}

	int iMaxClip = 0;
	if ( bClip )
	{
		s_iSeenClip = max( s_iSeenClip, s_iClip );
		iMaxClip = max( max( HUD_GetWeaponMaxClip( s_iWeaponId ), s_iSeenClip ), 1 );
	}

	const float flSecondary = s_iSecondary > 0 ? S( 90 ) : 0.0f;
	DrawBackdrop( flBarX - S( 8 ) - flSecondary, flTop, S( AMMO_BAR + 16 ) + flSecondary, flBottom - flTop );

	// Large number: the clip, or everything if the weapon has none
	const int iMain = bClip ? s_iClip : s_iReserve;
	const float flFraction = bClip ? min( (float)s_iClip / iMaxClip, 1.0f ) : 0.0f;
	s_ClipBar.Update( iMain, flFraction, s_flTime, dt );
	const bool bLow = bClip ? s_iClip <= iMaxClip * LOW_CLIP : s_iReserve == 0;
	GetStyle( bLow, s_ClipBar.flFlash * 0.5f, color, flAlpha );

	float x = flRight;
	if ( bClip )
	{
		// Reserve at the right, fixed space for three digits
		x -= 3 * s_Small.iCell;
		color_t reserve;
		float flReserveAlpha;
		GetStyle( s_iReserve == 0, 0.0f, reserve, flReserveAlpha );
		DrawNumber( s_Small, flRight - NumberWidth( s_Small, s_iReserve ), flNumberBottom - S( DIGITS_SMALL ), s_iReserve, reserve, flReserveAlpha * 0.8f );
		x -= S( 14 );
	}
	DrawNumber( s_Big, x - NumberWidth( s_Big, iMain ), flTop, iMain, color, flAlpha );

	const int iIcon = HUD_GetWeaponAmmoIcon( s_iWeaponId );
	const float flIconHeight = S( 34 );
	const float flIconWidth = iIcon == AMMOICON_BULLET ? S( 13 ) : flIconHeight;
	DrawShape( SHAPE_AMMO + iIcon, flBarX, flNumberBottom - floorf( ( S( DIGITS_BIG ) + flIconHeight ) * 0.5f ), flIconWidth, flIconHeight, color, flAlpha );

	if ( bClip && iMaxClip <= MAX_ROUNDS )
	{
		// One mark for every round, whole pixels so all look the same
		const float flGap = max( 1.0f, S( 3 ) );
		const float flWidth = floorf( ( S( AMMO_BAR ) + flGap ) / iMaxClip ) - flGap;
		const float flStart = flRight - iMaxClip * ( flWidth + flGap ) + flGap;
		for ( int i = 0; i < iMaxClip; i++ )
		{
			const float flX = flStart + i * ( flWidth + flGap );
			DrawTrack( flX, flBarY, flWidth, S( BAR_HEIGHT ), color, S( 2 ) );
			// Empties from the left, the last rounds stay next to the reserve
			if ( i >= iMaxClip - s_iClip )
				DrawShape( SHAPE_BOX, flX, flBarY, flWidth, S( BAR_HEIGHT ), color, flAlpha, S( 2 ) );
		}
	}
	else if ( bClip )
	{
		DrawBar( flBarX, flBarY, S( AMMO_BAR ), flFraction, s_ClipBar.flTrail, color, flAlpha );
	}

	// Grenades of the MP5
	if ( s_iSecondary > 0 )
	{
		const float flX = flBarX - S( 90 );
		GetStyle( false, 0.0f, color, flAlpha );
		DrawShape( SHAPE_AMMO + AMMOICON_BULLET, flX, flNumberBottom - S( 26 ), S( 14 ), S( 26 ), color, flAlpha );
		DrawNumber( s_Small, flX + S( 24 ), flNumberBottom - S( DIGITS_SMALL ), s_iSecondary, color, flAlpha );
	}
}

// Fits a picture of the game into the rectangle. False if there is none.
static bool DrawImage( const char *pszList, const char *pszName, float x, float y, float w, float h, bool bRight, const color_t &color, float flAlpha )
{
	const hudimage_t &image = HudImage_Get( pszList, pszName );
	if ( !image.iTexture )
		return false;

	const float flSize = min( w / image.iWidth, h / image.iHeight );
	const float flWidth = floorf( image.iWidth * flSize + 0.5f );
	const float flHeight = floorf( image.iHeight * flSize + 0.5f );
	x += bRight ? w - flWidth : floorf( ( w - flWidth ) * 0.5f );
	y += floorf( ( h - flHeight ) * 0.5f );

	glBindTexture( GL_TEXTURE_2D, image.iTexture );
	glUniform4f( glGetUniformLocation( s_iProgram, "u_TexRect" ), 0.0f, 0.0f, 1.0f, 1.0f );
	const float flShadow = max( 1.0f, S( 2 ) );
	DrawShape( SHAPE_TEXT, x + flShadow, y + flShadow, flWidth, flHeight, COLOR_SHADOW, flAlpha * 0.55f );
	DrawShape( SHAPE_TEXT, x, y, flWidth, flHeight, color, flAlpha );
	return true;
}

// The letters are the ones of the game, both halves of the picture put together again
static void DrawLogo( float flScreenWidth, float flScreenHeight )
{
	// Pixels in the large version of the sprites
	const float WIDTH = 1428.0f, HEIGHT = 90.0f;
	static const struct { int iHalf; float flLeft, flRight; } letters[] =
	{
		{ 0, 0, 100 }, { 0, 110, 300 }, { 0, 320, 500 }, { 0, 520, 660 }, { 0, 670, 768 },		// H lambda L F -
		{ 1, 0, 170 }, { 1, 180, 330 }, { 1, 350, 530 }, { 1, 540, 660 },						// L I F E
	};
	// Where the halves start, their empty border is cut off when they are loaded
	static const struct { const char *pszName; float flStart, flCutX, flCutY; } halves[2] =
	{
		{ "title_half", 0.0f, 2.0f, 1.0f },
		{ "title_life", 768.0f, 51.0f, 2.0f },
	};
	const int NUM_LETTERS = sizeof( letters ) / sizeof( letters[0] );

	const float flWidth = min( S( LOGO_WIDTH ), flScreenWidth * 0.86f );
	const float flScale = flWidth / WIDTH, flHeight = HEIGHT * flScale;
	const float px = s_Logo.x, py = s_Logo.y;
	float x = px == -1.0f ? ( flScreenWidth - flWidth ) * 0.5f : px < 0.0f ? ( 1.0f + px ) * flScreenWidth - flWidth : px * flScreenWidth;
	float y = py == -1.0f ? ( flScreenHeight - flHeight ) * 0.5f : py < 0.0f ? ( 1.0f + py ) * flScreenHeight - flHeight : py * flScreenHeight;
	x = floorf( max( 0.0f, min( x, flScreenWidth - flWidth ) ) );
	y = floorf( max( 0.0f, min( y, flScreenHeight - flHeight ) ) );

	const float flShadow = max( 1.0f, S( 2 ) );
	for ( int i = 0; i < NUM_LETTERS; i++ )
	{
		const hudimage_t &image = HudImage_Get( "hud", halves[letters[i].iHalf].pszName );
		if ( !image.iTexture )
			return;

		// One letter after the other, every one fades in softly
		float flLetter = ( s_Logo.flWrite * ( NUM_LETTERS + 3.0f ) - i ) / 4.0f;
		flLetter = max( 0.0f, min( flLetter, 1.0f ) );
		const float flAlpha = flLetter * flLetter * ( 3.0f - 2.0f * flLetter ) * s_Logo.flAlpha;
		if ( flAlpha <= 0.0f )
			continue;

		const float flCutX = halves[letters[i].iHalf].flCutX;
		const float flFrom = max( letters[i].flLeft - flCutX, 0.0f );
		const float flTo = min( letters[i].flRight - flCutX, (float)image.iWidth );
		glBindTexture( GL_TEXTURE_2D, image.iTexture );
		glUniform4f( glGetUniformLocation( s_iProgram, "u_TexRect" ), flFrom / image.iWidth, 0.0f, flTo / image.iWidth, 1.0f );

		const float lx = x + ( halves[letters[i].iHalf].flStart + flCutX + flFrom ) * flScale;
		const float ly = y + halves[letters[i].iHalf].flCutY * flScale;
		const float lw = ( flTo - flFrom ) * flScale, lh = image.iHeight * flScale;
		static const color_t white = { 1.0f, 1.0f, 1.0f };
		DrawShape( SHAPE_TEXT, lx + flShadow, ly + flShadow, lw, lh, COLOR_SHADOW, flAlpha * 0.7f );
		DrawShape( SHAPE_TEXT, lx, ly, lw, lh, i == 1 ? COLOR_NORMAL : white, flAlpha );
	}

	// The same line as under chapter names
	const float flPart = s_Logo.flWrite * s_Logo.flWrite * ( 3.0f - 2.0f * s_Logo.flWrite );
	const float flLength = flWidth * 0.5f * flPart, flThick = max( 2.0f, S( 4 ) );
	const float flLineX = x + ( flWidth - flLength ) * 0.5f, flLineY = floorf( y + flHeight + S( 22 ) );
	DrawShape( SHAPE_BOX, flLineX + 1.0f, flLineY + 1.0f, flLength, flThick, COLOR_SHADOW, s_Logo.flAlpha * 0.55f, flThick * 0.5f );
	DrawShape( SHAPE_BOX, flLineX, flLineY, flLength, flThick, COLOR_NORMAL, s_Logo.flAlpha * 0.95f, flThick * 0.5f );
}

// Symbol of the ammo a weapon uses, centred
static void DrawAmmoIcon( int iWeaponId, bool bSecondary, float flCenterX, float flCenterY, float flSize, const color_t &color, float flAlpha )
{
	const int iIcon = bSecondary ? AMMOICON_BULLET : HUD_GetWeaponAmmoIcon( iWeaponId );
	const float flWidth = iIcon != AMMOICON_BULLET ? flSize : floorf( flSize * ( bSecondary ? 0.54f : 0.38f ) );
	DrawShape( SHAPE_AMMO + iIcon, floorf( flCenterX - flWidth * 0.5f ), floorf( flCenterY - flSize * 0.5f ), flWidth, flSize, color, flAlpha );
}

static void DrawWeaponCard( const hudweapon_t &weapon, float x, float y, float flFade )
{
	const float w = S( CARD_WIDTH ), h = S( CARD_HEIGHT ), flRadius = S( 5 );
	const color_t color = weapon.bHasAmmo ? COLOR_NORMAL : COLOR_LOW;
	const float flAlpha = flFade * ( weapon.bSelected ? 1.0f : 0.7f );

	DrawShape( SHAPE_BOX, x, y, w, h, COLOR_SHADOW, 0.68f * flFade, flRadius );
	if ( weapon.bSelected )
	{
		DrawShape( SHAPE_BOX, x, y, w, h, color, 0.2f * flFade, flRadius );
		DrawShape( SHAPE_BOX, x, y, S( 4 ), h, color, flFade, S( 2 ) );
	}

	const float flBorder = S( 12 );
	if ( !DrawImage( weapon.pszName, "weapon", x + flBorder, y + S( 4 ), w - flBorder * 2.0f, h - S( 14 ), false, color, flAlpha ) )
		DrawAmmoIcon( weapon.iId, false, x + w * 0.5f, y + h * 0.5f, S( 40 ), color, flAlpha );

	// Ammo that is left, two halves if there are two types
	if ( weapon.flAmmo >= 0.0f )
	{
		const float flBar = max( 2.0f, S( 3 ) );
		const float flBarY = y + h - S( 5 ) - flBar;
		const bool bTwo = weapon.flAmmo2 >= 0.0f;
		const float flWidth = bTwo ? floorf( ( w - flBorder * 3.0f ) * 0.5f ) : w - flBorder * 2.0f;
		for ( int i = 0; i < ( bTwo ? 2 : 1 ); i++ )
		{
			const float flFraction = min( i ? weapon.flAmmo2 : weapon.flAmmo, 1.0f );
			const float flX = x + flBorder + i * ( flWidth + flBorder );
			DrawShape( SHAPE_BOX, flX, flBarY, flWidth, flBar, color, 0.2f * flFade, flBar * 0.5f );
			if ( flFraction > 0.0f )
				DrawShape( SHAPE_BOX, flX, flBarY, max( flBar, floorf( flWidth * flFraction ) ), flBar, color, flAlpha, flBar * 0.5f );
		}
	}
}

static void DrawWeaponMenu( float dt )
{
	s_flMenuOpen = min( s_flMenuOpen + dt * 10.0f, 1.0f );
	const float flFade = 0.3f + 0.7f * s_flMenuOpen;
	const float flGap = S( MENU_GAP ), flTabHeight = S( 38 ), flMark = S( 8 );
	const float flTop = S( MENU_Y );
	float x = S( MENU_X );

	for ( int iSlot = 0; iSlot < MENU_SLOTS; iSlot++ )
	{
		const bool bOpen = iSlot == s_iActiveSlot;
		const float w = S( bOpen ? CARD_WIDTH : TAB_WIDTH );

		int iWeapons = 0;
		bool bAmmo = false;
		for ( int i = 0; i < s_iNumWeapons; i++ )
		{
			if ( s_Weapons[i].iSlot == iSlot )
			{
				iWeapons++;
				bAmmo = bAmmo || s_Weapons[i].bHasAmmo;
			}
		}

		// Number of the slot
		const color_t color = iWeapons && !bAmmo ? COLOR_LOW : COLOR_NORMAL;
		DrawShape( SHAPE_BOX, x, flTop, w, flTabHeight, COLOR_SHADOW, 0.68f * flFade, S( 5 ) );
		if ( bOpen )
			DrawShape( SHAPE_BOX, x, flTop, w, flTabHeight, color, 0.2f * flFade, S( 5 ) );
		DrawNumber( s_Small, x + floorf( ( S( TAB_WIDTH ) - s_Small.iCell ) * 0.5f ), flTop + floorf( ( flTabHeight - s_Small.iHeight ) * 0.5f ), iSlot + 1,
			color, flFade * ( bOpen ? 1.0f : iWeapons ? 0.7f : 0.25f ) );

		// Below: pictures in the open slot, a mark for every weapon in the others
		float y = flTop + flTabHeight + flGap;
		for ( int i = 0; i < s_iNumWeapons; i++ )
		{
			const hudweapon_t &weapon = s_Weapons[i];
			if ( weapon.iSlot != iSlot )
				continue;

			if ( bOpen )
			{
				DrawWeaponCard( weapon, x, y, flFade );
				y += S( CARD_HEIGHT ) + flGap;
			}
			else
			{
				DrawShape( SHAPE_BOX, x, y, w, flMark, COLOR_SHADOW, 0.68f * flFade, S( 2 ) );
				DrawShape( SHAPE_BOX, x, y, w, flMark, weapon.bHasAmmo ? COLOR_NORMAL : COLOR_LOW, 0.6f * flFade, S( 2 ) );
				y += flMark + max( 2.0f, S( 4 ) );
			}
		}
		x += w + flGap;
	}
}

static void DrawPickup( const hudpickup_t &pickup, float flScreenWidth, float flScreenHeight )
{
	// A second column if the screen is too low
	const float flRow = S( PICKUP_ROW );
	const int iRows = max( 1, (int)( ( flScreenHeight - S( PICKUP_BOTTOM ) - S( MENU_Y + 60 ) ) / flRow ) );

	const float flIn = min( max( pickup.flAge, 0.0f ) / 0.18f, 1.0f );
	const float flFade = flIn * min( pickup.flTimeLeft / PICKUP_FADE, 1.0f );
	const float flFlash = 1.0f - min( max( pickup.flAge, 0.0f ) / 0.5f, 1.0f );
	const bool bRed = pickup.iType == PICKUP_WEAPON && !pickup.bHasAmmo;
	const color_t color = Blend( bRed ? COLOR_LOW : COLOR_NORMAL, COLOR_LOSS, flFlash * 0.6f );
	const float flAlpha = 0.9f * flFade;

	const float flWidth = S( 176 );
	const float flRight = flScreenWidth - S( MARGIN_X ) - ( pickup.iRow / iRows ) * S( 200 ) + floorf( S( 40 ) * ( 1.0f - flIn ) * ( 1.0f - flIn ) );
	const float y = flScreenHeight - S( PICKUP_BOTTOM ) - ( pickup.iRow % iRows + 1 ) * flRow;
	const float flMiddle = y + floorf( flRow * 0.5f );

	if ( pickup.iType == PICKUP_AMMO )
	{
		// Symbol at the right, all numbers end in the same column
		const float flIcon = S( 32 );
		const float flPlus = S( 13 ), flThick = max( 2.0f, S( 3 ) );
		const float flNumber = flRight - flIcon - S( 14 ) - NumberWidth( s_Small, pickup.iCount );
		const float flPlusX = flNumber - S( 6 ) - flPlus;
		DrawShape( SHAPE_BOX, flPlusX, flMiddle - S( 14 ), flRight - flPlusX, S( 28 ), COLOR_SHADOW, 0.42f * flFade, S( 14 ), S( 40 ) );
		DrawShape( SHAPE_BOX, flPlusX, flMiddle - floorf( flThick * 0.5f ), flPlus, flThick, color, flAlpha );
		DrawShape( SHAPE_BOX, flPlusX + floorf( ( flPlus - flThick ) * 0.5f ), flMiddle - floorf( flThick * 0.5f ) - floorf( ( flPlus - flThick ) * 0.5f ), flThick, flPlus, color, flAlpha );
		DrawNumber( s_Small, flNumber, flMiddle - floorf( s_Small.iHeight * 0.5f ), pickup.iCount, color, flAlpha );
		DrawAmmoIcon( pickup.iWeaponId, pickup.bSecondary, flRight - flIcon * 0.5f, flMiddle, flIcon, color, flAlpha );
		return;
	}

	const bool bWeapon = pickup.iType == PICKUP_WEAPON;
	if ( !bWeapon && !HudImage_Get( "hud", pickup.szName ).iTexture )
		return;

	const float w = bWeapon ? flWidth : flRow;
	DrawShape( SHAPE_BOX, flRight - w, flMiddle - S( 18 ), w, S( 36 ), COLOR_SHADOW, 0.42f * flFade, S( 16 ), S( 40 ) );
	if ( !DrawImage( bWeapon ? pickup.szName : "hud", bWeapon ? "weapon" : pickup.szName, flRight - w, y + S( 3 ), w, flRow - S( 6 ), true, color, flAlpha ) && bWeapon )
		DrawAmmoIcon( pickup.iWeaponId, false, flRight - S( 16 ), flMiddle, S( 32 ), color, flAlpha );
}

static void DrawDamage( float flScreenHeight )
{
	const float flSize = S( DAMAGE_SIZE );
	for ( int i = 0; i < s_iNumDamage; i++ )
	{
		const float x = S( MARGIN_X );
		const float y = flScreenHeight - S( DAMAGE_BOTTOM ) - s_Damage[i].iRow * S( DAMAGE_ROW ) - flSize;
		const float flAlpha = s_Damage[i].flAlpha;
		DrawShape( SHAPE_BOX, x, y, flSize, flSize, COLOR_SHADOW, 0.5f * min( flAlpha * 2.0f, 1.0f ), S( 16 ), S( 40 ) );
		DrawShape( SHAPE_DAMAGE + s_Damage[i].iType, x, y, flSize, flSize, COLOR_NORMAL, flAlpha );
	}
}

static void DrawPain( float flCenterX, float flCenterY, float dt )
{
	const float flYaw = gHUD.m_vecAngles[1] * 3.14159265f / 180.0f;
	const float flForwardX = cosf( flYaw ), flForwardY = sinf( flYaw );

	for ( int i = 0; i < MAX_PAINS; i++ )
	{
		if ( s_Pains[i].flLeft <= 0.0f )
			continue;

		const float flFade = s_Pains[i].flLeft / PAIN_TIME;
		s_Pains[i].flLeft -= dt;

		const float dx = s_Pains[i].vecFrom[0] - gHUD.m_vecOrigin[0];
		const float dy = s_Pains[i].vecFrom[1] - gHUD.m_vecOrigin[1];
		const bool bNear = dx * dx + dy * dy <= PAIN_NEAR * PAIN_NEAR;
		const float flFront = dx * flForwardX + dy * flForwardY;
		const float flRight = dx * flForwardY - dy * flForwardX;

		glUniform2f( glGetUniformLocation( s_iProgram, "u_Arc" ), bNear ? 0.0f : atan2f( flRight, flFront ), bNear ? 3.15f : 0.55f );
		const float flRadius = S( PAIN_RADIUS ) + floorf( S( 14 ) * flFade * flFade );	// pulls together
		DrawShape( SHAPE_ARC, flCenterX - flRadius, flCenterY - flRadius, flRadius * 2.0f, flRadius * 2.0f, COLOR_LOW,
			( bNear ? 0.6f : 0.95f ) * min( flFade * 1.6f, 1.0f ), S( 9 ), max( 1.5f, S( 3 ) ) );
	}
}

static float LineWidth( const font_t &font, const char *pszText )
{
	int iWidth = 0;
	for ( ; *pszText && *pszText != '\n'; pszText++ )
		iWidth += font.iAdvance[(unsigned char)*pszText];
	return (float)iWidth;
}

static void DrawMessage( int iText, float flScreenWidth, float flScreenHeight )
{
	const bool bTitle = s_Texts[iText].bTitle;
	const char *pszText = s_Texts[iText].pszText;
	font_t &font = bTitle ? s_TitleFont : s_TextFont;
	const int iFontSize = (int)max( 8.0f, S( bTitle ? TITLE_SIZE : TEXT_SIZE ) );
	if ( font.iWantedHeight != iFontSize )
		CreateTextFont( font, iFontSize );
	if ( !font.iTexture )
		return;

	int iLines = 1;
	float flWidest = LineWidth( font, pszText );
	for ( const char *p = pszText; *p; p++ )
	{
		if ( *p == '\n' )
		{
			iLines++;
			flWidest = max( flWidest, LineWidth( font, p + 1 ) );
		}
	}

	// Smaller if it does not fit on the screen
	float flLine = max( S( bTitle ? TITLE_LINE : TEXT_LINE ), (float)iFontSize );
	float flShrink = min( 1.0f, flScreenWidth * 0.94f / max( flWidest, 1.0f ) );
	flShrink = min( flShrink, flScreenHeight * 0.94f / ( iLines * flLine ) );
	flLine *= flShrink;
	flWidest *= flShrink;

	const float flHeight = iLines * flLine;
	const float px = s_Texts[iText].x, py = s_Texts[iText].y;
	float flTop = py == -1.0f ? ( flScreenHeight - flHeight ) * 0.5f : py < 0.0f ? ( 1.0f + py ) * flScreenHeight - flHeight : py * flScreenHeight;
	flTop = floorf( max( 0.0f, min( flTop, flScreenHeight - flHeight ) ) );

	glBindTexture( GL_TEXTURE_2D, font.iTexture );
	glUniform1i( glGetUniformLocation( s_iProgram, "u_Shape" ), SHAPE_TEXT );
	glUniform1f( glGetUniformLocation( s_iProgram, "u_Grow" ), 0.0f );
	const GLint iRect = glGetUniformLocation( s_iProgram, "u_Rect" );
	const GLint iTexRect = glGetUniformLocation( s_iProgram, "u_TexRect" );
	const GLint iColor = glGetUniformLocation( s_iProgram, "u_Color" );
	const float w = font.iCellWidth * flShrink, h = font.iCellHeight * flShrink;
	const float flShadow = max( 1.0f, S( 2 ) );

	// All shadows first, so that none falls on a neighbour
	float flTitleAlpha = 0.0f;
	for ( int iPass = 0; iPass < 2; iPass++ )
	{
		int iChar = s_Texts[iText].iFirstColor;
		float y = flTop;
		const char *p = pszText;
		for ( int iLine = 0; iLine < iLines; iLine++, y += flLine )
		{
			const float flWidth = LineWidth( font, p ) * flShrink;
			float x = px == -1.0f ? ( flScreenWidth - flWidth ) * 0.5f : px < 0.0f ? ( 1.0f + px ) * flScreenWidth - flWidest : px * flScreenWidth;
			x = floorf( max( 0.0f, min( x, flScreenWidth - flWidth ) ) );

			for ( ; *p && *p != '\n'; p++, iChar++ )
			{
				const int c = (unsigned char)*p;
				if ( iChar >= s_iNumTextColors )
					return;
				const float flAlpha = s_TextColors[iChar].a;
				if ( c > 32 && flAlpha > 0.0f )
				{
					const float u = (float)( ( c % 16 ) * font.iCellWidth ) / font.iWidth, v = (float)( ( c / 16 - 2 ) * font.iCellHeight ) / font.iHeight;
					const float flOffset = iPass ? 0.0f : flShadow;
					glUniform4f( iTexRect, u, v, u + (float)font.iCellWidth / font.iWidth, v + (float)font.iCellHeight / font.iHeight );
					glUniform4f( iRect, x - font.iPad * flShrink + flOffset, y + flOffset, w, h );
					if ( iPass )
						glUniform4f( iColor, s_TextColors[iChar].r, s_TextColors[iChar].g, s_TextColors[iChar].b, flAlpha );
					else
						glUniform4f( iColor, COLOR_SHADOW.r, COLOR_SHADOW.g, COLOR_SHADOW.b, flAlpha * 0.7f );
					glDrawArrays( GL_TRIANGLE_STRIP, 0, 4 );
					flTitleAlpha += iPass ? flAlpha : 0.0f;
				}
				else if ( iPass && c <= 32 )
					flTitleAlpha += flAlpha;
				x += font.iAdvance[c] * flShrink;
			}
			if ( *p )
				p++;	// line break
		}
	}

	// A line grows under chapter names while they are written
	if ( bTitle && flWidest > 0.0f )
	{
		const int iNumChars = strlen( pszText ) - ( iLines - 1 );
		const float flPart = min( 1.0f, flTitleAlpha / max( iNumChars, 1 ) );
		const float flLength = flWidest * 0.5f * flPart, flThick = max( 2.0f, S( 4 ) );
		const float x = px == -1.0f ? ( flScreenWidth - flLength ) * 0.5f : px < 0.0f ? ( 1.0f + px ) * flScreenWidth - flLength : px * flScreenWidth;
		const float y = flTop + flHeight + S( 4 );
		DrawShape( SHAPE_BOX, x + 1.0f, y + 1.0f, flLength, flThick, COLOR_SHADOW, flPart * 0.55f, flThick * 0.5f );
		DrawShape( SHAPE_BOX, x, y, flLength, flThick, COLOR_NORMAL, flPart * 0.95f, flThick * 0.5f );
	}
}

// One layer of the crosshair, the dark one is a pixel larger on every side
struct crosshairlayer_t
{
	float	x, y;		// centre
	float	flThick;	// even, so that both sides are the same
	float	flGrow;
	color_t	color;
	float	flAlpha;

	void Box( float cx, float cy, float w, float h ) const
	{
		DrawShape( SHAPE_BOX, x + cx - w * 0.5f - flGrow, y + cy - h * 0.5f - flGrow, w + flGrow * 2.0f, h + flGrow * 2.0f, color, flAlpha, flGrow );
	}

	void Dot( void ) const
	{
		Box( 0.0f, 0.0f, flThick, flThick );
	}

	// Left and right, or above and below
	void Pair( bool bVertical, float flStart, float flLength ) const
	{
		const float flMiddle = flStart + flLength * 0.5f;
		for ( int i = -1; i <= 1; i += 2 )
		{
			if ( bVertical )
				Box( 0.0f, i * flMiddle, flThick, flLength );
			else
				Box( i * flMiddle, 0.0f, flLength, flThick );
		}
	}

	void Arc( float flRadius, float flDirection, float flHalfWidth, float flWidth ) const
	{
		const float r = flWidth + flGrow, flSize = flRadius + r;
		glUniform2f( glGetUniformLocation( s_iProgram, "u_Arc" ), flDirection, flHalfWidth );
		DrawShape( SHAPE_ARC, x - flSize, y - flSize, flSize * 2.0f, flSize * 2.0f, color, flAlpha, r );
	}

	void Diagonal( float flStart, float flEnd ) const
	{
		const float flSize = flEnd + flThick + flGrow;
		glUniform2f( glGetUniformLocation( s_iProgram, "u_Arc" ), flStart, flEnd );
		DrawShape( SHAPE_HITMARK, x - flSize, y - flSize, flSize * 2.0f, flSize * 2.0f, color, flAlpha, flThick * 0.5f + flGrow );
	}
};

static void DrawCrosshairLayer( const crosshairlayer_t &c )
{
	const float t = c.flThick;
	switch ( s_iCrosshair )
	{
	case CROSSHAIR_REVOLVER:
		c.Pair( false, S( 5 ), t );
		c.Pair( true, S( 5 ), t );
		break;
	case CROSSHAIR_WIDE:
		c.Dot();
		c.Pair( false, S( 14 ), S( 6 ) );
		c.Pair( true, S( 14 ), S( 6 ) );
		break;
	case CROSSHAIR_CROSSBOW:
		c.Dot();
		c.Pair( false, S( 11 ), S( 9 ) );
		c.Pair( true, S( 6 ), t );
		break;
	case CROSSHAIR_RING:
		c.Dot();
		c.Arc( S( 13 ), 0.0f, 3.15f, t * 0.9f );
		break;
	case CROSSHAIR_ROCKET:
		c.Dot();
		for ( int i = -1; i <= 1; i += 2 )
		{
			// Corners of a frame
			for ( int j = -1; j <= 1; j += 2 )
			{
				const float flEdge = S( 18 ), flLength = S( 7 );
				c.Box( i * ( flEdge - flLength * 0.5f ), j * ( flEdge - t * 0.5f ), flLength, t );
				c.Box( i * ( flEdge - t * 0.5f ), j * ( flEdge - flLength * 0.5f ), t, flLength );
			}
		}
		break;
	case CROSSHAIR_GAUSS:
		c.Dot();
		for ( int i = 0; i < 4; i++ )
			c.Arc( S( 17 ), ( i + 0.5f ) * 1.5707963f, 0.6f, t * 0.7f );
		break;
	case CROSSHAIR_EGON:
		c.Dot();
		c.Arc( S( 19 ), 0.0f, 3.15f, t * 0.9f );
		break;
	case CROSSHAIR_DIAGONAL:
		c.Dot();
		c.Diagonal( S( 7 ), S( 13 ) );
		break;
	case CROSSHAIR_DOT:
		c.Dot();
		break;
	case CROSSHAIR_SCOPE:
		c.Dot();
		c.Pair( false, S( 12 ), S( 108 ) );
		c.Pair( true, S( 12 ), S( 36 ) );
		for ( int i = 1; i <= 4; i++ )
		{
			c.Box( S( 24.0f * i ), 0.0f, t, 2.0f * S( i % 2 ? 4.0f : 7.0f ) );
			c.Box( -S( 24.0f * i ), 0.0f, t, 2.0f * S( i % 2 ? 4.0f : 7.0f ) );
		}
		break;
	default:
		c.Pair( false, S( 6 ), S( 7 ) );
		c.Pair( true, S( 6 ), S( 7 ) );
		break;
	}
}

static void DrawCrosshair( float x, float y )
{
	crosshairlayer_t layer;
	layer.x = floorf( x );
	layer.y = floorf( y );
	layer.flThick = 2.0f * max( 1.0f, S( 1 ) );
	layer.flGrow = 1.0f;
	layer.color = COLOR_SHADOW;
	layer.flAlpha = 0.5f;
	DrawCrosshairLayer( layer );

	layer.flGrow = 0.0f;
	layer.color = s_bCrosshairTarget ? COLOR_LOW : COLOR_NORMAL;
	layer.flAlpha = 0.95f;
	DrawCrosshairLayer( layer );
}

static void DrawHitMark( float flCenterX, float flCenterY, float dt )
{
	const bool bKill = ( s_bitsHitMark & HITMARK_KILL ) != 0;
	const bool bHead = ( s_bitsHitMark & HITMARK_HEAD ) != 0;
	const color_t &color = bKill ? COLOR_LOW : bHead ? COLOR_NORMAL : COLOR_LOSS;

	// Jumps outwards at the start and comes back
	const float flPop = s_flHitMark * s_flHitMark * s_flHitMark;
	const float flStart = S( 9 ) + flPop * S( bKill ? 8 : 4 );
	const float flEnd = flStart + S( bKill ? 13 : bHead ? 11 : 8 );
	const float flThick = max( 0.8f, s_flScale * ( bKill || bHead ? 1.5f : 1.1f ) );
	const float flAlpha = min( s_flHitMark * 2.0f, 1.0f );
	const float flSize = flEnd + S( 4 );

	glUniform2f( glGetUniformLocation( s_iProgram, "u_Arc" ), flStart, flEnd );
	DrawShape( SHAPE_HITMARK, flCenterX - flSize, flCenterY - flSize, flSize * 2.0f, flSize * 2.0f, COLOR_SHADOW, 0.5f * flAlpha, flThick + max( 1.0f, S( 1 ) ), 2.0f );
	DrawShape( SHAPE_HITMARK, flCenterX - flSize, flCenterY - flSize, flSize * 2.0f, flSize * 2.0f, color, flAlpha, flThick );

	s_flHitMark = max( 0.0f, s_flHitMark - dt / ( bKill ? HITMARK_TIME_KILL : HITMARK_TIME ) );
}

static void DrawFlashlight( float flRight, float dt )
{
	const bool bVisible = s_bFlashlightOn || s_iBattery < 99;
	s_flFlashlight = min( max( s_flFlashlight + ( bVisible ? dt * 8.0f : -dt * 2.0f ), 0.0f ), 1.0f );
	if ( s_flFlashlight <= 0.0f )
		return;

	const float w = S( FLASHLIGHT_BAR ), h = S( 30 );
	const float x = flRight - w, y = S( MENU_Y );
	color_t color;
	float flAlpha;
	GetStyle( s_iBattery < FLASHLIGHT_LOW, 0.0f, color, flAlpha );
	flAlpha *= s_flFlashlight * ( s_bFlashlightOn ? 1.0f : 0.6f );

	const float flBarY = y + h + S( 8 ), flBar = S( BAR_HEIGHT );
	const float flFraction = min( max( s_iBattery / 100.0f, 0.0f ), 1.0f );
	DrawShape( SHAPE_BOX, x - S( 8 ), y, w + S( 16 ), h + S( 14 ), COLOR_SHADOW, 0.42f * s_flFlashlight, S( 20 ), S( 56 ) );
	DrawShape( s_bFlashlightOn ? SHAPE_FLASHLIGHT_ON : SHAPE_FLASHLIGHT, x, y + floorf( ( h - S( 48 ) ) * 0.5f ), S( 48 ), S( 48 ), color, flAlpha );
	DrawNumber( s_Small, flRight - NumberWidth( s_Small, s_iBattery ), y + floorf( ( h - s_Small.iHeight ) * 0.5f ), s_iBattery, color, flAlpha );
	DrawShape( SHAPE_BOX, x, flBarY, w, flBar, COLOR_SHADOW, 0.55f * s_flFlashlight, flBar * 0.5f );
	DrawShape( SHAPE_BOX, x, flBarY, w, flBar, color, 0.16f * s_flFlashlight, flBar * 0.5f );
	if ( flFraction > 0.0f )
		DrawShape( SHAPE_BOX, x, flBarY, max( flBar, w * flFraction ), flBar, color, flAlpha, flBar * 0.5f );
}

void ModernHud_Draw( void )
{
	if ( !s_bMenu )
		s_flMenuOpen = 0.0f;

	const bool bHitMark = s_flHitMark > 0.0f && mod_hitmark->value && gHUD.m_pCvarDraw->value && !gHUD.m_iIntermission
		&& !( gHUD.m_iHideHUDDisplay & HIDEHUD_ALL );
	if ( !bHitMark )
		s_flHitMark = 0.0f;

	if ( ( bHitMark || s_bCrosshair || s_bHealth || s_bArmor || s_bAmmo || s_bMenu || s_iNumPickups || s_iNumDamage || s_bPain || s_bFlashlight || s_iTrain || s_iNumTexts || s_bLogo ) && ModernHud_Active() )
	{
		CGLStateGuard guard;

		GLint viewport[4];
		glGetIntegerv( GL_VIEWPORT, viewport );
		if ( viewport[2] > 0 && viewport[3] > 0 )
		{
			s_flTime = gEngfuncs.GetClientTime();
			float dt = s_flTime - s_flLastTime;
			s_flLastTime = s_flTime;
			dt = dt < 0.0f ? 0.0f : min( dt, 0.1f );

			s_flScale = viewport[3] / 1080.0f * min( max( mod_hud_scale->value, 0.5f ), 2.0f );
			// Narrow windows: both groups have to fit side by side
			s_flScale = min( s_flScale, viewport[2] / 1000.0f );

			glActiveTexture( GL_TEXTURE0 );
			if ( s_Big.iWantedHeight != (int)max( 6.0f, S( DIGITS_BIG ) ) )
				CreateDigits( s_Big, (int)max( 6.0f, S( DIGITS_BIG ) ) );
			if ( s_Small.iWantedHeight != (int)max( 6.0f, S( DIGITS_SMALL ) ) )
				CreateDigits( s_Small, (int)max( 6.0f, S( DIGITS_SMALL ) ) );

			glDisable( GL_DEPTH_TEST );
			glDisable( GL_STENCIL_TEST );
			glDisable( GL_SCISSOR_TEST );
			glDisable( GL_ALPHA_TEST );
			glDisable( GL_CULL_FACE );
			glDisable( GL_SAMPLE_ALPHA_TO_COVERAGE );
			glDisable( GL_FRAMEBUFFER_SRGB );
			glPolygonMode( GL_FRONT_AND_BACK, GL_FILL );
			glColorMask( GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE );
			glEnable( GL_BLEND );
			glBlendEquation( GL_FUNC_ADD );
			glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
			glBindVertexArray( s_iVertexArray );

			glUseProgram( s_iProgram );
			glUniform1i( glGetUniformLocation( s_iProgram, "u_Glyphs" ), 0 );
			glUniform2f( glGetUniformLocation( s_iProgram, "u_Screen" ), (float)viewport[2], (float)viewport[3] );

			const float flBottom = viewport[3] - S( MARGIN_Y );
			if ( s_bPain )
				DrawPain( viewport[2] * 0.5f, viewport[3] * 0.5f, dt );
			if ( s_bCrosshair )
				DrawCrosshair( viewport[2] * 0.5f, viewport[3] * 0.5f );
			if ( bHitMark )
				DrawHitMark( viewport[2] * 0.5f, viewport[3] * 0.5f, dt );
			DrawDamage( (float)viewport[3] );
			if ( s_bFlashlight )
				DrawFlashlight( viewport[2] - S( MARGIN_X ), dt );
			if ( s_bHealth || s_bArmor )
				DrawHealthAndArmor( flBottom, dt );
			if ( s_iTrain )
				DrawTrain( (float)viewport[2], flBottom, dt );
			if ( s_bAmmo )
				DrawAmmo( viewport[2] - S( MARGIN_X ), flBottom, dt );
			for ( int i = 0; i < s_iNumPickups; i++ )
				DrawPickup( s_Pickups[i], (float)viewport[2], (float)viewport[3] );
			if ( s_bLogo )
				DrawLogo( (float)viewport[2], (float)viewport[3] );
			for ( int i = 0; i < s_iNumTexts; i++ )
				DrawMessage( i, (float)viewport[2], (float)viewport[3] );
			if ( s_bMenu )
				DrawWeaponMenu( dt );
		}
	}

	s_bHealth = s_bArmor = s_bAmmo = s_bMenu = s_bPain = s_bFlashlight = s_bCrosshair = false;
	s_iNumWeapons = s_iNumPickups = s_iNumDamage = 0;
	s_iNumTexts = s_iNumTextColors = 0;
	s_bLogo = false;
	if ( !s_iTrain )
		s_iLastTrain = 0;
	s_iTrain = 0;
}

#endif // _WIN32
