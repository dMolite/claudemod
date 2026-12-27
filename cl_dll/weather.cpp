//=============================================================================
//
// Purpose: Which weather is on this map, see weather.h
//
//=============================================================================
#include "hud.h"
#include "cl_util.h"
#include "parsemsg.h"
#include "weather.h"

#define WEATHER_FILE	"weather.txt"
#define MAX_LINE		256
#define MAX_WORDS		32
#define TO_RADIANS		0.0174532925f
#define CHANGE_TIME		4.0f		// seconds from one weather to the next
#define START_TIME		1.0f		// after the start of a map there is nothing to fade from
#define FAR_FOG			0.00002f	// 1 / end of fog that nobody can see

static cvar_t		*mod_weather = NULL;

static bool			s_bNewMap = true;
static weather_t	s_Map;				// from the file
static weather_t	s_Entity;			// from env_weather
static bool			s_bEntity = false;
static weather_t	s_Test;				// from mod_weathertest
static bool			s_bTest = false;

static weather_t	s_Wanted;			// one of these three
static weather_t	s_Shown;			// on the way there
static weather_t	s_FogFrom, s_FogTo;
static float		s_flFogFade = 1.0f;	// 0 to 1
static bool			s_bNoFade = true;
static float		s_flStart = -1.0f, s_flLastTime = 0.0f;
static weather_t	s_Current;			// s_Shown with mod_weather

static void Weather_Clear( weather_t &weather )
{
	memset( &weather, 0, sizeof( weather ) );
}

//-----------------------------------------------------------------------------
// Reading words like: rain 1 wind 100 45
//-----------------------------------------------------------------------------
static bool ReadNumber( char **ppWords, int iWords, int &iNext, float flMin, float flMax, float &flValue )
{
	if ( iNext >= iWords )
		return false;

	char *pszEnd = NULL;
	const float flRead = (float)strtod( ppWords[iNext], &pszEnd );
	if ( pszEnd == ppWords[iNext] || *pszEnd || !( flRead >= flMin && flRead <= flMax ) )
		return false;

	flValue = flRead;
	iNext++;
	return true;
}

// Tells what is wrong, or returns NULL
static const char *Weather_Parse( char **ppWords, int iWords, weather_t &weather )
{
	Weather_Clear( weather );
	if ( !iWords )
		return "weather is missing";

	for ( int i = 0; i < iWords; )
	{
		const char *pszWord = ppWords[i++];
		if ( !_stricmp( pszWord, "none" ) )
			continue;
		else if ( !_stricmp( pszWord, "rain" ) )
		{
			if ( !ReadNumber( ppWords, iWords, i, 0.0f, 2.0f, weather.flRain ) )
				return "rain needs a strength from 0 to 2";
		}
		else if ( !_stricmp( pszWord, "snow" ) )
		{
			if ( !ReadNumber( ppWords, iWords, i, 0.0f, 2.0f, weather.flSnow ) )
				return "snow needs a strength from 0 to 2";
		}
		else if ( !_stricmp( pszWord, "fog" ) )
		{
			if ( !ReadNumber( ppWords, iWords, i, 0.0f, 20000.0f, weather.flFogStart ) || !ReadNumber( ppWords, iWords, i, 100.0f, 20000.0f, weather.flFogEnd ) )
				return "fog needs a start from 0 and an end from 100 to 20000";
			if ( weather.flFogEnd < weather.flFogStart + 50.0f )
				return "fog has to end at least 50 behind its start";
			for ( int c = 0; c < 3; c++ )
			{
				if ( !ReadNumber( ppWords, iWords, i, 0.0f, 255.0f, weather.fogColor[c] ) )
					return "fog needs a color of three numbers from 0 to 255";
			}
		}
		else if ( !_stricmp( pszWord, "wind" ) )
		{
			float flSpeed = 0.0f, flAngle = 0.0f;
			if ( !ReadNumber( ppWords, iWords, i, 0.0f, WEATHER_MAX_WIND, flSpeed ) || !ReadNumber( ppWords, iWords, i, -360.0f, 360.0f, flAngle ) )
				return "wind needs a speed from 0 to 500 and a direction from 0 to 360";
			weather.wind[0] = flSpeed * cosf( flAngle * TO_RADIANS );
			weather.wind[1] = flSpeed * sinf( flAngle * TO_RADIANS );
		}
		else
			return "unknown word";
	}
	if ( weather.flRain > 0.0f && weather.flSnow > 0.0f )
		return "rain and snow do not work together";
	return NULL;
}

