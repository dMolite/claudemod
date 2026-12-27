//=============================================================================
//
// Purpose: Window with the settings of the mod, see vgui_ModSettings.h
//
// One panel draws everything itself. New settings only need a line in s_Settings.
// All sizes are for a screen height of 1080 and scaled to the real one.
//
//=============================================================================
#include <SDL2/SDL_mouse.h>

#include "VGUI_Font.h"
#include "VGUI_App.h"

#include "hud.h"
#include "cl_util.h"
#include "camera.h"
#include "kbutton.h"
#include "const.h"
#include "net_api.h"
#include "keydefs.h"
extern "C"
{
#include "pm_shared.h"
}

#include "vgui_int.h"
#include "vgui_TeamFortressViewport.h"
#include "vgui_ModSettings.h"

#ifndef ARRAYSIZE
#define ARRAYSIZE( a )	( sizeof( a ) / sizeof( ( a )[0] ) )
#endif

#define WINDOW_X		60
#define WINDOW_WIDTH	1060
#define WINDOW_HEIGHT	680
#define TITLE_HEIGHT	70
#define TAB_WIDTH		220
#define TAB_HEIGHT		50
#define ROW_HEIGHT		50
#define ROW_X			250		// labels
#define CONTROL_X		640		// switches, sliders, keys
#define CONTROL_WIDTH	380
#define VALUE_WIDTH		90
#define FOOTER_HEIGHT	130
#define BUTTON_HEIGHT	44
#define WINDOW_COLOR	9		// dark grey

enum settingtype_t { SETTING_SWITCH = 0, SETTING_SLIDER, SETTING_KEY };

enum { GROUP_VIDEO = 0, GROUP_EFFECTS, GROUP_HUD, GROUP_WEAPONS, GROUP_LAMP, GROUP_MOVE, GROUP_ENEMIES, GROUP_KEYS, NUM_GROUPS };

static const char *s_pszGroups[NUM_GROUPS] =
{
	"Video",
	"Screen effects",
	"HUD",
	"Weapons, effects",
	"Flashlight",
	"Movement",
	"Enemies",
	"Keys",
};

struct setting_t
{
	int			iGroup;
	int			iType;
	const char	*pszName;		// variable or command
	const char	*pszLabel;
	const char	*pszHint;
	float		flDefault;		// same as where the variable is registered
	float		flMin, flMax, flStep;
	const char	*pszPhysKey;	// only for rules of the server: what it tells the client
};

static const setting_t s_Settings[] =
{
	{ GROUP_VIDEO, SETTING_SWITCH, "mod_post", "Image effects", "Main switch for this page and \"Screen effects\"", 1, 0, 1, 1, NULL },
	{ GROUP_VIDEO, SETTING_SLIDER, "mod_brightness", "Brightness", "1 = normal", 1, 0.5f, 2, 0.05f, NULL },
	{ GROUP_VIDEO, SETTING_SLIDER, "mod_contrast", "Contrast", "1 = normal", 1, 0.5f, 2, 0.05f, NULL },
	{ GROUP_VIDEO, SETTING_SLIDER, "mod_saturation", "Saturation", "0 = black and white, 1 = normal", 1, 0, 2, 0.05f, NULL },
	{ GROUP_VIDEO, SETTING_SLIDER, "mod_temperature", "Color temperature", "Left is cooler, right is warmer, 0 = normal", 0, -1, 1, 0.05f, NULL },
	{ GROUP_VIDEO, SETTING_SLIDER, "mod_bloom", "Bloom", "Glow around bright spots, 0 = off", 0.7f, 0, 2, 0.05f, NULL },
	{ GROUP_VIDEO, SETTING_SLIDER, "mod_bloom_threshold", "Bloom threshold", "Lower: more spots glow", 0.6f, 0, 0.95f, 0.05f, NULL },
	{ GROUP_VIDEO, SETTING_SLIDER, "mod_vignette", "Vignette", "Dark edges of the image, 0 = off", 0.4f, 0, 1, 0.05f, NULL },
	{ GROUP_VIDEO, SETTING_SLIDER, "mod_vignette_start", "Vignette start", "Higher: only the outer edge gets dark", 0.35f, 0, 0.95f, 0.05f, NULL },

	{ GROUP_EFFECTS, SETTING_SLIDER, "mod_sharpen", "Sharpness", "0 = off, 0.4 = normal", 0.4f, 0, 1, 0.05f, NULL },
	{ GROUP_EFFECTS, SETTING_SLIDER, "mod_water", "Water surface", "Reflections and ripples. 0 = original, 1 = normal", 1, 0, 2, 0.1f, NULL },
	{ GROUP_EFFECTS, SETTING_SLIDER, "mod_weather", "Weather", "Rain, snow and fog on maps with weather. 0 = off, 1 = normal", 1, 0, 2, 0.1f, NULL },
	{ GROUP_EFFECTS, SETTING_SLIDER, "mod_underwater", "Under water", "Waves, soft edges and color. 0 = off, 1 = normal", 1, 0, 2, 0.1f, NULL },
	{ GROUP_EFFECTS, SETTING_SLIDER, "mod_painfx", "Damage", "Red edges when hit, less color with low health. 0 = off, 1 = normal", 1, 0, 2, 0.1f, NULL },
	{ GROUP_EFFECTS, SETTING_SLIDER, "mod_deathfx", "Death", "The image turns gray and dark. 0 = off, 1 = normal", 1, 0, 2, 0.1f, NULL },

	{ GROUP_HUD, SETTING_SWITCH, "mod_hud", "New HUD", "Off: original display, also crosshair and hit marker", 1, 0, 1, 1, NULL },
	{ GROUP_HUD, SETTING_SLIDER, "mod_hud_scale", "Size", "1 = normal", 1, 0.5f, 2, 0.05f, NULL },
	{ GROUP_HUD, SETTING_SWITCH, "mod_crosshair", "New crosshair", "Also the laser dot. Needs the new HUD.", 1, 0, 1, 1, NULL },
	{ GROUP_HUD, SETTING_SWITCH, "mod_hitmark", "Hit marker", "Shows when you hit. Needs the new HUD.", 1, 0, 1, 1, NULL },

	{ GROUP_WEAPONS, SETTING_SLIDER, "mod_sway", "Weapon sway", "0 = off, 1 = normal", 1, 0, 3, 0.1f, NULL },
	{ GROUP_WEAPONS, SETTING_SLIDER, "mod_recoil", "Weapon recoil", "Only visual, your aim stays the same. 0 = off, 1 = normal", 1, 0, 3, 0.1f, NULL },
	{ GROUP_WEAPONS, SETTING_SLIDER, "mod_muzzleflash", "Muzzle flash", "Flame and sparks. 0 = original, 1 = normal", 1, 0, 2, 0.1f, NULL },
	{ GROUP_WEAPONS, SETTING_SLIDER, "mod_gunlight", "Muzzle light", "0 = off, 1 = normal", 1, 0, 3, 0.1f, NULL },
	{ GROUP_WEAPONS, SETTING_SLIDER, "mod_gunsmoke", "Muzzle smoke", "0 = off, 1 = normal", 1, 0, 2, 0.1f, NULL },
	{ GROUP_WEAPONS, SETTING_SLIDER, "mod_impacts", "Impact effects", "Dust, sparks and splinters. 0 = original, 1 = normal", 1, 0, 3, 0.1f, NULL },
	{ GROUP_WEAPONS, SETTING_SLIDER, "mod_blood", "Hit effects", "Blood and sparks on enemies. 0 = original, 1 = normal", 1, 0, 2, 0.1f, NULL },
	{ GROUP_WEAPONS, SETTING_SLIDER, "mod_explosions", "Explosion effects", "Fire, smoke, debris, rocket trails. 0 = original, 1 = normal", 1, 0, 2, 0.1f, NULL },

	{ GROUP_LAMP, SETTING_SLIDER, "mod_flashlight", "Brightness", "0 = original flashlight, 1 = normal", 1, 0, 3, 0.1f, NULL },

	{ GROUP_MOVE, SETTING_SWITCH, "mod_sprint", "Sprint", "The speed key (Shift) runs. Off: it walks slowly as in the original.", 1, 0, 1, 1, PHYSKEY_SPRINT },
	{ GROUP_MOVE, SETTING_SWITCH, "mod_slide", "Slide", "Duck while sprinting. Needs sprint.", 1, 0, 1, 1, PHYSKEY_SLIDE },
	{ GROUP_MOVE, SETTING_SWITCH, "mod_mantle", "Climb ledges", "Jump at a ledge and hold forward", 1, 0, 1, 1, PHYSKEY_MANTLE },
	{ GROUP_MOVE, SETTING_SWITCH, "mod_lean", "Lean", "Look around corners. See \"Keys\" for the keys.", 1, 0, 1, 1, PHYSKEY_LEAN },

	{ GROUP_ENEMIES, SETTING_SWITCH, "mod_smartgrunts", "Smarter soldiers", "Cover, flanking, fair search. Off: they fight as in the original.", 1, 0, 1, 1, NULL },

	{ GROUP_KEYS, SETTING_KEY, "mod_menu", "This window", "Opens and closes the settings. Suggestion: F2", 0, 0, 0, 0, NULL },
	{ GROUP_KEYS, SETTING_KEY, "togglewalk", "Toggle walk", "Press once to walk slowly, press again to run", 0, 0, 0, 0, NULL },
	{ GROUP_KEYS, SETTING_KEY, "+walk", "Walk (hold)", "Walk slowly while the key is held", 0, 0, 0, 0, NULL },
	{ GROUP_KEYS, SETTING_KEY, "+lean", "Lean with strafe keys", "Hold: the strafe keys lean instead of moving", 0, 0, 0, 0, NULL },
	{ GROUP_KEYS, SETTING_KEY, "+leanleft", "Lean left", "Lean to the left while the key is held", 0, 0, 0, 0, NULL },
	{ GROUP_KEYS, SETTING_KEY, "+leanright", "Lean right", "Lean to the right while the key is held", 0, 0, 0, 0, NULL },
};

