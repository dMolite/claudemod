//=============================================================================
//
// Purpose: env_weather, weather made by the author of a map
//
// The server only says what the weather is, the client draws it
// (cl_dll/weather.cpp). It goes before the line of the map in weather.txt.
//
//=============================================================================
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "env_weather.h"

extern int gmsgWeather;

#define SF_WEATHER_START_OFF	0x0001

#define MAX_WEATHER_TEXT		180		// a message has room for 192 bytes

class CEnvWeather : public CPointEntity
{
public:
	void	Spawn( void );
	void	KeyValue( KeyValueData *pkvd );
	void	Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value );

	virtual int		Save( CSave &save );
	virtual int		Restore( CRestore &restore );
	static	TYPEDESCRIPTION m_SaveData[];

	string_t	m_iszWeather;	// same words as in weather.txt: rain 1 wind 100 90
	BOOL		m_fOn;
	float		m_flSwitchedOn;
};

LINK_ENTITY_TO_CLASS( env_weather, CEnvWeather );

TYPEDESCRIPTION CEnvWeather::m_SaveData[] =
{
	DEFINE_FIELD( CEnvWeather, m_iszWeather, FIELD_STRING ),
	DEFINE_FIELD( CEnvWeather, m_fOn, FIELD_BOOLEAN ),
	DEFINE_FIELD( CEnvWeather, m_flSwitchedOn, FIELD_TIME ),
};

IMPLEMENT_SAVERESTORE( CEnvWeather, CPointEntity );

// Several can be on: the last one that was switched on counts. Empty = weather.txt decides.
static const char *Weather_Current( void )
{
	CEnvWeather *pBest = NULL;
	CBaseEntity *pEntity = NULL;
	while ( ( pEntity = UTIL_FindEntityByClassname( pEntity, "env_weather" ) ) != NULL )
	{
		CEnvWeather *pWeather = (CEnvWeather *)pEntity;
		if ( pWeather->m_fOn && ( !pBest || pWeather->m_flSwitchedOn >= pBest->m_flSwitchedOn ) )
			pBest = pWeather;
	}
	return pBest ? STRING( pBest->m_iszWeather ) : "";
}

static void Weather_Write( const char *pszWeather )
{
	char szText[MAX_WEATHER_TEXT];
	strncpy( szText, pszWeather, sizeof( szText ) - 1 );
	szText[sizeof( szText ) - 1] = 0;
	WRITE_STRING( szText );
}

void Weather_SendTo( CBasePlayer *pPlayer )
{
	// Most maps have none, the client does not have to know
	if ( !UTIL_FindEntityByClassname( NULL, "env_weather" ) )
		return;

	MESSAGE_BEGIN( MSG_ONE, gmsgWeather, NULL, pPlayer->pev );
		Weather_Write( Weather_Current() );
	MESSAGE_END();
}

void CEnvWeather::Spawn( void )
{
	pev->solid = SOLID_NOT;
	pev->movetype = MOVETYPE_NONE;
	pev->effects |= EF_NODRAW;

	if ( FStringNull( m_iszWeather ) )
	{
		ALERT( at_console, "env_weather at %.0f %.0f %.0f without weather\n", pev->origin.x, pev->origin.y, pev->origin.z );
		m_iszWeather = MAKE_STRING( "none" );
	}
	if ( strlen( STRING( m_iszWeather ) ) >= MAX_WEATHER_TEXT )
		ALERT( at_console, "env_weather at %.0f %.0f %.0f: weather is too long\n", pev->origin.x, pev->origin.y, pev->origin.z );

	m_fOn = !FBitSet( pev->spawnflags, SF_WEATHER_START_OFF );
	m_flSwitchedOn = gpGlobals->time;
}

void CEnvWeather::KeyValue( KeyValueData *pkvd )
{
	if ( FStrEq( pkvd->szKeyName, "weather" ) )
	{
		m_iszWeather = ALLOC_STRING( pkvd->szValue );
		pkvd->fHandled = TRUE;
	}
	else
		CPointEntity::KeyValue( pkvd );
}

void CEnvWeather::Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
{
	if ( !ShouldToggle( useType, m_fOn ) )
		return;

	m_fOn = !m_fOn;
	if ( m_fOn )
		m_flSwitchedOn = gpGlobals->time;

	MESSAGE_BEGIN( MSG_ALL, gmsgWeather );
		Weather_Write( Weather_Current() );
	MESSAGE_END();
}