//-----------------------------------------------------------------------------
// The file: one line per map
//-----------------------------------------------------------------------------

// 0 = no, 1 = fits to a name with * at the end, 2 = exact
static int MapFits( const char *pszPattern, const char *pszMap )
{
	if ( !_stricmp( pszPattern, pszMap ) )
		return 2;
	const size_t iLength = strlen( pszPattern );
	return iLength && pszPattern[iLength - 1] == '*' && !_strnicmp( pszPattern, pszMap, iLength - 1 ) ? 1 : 0;
}

static int SplitWords( char *pszLine, char **ppWords )
{
	int iWords = 0;
	for ( char *p = strtok( pszLine, " \t" ); p && iWords < MAX_WORDS; p = strtok( NULL, " \t" ) )
		ppWords[iWords++] = p;
	return iWords;
}

static void Weather_LoadFile( const char *pszMap )
{
	Weather_Clear( s_Map );

	int iLength = 0;
	byte *pFile = gEngfuncs.COM_LoadFile( (char *)WEATHER_FILE, 5, &iLength );
	if ( !pFile )
		return;

	const char *p = (const char *)pFile, *pEnd = p + iLength;
	if ( iLength >= 3 && !memcmp( p, "\xEF\xBB\xBF", 3 ) )	// UTF-8 mark of some editors
		p += 3;

	int iBest = 0;
	for ( int iLine = 1; p < pEnd; iLine++ )
	{
		const char *pStart = p;
		while ( p < pEnd && *p != '\n' )
			p++;
		int iCount = (int)( p - pStart );
		if ( p < pEnd )
			p++;

		// Comments may be as long as they like
		for ( int i = 0; i + 1 < iCount; i++ )
		{
			if ( pStart[i] == '/' && pStart[i + 1] == '/' )
				iCount = i;
		}
		while ( iCount && (unsigned char)pStart[iCount - 1] <= ' ' )
			iCount--;

		if ( iCount >= MAX_LINE )
		{
			gEngfuncs.Con_Printf( "%s line %d: too long, skipped\n", WEATHER_FILE, iLine );
			continue;
		}

		char szLine[MAX_LINE], *pszWords[MAX_WORDS];
		memcpy( szLine, pStart, iCount );
		szLine[iCount] = 0;
		const int iWords = SplitWords( szLine, pszWords );
		if ( !iWords )
			continue;

		// Every line is checked, not only the one for this map
		weather_t weather;
		const char *pszError = Weather_Parse( pszWords + 1, iWords - 1, weather );
		if ( pszError )
		{
			gEngfuncs.Con_Printf( "%s line %d: %s, skipped\n", WEATHER_FILE, iLine, pszError );
			continue;
		}

		const int iFits = MapFits( pszWords[0], pszMap );
		if ( iFits > iBest )
		{
			iBest = iFits;
			s_Map = weather;
		}
	}

	gEngfuncs.COM_FreeFile( pFile );
}

static void Weather_LoadMap( void )
{
	// maps/c1a0.bsp
	const char *pszLevel = gEngfuncs.pfnGetLevelName();
	if ( !pszLevel || !pszLevel[0] )
		return;
	s_bNewMap = false;

	const char *pszSlash = strrchr( pszLevel, '/' );
	char szMap[64];
	strncpy( szMap, pszSlash ? pszSlash + 1 : pszLevel, sizeof( szMap ) - 1 );
	szMap[sizeof( szMap ) - 1] = 0;
	char *pszDot = strrchr( szMap, '.' );
	if ( pszDot )
		*pszDot = 0;

	Weather_LoadFile( szMap );
}

