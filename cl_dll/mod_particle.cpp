//=============================================================================
//
// Purpose: Particle shared by the effects of the mod, see mod_particle.h
//
//=============================================================================
#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "triangleapi.h"
#include "explosion_fx.h"
#include "fog.h"

#include <new>
#include "mod_particle.h" // last, removes the min and max macros

#define TRAIL_INTERVAL	0.035f	// seconds between two puffs of a trail
#define FOLLOW_VIEWMODEL	-1
#define BEHIND_DISTANCE	300.0f	// effects behind the player are not drawn from here on
#define VIEWMODEL_DEPTH	11.0f	// effects at the view model are drawn that close, the player keeps more distance to walls

extern vec3_t v_origin, v_angles; // last view

static bool s_bUpdated = false;

void *CModParticle::operator new( size_t size ) noexcept
{
	void *pBlock = g_pParticleMan->RequestNewMemBlock( (int)size );
	if ( pBlock )
		memset( pBlock, 0, size ); // blocks are reused and not cleared
	return pBlock;
}

void CModParticle::SetLife( float flLife, float flFadeStart )
{
	m_flBorn = m_flLastThink = gEngfuncs.GetClientTime();
	m_flLife = flLife;
	m_flFadeStart = flFadeStart;
	m_flDieTime = m_flBorn + flLife;
}

void CModParticle::Follow( const struct cl_entity_s *entity, int iAttachment, const Vector &vecDirection, float flAhead )
{
	m_iFollow = entity == gEngfuncs.GetViewModel() ? FOLLOW_VIEWMODEL : entity->index;
	m_iAttachment = iAttachment;
	m_pFollowModel = entity->model;
	m_vDirection = vecDirection;
	m_flAhead = flAhead;
}

bool CModParticle::UpdateFollow( void )
{
	const cl_entity_t *entity = m_iFollow == FOLLOW_VIEWMODEL ? gEngfuncs.GetViewModel() : gEngfuncs.GetEntityByIndex( m_iFollow );
	if ( !entity || entity->model != m_pFollowModel )
		return false;

	if ( m_iFollow == FOLLOW_VIEWMODEL )
		m_vDirection = ModParticle_ViewModelForward();

	const float *pos = entity->attachment[m_iAttachment];
	m_vOrigin = Vector( pos[0], pos[1], pos[2] ) + m_vDirection * m_flAhead;
	return true;
}

void CModParticle::Think( float time )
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

	if ( m_bBubble && gEngfuncs.PM_PointContents( m_vOrigin, NULL ) != CONTENTS_WATER )
	{
		Die();
		return;
	}

	if ( m_iFollow && !UpdateFollow() )
	{
		Die();
		return;
	}

	if ( m_flDrag > 0.0f && dt > 0.0f )
	{
		m_vVelocity.z -= m_flRise;
		m_vVelocity = m_vVelocity * expf( -m_flDrag * dt );
		m_vVelocity.z += m_flRise;
	}

	// Grows fast, then slower
	m_flSize = m_flStartSize + ( m_flEndSize - m_flStartSize ) * ( 1.0f - ( 1.0f - flAge ) * ( 1.0f - flAge ) );
	m_flBrightness = m_flStartBrightness * ( flAge < m_flFadeStart ? 1.0f : ( 1.0f - flAge ) / ( 1.0f - m_flFadeStart ) );
	if ( flAge < m_flFadeIn )
		m_flBrightness *= flAge / m_flFadeIn;

	if ( m_flCool > 0.0f )
	{
		const float flCooled = flAge < m_flCool ? flAge / m_flCool : 1.0f;
		m_vColor = m_vHotColor + ( m_vCoolColor - m_vHotColor ) * flCooled;
	}

	if ( m_iPlayFrames > 0 )
		m_iFrame = m_iFirstFrame + (int)( flAge * m_iPlayFrames );

	if ( m_flTrail > 0.0f && flNow >= m_flNextTrail && flAge < 0.7f )
	{
		m_flNextTrail = flNow + TRAIL_INTERVAL;
		ExplosionFX_Trail( m_vOrigin, m_flTrail * ( 1.0f - flAge ) );
	}

	CBaseParticle::Think( time );
}

void CModParticle::Draw( void )
{
	// Fades out in the fog, the brightness comes back afterwards
	const float flBrightness = m_flBrightness;
	m_flBrightness *= Fog_At( m_vOrigin );

	if ( m_flStreak > 0.0f )
		DrawStreak();
	else if ( m_flLength > 0.0f )
		DrawJet();
	else if ( m_flPull > 0.0f )
		DrawPulled();
	else
		CBaseParticle::Draw();

	m_flBrightness = flBrightness;
}

