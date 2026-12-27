//=============================================================================
//
// Purpose: Draws rain and snow, see rain_fx.h
//
//=============================================================================
#ifdef _WIN32

#include <GL/glew.h>
#include <stddef.h>

#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "com_model.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "triangleapi.h"
#include "event_api.h"
#include "pm_shared.h"
#include "gl_core.h"
#include "world_light.h"
#include "screen_fx.h"
#include "sky_map.h"
#include "weather.h"
#include "fog.h"
#include "rain_fx.h"

#define RAIN_SPEED		900.0f		// units per second
#define SNOW_SPEED		80.0f
#define SNOW_MAX_SLOPE	1.2f		// stronger wind makes the flakes fall faster, not flatter

// The grid. Same numbers in vs_rain.vert.
#define GRID			256			// cells in each direction, power of 2
#define CELL			8.0f
#define MAX_SECTIONS	3			// open places above each other
#define NOWHERE			99999.0f

#define MAX_ENTITIES	256
#define TWO_PI			6.2831853f

#define MAX_DROPS		48000		// all layers together
#define DROP_VERTICES	6
#define SPEEDS			4			// not all drops are equally fast, same number in vs_rain.vert

#define MAX_SPLASHES	2600
#define SPLASH_RATE		2600.0f		// per second
#define SPLASH_RADIUS	600.0f
#define SPLASH_TIME		0.24f
#define RING_TIME		0.8f
#define MAX_STEP		0.25f		// a longer frame is a jump in time

#define LIGHT_TIME		1.0f		// seconds until the rain has the light of a new place

// Boxes around the eye. Far drops are wider and fewer, otherwise nobody would see them.
struct layer_t
{
	int		iDrops;		// at strength 1
	float	size[3];	// whole box
	float	flWidth, flLength;
	float	flAlpha;
};

static const layer_t s_Layers[] =
{
	{ 4000, { 500.0f, 500.0f, 500.0f }, 0.35f, 26.0f, 0.30f },
	{ 14000, { 1700.0f, 1700.0f, 1100.0f }, 0.9f, 48.0f, 0.24f },
};
// Flakes: width and how far they swing to the side
static const layer_t s_SnowLayers[] =
{
	{ 7000, { 450.0f, 450.0f, 450.0f }, 0.9f, 7.0f, 0.85f },
	{ 17000, { 1300.0f, 1300.0f, 800.0f }, 2.0f, 14.0f, 0.75f },
};
#define NUM_LAYERS		2

// The rain of Counter-Strike has to be copied by hand (sound/ambience of the mod
// folder), without it there is a waterfall of Half-Life.
struct rainsound_t { const char *pszName; float flVolume; };

static const rainsound_t s_Sounds[] =
{
	{ "ambience/rain.wav", 1.0f },
	{ "ambience/waterfall3.wav", 0.35f },
};
#define NUM_SOUNDS		2

#define SOUND_STOP		( 1 << 5 )	// duplicated in protocol.h
#define SOUND_VOLUME	( 1 << 6 )	// duplicated in protocol.h
#define SOUND_DELAY		0.5f		// seconds after the start of a map
#define SOUND_REPEAT	1.0f		// seconds, starts it again if something stopped it
#define SOUND_FADE		1.5f		// volume per second
#define SOUND_NEAR		120.0f		// rain that far away still counts like rain at the ear

struct section_t { float flBottom, flTop; int iEnd; };

struct cell_t
{
	int			x, y;			// place in the world, in cells
	int			iSections;
	section_t	sections[MAX_SECTIONS];

	// The section next to the eye, with entities
	section_t	open;
	int			iEntity;		// what stops the rain, -1 = the world
};

struct roof_t
{
	int		iModel;
	vec3_t	origin, angles;
	bool	bSolid;				// otherwise only its water counts
	bool	bWater;				// all of it is water
};

struct splash_t
{
	vec3_t	pos, normal;
	float	flBorn;
	float	flSeed;
	bool	bRing;
};

struct splashvertex_t
{
	float	pos[3];
	float	u, v;
	float	flAge;		// 0 to 1
	float	flKind;		// 0 = drops flying up, 1 = wet spot, 2 = ring on water
	float	flSeed;
};

static CSkyMap		s_Map;
static bool			s_bNewMap = true;
static bool			s_bMapLoaded = false;

static cell_t		s_Cells[GRID * GRID];
static float		s_Texture[GRID * GRID][2];	// bottom and top for the shader
static bool			s_bNewCells = true;			// all of them are worthless
static bool			s_bUpload = true;
static int			s_iCenter[2];
static float		s_flEyeHeight = 0.0f;
static float		s_Slope[2];
static int			s_iOpenCells = 0;

static roof_t		s_Roofs[MAX_ENTITIES], s_LastRoofs[MAX_ENTITIES];
static int			s_iRoofs = 0, s_iLastRoofs = 0;