//-----------------------------------------------------------------------------
// mod_weathertest
//-----------------------------------------------------------------------------
static void Weather_Test_f( void )
{
	const int iArgs = gEngfuncs.Cmd_Argc();
	if ( iArgs < 2 )
	{
		gEngfuncs.Con_Printf( "Weather on every map, until you switch it off:\n"
			"  mod_weathertest rain 1                strength 0 to 2\n"
			"  mod_weathertest rain 1 wind 150 90    speed 0 to 500, direction 0 to 360\n"
			"  mod_weathertest snow 1                strength 0 to 2\n"
			"  mod_weathertest fog 0 3000 140 145 150    start, end, red, green, blue\n"
			"  mod_weathertest none                  no weather\n"
			"  mod_weathertest off                   back to weather.txt, reads the file again\n" );
		return;
	}

	if ( !_stricmp( gEngfuncs.Cmd_Argv( 1 ), "off" ) )
	{
		s_bTest = false;
		s_bNewMap = true;
		s_bNoFade = true;
		return;
	}

	char szWords[MAX_WORDS][32], *pszWords[MAX_WORDS];
	int iWords = 0;
	for ( int i = 1; i < iArgs && iWords < MAX_WORDS; i++, iWords++ )
	{
		strncpy( szWords[iWords], gEngfuncs.Cmd_Argv( i ), sizeof( szWords[0] ) - 1 );
		szWords[iWords][sizeof( szWords[0] ) - 1] = 0;
		pszWords[iWords] = szWords[iWords];
	}

	weather_t weather;
	const char *pszError = Weather_Parse( pszWords, iWords, weather );
	if ( pszError )
	{
		gEngfuncs.Con_Printf( "mod_weathertest: %s\n", pszError );
		return;
	}

	s_Test = weather;
	s_bTest = true;
	s_bNoFade = true;
	if ( mod_weather->value <= 0.0f )
		gEngfuncs.Con_Printf( "mod_weather is 0, no weather is drawn\n" );
}

//-----------------------------------------------------------------------------
// Message of env_weather: the words, or nothing if weather.txt decides
//-----------------------------------------------------------------------------
static int MsgFunc_Weather( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	char szLine[MAX_LINE], *pszWords[MAX_WORDS];
	strncpy( szLine, READ_STRING(), sizeof( szLine ) - 1 );
	szLine[sizeof( szLine ) - 1] = 0;

	const int iWords = SplitWords( szLine, pszWords );
	s_bEntity = false;
	if ( iWords )
	{
		const char *pszError = Weather_Parse( pszWords, iWords, s_Entity );
		if ( pszError )
			gEngfuncs.Con_Printf( "env_weather: %s\n", pszError );
		s_bEntity = !pszError;
	}
	return 1;
}

void Weather_Init( void )
{
	mod_weather = CVAR_CREATE( "mod_weather", "1", FCVAR_ARCHIVE );
	gEngfuncs.pfnAddCommand( "mod_weathertest", Weather_Test_f );
	gEngfuncs.pfnHookUserMsg( "Weather", MsgFunc_Weather );
}

void Weather_VidInit( void )
{
	s_bNewMap = true;
	Weather_Clear( s_Map );
	s_bEntity = false;
	s_flStart = -1.0f;
	Weather_Clear( s_Current );
}

//-----------------------------------------------------------------------------
// From one weather to the next
//-----------------------------------------------------------------------------
static float Approach( float flValue, float flTarget, float flStep )
{
	return flValue < flTarget ? min( flValue + flStep, flTarget ) : max( flValue - flStep, flTarget );
}

static float FogDensity( const weather_t &weather )
{
	return weather.flFogEnd > 0.0f ? 1.0f / weather.flFogEnd : 0.0f;
}

static void CopyFogLook( const weather_t &from, weather_t &to )
{
	to.flFogStart = from.flFogStart;
	VectorCopy( from.fogColor, to.fogColor );
}