static void DrawQuad( const Vector *v, int iRendermode, const Vector &color, float flBrightness )
{
	static const float uv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };

	triangleapi_t *pTri = gEngfuncs.pTriAPI;
	pTri->RenderMode( iRendermode );
	pTri->CullFace( TRI_NONE );
	pTri->Color4f( color.x / 255.0f, color.y / 255.0f, color.z / 255.0f, flBrightness / 255.0f );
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

void CModParticle::DrawSprite( Vector *v, int iFrame, float flBrightness )
{
	if ( !gEngfuncs.pTriAPI->SpriteTexture( m_pTexture, iFrame ) )
		return;

	// The view model may reach into a wall. Closer to the eye and smaller looks the same and stays visible.
	if ( m_iFollow == FOLLOW_VIEWMODEL )
	{
		const Vector vecEye( v_origin[0], v_origin[1], v_origin[2] );
		const float flDist = ( m_vOrigin - vecEye ).Length();
		if ( flDist > VIEWMODEL_DEPTH )
		{
			for ( int i = 0; i < 4; i++ )
				v[i] = vecEye + ( v[i] - vecEye ) * ( VIEWMODEL_DEPTH / flDist );
		}
	}

	DrawQuad( v, m_iRendermode, m_vColor, flBrightness );
}

//-----------------------------------------------------------------------------
// Stands on its origin and points in its direction, turned towards the eye
//-----------------------------------------------------------------------------
void CModParticle::DrawJet( void )
{
	const Vector vecTo = m_vOrigin - v_origin;
	Vector vecSide = CrossProduct( m_vDirection, vecTo.Normalize() );
	const float flSide = vecSide.Length();
	if ( flSide < 0.02f )
		return;
	vecSide = vecSide * ( m_flSize * 0.5f / flSide );

	// Flat, so it fades out when seen from the front or from behind
	const float flFade = flSide * 4.0f > 1.0f ? 1.0f : flSide * 4.0f;

	const Vector vecTip = m_vOrigin + m_vDirection * m_flLength;
	Vector v[4] = { vecTip - vecSide, vecTip + vecSide, m_vOrigin + vecSide, m_vOrigin - vecSide };
	DrawSprite( v, m_iFrame, m_flBrightness * flFade );
}

//-----------------------------------------------------------------------------
// Streak along the direction of flight, turned towards the eye
//-----------------------------------------------------------------------------
void CModParticle::DrawStreak( void )
{
	Vector vecTail = m_vVelocity * -m_flStreak;
	const float flLength = vecTail.Length();
	if ( flLength < m_flSize )
		vecTail = flLength > 0.01f ? vecTail * ( m_flSize / flLength ) : Vector( 0.0f, 0.0f, -m_flSize );

	Vector vecSide = CrossProduct( vecTail, m_vOrigin - v_origin );
	if ( vecSide.Length() < 0.01f )
		return;
	vecSide = vecSide.Normalize() * ( m_flSize * 0.5f );

	if ( !gEngfuncs.pTriAPI->SpriteTexture( m_pTexture, 0 ) )
		return;

	const Vector v[4] = { m_vOrigin - vecSide, m_vOrigin + vecSide, m_vOrigin + vecTail + vecSide, m_vOrigin + vecTail - vecSide };
	DrawQuad( v, m_iRendermode, m_vColor, m_flBrightness );
}

//-----------------------------------------------------------------------------
// Moved closer to the eye and made smaller by the same amount: looks the same,
// but the flat sprite does not cut through the wall or floor behind it
//-----------------------------------------------------------------------------
void CModParticle::DrawPulled( void )
{
	const Vector vecTo = m_vOrigin - v_origin;
	const float flDist = vecTo.Length();

	// Nothing may fill the whole screen when the player walks through it
	float flNear = ( flDist - m_flSize * 0.15f ) / ( m_flSize * 0.6f );
	if ( flNear <= 0.0f )
		return;
	if ( flNear > 1.0f )
		flNear = 1.0f;

	float flPull = m_flSize * m_flPull;
	if ( flPull > flDist * 0.5f )
		flPull = flDist * 0.5f;
	const float flScale = 1.0f - flPull / flDist;
	const float flHalf = m_flSize * 0.5f * flScale;

	// Stays upright when the view tilts, for example while leaning
	const Vector vecAngles( v_angles[0], v_angles[1], 0.0f );
	Vector forward, right, up;
	gEngfuncs.pfnAngleVectors( vecAngles, forward, right, up );

	const float flAngle = m_vAngles.z * DEG2RAD;
	const float c = cosf( flAngle ) * flHalf, s = sinf( flAngle ) * flHalf;
	const Vector x = right * c + up * s;
	const Vector y = up * c - right * s;
	const Vector org = Vector( v_origin[0], v_origin[1], v_origin[2] ) + vecTo * flScale;

	Vector v[4] = { org - x + y, org + x + y, org + x - y, org - x - y };
	DrawSprite( v, m_iFrame, m_flBrightness * flNear );
}