static splash_t		s_Splashes[MAX_SPLASHES];
static int			s_iNextSplash = 0;
static float		s_flNewSplashes = 0.0f;
static float		s_flLastTime = 0.0f;

static vec3_t		s_vecLight;
static bool			s_bLight = false;

static float		s_flShare = 0.0f;			// how much of the surroundings has rain, 0 to 1
static float		s_flWantedVolume = 0.0f;
static float		s_flVolume = 0.0f, s_flSentVolume = 0.0f;
static float		s_flSoundStart = -1.0f, s_flSoundTime = 0.0f, s_flSoundSent = 0.0f;

static int			s_iGeneration = 0;			// GLCore_Generation the objects belong to
static int			s_iReload = 0;
static GLuint		s_iRainProgram = 0, s_iSplashProgram = 0;
static GLuint		s_iRainArray = 0, s_iRainBuffer = 0;
static GLuint		s_iSplashArray = 0, s_iSplashBuffer = 0;
static GLuint		s_iGridTexture = 0;

void RainFX_VidInit( void )
{
	s_bNewMap = true;
	s_bMapLoaded = false;
	s_Map.Clear();
	s_bNewCells = true;
	s_bLight = false;
	s_iRoofs = s_iLastRoofs = 0;
	memset( s_Splashes, 0, sizeof( s_Splashes ) );
	s_flNewSplashes = 0.0f;
	s_flLastTime = 0.0f;
	s_flWantedVolume = s_flVolume = s_flSentVolume = 0.0f;
	s_flSoundStart = -1.0f;
}

void RainFX_AddEntity( struct cl_entity_s *ent, const char *pszModel )
{
	if ( !s_bMapLoaded || !pszModel || pszModel[0] != '*' || s_iRoofs >= MAX_ENTITIES || ( ent->curstate.effects & EF_NODRAW ) )
		return;

	const int iModel = atoi( pszModel + 1 );
	if ( iModel <= 0 || iModel >= (int)s_Map.m_Models.size() )
		return;

	// Fences and light effects let the rain through
	const int iMode = ent->curstate.rendermode;
	if ( iMode != kRenderNormal && ( iMode != kRenderTransTexture || ent->curstate.renderamt <= 0 ) )
		return;

	roof_t &roof = s_Roofs[s_iRoofs++];
	memset( &roof, 0, sizeof( roof ) );		// compared with memcmp
	roof.iModel = iModel;
	VectorCopy( ent->origin, roof.origin );
	VectorCopy( ent->angles, roof.angles );
	// The texture does not always say it, but the server does
	roof.bWater = ent->curstate.skin <= CONTENTS_WATER && ent->curstate.skin >= CONTENTS_LAVA;
	roof.bSolid = iMode == kRenderNormal || ent->curstate.solid != SOLID_NOT;
}

//-----------------------------------------------------------------------------
// Sound
//-----------------------------------------------------------------------------
static const rainsound_t &RainFX_FindSound( void )
{
	static int iSound = -1;
	if ( iSound < 0 )
	{
		char szFile[64];
		int iLength = 0;
		sprintf( szFile, "sound/%s", s_Sounds[0].pszName );
		byte *pFile = gEngfuncs.COM_LoadFile( szFile, 5, &iLength );
		iSound = pFile ? 0 : NUM_SOUNDS - 1;
		if ( pFile )
			gEngfuncs.COM_FreeFile( pFile );
	}
	return s_Sounds[iSound];
}

static void RainFX_SendSound( float flVolume, int iFlags )
{
	cl_entity_t *pPlayer = gEngfuncs.GetLocalPlayer();
	if ( !pPlayer )
		return;

	// Everywhere equally loud. With SOUND_VOLUME the engine changes the running one or starts it.
	const rainsound_t &sound = RainFX_FindSound();
	gEngfuncs.pEventAPI->EV_PlaySound( pPlayer->index, pPlayer->origin, CHAN_STATIC, sound.pszName, flVolume * sound.flVolume, ATTN_NONE, iFlags, PITCH_NORM );
}

static void RainFX_UpdateSound( void )
{
	const float flTime = gEngfuncs.GetClientTime();
	if ( s_flSoundStart < 0.0f || flTime < s_flSoundTime )
	{
		s_flSoundStart = s_flSoundTime = flTime;
		s_flVolume = s_flSentVolume = 0.0f;
	}
	const float dt = min( flTime - s_flSoundTime, MAX_STEP );
	s_flSoundTime = flTime;

	// The engine may have saved the sound together with the game. Stop that one
	// for sure, otherwise there would be two or one that never ends.
	if ( flTime < s_flSoundStart + SOUND_DELAY )
	{
		RainFX_SendSound( 0.0f, SOUND_STOP );
		return;
	}

	const float flStep = SOUND_FADE * dt;
	s_flVolume += max( -flStep, min( s_flWantedVolume - s_flVolume, flStep ) );

	if ( s_flVolume < 0.01f && s_flWantedVolume < 0.01f )
	{
		if ( s_flSentVolume > 0.0f )
			RainFX_SendSound( 0.0f, SOUND_STOP );
		s_flSentVolume = 0.0f;
		return;
	}
	if ( fabsf( s_flVolume - s_flSentVolume ) < 0.02f && flTime < s_flSoundSent + SOUND_REPEAT )
		return;
	RainFX_SendSound( s_flVolume, SOUND_VOLUME );
	s_flSentVolume = s_flVolume;
	s_flSoundSent = flTime;
}

