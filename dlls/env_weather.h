//=============================================================================
//
// Purpose: env_weather, see env_weather.cpp
//
//=============================================================================
#ifndef ENV_WEATHER_H
#define ENV_WEATHER_H

class CBasePlayer;

// Tells a player who is new or was loaded which weather is on
void Weather_SendTo( CBasePlayer *pPlayer );

#endif // ENV_WEATHER_H
