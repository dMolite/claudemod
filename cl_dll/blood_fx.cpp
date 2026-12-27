//=============================================================================
//
// Purpose: Blood spray and hits on armor, see blood_fx.h
//
// The server decides if something bleeds and in which color (UTIL_BloodDrips,
// UTIL_Ricochet in dlls/util.cpp).
//
//=============================================================================
#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "triangleapi.h"
#include "parsemsg.h"
#include "r_efx.h"
#include "Exports.h"
#include "impact_fx.h"
#include "blood_fx.h"

#include "mod_particle.h" // last, removes the min and max macros

#define BLOOD_MAXAMOUNT		2.0f	// limit of mod_blood
#define BLOOD_MAXQUEUE		48		// hits in one frame
#define BLOOD_MAXPARTICLES	110		// in one frame, at full amount
#define BLOOD_NEAR			600.0f	// full amount up to here
#define BLOOD_FAR			3000.0f	// nothing to see behind this
#define BLOOD_MINLIGHT		0.3f
#define BLOOD_SAMEHIT		32.0f	// hits that close in one frame are pellets of one shot
#define BLOOD_SELF			18.0f	// closer to the middle of the player: it is their own blood

#define COLOR_RED			247		// BLOOD_COLOR_RED in dlls/util.h, a color of the game palette
#define COLOR_YELLOW		195		// BLOOD_COLOR_YELLOW

#define FRAMES_SPLASH		4

struct queued_hit_t
{
	Vector	org;
	Vector	dir;		// of the shot, 0 = unknown
	bool	bArmor;
	int		iColor;
	float	flAmount;	// damage, for armor the size of the ricochet
};

static queued_hit_t	s_Queue[BLOOD_MAXQUEUE];
static int		s_iNumQueued = 0;
static int		s_iNumParticles = 0;

static cvar_t	*mod_blood = NULL;
static cvar_t	*violence_hblood = NULL;
static cvar_t	*violence_ablood = NULL;
static model_s	*s_pSplash = NULL;
static model_s	*s_pDrop = NULL;
static model_s	*s_pMist = NULL;
static model_s	*s_pRicochet = NULL;	// of the game

static float Rnd( float flMin, float flMax )
{
	return ModParticle_Random( flMin, flMax );
}

static bool BloodFX_Enabled( void )
{
	return ModParticle_Ready() && s_pSplash && s_pDrop && s_pMist && mod_blood && mod_blood->value > 0.0f;
}

static CModParticle *NewParticle( model_s *pSprite, const Vector &org, const Vector &vel, float flSize, float flEndSize, float flBrightness, float flLife, float flFadeStart )
{
	s_iNumParticles++;
	return ModParticle_New( "blood", pSprite, org, vel, flSize, flEndSize, flBrightness, flLife, flFadeStart );
}

static Vector BloodColor( int iColor, const Vector &light )
{
	Vector color( 40, 38, 36 ); // the censored version of the game has dark blood
	if ( iColor == COLOR_RED )
		color = Vector( 128, 9, 7 );
	else if ( iColor == COLOR_YELLOW )
		color = Vector( 172, 160, 28 );
	return Vector( color.x * light.x, color.y * light.y, color.z * light.z );
}

static bool IsOwnBlood( const Vector &org )
{
	const cl_entity_t *pPlayer = gEngfuncs.GetLocalPlayer();
	if ( !pPlayer || CL_IsThirdPerson() || g_iUser1 )
		return false;

	const float x = org.x - pPlayer->origin[0], y = org.y - pPlayer->origin[1];
	return x * x + y * y < BLOOD_SELF * BLOOD_SELF && fabs( org.z - pPlayer->origin[2] ) < 50.0f;
}

