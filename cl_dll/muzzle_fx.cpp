//=============================================================================
//
// Purpose: Muzzle flames, see muzzle_fx.h
//
// Every flash of the game is an event in a model and comes in here. The look
// of a kind of gun is one line in s_Looks.
//
//=============================================================================
#include <string.h>

#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "com_model.h"
#include "studio.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "dlight.h"
#include "triangleapi.h"
#include "r_studioint.h"
#include "pmtrace.h"
#include "ev_hldm.h"
#include "StudioModelRenderer.h"
#include "GameStudioModelRenderer.h"
#include "muzzle_fx.h"

#include "mod_particle.h" // last, removes the min and max macros

#define MUZZLE_MAXAMOUNT	2.0f	// limit of mod_muzzleflash
#define MUZZLE_WORLDSCALE	1.4f	// guns of others are seen from far away
#define MUZZLE_NEAR			900.0f	// sparks and glow up to here
#define MUZZLE_MAXFULL		12		// flashes with everything in one frame, the others only get the flame
#define MUZZLE_REPEAT		0.045f	// some view models have the event twice for one shot
#define MUZZLE_COOL			3.0f	// own shots forgotten per second
#define MUZZLE_MAXHEAT		8.0f	// flame is smallest from here on

#define FRAMES_STAR		0	// flash hider
#define FRAMES_BALL		4	// open barrel
#define FRAMES_KIND		4	// frames for each of them

enum { LOOK_PISTOL = 0, LOOK_SMG, LOOK_MAGNUM, LOOK_SHOTGUN, LOOK_DOUBLE, LOOK_HEAVY };

struct muzzle_look_t
{
	int		iFrame;		// first frame
	float	flSize;		// across, in units
	float	flLength;	// of the jet along the barrel
	float	flWidth;	// of the jet
	float	flGlow;
	float	flLife;
	int		iSparks;	// at most
};

static const muzzle_look_t s_Looks[] =
{
	{ FRAMES_BALL,	9.0f,	10.0f,	5.0f,	20.0f,	0.045f,	1 },	// LOOK_PISTOL
	{ FRAMES_STAR,	13.0f,	14.0f,	6.0f,	24.0f,	0.04f,	1 },	// LOOK_SMG
	{ FRAMES_BALL,	17.0f,	22.0f,	9.0f,	38.0f,	0.06f,	4 },	// LOOK_MAGNUM
	{ FRAMES_BALL,	21.0f,	25.0f,	12.0f,	44.0f,	0.06f,	6 },	// LOOK_SHOTGUN
	{ FRAMES_BALL,	26.0f,	30.0f,	15.0f,	54.0f,	0.07f,	10 },	// LOOK_DOUBLE
	{ FRAMES_STAR,	22.0f,	30.0f,	11.0f,	38.0f,	0.045f,	2 },	// LOOK_HEAVY
};

extern vec3_t v_origin; // last view
extern CGameStudioModelRenderer g_StudioRenderer;

static cvar_t	*mod_muzzleflash = NULL;
static model_s	*s_pFlame = NULL;
static model_s	*s_pJet = NULL;
static model_s	*s_pGlow = NULL;
static model_s	*s_pSpark = NULL;

static float	s_flHeat = 0.0f;		// recent own shots
static float	s_flLastOwn = 0.0f;
static float	s_flFrameTime = 0.0f;
static int		s_iFrameFlashes = 0;

void MuzzleFX_Init( void )
{
	mod_muzzleflash = CVAR_CREATE( "mod_muzzleflash", "1", FCVAR_ARCHIVE );
}

void MuzzleFX_VidInit( void )
{
	s_pFlame = ModParticle_LoadSprite( "sprites/mod_muzzle.spr" );
	s_pJet = ModParticle_LoadSprite( "sprites/mod_muzzlejet.spr" );
	s_pGlow = ModParticle_LoadSprite( "sprites/mod_glow.spr" );
	s_pSpark = ModParticle_LoadSprite( "sprites/mod_spark.spr" );
	s_flHeat = 0.0f;
	s_flLastOwn = 0.0f;
	s_flFrameTime = 0.0f;
	s_iFrameFlashes = 0;
}