static void Weather_StartFog( void )
{
	s_FogFrom = s_Shown;
	s_FogTo = s_Wanted;
	s_flFogFade = 0.0f;
	// No fog has no colour, take the one of the other side
	if ( s_FogFrom.flFogEnd <= 0.0f )
		CopyFogLook( s_FogTo, s_FogFrom );
	if ( s_FogTo.flFogEnd <= 0.0f )
		CopyFogLook( s_FogFrom, s_FogTo );
}

static void Weather_FadeFog( float dt )
{
	if ( s_flFogFade >= 1.0f )
		return;
	s_flFogFade = min( s_flFogFade + dt / CHANGE_TIME, 1.0f );

	const float f = s_flFogFade;
	const float flDensity = FogDensity( s_FogFrom ) * ( 1.0f - f ) + FogDensity( s_FogTo ) * f;
	s_Shown.flFogEnd = flDensity > FAR_FOG ? 1.0f / flDensity : 0.0f;
	s_Shown.flFogStart = s_FogFrom.flFogStart * ( 1.0f - f ) + s_FogTo.flFogStart * f;
	if ( s_Shown.flFogEnd > 0.0f )
		s_Shown.flFogStart = max( min( s_Shown.flFogStart, s_Shown.flFogEnd - 50.0f ), 0.0f );
	for ( int c = 0; c < 3; c++ )
		s_Shown.fogColor[c] = s_FogFrom.fogColor[c] * ( 1.0f - f ) + s_FogTo.fogColor[c] * f;
}

static void Weather_FadeRain( float dt )
{
	// Rain does not turn into snow, and turning wind would look strange: first one ends, then the other starts
	float flRain = s_Wanted.flRain, flSnow = s_Wanted.flSnow;
	const bool bFalls = s_Shown.flRain > 0.0f || s_Shown.flSnow > 0.0f;
	const bool bWind = s_Shown.wind[0] != s_Wanted.wind[0] || s_Shown.wind[1] != s_Wanted.wind[1];
	if ( bFalls && ( bWind || ( s_Shown.flRain > 0.0f && flSnow > 0.0f ) || ( s_Shown.flSnow > 0.0f && flRain > 0.0f ) ) )
		flRain = flSnow = 0.0f;
	else if ( !bFalls )
	{
		s_Shown.wind[0] = s_Wanted.wind[0];
		s_Shown.wind[1] = s_Wanted.wind[1];
	}
	s_Shown.flRain = Approach( s_Shown.flRain, flRain, dt / CHANGE_TIME );
	s_Shown.flSnow = Approach( s_Shown.flSnow, flSnow, dt / CHANGE_TIME );
}

void Weather_Update( void )
{
	if ( s_bNewMap )
		Weather_LoadMap();

	const float flTime = gEngfuncs.GetClientTime();
	if ( s_flStart < 0.0f || flTime < s_flLastTime )
		s_flStart = s_flLastTime = flTime;
	const float dt = flTime - s_flLastTime;
	s_flLastTime = flTime;

	const weather_t &wanted = s_bTest ? s_Test : s_bEntity ? s_Entity : s_Map;
	const bool bChanged = memcmp( &wanted, &s_Wanted, sizeof( wanted ) ) != 0;
	s_Wanted = wanted;

	if ( s_bNoFade || flTime < s_flStart + START_TIME )
	{
		s_bNoFade = false;
		s_Shown = s_Wanted;
		s_flFogFade = 1.0f;
	}
	else
	{
		if ( bChanged )
			Weather_StartFog();
		Weather_FadeFog( dt );
		Weather_FadeRain( dt );
	}

	Weather_Clear( s_Current );
	if ( !mod_weather || !( mod_weather->value > 0.0f ) )
		return;

	s_Current = s_Shown;
	const float flAmount = min( mod_weather->value, 2.0f );
	s_Current.flRain *= flAmount;
	s_Current.flSnow *= flAmount;
	// Thinner fog is further away. Never denser than the map wants, enemies see through it.
	if ( flAmount < 1.0f )
	{
		s_Current.flFogStart /= flAmount;
		s_Current.flFogEnd /= flAmount;
	}
}

const weather_t &Weather_Get( void )
{
	return s_Current;
}
