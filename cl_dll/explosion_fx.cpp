//=============================================================================
//
// Purpose: Explosions and smoke, see explosion_fx.h
//
//=============================================================================
#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "triangleapi.h"
#include "parsemsg.h"
#include "pm_defs.h"
#include "pm_materials.h"
#include "r_efx.h"
#include "dlight.h"
#include "impact_fx.h"
#include "explosion_fx.h"

#include "mod_particle.h" // last, removes the min and max macros

#define EXPLOSION_MAXAMOUNT	2.0f	// limit of mod_explosions
#define EXPLOSION_MAXQUEUE	32		// messages in one frame
#define EXPLOSION_MAXLOADS	64		// effects remembered for the count of particles
#define EXPLOSION_MAXTRAILS	96		// trail puffs in one frame
#define EXPLOSION_MAXLOAD	1200	// particles alive, Particleman has room for about 1900
#define EXPLOSION_MINDETAIL	0.25f
#define EXPLOSION_NEAR		900.0f	// full amount up to here
#define EXPLOSION_MINLIGHT	0.3f	// smoke and dust never get darker than this

#define ROCKET_MAX			16		// smoke trails of rockets
#define ROCKET_SPACING		14.0f	// units between two puffs
#define ROCKET_WAIT			0.5f	// seconds until a rocket that is not sent any more is forgotten

#define EXPLFLAG_WATER		0x80	// same in dlls/weapons.cpp

extern vec3_t v_origin; // last view

struct queued_explosion_t
{
	bool	bSmoke;		// only smoke, else an explosion
	Vector	org;
	Vector	normal;		// of the wall or floor next to it, 0 = in the air
	float	flDist;		// to that wall
	char	chTexture;
	float	flScale;	// of the sprite, 3 = hand grenade
	int		iFlags;
};

struct load_t
{
	int		iCount;
	float	flEnd;
};

static queued_explosion_t	s_Queue[EXPLOSION_MAXQUEUE];
static int		s_iNumQueued = 0;

static struct { Vector org; float flSize; } s_Trails[EXPLOSION_MAXTRAILS];
static int		s_iNumTrails = 0;

struct rocket_t
{
	int		iEntity;	// 0 = free
	int		iModel;
	float	flLastSeen;
	bool	bMoving;	// vecLast is valid
	Vector	vecLast;	// place of the last puff
};

static rocket_t	s_Rockets[ROCKET_MAX];

static load_t	s_Loads[EXPLOSION_MAXLOADS];
static int		s_iNextLoad = 0;
static int		s_iMade = 0;		// particles of the current effect

static cvar_t	*mod_explosions = NULL;
static model_s	*s_pFire = NULL;
static model_s	*s_pSmoke = NULL;
static model_s	*s_pDust = NULL;
static model_s	*s_pChip = NULL;
static model_s	*s_pSpark = NULL;
static model_s	*s_pGlow = NULL;
static model_s	*s_pBubble = NULL;

static float Rnd( float flMin, float flMax )
{
	return ModParticle_Random( flMin, flMax );
}

static bool ExplosionFX_Enabled( void )
{
	return ModParticle_Ready() && mod_explosions && mod_explosions->value > 0.0f &&
		s_pFire && s_pSmoke && s_pDust && s_pChip && s_pSpark && s_pGlow && s_pBubble;
}

static float Amount( void )
{
	return mod_explosions->value > EXPLOSION_MAXAMOUNT ? EXPLOSION_MAXAMOUNT : mod_explosions->value;
}

// Rounds by chance
static int Count( float flCount )
{
	return (int)( flCount + Rnd( 0.0f, 0.99f ) );
}

static CModParticle *NewParticle( model_s *pSprite, const Vector &org, const Vector &vel, float flSize, float flEndSize, float flBrightness, float flLife, float flFadeStart )
{
	CModParticle *p = ModParticle_New( "explosion", pSprite, org, vel, flSize, flEndSize, flBrightness, flLife, flFadeStart );
	if ( p )
		s_iMade++;
	return p;
}

// Soft cloud for smoke, dust and fire. Has a random angle but does not spin, that looked odd
static CModParticle *NewPuff( model_s *pSprite, const Vector &org, const Vector &vel, float flDrag, float flSize, float flEndSize, float flBrightness, float flLife, float flFadeStart )
{
	CModParticle *p = NewParticle( pSprite, org, vel, flSize, flEndSize, flBrightness, flLife, flFadeStart );
	if ( !p )
		return NULL;

	p->m_flDrag = flDrag;
	p->m_flPull = 0.45f;
	p->m_iFrame = gEngfuncs.pfnRandomLong( 0, 3 );
	p->m_vAngles.z = Rnd( 0, 360 );
	p->SetRenderFlag( RENDER_FACEPLAYER_ROTATEZ );
	return p;
}