void RainFX_EndFrame( void )
{
	s_iRoofs = 0;
	RainFX_UpdateSound();
	s_flWantedVolume = 0.0f;	// until the next picture with rain
}

//-----------------------------------------------------------------------------
// The grid. Cells are counted along the ground plane z = 0, from there the
// lines lean with the wind.
//-----------------------------------------------------------------------------
static cell_t &RainFX_Cell( int x, int y )
{
	return s_Cells[( y & ( GRID - 1 ) ) * GRID + ( x & ( GRID - 1 ) )];
}

static void RainFX_LoadMap( void )
{
	const char *pszLevel = gEngfuncs.pfnGetLevelName();
	if ( !pszLevel || !pszLevel[0] )
		return;
	s_bNewMap = false;

	int iLength = 0;
	byte *pFile = gEngfuncs.COM_LoadFile( (char *)pszLevel, 5, &iLength );
	s_bMapLoaded = s_Map.Load( pFile, iLength );
	if ( pFile )
		gEngfuncs.COM_FreeFile( pFile );

	if ( !s_bMapLoaded )
		gEngfuncs.Con_Printf( "Weather: cannot read %s, no rain or snow\n", pszLevel );
}

static void RainFX_TraceCell( cell_t &cell, int x, int y )
{
	const skyline_t line = { { ( x + 0.5f ) * CELL, ( y + 0.5f ) * CELL }, { s_Slope[0], s_Slope[1] } };
	skysection_t sections[MAX_SECTIONS];
	cell.x = x;
	cell.y = y;
	cell.iSections = s_Map.FindSections( line, sections, MAX_SECTIONS );
	for ( int i = 0; i < cell.iSections; i++ )
	{
		cell.sections[i].flBottom = sections[i].flBottom;
		cell.sections[i].flTop = sections[i].flTop;
		cell.sections[i].iEnd = sections[i].iEnd;
	}
}

// Several open places above each other: only the one next to the eye has rain
template <class T> static int RainFX_Nearest( const T *pSections, int iCount, float flHeight )
{
	int iBest = -1;
	float flBest = 0.0f;
	for ( int i = 0; i < iCount; i++ )
	{
		const float flGap = max( max( pSections[i].flBottom - flHeight, flHeight - pSections[i].flTop ), 0.0f );
		if ( iBest < 0 || flGap < flBest )
		{
			iBest = i;
			flBest = flGap;
		}
	}
	return iBest;
}

static const float ( *RainFX_RoofAxes( const roof_t &roof, vec3_t axes[3] ) )[3]
{
	if ( !roof.angles[0] && !roof.angles[1] && !roof.angles[2] )
		return NULL;

	vec3_t right;
	AngleVectors( roof.angles, axes[0], right, axes[2] );
	VectorScale( right, -1.0f, axes[1] );
	return (const float ( * )[3])axes;
}

static bool RainFX_HitRoof( const roof_t &roof, const skyline_t &line, skysection_t &hit )
{
	vec3_t axes[3];
	if ( !s_Map.HitModel( roof.iModel, roof.origin, RainFX_RoofAxes( roof, axes ), line, hit ) )
		return false;
	if ( roof.bWater )
	{
		hit.iEnd = SKYEND_WATER;
		hit.normal[0] = hit.normal[1] = 0.0f;
		hit.normal[2] = 1.0f;
	}
	return roof.bSolid || hit.iEnd == SKYEND_WATER;
}