#define NUM_SETTINGS	( (int)ARRAYSIZE( s_Settings ) )

// Rules of the server. The client registers them too, because the config is loaded before
// the server DLL. Without that the saved values would be lost, see RegisterSharedCvar in dlls/game.cpp.
static const char *s_pszServerCvars[] = { "mod_sprint", "mod_slide", "mod_mantle", "mod_lean", "mod_smartgrunts" };

// Things under the mouse
enum
{
	ITEM_NONE = 0,
	ITEM_CLOSE,
	ITEM_RESET_GROUP,
	ITEM_RESET_ALL,
	ITEM_OVERWRITE,
	ITEM_CANCEL,
	ITEM_TAB = 100,
	ITEM_CONTROL = 200,		// + index in s_Settings
	ITEM_CLEAR = 300,		// removes the key
};

enum { CAPTURE_NONE = 0, CAPTURE_WAIT, CAPTURE_CONFIRM };

struct box_t { int x, y, w, h; };

//-----------------------------------------------------------------------------
// Names of keys
//-----------------------------------------------------------------------------
struct keyname_t { int iKey; const char *pszName; const char *pszLabel; };

static const keyname_t s_KeyNames[] =
{
	{ K_TAB, "TAB", "Tab" }, { K_ENTER, "ENTER", "Enter" }, { K_ESCAPE, "ESCAPE", "Esc" },
	{ K_SPACE, "SPACE", "Space" }, { K_BACKSPACE, "BACKSPACE", "Backspace" },
	{ K_UPARROW, "UPARROW", "Up arrow" }, { K_DOWNARROW, "DOWNARROW", "Down arrow" },
	{ K_LEFTARROW, "LEFTARROW", "Left arrow" }, { K_RIGHTARROW, "RIGHTARROW", "Right arrow" },
	{ K_ALT, "ALT", "Alt" }, { K_CTRL, "CTRL", "Ctrl" }, { K_SHIFT, "SHIFT", "Shift" },
	{ K_INS, "INS", "Insert" }, { K_DEL, "DEL", "Delete" }, { K_PGDN, "PGDN", "Page down" }, { K_PGUP, "PGUP", "Page up" },
	{ K_HOME, "HOME", "Home" }, { K_END, "END", "End" },
	{ K_KP_HOME, "KP_HOME", "Num 7" }, { K_KP_UPARROW, "KP_UPARROW", "Num 8" }, { K_KP_PGUP, "KP_PGUP", "Num 9" },
	{ K_KP_LEFTARROW, "KP_LEFTARROW", "Num 4" }, { K_KP_5, "KP_5", "Num 5" }, { K_KP_RIGHTARROW, "KP_RIGHTARROW", "Num 6" },
	{ K_KP_END, "KP_END", "Num 1" }, { K_KP_DOWNARROW, "KP_DOWNARROW", "Num 2" }, { K_KP_PGDN, "KP_PGDN", "Num 3" },
	{ K_KP_ENTER, "KP_ENTER", "Num Enter" }, { K_KP_INS, "KP_INS", "Num 0" }, { K_KP_DEL, "KP_DEL", "Num ." },
	{ K_KP_SLASH, "KP_SLASH", "Num /" }, { K_KP_MINUS, "KP_MINUS", "Num -" }, { K_KP_PLUS, "KP_PLUS", "Num +" },
	{ K_CAPSLOCK, "CAPSLOCK", "Caps Lock" },
	{ K_MWHEELDOWN, "MWHEELDOWN", "Wheel down" }, { K_MWHEELUP, "MWHEELUP", "Wheel up" },
	{ K_MOUSE1, "MOUSE1", "Left mouse button" }, { K_MOUSE2, "MOUSE2", "Right mouse button" }, { K_MOUSE3, "MOUSE3", "Middle mouse button" },
	{ K_MOUSE4, "MOUSE4", "Mouse button 4" }, { K_MOUSE5, "MOUSE5", "Mouse button 5" },
	{ K_PAUSE, "PAUSE", "Pause" },
};

