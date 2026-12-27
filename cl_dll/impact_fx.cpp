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

#include <new>
#include "particleman.h" // last, removes the min and max macros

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

struct impact_t
{
	char	chTexture;

	// Dust cloud
	int		iDust;
	float	flDustSize;		// final size in units
	float	flDustAlpha;	// 0-255
	byte	DustColor[3];

	// Chips and splinters
	int		iChips;
	int		iChipFrame;		// 0 = chunky shapes, 2 = long shapes
	float	flChipSize;
	byte	ChipColor[3];

	// Sparks
	int		iSparks;
	byte	SparkColor[3];
};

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
static bool		s_bUpdated = false;

static float Rnd( float flMin, float flMax )
{
	return gEngfuncs.pfnRandomFloat( flMin, flMax );
}

//-----------------------------------------------------------------------------
// One particle. The size grows from start to end, brightness fades out.
//-----------------------------------------------------------------------------
class CImpactParticle : public CBaseParticle
{
public:
	// Particleman returns NULL when it is full, without noexcept that crashes
	void *operator new( size_t size ) noexcept
	{
		void *pBlock = g_pParticleMan->RequestNewMemBlock( (int)size );
		if ( pBlock )
			memset( pBlock, 0, size ); // blocks are reused and not cleared
		return pBlock;
	}
	void operator delete( void * ) {} // memory belongs to Particleman

	virtual void Think( float time )
	{
		const float flNow = gEngfuncs.GetClientTime();
		const float flAge = ( flNow - m_flBorn ) / m_flLife;
		const float dt = flNow - m_flLastThink;
		m_flLastThink = flNow;

		if ( flAge >= 1.0f || flAge < 0.0f )
		{
			Die();
			return;
		}

		if ( m_flDrag > 0.0f && dt > 0.0f )
			m_vVelocity = m_vVelocity * expf( -m_flDrag * dt );

		// Grows fast, then slower
		m_flSize = m_flStartSize + ( m_flEndSize - m_flStartSize ) * ( 1.0f - ( 1.0f - flAge ) * ( 1.0f - flAge ) );
		m_flBrightness = m_flStartBrightness * ( flAge < m_flFadeStart ? 1.0f : ( 1.0f - flAge ) / ( 1.0f - m_flFadeStart ) );

		CBaseParticle::Think( time );
	}

	virtual void Draw( void )
	{
		if ( m_flStreak <= 0.0f )
		{
			CBaseParticle::Draw();
			return;
		}

		// Streak along the direction of flight, turned towards the eye
		Vector vecTail = m_vVelocity * -m_flStreak;
		const float flLength = vecTail.Length();
		if ( flLength < m_flSize )
			vecTail = flLength > 0.01f ? vecTail * ( m_flSize / flLength ) : Vector( 0.0f, 0.0f, -m_flSize );

		Vector vecSide = CrossProduct( vecTail, m_vOrigin - v_origin );
		if ( vecSide.Length() < 0.01f )
			return;
		vecSide = vecSide.Normalize() * ( m_flSize * 0.5f );

		triangleapi_t *pTri = gEngfuncs.pTriAPI;
		if ( !pTri->SpriteTexture( m_pTexture, 0 ) )
			return;

		Vector v[4] = { m_vOrigin - vecSide, m_vOrigin + vecSide, m_vOrigin + vecTail + vecSide, m_vOrigin + vecTail - vecSide };
		static const float uv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };

		pTri->RenderMode( kRenderTransAdd );
		pTri->CullFace( TRI_NONE );
		pTri->Color4f( m_vColor.x / 255.0f, m_vColor.y / 255.0f, m_vColor.z / 255.0f, m_flBrightness / 255.0f );
		pTri->Begin( TRI_QUADS );
		for ( int i = 0; i < 4; i++ )
		{
			pTri->TexCoord2f( uv[i][0], uv[i][1] );
			pTri->Vertex3f( v[i].x, v[i].y, v[i].z );
		}
		pTri->End();
		pTri->CullFace( TRI_FRONT );
		pTri->RenderMode( kRenderNormal );
	}

	void SetLife( float flLife, float flFadeStart )
	{
		m_flBorn = m_flLastThink = gEngfuncs.GetClientTime();
		m_flLife = flLife;
		m_flFadeStart = flFadeStart;
		m_flDieTime = m_flBorn + flLife;
	}

	float	m_flBorn;
	float	m_flLife;
	float	m_flFadeStart;			// part of the life before fading
	float	m_flLastThink;
	float	m_flStartSize;
	float	m_flEndSize;
	float	m_flStartBrightness;
	float	m_flDrag;				// air resistance per second
	float	m_flStreak;				// 0 = normal sprite, else length in seconds of flight
};

static CImpactParticle *NewParticle( model_s *pSprite, const Vector &org, const Vector &vel, float flSize, float flEndSize, float flBrightness, float flLife, float flFadeStart )
{
	CImpactParticle *p = new CImpactParticle;
	if ( !p )
		return NULL;

	p->InitializeSprite( org, Vector( 0, 0, 0 ), pSprite, flSize, flBrightness );
	p->SetLife( flLife, flFadeStart );
	p->m_flStartSize = flSize;
	p->m_flEndSize = flEndSize;
	p->m_flStartBrightness = flBrightness;
	p->m_vVelocity = vel;
	p->m_flDrag = 0.0f;
	p->m_flStreak = 0.0f;
	p->m_flGravity = 0.0f;
	p->m_iRendermode = kRenderTransAlpha;
	strncpy( p->m_szClassname, "impact", sizeof( p->m_szClassname ) );
	p->SetLightFlag( LIGHT_NONE );
	p->SetCullFlag( CULL_FRUSTUM_SPHERE );
	return p;
}