static CModParticle *NewGlow( const Vector &org, float flSize, float flEndSize, float flBrightness, float flLife, const Vector &color )
{
	CModParticle *p = NewParticle( s_pGlow, org, Vector( 0, 0, 0 ), flSize, flEndSize, flBrightness, flLife, 0.0f );
	if ( !p )
		return NULL;

	p->m_flPull = 0.3f;
	p->m_iRendermode = kRenderTransAdd;
	p->m_vColor = color;
	p->SetRenderFlag( RENDER_FACEPLAYER );
	return p;
}

static Vector RandomDirection( void )
{
	Vector dir;
	float flLength;
	do
	{
		dir = Vector( Rnd( -1, 1 ), Rnd( -1, 1 ), Rnd( -1, 1 ) );
		flLength = dir.Length();
	} while ( flLength > 1.0f || flLength < 0.05f );
	return dir * ( 1.0f / flLength );
}

//-----------------------------------------------------------------------------
// How far a cloud can go before it would be inside a wall
//-----------------------------------------------------------------------------
static float FreeWay( const Vector &org, const Vector &dir, float flWay, float flKeepAway )
{
	Vector vecStart = org;
	Vector vecEnd = org + dir * ( flWay + flKeepAway );
	pmtrace_t *tr = gEngfuncs.PM_TraceLine( vecStart, vecEnd, PM_TRACELINE_PHYSENTSONLY, 2, -1 );
	if ( !tr || tr->fraction >= 1.0f )
		return flWay;

	const float flFree = ( flWay + flKeepAway ) * tr->fraction - flKeepAway;
	return flFree > 0.0f ? flFree : 0.0f;
}

static Vector Lit( const byte *color, const Vector &vecLight, float flShade )
{
	Vector vecColor;
	for ( int i = 0; i < 3; i++ )
	{
		const float c = color[i] * vecLight[i] * flShade;
		vecColor[i] = c > 255.0f ? 255.0f : c;
	}
	return vecColor;
}

static void AddLight( const Vector &org, float flRadius, float flTime, int r, int g, int b )
{
	dlight_t *dl = gEngfuncs.pEfxAPI->CL_AllocDlight( 0 );
	if ( !dl )
		return;

	dl->origin[0] = org.x;
	dl->origin[1] = org.y;
	dl->origin[2] = org.z;
	dl->radius = flRadius;
	dl->decay = flRadius / flTime;
	dl->die = gEngfuncs.GetClientTime() + flTime;
	dl->color.r = (byte)r;
	dl->color.g = (byte)g;
	dl->color.b = (byte)b;
}

//-----------------------------------------------------------------------------
// Part of the particles for a place: fewer in the distance and when there are
// many already
//-----------------------------------------------------------------------------
static float Detail( const Vector &org, float flRadius )
{
	const float flNow = gEngfuncs.GetClientTime();
	int iLoad = 0;
	for ( int i = 0; i < EXPLOSION_MAXLOADS; i++ )
	{
		// The time jumps back after loading
		if ( s_Loads[i].flEnd > flNow && s_Loads[i].flEnd < flNow + 10.0f )
			iLoad += s_Loads[i].iCount;
	}
	if ( iLoad >= EXPLOSION_MAXLOAD )
		return 0.0f;

	float flDetail = 1.0f - (float)iLoad / EXPLOSION_MAXLOAD;

	// Zoom brings things closer, big ones are seen from farther away
	float flDist = ( org - v_origin ).Length() * 90.0f / flRadius;
	if ( gHUD.m_iFOV > 0 )
		flDist *= gHUD.m_iFOV / 90.0f;
	if ( flDist > EXPLOSION_NEAR )
		flDetail *= EXPLOSION_NEAR / flDist;

	return flDetail < EXPLOSION_MINDETAIL ? EXPLOSION_MINDETAIL : flDetail;
}

static void AddLoad( int iCount, float flTime )
{
	s_Loads[s_iNextLoad].iCount = iCount;
	s_Loads[s_iNextLoad].flEnd = gEngfuncs.GetClientTime() + flTime;
	s_iNextLoad = ( s_iNextLoad + 1 ) % EXPLOSION_MAXLOADS;
}