// Name for the bind command, false if this key can not be bound
static bool KeyName( int iKey, char *pszName, int iSize )
{
	if ( iKey == K_ESCAPE || iKey == '"' )
		return false;

	for ( int i = 0; i < (int)ARRAYSIZE( s_KeyNames ); i++ )
	{
		if ( s_KeyNames[i].iKey == iKey )
		{
			_snprintf( pszName, iSize, "%s", s_KeyNames[i].pszName );
			pszName[iSize - 1] = 0;
			return true;
		}
	}

	if ( iKey >= K_F1 && iKey <= K_F12 )
		_snprintf( pszName, iSize, "F%d", iKey - K_F1 + 1 );
	else if ( iKey >= K_JOY1 && iKey <= K_JOY4 )
		_snprintf( pszName, iSize, "JOY%d", iKey - K_JOY1 + 1 );
	else if ( iKey >= K_AUX1 && iKey <= K_AUX32 )
		_snprintf( pszName, iSize, "AUX%d", iKey - K_AUX1 + 1 );
	else if ( iKey > ' ' && iKey < 127 )
		_snprintf( pszName, iSize, "%c", iKey );
	else
		return false;

	pszName[iSize - 1] = 0;
	return true;
}

static const char *KeyLabel( const char *pszName )
{
	static char szUpper[2];

	for ( int i = 0; i < (int)ARRAYSIZE( s_KeyNames ); i++ )
	{
		if ( !_stricmp( s_KeyNames[i].pszName, pszName ) )
			return s_KeyNames[i].pszLabel;
	}

	if ( pszName[0] >= 'a' && pszName[0] <= 'z' && !pszName[1] )
	{
		szUpper[0] = pszName[0] - 'a' + 'A';
		return szUpper;
	}
	return pszName;
}

// What the usual commands do, for the warning
static const struct { const char *pszCommand, *pszLabel; } s_CommandNames[] =
{
	{ "+forward", "Move forward" }, { "+back", "Move back" }, { "+moveleft", "Move left" }, { "+moveright", "Move right" },
	{ "+left", "Turn left" }, { "+right", "Turn right" }, { "+strafe", "Strafe modifier" },
	{ "+jump", "Jump" }, { "+duck", "Duck" }, { "+speed", "Sprint" }, { "+use", "Use" }, { "+reload", "Reload" },
	{ "+moveup", "Swim up" }, { "+movedown", "Swim down" }, { "+attack", "Attack" }, { "+attack2", "Secondary attack" },
	{ "impulse 100", "Flashlight" }, { "impulse 201", "Spray logo" }, { "lastinv", "Last weapon" },
	{ "invprev", "Previous weapon" }, { "invnext", "Next weapon" }, { "+voicerecord", "Voice chat" },
	{ "messagemode", "Chat" }, { "messagemode2", "Team chat" }, { "+showscores", "Scoreboard" },
	{ "snapshot", "Screenshot" }, { "save quick", "Quick save" }, { "load quick", "Quick load" },
	{ "toggleconsole", "Console" }, { "pause", "Pause" }, { "quit prompt", "Quit" },
	{ "slot1", "Weapons 1" }, { "slot2", "Weapons 2" }, { "slot3", "Weapons 3" }, { "slot4", "Weapons 4" }, { "slot5", "Weapons 5" },
};

static const char *CommandLabel( const char *pszCommand )
{
	for ( int i = 0; i < NUM_SETTINGS; i++ )
	{
		if ( s_Settings[i].iType == SETTING_KEY && !_stricmp( s_Settings[i].pszName, pszCommand ) )
			return s_Settings[i].pszLabel;
	}
	for ( int i = 0; i < (int)ARRAYSIZE( s_CommandNames ); i++ )
	{
		if ( !_stricmp( s_CommandNames[i].pszCommand, pszCommand ) )
			return s_CommandNames[i].pszLabel;
	}
	return pszCommand;
}

// First key with this command or NULL
static const char *FindKey( const char *pszCommand )
{
	const char *pszKey = gEngfuncs.Key_LookupBinding( pszCommand );
	// The engine compares commands with a plus without it
	if ( ( !pszKey || !pszKey[0] ) && pszCommand[0] == '+' )
		pszKey = gEngfuncs.Key_LookupBinding( pszCommand + 1 );
	return pszKey && pszKey[0] ? pszKey : NULL;
}

//-----------------------------------------------------------------------------
// Values
//-----------------------------------------------------------------------------

// True if the server runs in this game. A guest can not change its rules.
static bool IsServerHere( void )
{
	if ( gEngfuncs.GetMaxClients() <= 1 )
		return true;

	net_status_t status;
	memset( &status, 0, sizeof( status ) );
	gEngfuncs.pNetAPI->Status( &status );
	return status.remote_address.type == NA_LOOPBACK;
}

static bool IsLocked( const setting_t &setting )
{
	return setting.pszPhysKey && !IsServerHere();
}