static void RainFX_AddRoof( int iRoof )
{
	const roof_t &roof = s_Roofs[iRoof];
	const skymodel_t &model = s_Map.m_Models[roof.iModel];

	// Box in the world, when turned the one around all directions
	vec3_t mins, maxs;
	float flRadius = 0.0f;
	int i;
	for ( i = 0; i < 3; i++ )
	{
		mins[i] = model.mins[i];
		maxs[i] = model.maxs[i];
		const float r = max( fabsf( mins[i] ), fabsf( maxs[i] ) );
		flRadius += r * r;
	}
	if ( roof.angles[0] || roof.angles[1] || roof.angles[2] )
	{
		flRadius = sqrtf( flRadius );
		for ( i = 0; i < 3; i++ )
		{
			mins[i] = -flRadius;
			maxs[i] = flRadius;
		}
	}
	VectorAdd( mins, roof.origin, mins );
	VectorAdd( maxs, roof.origin, maxs );

	// Lines that may hit it
	int iFirst[2], iLast[2];
	for ( i = 0; i < 2; i++ )
	{
		const float a = s_Slope[i] * mins[2], b = s_Slope[i] * maxs[2];
		iFirst[i] = max( (int)floorf( ( mins[i] - max( a, b ) ) / CELL ), s_iCenter[i] - GRID / 2 );
		iLast[i] = min( (int)floorf( ( maxs[i] - min( a, b ) ) / CELL ), s_iCenter[i] + GRID / 2 - 1 );
	}

	for ( int y = iFirst[1]; y <= iLast[1]; y++ )
	{
		for ( int x = iFirst[0]; x <= iLast[0]; x++ )
		{
			cell_t &cell = RainFX_Cell( x, y );
			if ( cell.open.flBottom >= cell.open.flTop || maxs[2] <= cell.open.flBottom )
				continue;

			const skyline_t line = { { ( x + 0.5f ) * CELL, ( y + 0.5f ) * CELL }, { s_Slope[0], s_Slope[1] } };
			skysection_t hit;
			if ( !RainFX_HitRoof( roof, line, hit ) || hit.flTop <= cell.open.flBottom )
				continue;
			cell.open.flBottom = min( hit.flTop, cell.open.flTop );
			cell.open.iEnd = hit.iEnd;
			cell.iEntity = iRoof;
		}
	}
}

// How much rain is around the ear: 1 in the open, little deep inside a building
static void RainFX_UpdateShare( const float *eye )
{
	float flOpen = 0.0f, flAll = 0.0f;
	for ( int y = s_iCenter[1] - GRID / 2; y < s_iCenter[1] + GRID / 2; y += 4 )
	{
		for ( int x = s_iCenter[0] - GRID / 2; x < s_iCenter[0] + GRID / 2; x += 4 )
		{
			const cell_t &cell = RainFX_Cell( x, y );
			const float dx = ( x - s_iCenter[0] ) * CELL, dy = ( y - s_iCenter[1] ) * CELL;
			const float flSide = dx * dx + dy * dy + SOUND_NEAR * SOUND_NEAR;
			flAll += 1.0f / flSide;
			if ( cell.open.flBottom >= cell.open.flTop )
				continue;
			// Rain on the roof above is further away than rain next to the player
			const float dz = max( max( cell.open.flBottom - eye[2], eye[2] - cell.open.flTop ), 0.0f );
			flOpen += 1.0f / ( flSide + 4.0f * dz * dz );
		}
	}
	s_flShare = flOpen / flAll;
}

static void RainFX_UpdateGrid( const float *eye, const float *slope )
{
	if ( slope[0] != s_Slope[0] || slope[1] != s_Slope[1] )
	{
		s_Slope[0] = slope[0];
		s_Slope[1] = slope[1];
		s_bNewCells = true;
	}

	int iCenter[2], i;
	for ( i = 0; i < 2; i++ )
		iCenter[i] = (int)floorf( ( eye[i] - slope[i] * eye[2] ) / CELL );

	const bool bMoved = s_bNewCells || iCenter[0] != s_iCenter[0] || iCenter[1] != s_iCenter[1];
	const bool bRoofs = s_iRoofs != s_iLastRoofs || memcmp( s_Roofs, s_LastRoofs, s_iRoofs * sizeof( roof_t ) );
	if ( !bMoved && !bRoofs && fabsf( eye[2] - s_flEyeHeight ) < 16.0f )
		return;

	s_iCenter[0] = iCenter[0];
	s_iCenter[1] = iCenter[1];
	s_flEyeHeight = eye[2];
	s_iLastRoofs = s_iRoofs;
	memcpy( s_LastRoofs, s_Roofs, s_iRoofs * sizeof( roof_t ) );

	// Only cells that are new in the grid need a look at the map
	for ( int y = iCenter[1] - GRID / 2; y < iCenter[1] + GRID / 2; y++ )
	{
		for ( int x = iCenter[0] - GRID / 2; x < iCenter[0] + GRID / 2; x++ )
		{
			cell_t &cell = RainFX_Cell( x, y );
			if ( s_bNewCells || cell.x != x || cell.y != y )
				RainFX_TraceCell( cell, x, y );

			const int iNearest = RainFX_Nearest( cell.sections, cell.iSections, eye[2] );
			cell.iEntity = -1;
			if ( iNearest >= 0 )
				cell.open = cell.sections[iNearest];
			else
			{
				cell.open.flBottom = cell.open.flTop = NOWHERE;
				cell.open.iEnd = SKYEND_NOTHING;
			}
		}
	}
	s_bNewCells = false;

	for ( i = 0; i < s_iRoofs; i++ )
		RainFX_AddRoof( i );

	s_iOpenCells = 0;
	for ( i = 0; i < GRID * GRID; i++ )
	{
		s_Texture[i][0] = s_Cells[i].open.flBottom;
		s_Texture[i][1] = s_Cells[i].open.flTop;
		if ( s_Cells[i].open.flBottom < s_Cells[i].open.flTop )
			s_iOpenCells++;
	}
	RainFX_UpdateShare( eye );
	s_bUpload = true;
}

