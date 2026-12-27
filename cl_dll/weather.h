//=============================================================================
//
// Purpose: Which weather is on this map
//
// From weather.txt in the mod folder (source: cl_dll/weather.txt), from an
// env_weather of the map (dlls/env_weather.cpp), or from the command mod_weathertest.
// The later ones go first. When env_weather switches, the weather changes slowly.
// Only decides, rain_fx.cpp and fog.cpp draw.
//
//=============================================================================
#ifndef WEATHER_H
#define WEATHER_H

#define WEATHER_MAX_WIND	500.0f

struct weather_t
{
	float	flRain;		// 0 = none, 1 = normal, up to 2
	float	flSnow;		// the same, never together with rain
	float	wind[2];	// units per second
	float	flFogStart;	// distance where the fog begins
	float	flFogEnd;	// nothing to see from here on, 0 = no fog
	float	fogColor[3];	// 0 to 255
};

// Registers mod_weather, mod_weathertest and the message of env_weather, call from HUD_Init
void Weather_Init( void );

// Call from HUD_VidInit, there may be a new map
void Weather_VidInit( void );

// Once per frame from V_CalcRefdef, before anybody asks for the weather
void Weather_Update( void );

// Weather of this frame, already with mod_weather. Only during the game.
const weather_t &Weather_Get( void );

#endif // WEATHER_H