static bool InPVS( const Vector &org, float flRadius )
{
	Vector mins = org - Vector( flRadius, flRadius, flRadius );
	Vector maxs = org + Vector( flRadius, flRadius, flRadius );
	return gEngfuncs.pTriAPI->BoxInPVS( mins, maxs ) != 0;
}

//-----------------------------------------------------------------------------
// Under water: a flash, foam and bubbles instead of fire
//-----------------------------------------------------------------------------
static void DrawWaterExplosion( const queued_explosion_t *q, float flRadius, float flDetail )
{
	const Vector vecLight = ModParticle_Light( q->org, EXPLOSION_MINLIGHT );

	NewGlow( q->org, flRadius * 3.0f, flRadius * 1.5f, 170, 0.2f, Vector( 170, 215, 255 ) );

	static const byte Foam[3] = { 190, 215, 225 };
	for ( int i = Count( 10 * flDetail ); i > 0; i-- )
	{
		const Vector dir = RandomDirection();
		const float flSize = flRadius * Rnd( 0.9f, 1.4f );
		const float flWay = FreeWay( q->org, dir, flRadius * Rnd( 0.2f, 0.9f ), flSize * 0.3f );
		CModParticle *p = NewPuff( s_pDust, q->org, dir * ( flWay * 5.0f ), 5.0f, flSize * 0.3f, flSize, Rnd( 70, 120 ), Rnd( 0.6f, 1.1f ), 0.1f );
		if ( !p )
			return;
		p->m_vColor = Lit( Foam, vecLight, Rnd( 0.8f, 1.0f ) );
		p->m_flRise = 40.0f;
	}

	for ( int i = Count( 60 * flDetail ); i > 0; i-- )
	{
		const Vector dir = RandomDirection();
		const float flWay = FreeWay( q->org, dir, flRadius * Rnd( 0.2f, 1.1f ), 2.0f );
		const float flSize = Rnd( 1.2f, 2.6f ) * Rnd( 1.2f, 2.6f );
		CModParticle *p = NewParticle( s_pBubble, q->org, dir * ( flWay * 4.0f ), flSize, flSize * 1.2f, 200, Rnd( 0.8f, 2.4f ), 0.7f );
		if ( !p )
			return;
		p->m_vColor = Vector( 170, 195, 205 );
		p->m_iRendermode = kRenderTransAdd;
		p->m_flDrag = 4.0f;
		p->m_flRise = Rnd( 50, 110 );
		p->m_bBubble = true;
		p->SetRenderFlag( RENDER_FACEPLAYER );
	}
}

//-----------------------------------------------------------------------------
// Dust along the ground, earth thrown up and pieces of the material
//-----------------------------------------------------------------------------
static bool DrawGround( const queued_explosion_t *q, const Vector &ground, float flRadius, float flDetail )
{
	const impact_t *pMaterial = ImpactFX_Material( q->chTexture );
	const Vector n = q->normal;
	const Vector vecLight = ModParticle_Light( ground + n * 4.0f, EXPLOSION_MINLIGHT );
	const bool bWall = n.z < 0.7f;
	const float flDust = pMaterial->flDustAlpha / 235.0f;	// metal and glass give little

	// Ring along the surface
	const float flTurn = Rnd( 0, 360 );
	Vector side = fabsf( n.z ) > 0.9f ? Vector( 1, 0, 0 ) : Vector( 0, 0, 1 );
	side = CrossProduct( n, side ).Normalize();
	const Vector side2 = CrossProduct( n, side );

	const int iRing = Count( 14 * flDetail );
	for ( int i = 0; i < iRing; i++ )
	{
		const float flAngle = ( flTurn + 360.0f * i / iRing + Rnd( -10, 10 ) ) * DEG2RAD;
		const Vector dir = ( side * cosf( flAngle ) + side2 * sinf( flAngle ) + n * Rnd( 0.05f, 0.25f ) ).Normalize();
		const float flSize = flRadius * Rnd( 0.8f, 1.25f );
		const Vector org = ground + n * ( flSize * 0.15f );
		const float flWay = FreeWay( org, dir, flRadius * Rnd( 0.8f, 1.6f ), flSize * 0.25f );
		CModParticle *p = NewPuff( s_pDust, org, dir * ( flWay * 4.0f ), 4.0f, flSize * 0.25f, flSize, 240 * flDust * Rnd( 0.75f, 1.0f ), Rnd( 1.3f, 2.5f ), 0.15f );
		if ( !p )
			return false;
		p->m_vCoolColor = Lit( pMaterial->DustColor, vecLight, Rnd( 0.95f, 1.2f ) );
		p->m_vHotColor = Vector( 255, 165, 85 );
		p->m_flCool = 0.12f;
		p->m_flRise = bWall ? -14.0f : 8.0f;
	}

	// Earth thrown away from the surface
	for ( int i = Count( 6 * flDetail ); i > 0; i-- )
	{
		const Vector dir = ModParticle_Scatter( n, 0.45f );
		const float flSize = flRadius * Rnd( 0.5f, 0.85f );
		const float flWay = FreeWay( ground + n * 2.0f, dir, flRadius * Rnd( 0.9f, 1.8f ), flSize * 0.3f );
		CModParticle *p = NewPuff( s_pDust, ground + n * 2.0f, dir * ( flWay * 3.5f ), 3.5f, flSize * 0.2f, flSize, 235 * flDust, Rnd( 0.8f, 1.5f ), 0.15f );
		if ( !p )
			return false;
		p->m_vCoolColor = Lit( pMaterial->DustColor, vecLight, Rnd( 0.55f, 0.75f ) );
		p->m_vHotColor = Vector( 255, 150, 70 );
		p->m_flCool = 0.2f;
		p->m_flRise = -30.0f;
	}
	return true;
}

