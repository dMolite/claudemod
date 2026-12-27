//=============================================================================
//
// Purpose: Bullet impacts by material, see impact_fx.h
//
// Every material is one line in s_Impacts. Sprites are made by
// cl_dll/sprites/make_sprites.py.
//
//=============================================================================
#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "triangleapi.h"
#include "pm_materials.h"
#include "r_efx.h"
#include "impact_fx.h"

#include "mod_particle.h" // last, removes the min and max macros

#define IMPACT_MAXAMOUNT	3.0f	// limit of mod_impacts
#define IMPACT_OFFSET		1.0f	// start in front of the wall
#define IMPACT_MAXQUEUE		64		// impacts from the server in one frame
#define IMPACT_BUDGET		15.0f	// pistol impacts from the server per second at full amount
#define IMPACT_BURST		10.0f	// that many may come at once
#define IMPACT_MINTHIN		0.25f
#define IMPACT_NEAR			700.0f	// full amount up to here
#define IMPACT_FAR			3500.0f	// nothing to see behind this
#define IMPACT_BEHIND		300.0f	// not drawn behind the player from here on
#define IMPACT_MINLIGHT		0.25f	// dust and chips never get darker than this

// The first line is used for everything not listed
static const impact_t s_Impacts[] =
{
	//                    dust                               chips                                sparks
	{ CHAR_TEX_CONCRETE,  4, 16, 235, { 165, 160, 150 },     5, 0, 1.3f, { 150, 146, 138 },       0, { 0, 0, 0 } },
	{ CHAR_TEX_TILE,      3, 13, 210, { 205, 205, 200 },     6, 0, 1.3f, { 215, 215, 210 },       0, { 0, 0, 0 } },
	{ CHAR_TEX_DIRT,      4, 18, 235, { 110, 85, 58 },       5, 0, 1.4f, { 82, 62, 42 },          0, { 0, 0, 0 } },
	{ CHAR_TEX_SNOW,      4, 17, 235, { 235, 240, 245 },     3, 0, 1.0f, { 240, 244, 250 },       0, { 0, 0, 0 } },
	{ CHAR_TEX_WOOD,      3, 12, 215, { 150, 118, 80 },      8, 2, 2.8f, { 165, 122, 74 },        0, { 0, 0, 0 } },
	{ CHAR_TEX_GLASS,     1, 9,  110, { 210, 225, 230 },     9, 0, 1.1f, { 205, 230, 238 },       0, { 0, 0, 0 } },
	{ CHAR_TEX_SLOSH,     2, 12, 160, { 175, 195, 205 },     6, 0, 0.6f, { 185, 210, 225 },       0, { 0, 0, 0 } },
	{ CHAR_TEX_METAL,     1, 9,  120, { 120, 120, 120 },     0, 0, 0.0f, { 0, 0, 0 },             9, { 255, 190, 95 } },
	{ CHAR_TEX_GRATE,     1, 8,  100, { 120, 120, 120 },     0, 0, 0.0f, { 0, 0, 0 },             9, { 255, 190, 95 } },
	{ CHAR_TEX_VENT,      1, 10, 130, { 140, 140, 140 },     0, 0, 0.0f, { 0, 0, 0 },             6, { 255, 205, 130 } },
	{ CHAR_TEX_COMPUTER,  2, 12, 200, { 80, 80, 85 },        3, 0, 0.9f, { 60, 62, 66 },          8, { 150, 200, 255 } },
};

extern vec3_t v_origin, v_angles; // last view

struct queued_impact_t
{
	Vector	org;
	Vector	normal;
	char	chTexture;
	float	flScale;
	bool	bEngineEffect;
};

static queued_impact_t	s_Queue[IMPACT_MAXQUEUE];
static int		s_iNumQueued = 0;
static float	s_flBudget = IMPACT_BURST;
static float	s_flBudgetTime = 0.0f;

static cvar_t	*mod_impacts = NULL;
static model_s	*s_pDust = NULL;
static model_s	*s_pChip = NULL;
static model_s	*s_pSpark = NULL;
static model_s	*s_pGlow = NULL;

static float Rnd( float flMin, float flMax )
{
	return ModParticle_Random( flMin, flMax );
}

static CModParticle *NewParticle( model_s *pSprite, const Vector &org, const Vector &vel, float flSize, float flEndSize, float flBrightness, float flLife, float flFadeStart )
{
	return ModParticle_New( "impact", pSprite, org, vel, flSize, flEndSize, flBrightness, flLife, flFadeStart );
}

void ImpactFX_Init( void )
{
	mod_impacts = CVAR_CREATE( "mod_impacts", "1", FCVAR_ARCHIVE );
}