//-----------------------------------------------------------------------------
// Random direction around the normal, 0 = straight, 1 = flat along the wall
//-----------------------------------------------------------------------------
static Vector Scatter( const Vector &normal, float flSpread )
{
	Vector dir( normal.x + Rnd( -flSpread, flSpread ), normal.y + Rnd( -flSpread, flSpread ), normal.z + Rnd( -flSpread, flSpread ) );
	const float flOut = DotProduct( dir, normal );
	if ( flOut < 0.1f )
		dir = dir + normal * ( 0.1f - flOut );
	return dir.Normalize();
}

void ImpactFX_Init( void )
{
	mod_impacts = CVAR_CREATE( "mod_impacts", "1", FCVAR_ARCHIVE );
}

static model_s *LoadImpactSprite( const char *pszFile )
{
	// Ask for the file first, the engine may not like missing sprites
	int iLength = 0;
	byte *pFile = gEngfuncs.COM_LoadFile( (char *)pszFile, 5, &iLength );
	if ( !pFile )
	{
		gEngfuncs.Con_Printf( "mod_impacts: %s not found\n", pszFile );
		return NULL;
	}
	gEngfuncs.COM_FreeFile( pFile );

	HSPRITE hSprite = gEngfuncs.pfnSPR_Load( pszFile );
	return hSprite ? (model_s *)gEngfuncs.GetSpritePointer( hSprite ) : NULL;
}

void ImpactFX_VidInit( void )
{
	s_iNumQueued = 0;
	s_flBudget = IMPACT_BURST;
	s_flBudgetTime = 0.0f;

	s_pDust = LoadImpactSprite( "sprites/mod_dust.spr" );
	s_pChip = LoadImpactSprite( "sprites/mod_chip.spr" );
	s_pSpark = LoadImpactSprite( "sprites/mod_spark.spr" );
	s_pGlow = LoadImpactSprite( "sprites/mod_glow.spr" );
}

void ImpactFX_RegisterParticles( void )
{
	g_pParticleMan->AddCustomParticleClassSize( sizeof( CImpactParticle ) );
}

void ImpactFX_ParticlesUpdated( void )
{
	// Particleman crashes if a particle is made before its first Update
	s_bUpdated = true;
}

bool ImpactFX_Bullet( const float *pos, const float *normal, char chTexture, float flScale, float flThin )
{
	if ( !g_pParticleMan || !s_bUpdated || !mod_impacts || mod_impacts->value <= 0.0f )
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

	const impact_t *pImpact = &s_Impacts[0];
	for ( int i = 0; i < (int)( sizeof( s_Impacts ) / sizeof( s_Impacts[0] ) ); i++ )
	{
		if ( s_Impacts[i].chTexture == chTexture )
			pImpact = &s_Impacts[i];
	}

	const float flAmount = ( mod_impacts->value > IMPACT_MAXAMOUNT ? IMPACT_MAXAMOUNT : mod_impacts->value ) * flScale * flThin;
	const float flSize = sqrtf( flScale );

	// Dust and chips are lit once by the place they start at
	float flLight[3] = { 255, 255, 255 };
	gEngfuncs.pTriAPI->LightAtPoint( org, flLight );
	Vector vecLight;
	for ( int i = 0; i < 3; i++ )
	{
		float l = flLight[i] / 255.0f * 1.9f;
		vecLight[i] = l < IMPACT_MINLIGHT ? IMPACT_MINLIGHT : ( l > 1.0f ? 1.0f : l );
	}

	// Rounds by chance, so small amounts still show something now and then
	const int iDust = (int)( pImpact->iDust * flAmount + Rnd( 0.0f, 0.99f ) );
	const int iChips = (int)( pImpact->iChips * flAmount + Rnd( 0.0f, 0.99f ) );
	const int iSparks = (int)( pImpact->iSparks * flAmount + Rnd( 0.0f, 0.99f ) );

	for ( int i = 0; i < iDust; i++ )
	{
		// The first puff shoots out of the hole, the others stay at the wall
		const Vector vel = Scatter( n, i == 0 ? 0.2f : 0.9f ) * ( i == 0 ? Rnd( 70, 110 ) : Rnd( 25, 60 ) ) * flSize;
		const float flEnd = pImpact->flDustSize * flSize * Rnd( 0.8f, 1.2f );
		CImpactParticle *p = NewParticle( s_pDust, org, vel, flEnd * 0.2f, flEnd, pImpact->flDustAlpha * Rnd( 0.7f, 1.0f ), Rnd( 0.6f, 1.1f ), 0.05f );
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
		CImpactParticle *p = NewParticle( s_pChip, org, Scatter( n, 0.8f ) * Rnd( 60, 170 ), flChip, flChip, 255, Rnd( 0.6f, 1.2f ), 0.7f );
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
		CImpactParticle *p = NewParticle( s_pSpark, org, Scatter( n, 1.0f ) * Rnd( 90, 330 ), Rnd( 0.7f, 1.2f ), 0.4f, 255, Rnd( 0.15f, 0.5f ), 0.4f );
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
		CImpactParticle *p = NewParticle( s_pGlow, org, Vector( 0, 0, 0 ), 9.0f * flSize, 5.0f * flSize, 200, 0.08f, 0.0f );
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