static float GetValue( const setting_t &setting )
{
	if ( IsLocked( setting ) )
	{
		const char *pszValue = gEngfuncs.PhysInfo_ValueForKey( setting.pszPhysKey );
		return pszValue ? atof( pszValue ) : 0.0f;
	}
	return gEngfuncs.pfnGetCvarFloat( (char *)setting.pszName );
}

static void SetValue( const setting_t &setting, float flValue )
{
	if ( setting.iType == SETTING_KEY || IsLocked( setting ) )
		return;

	flValue = floorf( flValue / setting.flStep + 0.5f ) * setting.flStep;
	flValue = min( max( flValue, setting.flMin ), setting.flMax );
	if ( flValue != GetValue( setting ) )
		gEngfuncs.Cvar_SetValue( (char *)setting.pszName, flValue );
}

//-----------------------------------------------------------------------------
// The window
//-----------------------------------------------------------------------------
class CModSettingsPanel : public CMenuPanel, public InputSignal
{
public:
	CModSettingsPanel( int wide, int tall );

	virtual void Open( void );
	virtual void Close( void );

	int KeyInput( int down, int keynum, const char *pszCurrentBinding );
	bool CancelCapture( void );

	// InputSignal
	virtual void cursorMoved( int x, int y, Panel *panel );
	virtual void cursorEntered( Panel *panel ) {}
	virtual void cursorExited( Panel *panel ) {}
	virtual void mousePressed( MouseCode code, Panel *panel );
	virtual void mouseDoublePressed( MouseCode code, Panel *panel ) { mousePressed( code, panel ); }
	virtual void mouseReleased( MouseCode code, Panel *panel );
	virtual void mouseWheeled( int delta, Panel *panel );
	virtual void keyPressed( KeyCode code, Panel *panel ) {}
	virtual void keyTyped( KeyCode code, Panel *panel ) {}
	virtual void keyReleased( KeyCode code, Panel *panel ) {}
	virtual void keyFocusTicked( Panel *panel ) {}

protected:
	virtual void paintBackground() {}
	virtual void paint();

private:
	void	UpdateLayout( void );
	int		S( float flSize ) const { return (int)( flSize * m_flScale + 0.5f ); }
	void	GetMouse( int &x, int &y );

	bool	GetBox( int iItem, box_t &box );
	int		ItemAt( int x, int y );
	void	Click( int iItem );
	void	DragSlider( void );
	void	ResetGroup( int iGroup );

	void	StartCapture( int iSetting );
	void	PollMouseButtons( void );
	void	BindKey( void );
	void	CleanOldKeys( void );

	void	Fill( int x, int y, int w, int h, int r, int g, int b, int a );
	void	Outline( const box_t &box, int r, int g, int b, int a );
	int		TextWidth( Font *pFont, const char *pszText );
	void	Text( Font *pFont, int x, int y, int h, const char *pszText, int r, int g, int b );
	void	CenterText( Font *pFont, const box_t &box, const char *pszText, int r, int g, int b );
	void	DrawButton( int iItem, const char *pszText );
	void	DrawClearButton( int iItem );
	void	DrawSetting( int iSetting );
	void	DrawFooter( void );

	float	m_flScale;			// 0 = fonts have to be created
	Font	*m_pFont, *m_pTitleFont, *m_pSmallFont;
	int		m_iWindowX, m_iWindowY;

	int		m_iGroup;
	int		m_iHot;				// under the mouse
	int		m_iPressed;			// mouse button went down here
	int		m_iDrag;			// slider + 1
	bool	m_bAskResetAll;

	int		m_iCapture;
	int		m_iCaptureSetting;
	char	m_szNewKey[32];
	char	m_szNewKeyBinding[128];
	Uint32	m_iMouseButtons;	// last state while waiting for a key

	int		m_iCleanSetting;	// this command should only be on m_szNewKey
	int		m_iCleanTries;

};

static CModSettingsPanel *s_pPanel = NULL;

CModSettingsPanel::CModSettingsPanel( int wide, int tall ) : CMenuPanel( 255, false, 0, 0, wide, tall )
{
	m_flScale = 0.0f;
	m_pFont = m_pTitleFont = m_pSmallFont = NULL;
	m_iWindowX = m_iWindowY = 0;
	m_iGroup = 0;
	m_iHot = m_iPressed = ITEM_NONE;
	m_iDrag = 0;
	m_bAskResetAll = false;
	m_iCapture = CAPTURE_NONE;
	m_iCaptureSetting = 0;
	m_szNewKey[0] = m_szNewKeyBinding[0] = 0;
	m_iMouseButtons = 0;
	m_iCleanSetting = -1;
	m_iCleanTries = 0;
	addInputSignal( this );
}

void CModSettingsPanel::Open( void )
{
	m_iHot = m_iPressed = ITEM_NONE;
	m_iDrag = 0;
	m_bAskResetAll = false;
	m_iCapture = CAPTURE_NONE;
	CMenuPanel::Open();

	// The game does not hear any more when a mouse button goes up, so nobody keeps shooting
	for ( int i = 0; i < 5; i++ )
		gEngfuncs.Key_Event( K_MOUSE1 + i, 0 );
}

void CModSettingsPanel::Close( void )
{
	if ( m_iDrag )
		App::getInstance()->setMouseCapture( NULL );
	m_iDrag = 0;
	m_iCapture = CAPTURE_NONE;
	CMenuPanel::Close();
}

void CModSettingsPanel::UpdateLayout( void )
{
	int iWide, iTall;
	getParent()->getSize( iWide, iTall );
	setBounds( 0, 0, iWide, iTall );

	const float flScale = min( iTall / 1080.0f, iWide / (float)( WINDOW_WIDTH + WINDOW_X * 2 ) );
	if ( flScale != m_flScale )
	{
		m_flScale = flScale;
		// Fonts stay in the memory of the engine, this only happens after a new resolution
		m_pFont = new Font( "Bahnschrift", max( S( 27 ), 13 ), 0, 0, 400, false, false, false, false );
		m_pTitleFont = new Font( "Bahnschrift", max( S( 36 ), 16 ), 0, 0, 400, false, false, false, false );
		m_pSmallFont = new Font( "Bahnschrift", max( S( 23 ), 12 ), 0, 0, 400, false, false, false, false );
	}

	m_iWindowX = S( WINDOW_X );
	m_iWindowY = ( iTall - S( WINDOW_HEIGHT ) ) / 2;
}

void CModSettingsPanel::GetMouse( int &x, int &y )
{
	App::getInstance()->getCursorPos( x, y );
	screenToLocal( x, y );
}