void ImpactFX_VidInit( void )
{
	s_iNumQueued = 0;
	s_flBudget = IMPACT_BURST;
	s_flBudgetTime = 0.0f;

	s_pDust = ModParticle_LoadSprite( "sprites/mod_dust.spr" );
	s_pChip = ModParticle_LoadSprite( "sprites/mod_chip.spr" );
	s_pSpark = ModParticle_LoadSprite( "sprites/mod_spark.spr" );
	s_pGlow = ModParticle_LoadSprite( "sprites/mod_glow.spr" );
}

const impact_t *ImpactFX_Material( char chTexture )
{
	for ( int i = 0; i < (int)( sizeof( s_Impacts ) / sizeof( s_Impacts[0] ) ); i++ )
	{
		if ( s_Impacts[i].chTexture == chTexture )
			return &s_Impacts[i];
	}
	return &s_Impacts[0];
}

bool ImpactFX_Bullet( const float *pos, const float *normal, char chTexture, float flScale, float flThin )
{
	if ( !ModParticle_Ready() || !mod_impacts || mod_impacts->value <= 0.0f )
		return false;
	if ( !s_pDust || !s_pChip || !s_pSpark || !s_pGlow )
		return false;

	if ( chTexture == CHAR_TEX_FLESH )
		return false;

	const Vector n( normal[0], normal[1], normal[2] );
	if ( n.Length() < 0.5f )
		return false;

	Vector org( pos[0] + n.x * IMPACT_OFFSET, pos[1] + n.y * IMPACT_OFFSET, pos[2] + n.z * IMPACT_OFFSET );
	if ( gEngfuncs.PM_PointContents( org, NULL ) <= CONTENTS_WATER )
		return false;

	const impact_t *pImpact = ImpactFX_Material( chTexture );

	const float flAmount = ( mod_impacts->value > IMPACT_MAXAMOUNT ? IMPACT_MAXAMOUNT : mod_impacts->value ) * flScale * flThin;
	const float flSize = sqrtf( flScale );

	// Dust and chips are lit once by the place they start at
	const Vector vecLight = ModParticle_Light( org, IMPACT_MINLIGHT );

	// Rounds by chance, so small amounts still show something now and then
	const int iDust = (int)( pImpact->iDust * flAmount + Rnd( 0.0f, 0.99f ) );
	const int iChips = (int)( pImpact->iChips * flAmount + Rnd( 0.0f, 0.99f ) );
	const int iSparks = (int)( pImpact->iSparks * flAmount + Rnd( 0.0f, 0.99f ) );

	for ( int i = 0; i < iDust; i++ )
	{
		// The first puff shoots out of the hole, the others stay at the wall
		const Vector vel = ModParticle_Scatter( n, i == 0 ? 0.2f : 0.9f ) * ( i == 0 ? Rnd( 70, 110 ) : Rnd( 25, 60 ) ) * flSize;
		const float flEnd = pImpact->flDustSize * flSize * Rnd( 0.8f, 1.2f );
		CModParticle *p = NewParticle( s_pDust, org, vel, flEnd * 0.2f, flEnd, pImpact->flDustAlpha * Rnd( 0.7f, 1.0f ), Rnd( 0.6f, 1.1f ), 0.05f );
		if ( !p )
			return true;

		p->m_vColor = Vector( pImpact->DustColor[0] * vecLight.x, pImpact->DustColor[1] * vecLight.y, pImpact->DustColor[2] * vecLight.z );
		p->m_iFrame = gEngfuncs.pfnRandomLong( 0, 3 );
		p->m_flDrag = 6.0f;
		p->m_flGravity = 0.015f;
		p->m_vAngles.z = Rnd( 0, 360 );
		p->SetRenderFlag( RENDER_FACEPLAYER_ROTATEZ );
	}

	for ( int i = 0; i < iChips; i++ )
	{
		const float flChip = pImpact->flChipSize * Rnd( 0.6f, 1.4f );
		CModParticle *p = NewParticle( s_pChip, org, ModParticle_Scatter( n, 0.8f ) * Rnd( 60, 170 ), flChip, flChip, 255, Rnd( 0.6f, 1.2f ), 0.7f );
		if ( !p )
			return true;

		const float flShade = Rnd( 0.75f, 1.1f );
		for ( int c = 0; c < 3; c++ )
		{
			const float flColor = pImpact->ChipColor[c] * vecLight[c] * flShade;
			p->m_vColor[c] = flColor > 255.0f ? 255.0f : flColor;
		}
		p->m_iFrame = pImpact->iChipFrame + gEngfuncs.pfnRandomLong( 0, 1 );
		p->m_flGravity = 0.7f;
		p->m_flBounceFactor = 0.35f;
		p->m_vAngles.z = Rnd( 0, 360 );
		p->m_vAVelocity.z = Rnd( -600, 600 );
		p->SetRenderFlag( RENDER_FACEPLAYER_ROTATEZ );
		p->SetCollisionFlags( TRI_COLLIDEWORLD );
	}

	for ( int i = 0; i < iSparks; i++ )
	{
		CModParticle *p = NewParticle( s_pSpark, org, ModParticle_Scatter( n, 1.0f ) * Rnd( 90, 330 ), Rnd( 0.7f, 1.2f ), 0.4f, 255, Rnd( 0.15f, 0.5f ), 0.4f );
		if ( !p )
			return true;

		p->m_vColor = Vector( pImpact->SparkColor[0], pImpact->SparkColor[1], pImpact->SparkColor[2] );
		p->m_iRendermode = kRenderTransAdd;
		p->m_flGravity = 0.6f;
		p->m_flDrag = 1.5f;
		p->m_flStreak = 0.03f;
		p->SetRenderFlag( RENDER_FACEPLAYER );
	}

	if ( iSparks > 0 )
	{
		CModParticle *p = NewParticle( s_pGlow, org, Vector( 0, 0, 0 ), 9.0f * flSize, 5.0f * flSize, 200, 0.08f, 0.0f );
		if ( p )
		{
			p->m_vColor = Vector( pImpact->SparkColor[0], pImpact->SparkColor[1], pImpact->SparkColor[2] );
			p->m_iRendermode = kRenderTransAdd;
			p->SetRenderFlag( RENDER_FACEPLAYER );
		}
	}

	return true;
}