static bool DrawDebris( const queued_explosion_t *q, const Vector &org, bool bAir, float flRadius, float flDetail )
{
	static const byte Scrap[3] = { 70, 68, 66 };
	const impact_t *pMaterial = ImpactFX_Material( q->chTexture );
	const bool bScrap = bAir || !pMaterial->iChips;	// parts of the bomb itself
	const Vector vecLight = ModParticle_Light( org, EXPLOSION_MINLIGHT );
	const float flSpeed = sqrtf( flRadius / 90.0f );

	const int iChunks = Count( ( bScrap ? 8 : 18 ) * flDetail );
	const int iTrails = Count( 5 * flDetail );
	for ( int i = 0; i < iChunks; i++ )
	{
		const Vector dir = bAir ? RandomDirection() : ModParticle_Scatter( q->normal, 0.85f );
		const bool bTrail = i < iTrails;
		const float flSize = ( bScrap ? 1.8f : pMaterial->flChipSize * 1.7f ) * Rnd( 0.6f, 1.6f ) * ( bTrail ? 1.5f : 1.0f );
		CModParticle *p = NewParticle( s_pChip, org, dir * ( Rnd( 220, 560 ) * flSpeed ), flSize, flSize, 255, bTrail ? Rnd( 0.9f, 1.4f ) : Rnd( 1.0f, 2.2f ), 0.75f );
		if ( !p )
			return false;
		p->m_vColor = Lit( bScrap ? Scrap : pMaterial->ChipColor, vecLight, Rnd( 0.7f, 1.05f ) );
		p->m_iFrame = ( bScrap ? 0 : pMaterial->iChipFrame ) + gEngfuncs.pfnRandomLong( 0, 1 );
		p->m_flGravity = 0.8f;
		p->m_flDrag = 0.4f;
		p->m_flBounceFactor = 0.35f;
		p->m_vAngles.z = Rnd( 0, 360 );
		p->m_vAVelocity.z = Rnd( -700, 700 );
		p->m_flTrail = bTrail ? flRadius * Rnd( 0.12f, 0.2f ) : 0.0f;
		p->SetRenderFlag( RENDER_FACEPLAYER_ROTATEZ );
		p->SetCollisionFlags( TRI_COLLIDEWORLD );
	}
	s_iMade += iTrails * 20; // the puffs of the trails come later

	for ( int i = Count( ( bScrap ? 34 : 24 ) * flDetail ); i > 0; i-- )
	{
		const Vector dir = bAir ? RandomDirection() : ModParticle_Scatter( q->normal, 1.1f );
		CModParticle *p = NewParticle( s_pSpark, org, dir * ( Rnd( 250, 950 ) * flSpeed ), Rnd( 1.6f, 3.2f ), 1.0f, 255, Rnd( 0.3f, 0.95f ), 0.4f );
		if ( !p )
			return false;
		p->m_vHotColor = Vector( 255, 225, 150 );
		p->m_vCoolColor = Vector( 255, 120, 35 );
		p->m_flCool = 0.8f;
		p->m_iRendermode = kRenderTransAdd;
		p->m_flGravity = 0.6f;
		p->m_flDrag = 2.0f;
		p->m_flStreak = 0.035f;
		p->SetRenderFlag( RENDER_FACEPLAYER );
	}
	return true;
}

