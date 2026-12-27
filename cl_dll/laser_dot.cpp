//=============================================================================
//
// Purpose: New look for the laser dot of the rocket launcher, see laser_dot.h
//
// The dot stays an entity of the server, only its picture and size change here.
//
//=============================================================================
#include <string.h>

#include "hud.h"
#include "cl_util.h"
#include "cl_entity.h"
#include "hud_modern.h"
#include "laser_dot.h"

#define OLD_SPRITE	"sprites/laserdot.spr"
#define NEW_SPRITE	"sprites/mod_laserdot.spr"

#define SPRITE_SCALE	0.34f		// normal size in the world
#define SCALE_NEAR		0.0019f		// per unit of distance, not larger than this
#define SCALE_FAR		0.0007f		// not smaller than this, so it can be seen from far away

static model_s	*s_pNewModel = NULL;
static model_s	*s_pOldModel = NULL;

void LaserDot_VidInit( void )
{
	s_pNewModel = s_pOldModel = NULL;

	// Ask for the file first, the engine may not like missing sprites
	int iLength = 0;
	byte *pFile = gEngfuncs.COM_LoadFile( (char *)NEW_SPRITE, 5, &iLength );
	if ( !pFile )
		return;
	gEngfuncs.COM_FreeFile( pFile );

	const HSPRITE hSprite = gEngfuncs.pfnSPR_Load( NEW_SPRITE );
	if ( hSprite )
		s_pNewModel = (model_s *)gEngfuncs.GetSpritePointer( hSprite );
}

void LaserDot_AddEntity( cl_entity_s *pEntity, const char *pszModel )
{
	if ( !s_pNewModel || !pszModel )
		return;

	if ( !strcmp( pszModel, OLD_SPRITE ) )
		s_pOldModel = pEntity->model;
	else if ( strcmp( pszModel, NEW_SPRITE ) )
		return;

	if ( !ModernHud_CrosshairActive() )
	{
		if ( s_pOldModel && pEntity->model == s_pNewModel )
		{
			pEntity->model = s_pOldModel;
			pEntity->curstate.scale = 0.0f;
		}
		return;
	}

	const Vector vecDelta = pEntity->origin - gHUD.m_vecOrigin;
	const float flDistance = vecDelta.Length();
	float flScale = min( SPRITE_SCALE, flDistance * SCALE_NEAR );
	flScale = max( flScale, flDistance * SCALE_FAR );

	// Real lasers shimmer a little
	flScale *= 1.0f + 0.05f * sinf( gEngfuncs.GetClientTime() * 37.0f );

	pEntity->model = s_pNewModel;
	pEntity->curstate.scale = flScale;
}
