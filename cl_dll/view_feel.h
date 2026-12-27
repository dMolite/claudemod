//=============================================================================
//
// Purpose: Weapon model feel: sway, landing and recoil. Visual only, aim and
// bullets are not affected.
//
//=============================================================================
#ifndef VIEW_FEEL_H
#define VIEW_FEEL_H

struct ref_params_s;
struct cl_entity_s;

// Registers mod_sway and mod_recoil
void ViewFeel_Init( void );

// Moves the finished weapon model, call at the end of V_CalcNormalRefdef
void ViewFeel_Apply( struct ref_params_s *pparams, struct cl_entity_s *view );

// Kicks the weapon model, call from fire events of the local player.
// flBack: units towards the eye, flUp: degrees the muzzle rises
void ViewFeel_Kick( float flBack, float flUp );

#endif // VIEW_FEEL_H