static void DrawExplosion( const queued_explosion_t *q )
{
	// Same relation as the sprite of the engine
	float flRadius = 35.0f + 25.0f * q->flScale;
	if ( flRadius > 300.0f )
		flRadius = 300.0f;

	const bool bWater = ( q->iFlags & EXPLFLAG_WATER ) != 0;

	// Close to a surface everything starts nearer to it
	const bool bAir = q->normal.Length() < 0.5f || q->flDist > flRadius * 1.2f;
	const Vector ground = q->org - q->normal * q->flDist;
	Vector org = q->org;
	if ( !bAir && q->flDist > flRadius * 0.45f )
		org = ground + q->normal * ( flRadius * 0.45f );

	if ( !( q->iFlags & TE_EXPLFLAG_NODLIGHTS ) )
	{
		if ( bWater )
			AddLight( org, flRadius * 2.5f + 60.0f, 0.4f, 90, 130, 170 );
		else
		{
			AddLight( org, flRadius * 3.0f + 90.0f, 0.18f, 255, 225, 170 );
			AddLight( org, flRadius * 2.2f + 40.0f, 0.8f, 255, 145, 50 );
		}
	}

	if ( !InPVS( org, flRadius * 1.5f ) )
		return;

	float flDetail = Detail( org, flRadius );
	if ( flDetail <= 0.0f )
		return;
	flDetail *= Amount();

	if ( bWater )
	{
		DrawWaterExplosion( q, flRadius, flDetail );
		return;
	}

	// Flash and hot core
	NewGlow( org, flRadius * 5.5f, flRadius * 3.0f, 255, 0.13f, Vector( 255, 225, 170 ) );
	NewGlow( org, flRadius * 2.6f, flRadius * 1.6f, 200, 0.4f, Vector( 255, 130, 45 ) );

	// Soot, comes out of the fire while it burns away
	const Vector vecLight = ModParticle_Light( org, EXPLOSION_MINLIGHT );
	const Vector wind( Rnd( -12, 12 ), Rnd( -12, 12 ), 0.0f );
	for ( int i = Count( 11 * flDetail ); i > 0; i-- )
	{
		Vector dir = RandomDirection();
		if ( !bAir )
			dir = ( dir + q->normal * 0.6f ).Normalize();
		const float flSize = flRadius * Rnd( 1.15f, 1.7f );
		const float flWay = FreeWay( org, dir, flRadius * Rnd( 0.3f, 0.95f ), flSize * 0.25f );
		CModParticle *p = NewPuff( s_pSmoke, org, dir * ( flWay * 4.0f ) + wind, 4.0f, flSize * 0.4f, flSize, Rnd( 130, 185 ), Rnd( 1.3f, 2.4f ), 0.2f );
		if ( !p )
			return;

		// Dark below, lighter on top
		static const byte Soot[3] = { 122, 117, 111 };
		p->m_vCoolColor = Lit( Soot, vecLight, 0.7f + 0.35f * dir.z );
		p->m_vHotColor = Vector( 235, 105, 35 );
		p->m_flCool = 0.3f;
		p->m_flFadeIn = 0.07f;
		p->m_flRise = Rnd( 18, 45 );
	}

	// Fire
	for ( int i = Count( 16 * ( flDetail < 0.5f ? 0.5f : flDetail ) ); i > 0; i-- )
	{
		Vector dir = RandomDirection();
		if ( !bAir )
			dir = ( dir + q->normal * 0.45f ).Normalize();
		const float flSize = flRadius * Rnd( 1.1f, 1.7f );
		const float flWay = FreeWay( org, dir, flRadius * Rnd( 0.2f, 0.95f ), flSize * 0.2f );
		CModParticle *p = NewPuff( s_pFire, org, dir * ( flWay * 7.0f ), 7.0f, flSize * 0.45f, flSize, 235, Rnd( 0.35f, 0.75f ), 0.6f );
		if ( !p )
			return;
		p->m_vColor = Vector( 255, 255, 255 );
		p->m_iRendermode = kRenderTransAdd;
		p->m_iFirstFrame = p->m_iFrame = gEngfuncs.pfnRandomLong( 0, 1 ) * 12;
		p->m_iPlayFrames = 12;
		p->m_flRise = 45.0f;
	}

	if ( q->iFlags & TE_EXPLFLAG_NOPARTICLES )
		return;

	if ( !bAir && !DrawGround( q, ground, flRadius, flDetail ) )
		return;
	DrawDebris( q, bAir ? org : ground + q->normal * 4.0f, bAir, flRadius, flDetail );
}