//-----------------------------------------------------------------------------
// Light of the places the rain falls on
//-----------------------------------------------------------------------------
static void RainFX_UpdateLight( float dt )
{
	const int iSamples = s_bLight ? 2 : 64;
	vec3_t vecSum = { 0.0f, 0.0f, 0.0f };
	int iFound = 0;

	for ( int i = 0; i < iSamples; i++ )
	{
		const cell_t &cell = s_Cells[gEngfuncs.pfnRandomLong( 0, GRID * GRID - 1 )];
		if ( cell.open.flBottom >= cell.open.flTop || cell.open.iEnd == SKYEND_NOTHING )
			continue;

		const float z = cell.open.flBottom + 4.0f;
		float flPos[3] = { ( cell.x + 0.5f ) * CELL + s_Slope[0] * z, ( cell.y + 0.5f ) * CELL + s_Slope[1] * z, z };
		float flLight[3] = { 0.0f, 0.0f, 0.0f };
		gEngfuncs.pTriAPI->LightAtPoint( flPos, flLight );
		VectorAdd( vecSum, flLight, vecSum );
		iFound++;
	}

	if ( !iFound )
	{
		if ( !s_bLight )
			vecSum[0] = vecSum[1] = vecSum[2] = 0.5f;
		else
			return;
	}
	else
	{
		VectorScale( vecSum, 1.0f / ( 255.0f * iFound ), vecSum );
	}

	const float flNew = s_bLight ? 1.0f - expf( -dt / LIGHT_TIME ) : 1.0f;
	for ( int c = 0; c < 3; c++ )
		s_vecLight[c] += ( vecSum[c] - s_vecLight[c] ) * flNew;
	s_bLight = iFound > 0;
}

//-----------------------------------------------------------------------------
// Splashes
//-----------------------------------------------------------------------------
static void RainFX_NewSplash( const float *eye, const float *forward, float flTime )
{
	// More of them close to the player
	const float flAngle = gEngfuncs.pfnRandomFloat( 0.0f, TWO_PI );
	const float flDistance = SPLASH_RADIUS * powf( gEngfuncs.pfnRandomFloat( 0.0f, 1.0f ), 0.75f );
	const float dx = cosf( flAngle ) * flDistance, dy = sinf( flAngle ) * flDistance;
	if ( flDistance > 100.0f && dx * forward[0] + dy * forward[1] < 0.0f && fabsf( forward[2] ) < 0.7f )
		return;

	// From the height of the eye, close enough: nobody sees where exactly they are missing
	const skyline_t line = { { eye[0] + dx - s_Slope[0] * eye[2], eye[1] + dy - s_Slope[1] * eye[2] }, { s_Slope[0], s_Slope[1] } };
	const cell_t &cell = RainFX_Cell( (int)floorf( line.pos[0] / CELL ), (int)floorf( line.pos[1] / CELL ) );
	if ( cell.open.flBottom >= cell.open.flTop )
		return;

	// The cell is only a guess, look again at the exact place
	skysection_t sections[MAX_SECTIONS], hit;
	const int iNearest = RainFX_Nearest( sections, s_Map.FindSections( line, sections, MAX_SECTIONS ), eye[2] );
	if ( iNearest < 0 )
		return;
	hit = sections[iNearest];

	skysection_t roof;
	if ( cell.iEntity >= 0 && cell.iEntity < s_iRoofs && RainFX_HitRoof( s_Roofs[cell.iEntity], line, roof ) && roof.flTop > hit.flBottom && roof.flTop < hit.flTop )
		hit = roof;
	if ( hit.iEnd == SKYEND_NOTHING || hit.normal[2] < 0.3f )
		return;

	splash_t &splash = s_Splashes[s_iNextSplash];
	s_iNextSplash = ( s_iNextSplash + 1 ) % MAX_SPLASHES;
	splash.pos[0] = line.pos[0] + s_Slope[0] * hit.flBottom;
	splash.pos[1] = line.pos[1] + s_Slope[1] * hit.flBottom;
	splash.pos[2] = hit.flBottom;
	VectorCopy( hit.normal, splash.normal );
	splash.flBorn = flTime;
	splash.flSeed = gEngfuncs.pfnRandomFloat( 0.0f, 1.0f );
	splash.bRing = hit.iEnd == SKYEND_WATER;
}