//-----------------------------------------------------------------------------
// Where everything is. Returns false if the item is not there at the moment.
//-----------------------------------------------------------------------------
bool CModSettingsPanel::GetBox( int iItem, box_t &box )
{
	const int iButtonY = WINDOW_HEIGHT - BUTTON_HEIGHT - 20;
	float x, y, w, h = BUTTON_HEIGHT;

	if ( iItem >= ITEM_CONTROL )
	{
		const bool bClear = iItem >= ITEM_CLEAR;
		const int iSetting = iItem - ( bClear ? ITEM_CLEAR : ITEM_CONTROL );
		if ( iSetting >= NUM_SETTINGS || s_Settings[iSetting].iGroup != m_iGroup )
			return false;

		int iRow = 0;
		for ( int i = 0; i < iSetting; i++ )
		{
			if ( s_Settings[i].iGroup == m_iGroup )
				iRow++;
		}

		x = CONTROL_X;
		y = TITLE_HEIGHT + 16 + iRow * ROW_HEIGHT + 5;
		w = CONTROL_WIDTH;
		h = ROW_HEIGHT - 10;

		if ( s_Settings[iSetting].iType == SETTING_SLIDER )
			w -= VALUE_WIDTH;
		else if ( s_Settings[iSetting].iType == SETTING_SWITCH )
			w = 180;
		else
			w -= h + 8;

		if ( bClear )
		{
			if ( s_Settings[iSetting].iType != SETTING_KEY || !FindKey( s_Settings[iSetting].pszName ) )
				return false;
			x += w + 8;
			w = h;
		}
	}
	else if ( iItem >= ITEM_TAB )
	{
		const int iTab = iItem - ITEM_TAB;
		if ( iTab >= NUM_GROUPS )
			return false;
		x = 0;
		y = TITLE_HEIGHT + 16 + iTab * TAB_HEIGHT;
		w = TAB_WIDTH;
		h = TAB_HEIGHT;
	}
	else
	{
		y = iButtonY;
		switch ( iItem )
		{
		case ITEM_CLOSE:
			x = WINDOW_WIDTH - 200;
			w = 180;
			break;
		case ITEM_RESET_GROUP:
			if ( m_iGroup == GROUP_KEYS || m_iCapture == CAPTURE_CONFIRM )
				return false;
			x = 20;
			w = 330;
			break;
		case ITEM_RESET_ALL:
			if ( m_iCapture == CAPTURE_CONFIRM )
				return false;
			x = 370;
			w = 330;
			break;
		case ITEM_OVERWRITE:
			if ( m_iCapture != CAPTURE_CONFIRM )
				return false;
			x = 20;
			w = 330;
			break;
		case ITEM_CANCEL:
			if ( m_iCapture != CAPTURE_CONFIRM )
				return false;
			x = 370;
			w = 330;
			break;
		default:
			return false;
		}
	}

	box.x = m_iWindowX + S( x );
	box.y = m_iWindowY + S( y );
	box.w = S( w );
	box.h = S( h );
	return true;
}

int CModSettingsPanel::ItemAt( int x, int y )
{
	static const int iRanges[][2] = { { ITEM_CLOSE, ITEM_CANCEL + 1 }, { ITEM_TAB, ITEM_TAB + NUM_GROUPS },
		{ ITEM_CONTROL, ITEM_CONTROL + NUM_SETTINGS }, { ITEM_CLEAR, ITEM_CLEAR + NUM_SETTINGS } };

	for ( int i = 0; i < (int)ARRAYSIZE( iRanges ); i++ )
	{
		for ( int iItem = iRanges[i][0]; iItem < iRanges[i][1]; iItem++ )
		{
			box_t box;
			if ( GetBox( iItem, box ) && x >= box.x && y >= box.y && x < box.x + box.w && y < box.y + box.h )
				return iItem;
		}
	}
	return ITEM_NONE;
}

//-----------------------------------------------------------------------------
// Mouse
//-----------------------------------------------------------------------------
void CModSettingsPanel::DragSlider( void )
{
	const setting_t &setting = s_Settings[m_iDrag - 1];
	box_t box;
	if ( !GetBox( ITEM_CONTROL + m_iDrag - 1, box ) || box.w <= 0 )
		return;

	int x, y;
	GetMouse( x, y );
	SetValue( setting, setting.flMin + ( setting.flMax - setting.flMin ) * ( x - box.x ) / (float)box.w );
}

void CModSettingsPanel::cursorMoved( int x, int y, Panel *panel )
{
	if ( m_iDrag )
		DragSlider();
}

void CModSettingsPanel::mousePressed( MouseCode code, Panel *panel )
{
	if ( m_iCapture == CAPTURE_WAIT || code != MOUSE_LEFT || m_iDrag )
		return;

	int x, y;
	GetMouse( x, y );
	m_iPressed = ItemAt( x, y );

	if ( m_iPressed >= ITEM_CONTROL && m_iPressed < ITEM_CLEAR )
	{
		const int iSetting = m_iPressed - ITEM_CONTROL;
		if ( s_Settings[iSetting].iType == SETTING_SLIDER && !IsLocked( s_Settings[iSetting] ) )
		{
			m_iDrag = iSetting + 1;
			App::getInstance()->setMouseCapture( this );
			DragSlider();
		}
	}
}

// Buttons work when the mouse button goes up, otherwise closing the window would fire the weapon
void CModSettingsPanel::mouseReleased( MouseCode code, Panel *panel )
{
	if ( code != MOUSE_LEFT )
		return;

	const int iPressed = m_iPressed;
	m_iPressed = ITEM_NONE;

	if ( m_iDrag )
	{
		m_iDrag = 0;
		App::getInstance()->setMouseCapture( NULL );
		return;
	}

	int x, y;
	GetMouse( x, y );
	if ( m_iCapture != CAPTURE_WAIT && iPressed != ITEM_NONE && ItemAt( x, y ) == iPressed )
		Click( iPressed );
}

void CModSettingsPanel::mouseWheeled( int delta, Panel *panel )
{
	if ( m_iCapture == CAPTURE_WAIT && delta )
		gEngfuncs.Key_Event( delta > 0 ? K_MWHEELUP : K_MWHEELDOWN, 1 );
}

