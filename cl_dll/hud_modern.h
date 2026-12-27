//=============================================================================
//
// Purpose: New look for health, armor, ammo, weapon menu and pickups, drawn with OpenGL.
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

// Registers mod_hud and mod_hud_scale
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
inline void ModernHud_Draw( void ) {}

#endif

#endif // HUD_MODERN_H