CModParticle *ModParticle_New( const char *pszClass, model_s *pSprite, const Vector &org, const Vector &vel, float flSize, float flEndSize, float flBrightness, float flLife, float flFadeStart )
{
	CModParticle *p = new CModParticle;
	if ( !p )
		return NULL;

	p->InitializeSprite( org, Vector( 0, 0, 0 ), pSprite, flSize, flBrightness );
	p->SetLife( flLife, flFadeStart );
	p->m_flStartSize = flSize;
	p->m_flEndSize = flEndSize;
	p->m_flStartBrightness = flBrightness;
	p->m_vVelocity = vel;
	p->m_flGravity = 0.0f;
	p->m_iRendermode = kRenderTransAlpha;
	strncpy( p->m_szClassname, pszClass, sizeof( p->m_szClassname ) - 1 );
	p->SetLightFlag( LIGHT_NONE );
	p->SetCullFlag( CULL_FRUSTUM_SPHERE );
	return p;
}

void ModParticle_Register( void )
{
	g_pParticleMan->AddCustomParticleClassSize( sizeof( CModParticle ) );
}

void ModParticle_Updated( void )
{
	s_bUpdated = true;
}

bool ModParticle_Ready( void )
{
	return g_pParticleMan && s_bUpdated;
}

model_s *ModParticle_LoadSprite( const char *pszFile )
{
	// Ask for the file first, the engine may not like missing sprites
	int iLength = 0;
	byte *pFile = gEngfuncs.COM_LoadFile( (char *)pszFile, 5, &iLength );
	if ( !pFile )
	{
		gEngfuncs.Con_Printf( "%s not found\n", pszFile );
		return NULL;
	}
	gEngfuncs.COM_FreeFile( pFile );

	HSPRITE hSprite = gEngfuncs.pfnSPR_Load( pszFile );
	return hSprite ? (model_s *)gEngfuncs.GetSpritePointer( hSprite ) : NULL;
}

Vector ModParticle_ViewModelForward( void )
{
	// Models count the pitch the other way round
	const cl_entity_t *pView = gEngfuncs.GetViewModel();
	const Vector vecAngles( -pView->angles[0], pView->angles[1], pView->angles[2] );
	Vector forward, right, up;
	gEngfuncs.pfnAngleVectors( vecAngles, forward, right, up );
	return forward;
}

float ModParticle_Random( float flMin, float flMax )
{
	return gEngfuncs.pfnRandomFloat( flMin, flMax );
}

Vector ModParticle_Scatter( const Vector &normal, float flSpread )
{
	Vector dir( normal.x + ModParticle_Random( -flSpread, flSpread ), normal.y + ModParticle_Random( -flSpread, flSpread ), normal.z + ModParticle_Random( -flSpread, flSpread ) );
	const float flOut = DotProduct( dir, normal );
	if ( flOut < 0.1f )
		dir = dir + normal * ( 0.1f - flOut );
	return dir.Normalize();
}

float ModParticle_ThinByView( const Vector &org, float flNear, float flFar )
{
	const Vector vecAngles( v_angles[0], v_angles[1], v_angles[2] );
	Vector forward, right, up;
	gEngfuncs.pfnAngleVectors( vecAngles, forward, right, up );

	const Vector vecTo = org - v_origin;
	const float flDist = vecTo.Length();
	if ( flDist > BEHIND_DISTANCE && DotProduct( vecTo, forward ) < 0.0f )
		return 0.0f;

	// Zoom brings things closer
	const float flSeen = gHUD.m_iFOV > 0 ? flDist * gHUD.m_iFOV / 90.0f : flDist;
	if ( flSeen > flFar )
		return 0.0f;
	return flSeen > flNear ? flNear / flSeen : 1.0f;
}

Vector ModParticle_Light( const Vector &org, float flMin )
{
	float flPos[3] = { org.x, org.y, org.z };
	float flLight[3] = { 255, 255, 255 };
	gEngfuncs.pTriAPI->LightAtPoint( flPos, flLight );

	Vector vecLight;
	for ( int i = 0; i < 3; i++ )
	{
		const float l = flLight[i] / 255.0f * 1.9f;
		vecLight[i] = l < flMin ? flMin : ( l > 1.0f ? 1.0f : l );
	}
	return vecLight;
}