void CModSettingsPanel::ResetGroup( int iGroup )
{
	for ( int i = 0; i < NUM_SETTINGS; i++ )
	{
		if ( s_Settings[i].iGroup == iGroup )
			SetValue( s_Settings[i], s_Settings[i].flDefault );
	}
}

void CModSettingsPanel::Click( int iItem )
{
	const bool bAsked = m_bAskResetAll;
	m_bAskResetAll = false;

	if ( m_iCapture == CAPTURE_CONFIRM && iItem != ITEM_OVERWRITE )
		m_iCapture = CAPTURE_NONE;

	if ( iItem >= ITEM_CLEAR )
	{
		const char *pszKey = FindKey( s_Settings[iItem - ITEM_CLEAR].pszName );
		if ( pszKey )
		{
			char szCommand[64];
			_snprintf( szCommand, sizeof( szCommand ), "unbind \"%s\"\n", pszKey );
			szCommand[sizeof( szCommand ) - 1] = 0;
			gEngfuncs.pfnClientCmd( szCommand );
		}
	}
	else if ( iItem >= ITEM_CONTROL )
	{
		const setting_t &setting = s_Settings[iItem - ITEM_CONTROL];
		if ( setting.iType == SETTING_SWITCH )
			SetValue( setting, GetValue( setting ) != 0.0f ? 0.0f : max( setting.flDefault, 1.0f ) );
		else if ( setting.iType == SETTING_KEY )
			StartCapture( iItem - ITEM_CONTROL );
	}
	else if ( iItem >= ITEM_TAB )
		m_iGroup = iItem - ITEM_TAB;
	else if ( iItem == ITEM_CLOSE )
		gViewPort->HideTopMenu();
	else if ( iItem == ITEM_RESET_GROUP )
		ResetGroup( m_iGroup );
	else if ( iItem == ITEM_RESET_ALL )
	{
		if ( bAsked )
		{
			for ( int i = 0; i < NUM_GROUPS; i++ )
				ResetGroup( i );
		}
		m_bAskResetAll = !bAsked;
	}
	else if ( iItem == ITEM_OVERWRITE )
		BindKey();
}

//-----------------------------------------------------------------------------
// Keys
//-----------------------------------------------------------------------------
void CModSettingsPanel::StartCapture( int iSetting )
{
	m_iCapture = CAPTURE_WAIT;
	m_iCaptureSetting = iSetting;
	m_iCleanSetting = -1;
	m_iMouseButtons = SDL_GetMouseState( NULL, NULL );
}

bool CModSettingsPanel::CancelCapture( void )
{
	if ( m_iCapture == CAPTURE_NONE )
		return false;
	m_iCapture = CAPTURE_NONE;
	return true;
}

// While the cursor is visible the game gets no mouse buttons, and VGUI does not know number 4 and 5
void CModSettingsPanel::PollMouseButtons( void )
{
	static const int iButtons[5] = { SDL_BUTTON_LEFT, SDL_BUTTON_RIGHT, SDL_BUTTON_MIDDLE, SDL_BUTTON_X1, SDL_BUTTON_X2 };

	const Uint32 iState = SDL_GetMouseState( NULL, NULL );
	const Uint32 iNew = iState & ~m_iMouseButtons;
	m_iMouseButtons = iState;

	for ( int i = 0; i < 5; i++ )
	{
		// Comes back in KeyInput together with its command
		if ( m_iCapture == CAPTURE_WAIT && ( iNew & SDL_BUTTON( iButtons[i] ) ) )
			gEngfuncs.Key_Event( K_MOUSE1 + i, 1 );
	}
}

void CModSettingsPanel::BindKey( void )
{
	char szCommand[128];
	_snprintf( szCommand, sizeof( szCommand ), "bind \"%s\" \"%s\"\n", m_szNewKey, s_Settings[m_iCaptureSetting].pszName );
	szCommand[sizeof( szCommand ) - 1] = 0;
	gEngfuncs.pfnClientCmd( szCommand );

	m_iCapture = CAPTURE_NONE;
	m_iCleanSetting = m_iCaptureSetting;
	m_iCleanTries = 30;
}

// Removes the command from its old keys. Commands run later, so this takes a few frames.
void CModSettingsPanel::CleanOldKeys( void )
{
	if ( m_iCleanSetting < 0 )
		return;

	const char *pszKey = FindKey( s_Settings[m_iCleanSetting].pszName );
	if ( pszKey && _stricmp( pszKey, m_szNewKey ) )
	{
		char szCommand[64];
		_snprintf( szCommand, sizeof( szCommand ), "unbind \"%s\"\n", pszKey );
		szCommand[sizeof( szCommand ) - 1] = 0;
		gEngfuncs.pfnClientCmd( szCommand );
	}

	if ( --m_iCleanTries <= 0 )
		m_iCleanSetting = -1;
}

int CModSettingsPanel::KeyInput( int down, int keynum, const char *pszCurrentBinding )
{
	// Never hold back a key going up, otherwise the player keeps running
	if ( !down )
		return 1;

	if ( keynum == K_ESCAPE )
	{
		ModSettings_Escape();
		return 0;
	}

	if ( m_iCapture == CAPTURE_CONFIRM )
	{
		if ( keynum == K_ENTER || keynum == K_KP_ENTER )
			BindKey();
		return 0;
	}

	if ( m_iCapture == CAPTURE_NONE )
	{
		// Buttons and wheel belong to the window, all other keys still work in the game
		return ( keynum >= K_MOUSE1 && keynum <= K_MOUSE5 ) || keynum == K_MWHEELUP || keynum == K_MWHEELDOWN ? 0 : 1;
	}

	char szName[32];
	if ( !KeyName( keynum, szName, sizeof( szName ) ) )
		return 0;

	strcpy( m_szNewKey, szName );
	strncpy( m_szNewKeyBinding, pszCurrentBinding ? pszCurrentBinding : "", sizeof( m_szNewKeyBinding ) );
	m_szNewKeyBinding[sizeof( m_szNewKeyBinding ) - 1] = 0;

	if ( m_szNewKeyBinding[0] && _stricmp( m_szNewKeyBinding, s_Settings[m_iCaptureSetting].pszName ) )
		m_iCapture = CAPTURE_CONFIRM;
	else
		BindKey();
	return 0;
}

