//=============================================================================
//
// Purpose: Particle shared by the effects of the mod (impact_fx, explosion_fx).
// Include last, particleman.h removes the min and max macros.
//
//=============================================================================
#ifndef MOD_PARTICLE_H
#define MOD_PARTICLE_H

#include "particleman.h"

#define DEG2RAD ( 3.14159265f / 180.0f )

//-----------------------------------------------------------------------------
// The size grows from start to end, brightness fades out. All fields behind
// m_flDrag are extras and off when 0.
//-----------------------------------------------------------------------------
class CModParticle : public CBaseParticle
{
public:
	// Particleman returns NULL when it is full, without noexcept that crashes
	void *operator new( size_t size ) noexcept;
	void operator delete( void * ) {} // memory belongs to Particleman

	virtual void Think( float time );
	virtual void Draw( void );

	void SetLife( float flLife, float flFadeStart );

	float	m_flBorn;
	float	m_flLife;
	float	m_flFadeStart;			// part of the life before fading
	float	m_flLastThink;
	float	m_flStartSize;
	float	m_flEndSize;
	float	m_flStartBrightness;
	float	m_flDrag;				// air resistance per second

	float	m_flRise;				// up speed that is left when the drag has slowed it down
	float	m_flStreak;				// length in seconds of flight, drawn along the flight
	float	m_flFadeIn;				// part of the life until full brightness
	float	m_flPull;				// drawn that part of its size closer to the eye, hides cuts in walls
	float	m_flCool;				// part of the life in which m_vHotColor turns into m_vCoolColor
	Vector	m_vHotColor;
	Vector	m_vCoolColor;
	int		m_iFirstFrame;			// plays m_iPlayFrames frames once in its life
	int		m_iPlayFrames;
	float	m_flTrail;				// size of the smoke it leaves behind
	float	m_flNextTrail;
	bool	m_bBubble;				// disappears outside of water
	float	m_flLength;				// drawn that long along m_vDirection, m_flSize is the width

	// Stays at an attachment of a model, flAhead units in the direction
	void	Follow( const struct cl_entity_s *entity, int iAttachment, const Vector &vecDirection, float flAhead );

private:
	int		m_iFollow;				// index of the entity, FOLLOW_VIEWMODEL or 0
	int		m_iAttachment;
	model_s	*m_pFollowModel;		// gone when the entity changes its model
	Vector	m_vDirection;
	float	m_flAhead;

	bool	UpdateFollow( void );
	void	DrawSprite( Vector *v, int iFrame, float flBrightness );
	void	DrawJet( void );
	void	DrawStreak( void );
	void	DrawPulled( void );
};

// Returns NULL when Particleman is full
CModParticle *ModParticle_New( const char *pszClass, model_s *pSprite, const Vector &org, const Vector &vel, float flSize, float flEndSize, float flBrightness, float flLife, float flFadeStart );

// Tells Particleman the size of our particles, call right after its SetUp
void ModParticle_Register( void );

// Call after every IParticleMan::Update
void ModParticle_Updated( void );

// Particleman crashes if a particle is made before its first Update
bool ModParticle_Ready( void );

// Returns NULL and tells it in the console if the file is missing
model_s *ModParticle_LoadSprite( const char *pszFile );

// Direction of the view model, with sway and recoil
Vector ModParticle_ViewModelForward( void );

float ModParticle_Random( float flMin, float flMax );

// Random direction around the normal, 0 = straight, 1 = flat along the wall
Vector ModParticle_Scatter( const Vector &normal, float flSpread );

// Part of the particles for a place: 1 up to flNear, then fewer, 0 = can't be seen anyway
float ModParticle_ThinByView( const Vector &org, float flNear, float flFar );

// Light of the map at a place, 0 to 1 per color but never below flMin
Vector ModParticle_Light( const Vector &org, float flMin );

#endif // MOD_PARTICLE_H