static int LookFor( const cl_entity_t *entity, int iType )
{
	const char *pszModel = entity->model->name;

	if ( strstr( pszModel, "v_shotgun" ) )
		return entity->curstate.sequence == SHOTGUN_FIRE2 ? LOOK_DOUBLE : LOOK_SHOTGUN;
	if ( strstr( pszModel, "miniturret" ) || strstr( pszModel, "sentry" ) )
		return LOOK_SMG;
	if ( strstr( pszModel, "turret" ) )
		return LOOK_HEAVY;
	if ( strstr( pszModel, "hassassin" ) )
		return LOOK_PISTOL;

	// The models of the game use the first sprite for submachine guns
	const int iSize = iType / 10;
	if ( iType % 10 == 0 )
		return LOOK_SMG;
	return iSize <= 2 ? LOOK_PISTOL : ( iSize == 3 ? LOOK_MAGNUM : LOOK_SHOTGUN );
}

//-----------------------------------------------------------------------------
// Where the gun points. The muzzle lies in front of the hand or the barrel bone,
// and the bones of the model are still set up while its events run.
//-----------------------------------------------------------------------------
static Vector BarrelDirection( const cl_entity_t *entity, int iAttachment )
{
	const studiohdr_t *pHeader = g_StudioRenderer.m_pStudioHeader;
	if ( pHeader && iAttachment < pHeader->numattachments )
	{
		const mstudioattachment_t *pAttachment = (const mstudioattachment_t *)( (const byte *)pHeader + pHeader->attachmentindex ) + iAttachment;
		const Vector vecOrg( pAttachment->org[0], pAttachment->org[1], pAttachment->org[2] );
		if ( vecOrg.Length() > 1.0f && pAttachment->bone >= 0 && pAttachment->bone < pHeader->numbones )
		{
			const float ( *m )[4] = ( *g_StudioRenderer.m_plighttransform )[pAttachment->bone];
			Vector vecDir;
			for ( int i = 0; i < 3; i++ )
				vecDir[i] = vecOrg.x * m[i][0] + vecOrg.y * m[i][1] + vecOrg.z * m[i][2];
			return vecDir.Normalize();
		}
	}

	vec3_t angles, forward, right, up;
	VectorCopy( entity->angles, angles );
	AngleVectors( angles, forward, right, up );
	return Vector( forward[0], forward[1], forward[2] );
}