//-----------------------------------------------------------------------------
// Drawing. Alpha is turned around in VGUI, 0 is solid. Behind texts the engine draws some transparent
// areas solid, so Fill mixes the color with the background of the window itself.
//-----------------------------------------------------------------------------
void CModSettingsPanel::Fill( int x, int y, int w, int h, int r, int g, int b, int a )
{
	if ( w <= 0 || h <= 0 )
		return;
	r += ( WINDOW_COLOR - r ) * a / 255;
	g += ( WINDOW_COLOR - g ) * a / 255;
	b += ( WINDOW_COLOR - b ) * a / 255;
	drawSetColor( r, g, b, 0 );
	drawFilledRect( x, y, x + w, y + h );
}

void CModSettingsPanel::Outline( const box_t &box, int r, int g, int b, int a )
{
	const int iLine = max( 1, S( 2 ) );
	Fill( box.x, box.y, box.w, iLine, r, g, b, a );
	Fill( box.x, box.y + box.h - iLine, box.w, iLine, r, g, b, a );
	Fill( box.x, box.y + iLine, iLine, box.h - iLine * 2, r, g, b, a );
	Fill( box.x + box.w - iLine, box.y + iLine, iLine, box.h - iLine * 2, r, g, b, a );
}

int CModSettingsPanel::TextWidth( Font *pFont, const char *pszText )
{
	int iWide = 0, iTall = 0;
	pFont->getTextSize( pszText, iWide, iTall );
	return iWide;
}

// Text in the middle of a line of height h
void CModSettingsPanel::Text( Font *pFont, int x, int y, int h, const char *pszText, int r, int g, int b )
{
	drawSetTextFont( pFont );
	drawSetTextColor( r, g, b, 0 );
	drawPrintText( x, y + ( h - pFont->getTall() ) / 2, pszText, strlen( pszText ) );
}

void CModSettingsPanel::CenterText( Font *pFont, const box_t &box, const char *pszText, int r, int g, int b )
{
	Text( pFont, box.x + ( box.w - TextWidth( pFont, pszText ) ) / 2, box.y, box.h, pszText, r, g, b );
}

void CModSettingsPanel::DrawButton( int iItem, const char *pszText )
{
	box_t box;
	if ( !GetBox( iItem, box ) )
		return;

	const bool bHot = m_iHot == iItem;
	Fill( box.x, box.y, box.w, box.h, 255, 176, 41, bHot ? 175 : 230 );
	Outline( box, 255, 176, 41, bHot ? 0 : 120 );
	CenterText( m_pFont, box, pszText, 255, bHot ? 240 : 176, bHot ? 220 : 41 );
}

// The cross is made of small squares, the one of the font is not in the middle
void CModSettingsPanel::DrawClearButton( int iItem )
{
	box_t box;
	if ( !GetBox( iItem, box ) )
		return;

	DrawButton( iItem, "" );

	const bool bHot = m_iHot == iItem;
	const int iDot = max( 2, S( 3 ) );
	int iSize = max( 7, S( 16 ) );
	iSize += ( box.w - iSize ) & 1;		// same space on both sides
	const int x = box.x + ( box.w - iSize ) / 2, y = box.y + ( box.h - iSize ) / 2;

	for ( int i = 0; i <= iSize - iDot; i++ )
	{
		Fill( x + i, y + i, iDot, iDot, 255, bHot ? 240 : 176, bHot ? 220 : 41, 0 );
		Fill( x + iSize - iDot - i, y + i, iDot, iDot, 255, bHot ? 240 : 176, bHot ? 220 : 41, 0 );
	}
}

void CModSettingsPanel::DrawSetting( int iSetting )
{
	const setting_t &setting = s_Settings[iSetting];
	box_t box;
	if ( !GetBox( ITEM_CONTROL + iSetting, box ) )
		return;

	const bool bLocked = IsLocked( setting );
	const bool bHot = m_iHot == ITEM_CONTROL + iSetting && !bLocked;
	const int r = bLocked ? 130 : 255, g = bLocked ? 130 : 176, b = bLocked ? 130 : 41;

	if ( bLocked )
		Text( m_pFont, m_iWindowX + S( ROW_X ), box.y, box.h, setting.pszLabel, 130, 130, 130 );
	else
		Text( m_pFont, m_iWindowX + S( ROW_X ), box.y, box.h, setting.pszLabel, 235, 230, 220 );

	if ( setting.iType == SETTING_SWITCH )
	{
		const bool bOn = GetValue( setting ) != 0.0f;
		box_t half = box;
		half.w = box.w / 2;
		Fill( box.x, box.y, box.w, box.h, 0, 0, 0, 120 );
		if ( bOn )
			half.x += box.w - half.w;
		Fill( half.x, half.y, half.w, half.h, bOn ? r : 120, bOn ? g : 120, bOn ? b : 120, 0 );
		Outline( box, r, g, b, bHot ? 0 : 120 );

		half.x = box.x;
		CenterText( m_pFont, half, "Off", bOn ? 150 : 15, bOn ? 150 : 15, bOn ? 150 : 15 );
		half.x += box.w - half.w;
		CenterText( m_pFont, half, "On", bOn ? 15 : 150, bOn ? 15 : 150, bOn ? 15 : 150 );
	}
	else if ( setting.iType == SETTING_SLIDER )
	{
		const float flValue = GetValue( setting );
		const float flPart = min( max( ( flValue - setting.flMin ) / ( setting.flMax - setting.flMin ), 0.0f ), 1.0f );
		const bool bDrag = m_iDrag == iSetting + 1;
		const int iBarHeight = max( 3, S( 8 ) ), iKnob = max( 5, S( 14 ) );
		const int iBarY = box.y + ( box.h - iBarHeight ) / 2;
		const int iFilled = (int)( box.w * flPart );

		Fill( box.x, iBarY, box.w, iBarHeight, 110, 105, 95, 90 );
		Fill( box.x, iBarY, iFilled, iBarHeight, r, g, b, 0 );
		if ( bHot || bDrag )
			Fill( box.x + iFilled - iKnob / 2, box.y + S( 5 ), iKnob, box.h - S( 10 ), 255, 240, 220, 0 );
		else
			Fill( box.x + iFilled - iKnob / 2, box.y + S( 5 ), iKnob, box.h - S( 10 ), r, g, b, 0 );

		char szValue[32];
		_snprintf( szValue, sizeof( szValue ), "%.2f", flValue );
		szValue[sizeof( szValue ) - 1] = 0;
		Text( m_pFont, box.x + S( CONTROL_WIDTH ) - TextWidth( m_pFont, szValue ), box.y, box.h, szValue, r, g, b );
	}
	else
	{
		const bool bWaiting = m_iCapture != CAPTURE_NONE && m_iCaptureSetting == iSetting;
		const char *pszKey = FindKey( setting.pszName );

		Fill( box.x, box.y, box.w, box.h, 255, 176, 41, bWaiting ? 150 : bHot ? 200 : 235 );
		Outline( box, 255, 176, 41, bWaiting || bHot ? 0 : 120 );
		if ( bWaiting )
			CenterText( m_pFont, box, m_iCapture == CAPTURE_WAIT ? "Press a key ..." : KeyLabel( m_szNewKey ), 255, 240, 220 );
		else if ( pszKey )
			CenterText( m_pFont, box, KeyLabel( pszKey ), 255, 176, 41 );
		else
			CenterText( m_pFont, box, "not bound", 150, 145, 135 );

		DrawClearButton( ITEM_CLEAR + iSetting );
	}
}

