//=============================================================================
//
// Purpose: Window with the settings of the mod, opened with the command mod_menu
//
//=============================================================================
#ifndef VGUI_MODSETTINGS_H
#define VGUI_MODSETTINGS_H
#ifdef _WIN32
#pragma once
#endif

class CMenuPanel;

void ModSettings_Init( void );			// command and variables, before the config is loaded
CMenuPanel *ModSettings_Create( void );

// Key while the window is open, returns 0 if the engine must not handle it
int ModSettings_KeyInput( int down, int keynum, const char *pszCurrentBinding );

// Closes the window (or cancels waiting for a key), returns false if it was not open
bool ModSettings_Escape( void );

#endif // VGUI_MODSETTINGS_H