//-----------------------------------------------------------------------------
// A splash where it was hit, a little mist and drops that mostly fly on with the shot
//-----------------------------------------------------------------------------
static void DrawBlood( const queued_hit_t *q, float flThin )
{
	const float flMod = mod_blood->value > BLOOD_MAXAMOUNT ? BLOOD_MAXAMOUNT : mod_blood->value;
	const float flAmount = flMod * flThin;

	// 10 = pistol
	float flSize = sqrtf( q->flAmount / 10.0f );
	flSize = flSize < 0.6f ? 0.6f : ( flSize > 1.9f ? 1.9f : flSize );

	Vector org = q->org;
	const Vector color = BloodColor( q->iColor, ModParticle_Light( org, BLOOD_MINLIGHT ) );
	const bool bDir = q->dir.Length() > 0.5f;
	const Vector vecBack = bDir ? q->dir * -1.0f : Vector( 0, 0, 1 );

	if ( gEngfuncs.PM_PointContents( org, NULL ) == CONTENTS_WATER )
	{
		// A cloud that stays for a moment
		for ( int i = (int)( 2.0f * flAmount + Rnd( 0.0f, 0.99f ) ); i > 0; i-- )
		{
			CModParticle *p = NewParticle( s_pMist, org, ModParticle_Scatter( vecBack, 1.0f ) * Rnd( 5, 20 ), 4.0f * flSize, Rnd( 14, 22 ) * flSize, Rnd( 70, 110 ), Rnd( 0.9f, 1.6f ), 0.1f );
			if ( !p )
				return;
			p->m_vColor = color;
			p->m_flDrag = 2.0f;
			p->m_flPull = 0.3f;
			p->m_iFrame = gEngfuncs.pfnRandomLong( 0, 3 );
			p->m_vAngles.z = Rnd( 0, 360 );
			p->SetRenderFlag( RENDER_FACEPLAYER_ROTATEZ );
		}
		return;
	}

	const bool bOwn = IsOwnBlood( org );
	if ( !bOwn && Rnd( 0.0f, 1.0f ) < flAmount )
	{
		CModParticle *p = NewParticle( s_pSplash, org, vecBack * Rnd( 12, 28 ), 2.5f * flSize, Rnd( 9, 13 ) * flSize, 230, Rnd( 0.16f, 0.26f ), 0.3f );
		if ( !p )
			return;
		p->m_vColor = color;
		p->m_flPull = 0.3f;
		p->m_iFrame = gEngfuncs.pfnRandomLong( 0, FRAMES_SPLASH - 1 );
		p->m_vAngles.z = Rnd( 0, 360 );
		p->SetRenderFlag( RENDER_FACEPLAYER_ROTATEZ );
	}

	for ( int i = bOwn ? 0 : (int)( 1.4f * flAmount + Rnd( 0.0f, 0.99f ) ); i > 0; i-- )
	{
		CModParticle *p = NewParticle( s_pMist, org, ModParticle_Scatter( vecBack, 0.8f ) * Rnd( 15, 45 ), 3.0f * flSize, Rnd( 10, 16 ) * flSize, Rnd( 80, 125 ), Rnd( 0.3f, 0.55f ), 0.05f );
		if ( !p )
			return;
		p->m_vColor = color;
		p->m_flDrag = 4.0f;
		p->m_flGravity = 0.05f;
		p->m_flPull = 0.3f;
		p->m_iFrame = gEngfuncs.pfnRandomLong( 0, 3 );
		p->m_vAngles.z = Rnd( 0, 360 );
		p->SetRenderFlag( RENDER_FACEPLAYER_ROTATEZ );
	}

	for ( int i = (int)( ( 3.0f + 3.0f * flSize ) * flAmount * ( bOwn ? 0.4f : 1.0f ) + Rnd( 0.0f, 0.99f ) ); i > 0; i-- )
	{
		// Two of three go on in the direction of the shot, the others come back
		const bool bThrough = bDir && gEngfuncs.pfnRandomLong( 0, 2 ) > 0;
		Vector vel = bThrough ? ModParticle_Scatter( q->dir, 0.35f ) * Rnd( 90, 260 ) : ModParticle_Scatter( vecBack, bDir ? 0.8f : 1.2f ) * Rnd( 40, 120 );
		vel.z += Rnd( 10, 60 );

		const float flDrop = Rnd( 0.7f, 1.5f );
		CModParticle *p = NewParticle( s_pDrop, org, vel, flDrop, flDrop, 240, Rnd( 0.35f, 0.75f ), 0.6f );
		if ( !p )
			return;
		p->m_vColor = color * Rnd( 0.8f, 1.0f );
		p->m_flGravity = 0.8f;
		p->m_flDrag = 0.8f;
		p->m_flStreak = 0.022f;
		p->SetRenderFlag( RENDER_FACEPLAYER );
	}
}

static void DrawArmor( const queued_hit_t *q, float flThin )
{
	static const byte s_Color[3] = { 255, 200, 115 };

	const float flMod = mod_blood->value > BLOOD_MAXAMOUNT ? BLOOD_MAXAMOUNT : mod_blood->value;
	const Vector vecBack = q->dir.Length() > 0.5f ? q->dir * -1.0f : Vector( 0, 0, 1 );
	const int iSparks = (int)( ( 5.0f + 3.0f * q->flAmount ) * flMod * flThin + Rnd( 0.0f, 0.99f ) );

	ImpactFX_Sparks( q->org + vecBack, vecBack, iSparks, s_Color, 0.8f + 0.2f * q->flAmount );
	s_iNumParticles += iSparks + 1;
}