//-----------------------------------------------------------------------------
// Smoke that stays and rises
//-----------------------------------------------------------------------------
static void DrawSmoke( const queued_explosion_t *q )
{
	if ( q->iFlags & EXPLFLAG_WATER )
		return;

	float flRadius = 14.0f + 24.0f * q->flScale;
	if ( flRadius > 500.0f )
		flRadius = 500.0f;

	if ( !InPVS( q->org, flRadius * 1.5f ) )
		return;

	float flDetail = Detail( q->org, flRadius );
	if ( flDetail <= 0.0f )
		return;
	flDetail *= Amount();

	float flCount = 3.0f + 1.4f * q->flScale;
	if ( flCount > 12.0f )
		flCount = 12.0f;

	static const byte Smoke[3] = { 112, 109, 105 };
	const Vector vecLight = ModParticle_Light( q->org, EXPLOSION_MINLIGHT );
	const Vector wind( Rnd( -10, 10 ), Rnd( -10, 10 ), 0.0f );
	for ( int i = Count( flCount * flDetail ); i > 0; i-- )
	{
		const Vector dir = RandomDirection();
		const float flSize = flRadius * Rnd( 0.9f, 1.4f );
		const Vector org = q->org + dir * FreeWay( q->org, dir, flRadius * Rnd( 0.05f, 0.4f ), flSize * 0.25f );
		CModParticle *p = NewPuff( s_pSmoke, org, dir * 25.0f + wind, 0.8f, flSize * 0.55f, flSize, Rnd( 75, 120 ), Rnd( 2.2f, 3.8f ), 0.25f );
		if ( !p )
			return;
		p->m_vColor = Lit( Smoke, vecLight, 0.75f + 0.3f * dir.z );
		p->m_flFadeIn = 0.12f;
		p->m_flRise = Rnd( 25, 55 );
	}
}

static void DrawTrails( void )
{
	for ( int i = 0; i < s_iNumTrails; i++ )
	{
		const Vector vel( Rnd( -6, 6 ), Rnd( -6, 6 ), Rnd( 0, 10 ) );
		CModParticle *p = NewPuff( s_pDust, s_Trails[i].org, vel, 1.0f, s_Trails[i].flSize * 0.35f, s_Trails[i].flSize, 120, Rnd( 0.6f, 1.1f ), 0.05f );
		if ( !p )
			break;
		const Vector vecLight = ModParticle_Light( s_Trails[i].org, EXPLOSION_MINLIGHT );
		p->m_vColor = vecLight * Rnd( 80, 105 );
		p->m_flRise = 12.0f;
	}
	s_iNumTrails = 0;
}

//-----------------------------------------------------------------------------
// Smoke of a rocket at one place, bubbles under water
//-----------------------------------------------------------------------------
static void DrawRocketPuff( const Vector &org, const Vector &dir )
{
	Vector vecPos = org;
	if ( gEngfuncs.PM_PointContents( vecPos, NULL ) == CONTENTS_WATER )
	{
		const float flBubble = Rnd( 1.5f, 3.5f );
		CModParticle *b = NewParticle( s_pBubble, org, RandomDirection() * 25.0f, flBubble, flBubble, 200, Rnd( 0.8f, 1.6f ), 0.7f );
		if ( b )
		{
			b->m_vColor = Vector( 170, 195, 205 );
			b->m_iRendermode = kRenderTransAdd;
			b->m_flDrag = 2.0f;
			b->m_flRise = 60.0f;
			b->m_bBubble = true;
			b->SetRenderFlag( RENDER_FACEPLAYER );
		}
		return;
	}

	static const byte Smoke[3] = { 175, 172, 168 };
	const float flSize = Rnd( 26, 42 );
	CModParticle *p = NewPuff( s_pSmoke, org, RandomDirection() * 14.0f - dir * 60.0f, 2.5f, 17.0f, flSize, Rnd( 140, 185 ), Rnd( 1.5f, 2.6f ), 0.1f );
	if ( !p )
		return;
	p->m_vCoolColor = Lit( Smoke, ModParticle_Light( org, EXPLOSION_MINLIGHT ), Rnd( 0.85f, 1.05f ) );
	p->m_vHotColor = Vector( 255, 170, 80 );
	p->m_flCool = 0.07f;
	p->m_flRise = 9.0f;
}

