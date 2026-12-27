#version 150 compatibility

// Claude Mod: fog in front of the sky. See cl_dll/fog.cpp
// After a change: mod_reloadshaders

#define LAYER	1500.0	// the fog is that high: dense at the horizon, thinner above the head

uniform vec3 u_Color;
uniform vec2 u_Fog;		// start and end

in vec3 v_Direction;
out vec4 color;

void main()
{
	float up = normalize( v_Direction ).z;
	float dist = LAYER / max( up, 0.0001 );
	float fog = 2.0 * max( dist - u_Fog.x, 0.0 ) / ( u_Fog.y - u_Fog.x );
	color = vec4( u_Color, 1.0 - exp( -fog * fog ) );
}