static void AddQuad( splashvertex_t *&pOut, const float *pos, const float *x, const float *y, float flBottom, float flAge, float flKind, float flSeed )
{
	static const float corners[6][2] = { { -1, 0 }, { 1, 0 }, { 1, 1 }, { -1, 0 }, { 1, 1 }, { -1, 1 } };
	for ( int i = 0; i < 6; i++, pOut++ )
	{
		const float u = corners[i][0], v = corners[i][1] ? 1.0f : flBottom;
		for ( int c = 0; c < 3; c++ )
			pOut->pos[c] = pos[c] + x[c] * u + y[c] * v;
		pOut->u = u;
		pOut->v = v;
		pOut->flAge = flAge;
		pOut->flKind = flKind;
		pOut->flSeed = flSeed;
	}
}

static int RainFX_BuildSplashes( splashvertex_t *pOut, const float *right, float flTime )
{
	splashvertex_t *pStart = pOut;
	for ( int i = 0; i < MAX_SPLASHES; i++ )
	{
		const splash_t &splash = s_Splashes[i];
		const float flAge = ( flTime - splash.flBorn ) / ( splash.bRing ? RING_TIME : SPLASH_TIME );
		if ( !splash.flBorn || flAge < 0.0f || flAge >= 1.0f )
			continue;

		// Two directions along the ground
		const vec3_t vecAxis( 1.0f, 0.0f, 0.0f );
		vec3_t y = CrossProduct( splash.normal, vecAxis );
		VectorNormalize( y );
		vec3_t x = CrossProduct( y, splash.normal );

		const float flSize = ( splash.bRing ? 9.0f : 2.2f ) * ( 0.7f + 0.6f * splash.flSeed );
		VectorScale( x, flSize, x );
		VectorScale( y, flSize, y );
		vec3_t vecPos;
		VectorMA( splash.pos, splash.bRing ? 0.8f : 0.3f, splash.normal, vecPos );
		AddQuad( pOut, vecPos, x, y, -1.0f, flAge, splash.bRing ? 2.0f : 1.0f, splash.flSeed );

		// Drops flying up, turned towards the player
		if ( !splash.bRing || flAge < 0.25f )
		{
			vec3_t up = { 0.0f, 0.0f, 5.0f + 3.0f * splash.flSeed };
			VectorScale( right, 3.5f, x );
			AddQuad( pOut, splash.pos, x, up, 0.0f, splash.bRing ? flAge * 4.0f : flAge, 0.0f, splash.flSeed );
		}
	}
	return (int)( pOut - pStart );
}

//-----------------------------------------------------------------------------
// OpenGL objects
//-----------------------------------------------------------------------------
static void RainFX_LoadProgram( GLuint &iProgram, const char *pszVertex, const char *pszFragment )
{
	// A file with an error keeps the last working version
	const GLuint iNew = GLCore_LoadProgram( pszVertex, pszFragment );
	if ( !iNew )
		return;

	const GLuint iBlock = glGetUniformBlockIndex( iNew, "ModModelLight" );
	if ( iBlock != GL_INVALID_INDEX )
		glUniformBlockBinding( iNew, iBlock, WORLD_LIGHT_BINDING );
	glDeleteProgram( iProgram );
	iProgram = iNew;
}

static void RainFX_CreateBuffers( void )
{
	// Random points, each one six times for the two triangles of a drop
	static float seeds[MAX_DROPS * DROP_VERTICES][4];
	unsigned int iRandom = 12345;
	for ( int i = 0; i < MAX_DROPS; i++ )
	{
		float seed[4];
		for ( int c = 0; c < 4; c++ )
		{
			iRandom = iRandom * 1664525u + 1013904223u;
			seed[c] = ( iRandom >> 8 ) / 16777216.0f;
		}
		for ( int v = 0; v < DROP_VERTICES; v++ )
			memcpy( seeds[i * DROP_VERTICES + v], seed, sizeof( seed ) );
	}

	glGenVertexArrays( 1, &s_iRainArray );
	glGenBuffers( 1, &s_iRainBuffer );
	glBindVertexArray( s_iRainArray );
	glBindBuffer( GL_ARRAY_BUFFER, s_iRainBuffer );
	glBufferData( GL_ARRAY_BUFFER, sizeof( seeds ), seeds, GL_STATIC_DRAW );
	glEnableVertexAttribArray( 0 );
	glVertexAttribPointer( 0, 4, GL_FLOAT, GL_FALSE, sizeof( seeds[0] ), (void *)0 );

	glGenVertexArrays( 1, &s_iSplashArray );
	glGenBuffers( 1, &s_iSplashBuffer );
	glBindVertexArray( s_iSplashArray );
	glBindBuffer( GL_ARRAY_BUFFER, s_iSplashBuffer );
	glEnableVertexAttribArray( 0 );
	glVertexAttribPointer( 0, 3, GL_FLOAT, GL_FALSE, sizeof( splashvertex_t ), (void *)0 );
	glEnableVertexAttribArray( 1 );
	glVertexAttribPointer( 1, 2, GL_FLOAT, GL_FALSE, sizeof( splashvertex_t ), (void *)offsetof( splashvertex_t, u ) );
	glEnableVertexAttribArray( 2 );
	glVertexAttribPointer( 2, 3, GL_FLOAT, GL_FALSE, sizeof( splashvertex_t ), (void *)offsetof( splashvertex_t, flAge ) );

	glGenTextures( 1, &s_iGridTexture );
	glBindTexture( GL_TEXTURE_2D, s_iGridTexture );
	glTexImage2D( GL_TEXTURE_2D, 0, GL_RG32F, GRID, GRID, 0, GL_RG, GL_FLOAT, NULL );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
	s_bUpload = true;
}