static void DrawRockets( void )
{
	const float flNow = gEngfuncs.GetClientTime();
	cl_entity_t *pLocal = gEngfuncs.GetLocalPlayer();
	if ( !pLocal )
		return;

	for ( int i = 0; i < ROCKET_MAX; i++ )
	{
		rocket_t *r = &s_Rockets[i];
		if ( !r->iEntity )
			continue;

		// Gone or not in sight for a while, the time jumps back after loading
		if ( flNow - r->flLastSeen > ROCKET_WAIT || flNow < r->flLastSeen )
		{
			r->iEntity = 0;
			continue;
		}

		cl_entity_t *pEntity = gEngfuncs.GetEntityByIndex( r->iEntity );
		if ( !pEntity || !pEntity->model || pEntity->curstate.messagenum < pLocal->curstate.messagenum )
		{
			r->bMoving = false;
			continue;
		}

		// The number was given to something else
		if ( r->iModel && r->iModel != pEntity->curstate.modelindex )
		{
			r->iEntity = 0;
			continue;
		}
		r->iModel = pEntity->curstate.modelindex;
		r->flLastSeen = flNow;

		const Vector org( pEntity->origin[0], pEntity->origin[1], pEntity->origin[2] );
		if ( !r->bMoving || ( org - r->vecLast ).Length() > 600.0f )
		{
			r->bMoving = true;
			r->vecLast = org;
			continue;
		}

		Vector dir = org - r->vecLast;
		float flWay = dir.Length();
		if ( flWay < 0.1f )
			continue;
		dir = dir * ( 1.0f / flWay );

		s_iMade = 0;
		const float flDetail = Detail( org, 90.0f ) * Amount();
		if ( flDetail > 0.0f )
		{
			// The flame lasts one or two frames
			CModParticle *p = NewGlow( org - dir * 10.0f, Rnd( 22, 34 ), 16.0f, 230, 0.03f, Vector( 255, 175, 90 ) );
			if ( p )
				p->m_vVelocity = dir * 1000.0f;

			const float flSpacing = ROCKET_SPACING / ( flDetail < 1.0f ? sqrtf( flDetail ) : 1.0f );
			while ( flWay >= flSpacing )
			{
				r->vecLast = r->vecLast + dir * flSpacing;
				flWay -= flSpacing;
				DrawRocketPuff( r->vecLast, dir );
			}
		}
		else
			r->vecLast = org;

		// Rockets fly side by side, one entry per frame would push out the explosions
		static int s_iPuffs = 0;
		s_iPuffs += s_iMade;
		if ( s_iPuffs >= 40 )
		{
			AddLoad( s_iPuffs, 2.0f );
			s_iPuffs = 0;
		}
	}
}

void ExplosionFX_Trail( const float *pos, float flSize )
{
	if ( s_iNumTrails >= EXPLOSION_MAXTRAILS )
		return;

	s_Trails[s_iNumTrails].org = Vector( pos[0], pos[1], pos[2] );
	s_Trails[s_iNumTrails].flSize = flSize;
	s_iNumTrails++;
}

void ExplosionFX_DrawQueue( void )
{
	if ( !ModParticle_Ready() )
	{
		s_iNumQueued = s_iNumTrails = 0;
		return;
	}

	DrawTrails();
	if ( ExplosionFX_Enabled() )
		DrawRockets();

	for ( int i = 0; i < s_iNumQueued; i++ )
	{
		s_iMade = 0;
		if ( s_Queue[i].bSmoke )
			DrawSmoke( &s_Queue[i] );
		else
			DrawExplosion( &s_Queue[i] );

		if ( s_iMade > 0 )
			AddLoad( s_iMade, s_Queue[i].bSmoke ? 3.5f : 2.2f ); // most of it is gone after that time
	}
	s_iNumQueued = 0;
}

//-----------------------------------------------------------------------------
// Messages, sent by SendExplosion and SendSmoke in dlls/weapons.cpp
//-----------------------------------------------------------------------------
static queued_explosion_t *NewQueued( void )
{
	if ( s_iNumQueued >= EXPLOSION_MAXQUEUE )
		return NULL;
	queued_explosion_t *q = &s_Queue[s_iNumQueued++];
	memset( (void *)q, 0, sizeof( *q ) );
	return q;
}