void ImpactFX_Queue( const float *pos, const float *normal, char chTexture, float flScale, bool bEngineEffect )
{
	if ( s_iNumQueued >= IMPACT_MAXQUEUE )
		return;

	queued_impact_t *q = &s_Queue[s_iNumQueued++];
	q->org = Vector( pos[0], pos[1], pos[2] );
	q->normal = Vector( normal[0], normal[1], normal[2] );
	q->chTexture = chTexture;
	q->flScale = flScale;
	q->bEngineEffect = bEngineEffect;
}

//-----------------------------------------------------------------------------
// Part of the particles for a place, 0 = can't be seen anyway
//-----------------------------------------------------------------------------
static float ThinByView( const Vector &org, const Vector &forward )
{
	const Vector vecTo = org - v_origin;
	const float flDist = vecTo.Length();
	if ( flDist > IMPACT_BEHIND && DotProduct( vecTo, forward ) < 0.0f )
		return 0.0f;

	// Zoom brings things closer
	const float flSeen = gHUD.m_iFOV > 0 ? flDist * gHUD.m_iFOV / 90.0f : flDist;
	if ( flSeen > IMPACT_FAR )
		return 0.0f;
	return flSeen > IMPACT_NEAR ? IMPACT_NEAR / flSeen : 1.0f;
}

void ImpactFX_DrawQueue( void )
{
	if ( !s_iNumQueued )
		return;

	// Refill the budget, the time jumps back after loading
	const float flNow = gEngfuncs.GetClientTime();
	const float dt = flNow - s_flBudgetTime;
	s_flBudgetTime = flNow;
	s_flBudget += dt < 0.0f ? IMPACT_BURST : dt * IMPACT_BUDGET;
	if ( s_flBudget > IMPACT_BURST )
		s_flBudget = IMPACT_BURST;

	Vector forward, right, up;
	gEngfuncs.pfnAngleVectors( v_angles, forward, right, up );

	const bool bEnabled = mod_impacts && mod_impacts->value > 0.0f;

	for ( int i = 0; i < s_iNumQueued; i++ )
	{
		queued_impact_t *q = &s_Queue[i];
		if ( bEnabled )
		{
			float flThin = ThinByView( q->org, forward );
			if ( flThin <= 0.0f )
				continue;

			// The emptier the budget, the fewer particles
			flThin *= s_flBudget / IMPACT_BURST;
			if ( flThin < IMPACT_MINTHIN )
				flThin = IMPACT_MINTHIN;

			if ( ImpactFX_Bullet( q->org, q->normal, q->chTexture, q->flScale, flThin ) )
			{
				s_flBudget -= q->flScale * flThin;
				if ( s_flBudget < 0.0f )
					s_flBudget = 0.0f;
				continue;
			}
		}

		if ( q->bEngineEffect )
			gEngfuncs.pEfxAPI->R_BulletImpactParticles( q->org );
	}
	s_iNumQueued = 0;
}