// Inside a CGLStateGuard, unit 0 is active
static bool RainFX_Setup( void )
{
	const bool bNewContext = s_iGeneration != GLCore_Generation();
	if ( bNewContext )
	{
		// Old numbers belong to a dead context, forget them without deleting
		s_iGeneration = GLCore_Generation();
		s_iRainProgram = s_iSplashProgram = 0;
		RainFX_CreateBuffers();
	}
	if ( bNewContext || s_iReload != GLCore_ReloadCount() )
	{
		s_iReload = GLCore_ReloadCount();
		RainFX_LoadProgram( s_iRainProgram, "gl_shaders/vs_rain.vert", "gl_shaders/fs_rain.frag" );
		RainFX_LoadProgram( s_iSplashProgram, "gl_shaders/vs_splash.vert", "gl_shaders/fs_splash.frag" );
	}

	glBindTexture( GL_TEXTURE_2D, s_iGridTexture );
	if ( s_bUpload )
	{
		s_bUpload = false;
		glPushClientAttrib( GL_CLIENT_PIXEL_STORE_BIT );
		glPixelStorei( GL_UNPACK_ROW_LENGTH, 0 );
		glPixelStorei( GL_UNPACK_SKIP_ROWS, 0 );
		glPixelStorei( GL_UNPACK_SKIP_PIXELS, 0 );
		glPixelStorei( GL_UNPACK_ALIGNMENT, 4 );
		glTexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, GRID, GRID, GL_RG, GL_FLOAT, s_Texture );
		glPopClientAttrib();
	}
	return s_iRainProgram && s_iSplashProgram;
}

//-----------------------------------------------------------------------------
// Drawing
//-----------------------------------------------------------------------------
static void RainFX_DrawDrops( const layer_t *pLayers, const float *eye, float flAmount, float flSpeed, float flPixel, double flTime )
{
	const GLuint p = s_iRainProgram;
	glUseProgram( p );
	glBindVertexArray( s_iRainArray );
	glUniform1i( glGetUniformLocation( p, "u_Grid" ), 0 );
	glUniform3fv( glGetUniformLocation( p, "u_Eye" ), 1, eye );
	glUniform3fv( glGetUniformLocation( p, "u_Light" ), 1, s_vecLight );
	glUniform2fv( glGetUniformLocation( p, "u_Slope" ), 1, s_Slope );
	glUniform1f( glGetUniformLocation( p, "u_Pixel" ), flPixel );
	glUniform1i( glGetUniformLocation( p, "u_Fog" ), Fog_Active() );
	glUniform1i( glGetUniformLocation( p, "u_Snow" ), pLayers == s_SnowLayers );
	glUniform1f( glGetUniformLocation( p, "u_Time" ), (float)fmod( flTime, 1000.0 * TWO_PI ) );

	int iFirst = 0;
	for ( int i = 0; i < NUM_LAYERS; i++ )
	{
		const layer_t &layer = pLayers[i];

		// How far the drops have moved in their box, without growing numbers
		float flOffset[SPEEDS][3];
		for ( int s = 0; s < SPEEDS; s++ )
		{
			const double flFallen = -flSpeed * ( 0.85 + 0.1 * s ) * flTime;
			for ( int c = 0; c < 3; c++ )
			{
				const double d = ( flFallen * ( c < 2 ? s_Slope[c] : 1.0f ) - eye[c] ) / layer.size[c];
				flOffset[s][c] = (float)( d - floor( d ) );
			}
		}

		const int iDrops = min( (int)( layer.iDrops * flAmount ), MAX_DROPS - iFirst );
		glUniform3fv( glGetUniformLocation( p, "u_Offset" ), SPEEDS, flOffset[0] );
		glUniform3fv( glGetUniformLocation( p, "u_Box" ), 1, layer.size );
		glUniform3f( glGetUniformLocation( p, "u_Drop" ), layer.flWidth, layer.flLength, layer.flAlpha );
		glDrawArrays( GL_TRIANGLES, iFirst * DROP_VERTICES, iDrops * DROP_VERTICES );
		iFirst += iDrops;
	}
}