static int MsgFunc_Explosion( const char *pszName, int iSize, void *pbuf )
{
	vec3_t pos, normal;
	int i;

	BEGIN_READ( pbuf, iSize );
	for ( i = 0; i < 3; i++ )
		pos[i] = READ_COORD();
	const int iSprite = READ_SHORT();
	const float flScale = READ_BYTE() * 0.1f;
	const float flFramerate = READ_BYTE();
	const int iFlags = READ_BYTE();
	for ( i = 0; i < 3; i++ )
		normal[i] = READ_CHAR() / 127.0f;
	const float flDist = READ_BYTE();
	const char chTexture = (char)READ_BYTE();

	const int iEngineFlags = iFlags & ~EXPLFLAG_WATER;
	if ( !ExplosionFX_Enabled() )
	{
		// Exactly what TE_EXPLOSION does
		gEngfuncs.pEfxAPI->R_Explosion( pos, iSprite, flScale, flFramerate, iEngineFlags );
		return 1;
	}

	// Without size the engine plays only the sound
	gEngfuncs.pEfxAPI->R_Explosion( pos, iSprite, 0.0f, flFramerate, iEngineFlags | TE_EXPLFLAG_NODLIGHTS | TE_EXPLFLAG_NOPARTICLES );

	if ( flScale <= 0.0f )
		return 1;

	queued_explosion_t *q = NewQueued();
	if ( q )
	{
		q->org = Vector( pos[0], pos[1], pos[2] );
		q->normal = Vector( normal[0], normal[1], normal[2] );
		q->flDist = flDist;
		q->chTexture = chTexture;
		q->flScale = flScale;
		q->iFlags = iFlags;
	}
	return 1;
}

static int MsgFunc_SmokePuff( const char *pszName, int iSize, void *pbuf )
{
	vec3_t pos;

	BEGIN_READ( pbuf, iSize );
	for ( int i = 0; i < 3; i++ )
		pos[i] = READ_COORD();
	const int iSprite = READ_SHORT();
	const float flScale = READ_BYTE() * 0.1f;
	const float flFramerate = READ_BYTE();
	const int iFlags = READ_BYTE();

	if ( !ExplosionFX_Enabled() )
	{
		// Exactly what TE_SMOKE does
		TEMPENTITY *pTemp = gEngfuncs.pEfxAPI->R_DefaultSprite( pos, iSprite, flFramerate );
		if ( pTemp )
			gEngfuncs.pEfxAPI->R_Sprite_Smoke( pTemp, flScale );
		return 1;
	}

	queued_explosion_t *q = NewQueued();
	if ( q )
	{
		q->bSmoke = true;
		q->org = Vector( pos[0], pos[1], pos[2] );
		q->flScale = flScale;
		q->iFlags = iFlags;
	}
	return 1;
}

static int MsgFunc_SmokeTrail( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );
	const int iEntity = READ_SHORT();
	if ( !ExplosionFX_Enabled() )
		return 1;

	for ( int i = 0; i < ROCKET_MAX; i++ )
	{
		rocket_t *r = &s_Rockets[i];
		if ( r->iEntity && r->iEntity != iEntity )
			continue;

		// The beam came right before this message and has drawn nothing yet
		gEngfuncs.pEfxAPI->R_BeamKill( iEntity );

		memset( (void *)r, 0, sizeof( *r ) );
		r->iEntity = iEntity;
		r->flLastSeen = gEngfuncs.GetClientTime();
		break;
	}
	return 1;
}

void ExplosionFX_Init( void )
{
	mod_explosions = CVAR_CREATE( "mod_explosions", "1", FCVAR_ARCHIVE );
	gEngfuncs.pfnHookUserMsg( "Explosion", MsgFunc_Explosion );
	gEngfuncs.pfnHookUserMsg( "SmokePuff", MsgFunc_SmokePuff );
	gEngfuncs.pfnHookUserMsg( "SmokeTrail", MsgFunc_SmokeTrail );
}

void ExplosionFX_VidInit( void )
{
	s_iNumQueued = s_iNumTrails = 0;
	memset( s_Loads, 0, sizeof( s_Loads ) );
	memset( (void *)s_Rockets, 0, sizeof( s_Rockets ) );

	s_pFire = ModParticle_LoadSprite( "sprites/mod_fire.spr" );
	s_pSmoke = ModParticle_LoadSprite( "sprites/mod_smoke.spr" );
	s_pDust = ModParticle_LoadSprite( "sprites/mod_dust.spr" );
	s_pChip = ModParticle_LoadSprite( "sprites/mod_chip.spr" );
	s_pSpark = ModParticle_LoadSprite( "sprites/mod_spark.spr" );
	s_pGlow = ModParticle_LoadSprite( "sprites/mod_glow.spr" );
	s_pBubble = ModParticle_LoadSprite( "sprites/mod_bubble.spr" );
}
