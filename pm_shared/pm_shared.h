/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*	
*	This product contains software technology licensed from Id 
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc. 
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/

//
// pm_shared.h
//
#if !defined( PM_SHAREDH )
#define PM_SHAREDH
#pragma once

void PM_Init( struct playermove_s *ppmove );
void PM_Move ( struct playermove_s *ppmove, int server );
char PM_FindTextureType( char *name );

// Modern movement: physics info keys, set by the server, "1" = allowed
#define PHYSKEY_SPRINT			"spr"
#define PHYSKEY_SLIDE			"sld"
#define PHYSKEY_MANTLE			"mnt"
#define PHYSKEY_LEAN			"lea"

// Leaning uses two button bits without any other meaning in this game
#define IN_LEAN_LEFT			IN_ALT1
#define IN_LEAN_RIGHT			IN_CANCEL

#define PLAYER_LEAN_DISTANCE	20		// units, how far the eyes move sideways

// Spectator Movement modes (stored in pev->iuser1, so the physics code can get at them)
#define OBS_NONE				0
#define OBS_CHASE_LOCKED		1
#define OBS_CHASE_FREE			2
#define OBS_ROAMING				3		
#define OBS_IN_EYE				4
#define OBS_MAP_FREE			5
#define OBS_MAP_CHASE			6

#endif