static void RainFX_DrawSplashes( const float *right, float flTime )
{
	static splashvertex_t vertices[MAX_SPLASHES * 12];
	const int iCount = RainFX_BuildSplashes( vertices, right, flTime );
	if ( !iCount )
		return;

	const GLuint p = s_iSplashProgram;
	glUseProgram( p );
	glBindVertexArray( s_iSplashArray );
	glBindBuffer( GL_ARRAY_BUFFER, s_iSplashBuffer );
	glBufferData( GL_ARRAY_BUFFER, iCount * sizeof( splashvertex_t ), vertices, GL_STREAM_DRAW );
	glUniform3fv( glGetUniformLocation( p, "u_Light" ), 1, s_vecLight );
	glUniform1i( glGetUniformLocation( p, "u_Fog" ), Fog_Active() );
	glUniform1f( glGetUniformLocation( p, "u_Range" ), SPLASH_RADIUS );
	glDrawArrays( GL_TRIANGLES, 0, iCount );
}

void RainFX_Draw( void )
{
	const weather_t &weather = Weather_Get();
	const bool bSnow = weather.flSnow > 0.0f;
	if ( ( weather.flRain <= 0.0f && !bSnow ) || g_iUser1 >= OBS_MAP_FREE || !GLCore_Ready() || !GLEW_VERSION_3_1 )
		return;

	if ( s_bNewMap )
		RainFX_LoadMap();
	if ( !s_bMapLoaded )
		return;

	// Where the eye is. The axes of the view matrix have the length 1.
	float m[16], p[16], eye[3], right[3], forward[3];
	glGetFloatv( GL_MODELVIEW_MATRIX, m );
	glGetFloatv( GL_PROJECTION_MATRIX, p );
	for ( int i = 0; i < 3; i++ )
	{
		eye[i] = -( m[i * 4] * m[12] + m[i * 4 + 1] * m[13] + m[i * 4 + 2] * m[14] );
		right[i] = m[i * 4];
		forward[i] = -m[i * 4 + 2];
	}

	const float flWind = sqrtf( weather.wind[0] * weather.wind[0] + weather.wind[1] * weather.wind[1] );
	const float flSpeed = bSnow ? max( SNOW_SPEED, flWind / SNOW_MAX_SLOPE ) : RAIN_SPEED;
	const float slope[2] = { -weather.wind[0] / flSpeed, -weather.wind[1] / flSpeed };
	RainFX_UpdateGrid( eye, slope );
	if ( !bSnow )
	{
		s_flWantedVolume = min( 0.4f + 0.6f * weather.flRain, 1.0f ) * powf( s_flShare, 0.75f );
		if ( ScreenFX_InWater() )
			s_flWantedVolume *= 0.3f;
	}

	const float flTime = gEngfuncs.GetClientTime();
	float dt = flTime - s_flLastTime;
	s_flLastTime = flTime;
	if ( dt < 0.0f || dt > MAX_STEP )
	{
		// Loaded or a very long frame
		memset( s_Splashes, 0, sizeof( s_Splashes ) );
		s_flNewSplashes = 0.0f;
		dt = 0.0f;
	}

	// Nothing to see from here, or below the surface of water
	if ( !s_iOpenCells || ScreenFX_InWater() )
		return;

	RainFX_UpdateLight( dt );
	s_flNewSplashes += dt * SPLASH_RATE * weather.flRain;
	for ( ; s_flNewSplashes >= 1.0f; s_flNewSplashes -= 1.0f )
		RainFX_NewSplash( eye, forward, flTime );

	GLint iOldBuffer = 0, viewport[4];
	glGetIntegerv( GL_ARRAY_BUFFER_BINDING, &iOldBuffer );
	glGetIntegerv( GL_VIEWPORT, viewport );
	{
		CGLStateGuard guard;
		glActiveTexture( GL_TEXTURE0 );
		if ( RainFX_Setup() )
		{
			glDisable( GL_ALPHA_TEST );
			glDisable( GL_CULL_FACE );
			glDisable( GL_STENCIL_TEST );
			glEnable( GL_DEPTH_TEST );
			glDepthFunc( GL_LEQUAL );
			glDepthMask( GL_FALSE );
			glEnable( GL_BLEND );
			glBlendEquation( GL_FUNC_ADD );
			glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
			glPolygonMode( GL_FRONT_AND_BACK, GL_FILL );
			glColorMask( GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE );

			RainFX_DrawSplashes( right, flTime );
			RainFX_DrawDrops( bSnow ? s_SnowLayers : s_Layers, eye, bSnow ? weather.flSnow : weather.flRain, flSpeed, 2.0f / ( max( p[5], 0.01f ) * max( viewport[3], 1 ) ), flTime );
		}
	}
	glBindBuffer( GL_ARRAY_BUFFER, iOldBuffer );
}

#endif // _WIN32