bool MuzzleFX_Flash( const struct cl_entity_s *entity, int iAttachment, int iType )
{
	if ( !ModParticle_Ready() || !mod_muzzleflash || mod_muzzleflash->value <= 0.0f )
		return false;
	if ( !s_pFlame || !s_pJet || !s_pGlow || !s_pSpark || !entity || !entity->model )
		return false;

	const bool bOwn = entity == gEngfuncs.GetViewModel();
	const float flNow = gEngfuncs.GetClientTime();
	const muzzle_look_t *pLook = &s_Looks[LookFor( entity, iType )];

	const float flAmount = mod_muzzleflash->value > MUZZLE_MAXAMOUNT ? MUZZLE_MAXAMOUNT : mod_muzzleflash->value;
	float flScale = ( 0.5f + 0.5f * flAmount ) * ModParticle_Random( 0.75f, 1.1f );

	Vector vecDir;
	if ( bOwn )
	{
		// The time jumps back after loading
		const float dt = flNow - s_flLastOwn;
		if ( dt >= 0.0f && dt < MUZZLE_REPEAT )
			return true;
		s_flLastOwn = flNow;

		// Smaller in long bursts, the target must stay visible
		s_flHeat = dt < 0.0f ? 0.0f : s_flHeat - dt * MUZZLE_COOL;
		if ( s_flHeat < 0.0f )
			s_flHeat = 0.0f;
		flScale *= 1.0f - 0.3f * s_flHeat / MUZZLE_MAXHEAT;
		s_flHeat = s_flHeat + 1.0f > MUZZLE_MAXHEAT ? MUZZLE_MAXHEAT : s_flHeat + 1.0f;

		vecDir = ModParticle_ViewModelForward();
	}
	else
	{
		flScale *= MUZZLE_WORLDSCALE;
		vecDir = BarrelDirection( entity, iAttachment );
	}

	if ( flNow != s_flFrameTime )
	{
		s_flFrameTime = flNow;
		s_iFrameFlashes = 0;
	}

	Vector org( entity->attachment[iAttachment][0], entity->attachment[iAttachment][1], entity->attachment[iAttachment][2] );
	const bool bFull = ( org - v_origin ).Length() < MUZZLE_NEAR && s_iFrameFlashes++ < MUZZLE_MAXFULL;
	const float flLife = pLook->flLife * ModParticle_Random( 0.85f, 1.2f );

	// Flame around the muzzle, as seen from the front or from behind
	const float flSize = pLook->flSize * flScale;
	CModParticle *p = ModParticle_New( "muzzle", s_pFlame, org, Vector( 0, 0, 0 ), flSize * 0.7f, flSize, 235, flLife, 0.25f );
	if ( !p )
		return false;
	p->m_vColor = Vector( 255, 255, 255 );
	p->m_iRendermode = kRenderTransAdd;
	p->m_iFrame = pLook->iFrame + gEngfuncs.pfnRandomLong( 0, FRAMES_KIND - 1 );
	p->m_vAngles.z = ModParticle_Random( 0, 360 );
	p->m_flPull = 0.2f;
	p->Follow( entity, iAttachment, vecDir, flSize * 0.15f );
	p->SetRenderFlag( RENDER_FACEPLAYER_ROTATEZ );

	// Along the barrel, as seen from the side
	const float flLength = pLook->flLength * flScale * ModParticle_Random( 0.8f, 1.2f );
	const float flWidth = pLook->flWidth * flScale;
	p = ModParticle_New( "muzzle", s_pJet, org, Vector( 0, 0, 0 ), flWidth * 0.8f, flWidth, 215, flLife, 0.25f );
	if ( !p )
		return true;
	p->m_vColor = Vector( 255, 255, 255 );
	p->m_iRendermode = kRenderTransAdd;
	p->m_iFrame = gEngfuncs.pfnRandomLong( 0, 3 );
	p->m_flLength = flLength;
	p->Follow( entity, iAttachment, vecDir, 0.0f );
	p->SetRenderFlag( RENDER_FACEPLAYER );

	if ( !bFull )
		return true;

	const float flGlow = pLook->flGlow * flScale;
	p = ModParticle_New( "muzzle", s_pGlow, org, Vector( 0, 0, 0 ), flGlow, flGlow * 0.8f, 70, flLife * 1.5f, 0.0f );
	if ( !p )
		return true;
	p->m_vColor = Vector( 255, 165, 80 );
	p->m_iRendermode = kRenderTransAdd;
	p->m_flPull = 0.2f;
	p->Follow( entity, iAttachment, vecDir, 0.0f );
	p->SetRenderFlag( RENDER_FACEPLAYER );

	if ( gEngfuncs.PM_PointContents( org, NULL ) == CONTENTS_WATER )
		return true;

	for ( int i = gEngfuncs.pfnRandomLong( pLook->iSparks / 3, pLook->iSparks ); i > 0; i-- )
	{
		p = ModParticle_New( "muzzle", s_pSpark, org, ModParticle_Scatter( vecDir, 0.35f ) * ModParticle_Random( 180, 480 ), ModParticle_Random( 0.35f, 0.6f ), 0.2f, 230, ModParticle_Random( 0.06f, 0.18f ), 0.3f );
		if ( !p )
			return true;
		p->m_vColor = Vector( 255, 190, 95 );
		p->m_iRendermode = kRenderTransAdd;
		p->m_flGravity = 0.4f;
		p->m_flDrag = 4.0f;
		p->m_flStreak = 0.015f;
		p->SetRenderFlag( RENDER_FACEPLAYER );
	}
	return true;
}