void CModSettingsPanel::DrawFooter( void )
{
	const int x = m_iWindowX + S( 20 );
	const int y = m_iWindowY + S( WINDOW_HEIGHT - FOOTER_HEIGHT );
	const int h = S( 54 );

	Fill( m_iWindowX, y, S( WINDOW_WIDTH ), max( 1, S( 1 ) ), 255, 176, 41, 160 );

	if ( m_iCapture == CAPTURE_CONFIRM )
	{
		char szText[256];
		_snprintf( szText, sizeof( szText ), "Warning: %s is already used for \"%s\". Use it anyway?", KeyLabel( m_szNewKey ), CommandLabel( m_szNewKeyBinding ) );
		szText[sizeof( szText ) - 1] = 0;
		Text( m_pSmallFont, x, y, h, szText, 255, 90, 60 );
		DrawButton( ITEM_OVERWRITE, "Overwrite" );
		DrawButton( ITEM_CANCEL, "Cancel" );
	}
	else
	{
		const char *pszText = "Point at a setting to learn more.";
		if ( m_iCapture == CAPTURE_WAIT )
			pszText = "Press a key or mouse button. Esc cancels.";
		else if ( m_iHot >= ITEM_CLEAR )
			pszText = "Remove this key";
		else if ( m_iHot >= ITEM_CONTROL )
		{
			const setting_t &setting = s_Settings[m_iHot - ITEM_CONTROL];
			pszText = IsLocked( setting ) ? "This is decided by the server you are playing on." : setting.pszHint;
		}
		Text( m_pSmallFont, x, y, h, pszText, 200, 195, 185 );
		DrawButton( ITEM_RESET_GROUP, "Reset this group" );
		DrawButton( ITEM_RESET_ALL, m_bAskResetAll ? "Sure? Click again" : "Reset everything" );
	}
	DrawButton( ITEM_CLOSE, "Close" );
}

void CModSettingsPanel::paint()
{
	UpdateLayout();
	if ( m_iCapture == CAPTURE_WAIT )
		PollMouseButtons();
	CleanOldKeys();

	int x, y;
	GetMouse( x, y );
	m_iHot = m_iCapture == CAPTURE_WAIT ? ITEM_NONE : m_iDrag ? ITEM_CONTROL + m_iDrag - 1 : ItemAt( x, y );

	drawSetColor( WINDOW_COLOR, WINDOW_COLOR, WINDOW_COLOR, 45 );
	drawFilledRect( m_iWindowX, m_iWindowY, m_iWindowX + S( WINDOW_WIDTH ), m_iWindowY + S( WINDOW_HEIGHT ) );
	Fill( m_iWindowX, m_iWindowY, S( WINDOW_WIDTH ), max( 2, S( 4 ) ), 255, 176, 41, 0 );
	Text( m_pTitleFont, m_iWindowX + S( 20 ), m_iWindowY, S( TITLE_HEIGHT ), "Mod settings", 255, 176, 41 );

	for ( int i = 0; i < NUM_GROUPS; i++ )
	{
		box_t box;
		if ( !GetBox( ITEM_TAB + i, box ) )
			continue;
		const bool bActive = i == m_iGroup;
		if ( bActive || m_iHot == ITEM_TAB + i )
			Fill( box.x, box.y, box.w, box.h, 255, 176, 41, bActive ? 200 : 230 );
		if ( bActive )
			Fill( box.x, box.y, max( 2, S( 5 ) ), box.h, 255, 176, 41, 0 );
		Text( m_pFont, box.x + S( 20 ), box.y, box.h, s_pszGroups[i], bActive ? 255 : 200, bActive ? 176 : 195, bActive ? 41 : 185 );
	}

	for ( int i = 0; i < NUM_SETTINGS; i++ )
		DrawSetting( i );
	DrawFooter();
}

//-----------------------------------------------------------------------------
// Outside
//-----------------------------------------------------------------------------
static bool IsOpen( void )
{
	return gViewPort && s_pPanel && gViewPort->m_pCurrentMenu == s_pPanel;
}

static void ModSettings_Toggle_f( void )
{
	if ( IsOpen() )
	{
		gViewPort->HideTopMenu();
		return;
	}

	const char *pszLevel = gEngfuncs.pfnGetLevelName();
	if ( !gViewPort || !pszLevel || !pszLevel[0] )
	{
		gEngfuncs.Con_Printf( "mod_menu: only works in a running game\n" );
		return;
	}
	gViewPort->ShowVGUIMenu( MENU_MODSETTINGS );
}

void ModSettings_Init( void )
{
	for ( int i = 0; i < (int)ARRAYSIZE( s_pszServerCvars ); i++ )
		CVAR_CREATE( (char *)s_pszServerCvars[i], "1", FCVAR_ARCHIVE | FCVAR_SERVER );

	gEngfuncs.pfnAddCommand( "mod_menu", ModSettings_Toggle_f );
}

CMenuPanel *ModSettings_Create( void )
{
	s_pPanel = new CModSettingsPanel( ScreenWidth, ScreenHeight );
	return s_pPanel;
}

int ModSettings_KeyInput( int down, int keynum, const char *pszCurrentBinding )
{
	return IsOpen() ? s_pPanel->KeyInput( down, keynum, pszCurrentBinding ) : 1;
}

bool ModSettings_Escape( void )
{
	if ( !IsOpen() )
		return false;
	if ( !s_pPanel->CancelCapture() )
		gViewPort->HideTopMenu();
	return true;
}
