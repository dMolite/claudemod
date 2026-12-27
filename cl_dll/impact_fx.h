//=============================================================================
//
// Purpose: Bullet impacts by material: dust, chips, splinters, sparks.
// Drawn with Particleman, visual only.
//
//=============================================================================
#ifndef IMPACT_FX_H
#define IMPACT_FX_H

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

// Registers mod_impacts
void ImpactFX_Init( void );

// Loads the sprites, call for every map
void ImpactFX_VidInit( void );

// Look of a material, chTexture: CHAR_TEX_* from pm_materials.h. Never NULL.
const impact_t *ImpactFX_Material( char chTexture );

// Returns false if nothing was drawn, the caller then uses the engine effect.
// chTexture: CHAR_TEX_* from pm_materials.h, flScale: 1 = pistol bullet,
// flThin: part of the particles to draw, their size stays
bool ImpactFX_Bullet( const float *pos, const float *normal, char chTexture, float flScale, float flThin = 1.0f );

// Sparks and a short glow, n: direction they fly to, flSize: size of the glow, 1 = pistol bullet
void ImpactFX_Sparks( const Vector &org, const Vector &n, int iSparks, const byte *pColor, float flSize );

// Remembers an impact from a server message until the next ImpactFX_DrawQueue. Far or very many
// impacts get fewer particles. bEngineEffect: use the engine effect if ours can't be drawn
void ImpactFX_Queue( const float *pos, const float *normal, char chTexture, float flScale, bool bEngineEffect );

// Draws the remembered impacts, call once per frame before IParticleMan::Update
void ImpactFX_DrawQueue( void );

#endif // IMPACT_FX_H
