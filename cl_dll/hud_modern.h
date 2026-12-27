//=============================================================================
//
// Purpose: New look for health, armor, ammo, weapon menu, pickups, damage, flashlight, crosshair
// and train, drawn with OpenGL.
//
// The old HUD elements still decide when something is visible. They hand their
// values over instead of drawing sprites. If ModernHud_Active is false (software
// mode, old driver, missing shader, mod_hud 0) they draw themselves as before.
//
//=============================================================================
#ifndef HUD_MODERN_H
#define HUD_MODERN_H

// Ammo symbols, same order as in fs_hud.frag
enum ammoicon_t
{
	AMMOICON_BULLET = 0,
	AMMOICON_SHELL,
	AMMOICON_BOLT,
	AMMOICON_ROCKET,
	AMMOICON_ENERGY,
	AMMOICON_HORNET,
	AMMOICON_GRENADE,
	AMMOICON_CHARGE,
	AMMOICON_SNARK,
};

// Crosshairs, new weapons are assigned in hl_weapons.cpp
enum crosshair_t
{
	CROSSHAIR_CROSS = 0,
	CROSSHAIR_REVOLVER,
	CROSSHAIR_WIDE,
	CROSSHAIR_CROSSBOW,
	CROSSHAIR_RING,
	CROSSHAIR_ROCKET,
	CROSSHAIR_GAUSS,
	CROSSHAIR_EGON,
	CROSSHAIR_DIAGONAL,
	CROSSHAIR_DOT,
	CROSSHAIR_SCOPE,
};

// One weapon in the menu at the top
struct hudweapon_t
{
	int			iId;
	int			iSlot;
	const char	*pszName;	// weapon_xxx
	bool		bSelected;
	bool		bHasAmmo;
	float		flAmmo;		// 0-1, negative = no bar
	float		flAmmo2;
};

enum { PICKUP_AMMO = 0, PICKUP_WEAPON, PICKUP_ITEM };

// Something that was just picked up
struct hudpickup_t
{
	int			iType;		// PICKUP_
	int			iRow;		// from the bottom
	int			iCount;		// only ammo
	int			iWeaponId;	// weapon that uses the ammo, 0 = unknown
	bool		bSecondary;	// ammo of the second attack
	bool		bHasAmmo;	// only weapons
	char		szName[64];	// weapon_xxx or entry in hud.txt
	float		flAge;		// seconds
	float		flTimeLeft;
};

#ifdef _WIN32

// Registers mod_hud, mod_hud_scale, mod_crosshair, mod_hitmark and the HitMark message
void ModernHud_Init( void );

// Forgets old values, call from HUD_VidInit
void ModernHud_VidInit( void );

bool ModernHud_Active( void );

// Call every frame in which the value is visible
void ModernHud_SetHealth( int iHealth );
void ModernHud_SetArmor( int iArmor );
// iClip and iSecondary are -1 if the weapon has none
void ModernHud_SetAmmo( int iWeaponId, int iClip, int iReserve, int iSecondary );

// iActiveSlot is -1 if no slot is open. Add the weapons from top to bottom.
void ModernHud_SetWeaponMenu( int iActiveSlot );
void ModernHud_AddWeapon( const hudweapon_t &weapon );

void ModernHud_AddPickup( const hudpickup_t &pickup );

// Symbol of a kind of damage, iType counts like giDmgFlags. Row 0 is the lowest.
#define MODERNHUD_DAMAGE_TYPES	8
void ModernHud_AddDamage( int iType, int iRow, float flAlpha );

// A hit from this place, stays for a moment and turns with the view
void ModernHud_AddPain( const float *vecFrom );
void ModernHud_ClearPain( void );
void ModernHud_ShowPain( void );	// call every frame in which it is visible

void ModernHud_SetFlashlight( bool bOn, int iBattery );

// One message. x and y are like in titles.txt: 0-1, -1 = centered, other negative values from the
// right or bottom. The text has to stay valid until ModernHud_Draw. A colour with alpha follows
// for every character except line breaks, in the same order.
void ModernHud_AddText( const char *pszText, float x, float y, bool bTitle );
void ModernHud_AddTextColor( float r, float g, float b, float flAlpha );

// The game title at the start of the game, x and y like above. flWrite goes from 0 to 1 while the
// letters appear, flAlpha fades all of them.
void ModernHud_SetLogo( float x, float y, float flWrite, float flAlpha );

// Lever of a train: 1 stop, 2-4 forward, 5 back
void ModernHud_SetTrain( int iPosition );

// False = the engine has to draw the old crosshair
bool ModernHud_CrosshairActive( void );
void ModernHud_SetCrosshair( int iWeaponId, bool bZoomed, bool bOnTarget );

// Draws and clears what was set, call after all other HUD elements
void ModernHud_Draw( void );

#else

inline void ModernHud_Init( void ) {}
inline void ModernHud_VidInit( void ) {}
inline bool ModernHud_Active( void ) { return false; }
inline void ModernHud_SetHealth( int ) {}
inline void ModernHud_SetArmor( int ) {}
inline void ModernHud_SetAmmo( int, int, int, int ) {}
inline void ModernHud_SetWeaponMenu( int ) {}
inline void ModernHud_AddWeapon( const hudweapon_t & ) {}
inline void ModernHud_AddPickup( const hudpickup_t & ) {}
inline void ModernHud_AddDamage( int, int, float ) {}
inline void ModernHud_AddPain( const float * ) {}
inline void ModernHud_ClearPain( void ) {}
inline void ModernHud_ShowPain( void ) {}
inline void ModernHud_SetFlashlight( bool, int ) {}
inline void ModernHud_AddText( const char *, float, float, bool ) {}
inline void ModernHud_AddTextColor( float, float, float, float ) {}
inline void ModernHud_SetLogo( float, float, float, float ) {}
inline void ModernHud_SetTrain( int ) {}
inline bool ModernHud_CrosshairActive( void ) { return false; }
inline void ModernHud_SetCrosshair( int, bool, bool ) {}
inline void ModernHud_Draw( void ) {}

#endif

#endif // HUD_MODERN_H