void BloodFX_DrawQueue( void )
{
	s_iNumParticles = 0;
	const bool bEnabled = BloodFX_Enabled();

	for ( int i = 0; bEnabled && i < s_iNumQueued; i++ )
	{
		const queued_hit_t *q = &s_Queue[i];
		float flThin = ModParticle_ThinByView( q->org, BLOOD_NEAR, BLOOD_FAR );
		if ( flThin <= 0.0f )
			continue;

		// The more pellets hit the same place, the less for each of them
		int iSame = 0;
		for ( int j = 0; j < i; j++ )
		{
			if ( s_Queue[j].bArmor == q->bArmor && ( s_Queue[j].org - q->org ).Length() < BLOOD_SAMEHIT )
				iSame++;
		}
		flThin /= 1.0f + 0.4f * iSame;

		if ( s_iNumParticles >= BLOOD_MAXPARTICLES )
			break;

		if ( q->bArmor )
			DrawArmor( q, flThin );
		else
			DrawBlood( q, flThin );
	}
	s_iNumQueued = 0;
}

static void QueueHit( const Vector &org, const Vector &dir, bool bArmor, int iColor, float flAmount )
{
	if ( s_iNumQueued >= BLOOD_MAXQUEUE )
		return;

	queued_hit_t *q = &s_Queue[s_iNumQueued++];
	q->org = org;
	q->dir = dir;
	q->bArmor = bArmor;
	q->iColor = iColor;
	q->flAmount = flAmount;
}

static Vector ReadCoords( void )
{
	const float x = READ_COORD(), y = READ_COORD(), z = READ_COORD();
	return Vector( x, y, z );
}

static Vector ReadDirection( void )
{
	const int x = READ_CHAR(), y = READ_CHAR(), z = READ_CHAR();
	const Vector dir( x / 127.0f, y / 127.0f, z / 127.0f );
	return dir.Length() > 0.1f ? dir.Normalize() : Vector( 0, 0, 0 );
}

// Sent by UTIL_BloodDrips in dlls/util.cpp instead of TE_BLOODSPRITE
static int MsgFunc_Blood( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	Vector org = ReadCoords();
	const Vector dir = ReadDirection();
	const int iSpray = READ_SHORT();
	const int iDrop = READ_SHORT();
	const int iColor = READ_BYTE();
	const int iScale = READ_BYTE();
	const int iAmount = READ_BYTE();

	if ( !BloodFX_Enabled() )
	{
		gEngfuncs.pEfxAPI->R_BloodSprite( org, iColor, iSpray, iDrop, (float)iScale );
		return 1;
	}

	// The server has checked its own settings, these are the ones of this player
	const cvar_t *pViolence = iColor == COLOR_YELLOW ? violence_ablood : violence_hblood;
	if ( !pViolence || pViolence->value != 0.0f )
		QueueHit( org, dir, false, iColor, (float)iAmount );
	return 1;
}

// Sent by UTIL_Ricochet in dlls/util.cpp instead of TE_ARMOR_RICOCHET
static int MsgFunc_ArmorHit( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	Vector org = ReadCoords();
	const Vector dir = ReadDirection();
	const float flScale = READ_BYTE() * 0.1f;

	if ( BloodFX_Enabled() )
		QueueHit( org, dir, true, 0, flScale );
	else if ( s_pRicochet )
		gEngfuncs.pEfxAPI->R_RicochetSprite( org, s_pRicochet, 0.1f, flScale );

	gEngfuncs.pEfxAPI->R_RicochetSound( org );
	return 1;
}

void BloodFX_Init( void )
{
	mod_blood = CVAR_CREATE( "mod_blood", "1", FCVAR_ARCHIVE );
	violence_hblood = gEngfuncs.pfnGetCvarPointer( "violence_hblood" );
	violence_ablood = gEngfuncs.pfnGetCvarPointer( "violence_ablood" );
	gEngfuncs.pfnHookUserMsg( "Blood", MsgFunc_Blood );
	gEngfuncs.pfnHookUserMsg( "ArmorHit", MsgFunc_ArmorHit );
}

void BloodFX_VidInit( void )
{
	s_iNumQueued = 0;
	s_pSplash = ModParticle_LoadSprite( "sprites/mod_blood.spr" );
	s_pDrop = ModParticle_LoadSprite( "sprites/mod_blooddrop.spr" );
	s_pMist = ModParticle_LoadSprite( "sprites/mod_dust.spr" );
	s_pRicochet = ModParticle_LoadSprite( "sprites/richo1.spr" );
}
