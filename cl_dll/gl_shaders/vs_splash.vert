#version 150 compatibility

// Claude Mod: where the rain hits. See cl_dll/rain_fx.cpp
// After a change: mod_reloadshaders

#extension GL_ARB_explicit_attrib_location : require
layout(location = 0) in vec3 position;
layout(location = 1) in vec2 place;
layout(location = 2) in vec3 state;	// age 0 to 1, kind, random

uniform vec3 u_Light;
uniform float u_Range;
uniform bool u_Fog;

// Same data as in fs_model.frag
layout(std140) uniform ModModelLight
{
	vec3 lampPos;
	float lampBrightness;
	vec3 lampDir;
	float lampCosOuter;
	vec3 lampColor;
	float lampCosInner;
	float lampFalloff;
	float lampReach;
};

out vec4 v_Color;
out vec2 v_Place;
flat out vec3 v_State;

vec3 Flashlight( vec3 pos )
{
	vec3 toLamp = lampPos - pos;
	float dist = max( length( toLamp ), 1.0 );
	float cone = smoothstep( lampCosOuter, lampCosInner, dot( -toLamp / dist, lampDir ) );
	float d = dist / lampFalloff;
	float r = min( dist / lampReach, 1.0 );
	float fade = 1.0 - r * r * r * r;
	return lampColor * ( lampBrightness * cone * fade * fade / ( 1.0 + d * d ) );
}

void main()
{
	vec4 eye = gl_ModelViewMatrix * vec4( position, 1.0 );
	vec3 light = u_Light * 1.1 + vec3( 0.07, 0.075, 0.08 );
	if ( lampBrightness > 0.0 )
		light += Flashlight( eye.xyz ) * 0.8;

	v_Color = vec4( min( light * vec3( 0.90, 0.96, 1.0 ), 1.0 ), 1.0 - smoothstep( 0.6, 1.0, length( eye.xyz ) / u_Range ) );
	if ( u_Fog )
		v_Color.a *= exp( -pow( 2.0 * max( length( eye.xyz ) - gl_Fog.start, 0.0 ) / ( gl_Fog.end - gl_Fog.start ), 2.0 ) );
	v_Place = place;
	v_State = state;

	// A bit closer on the same line of sight, so it lies on top of the ground
	eye.xyz *= 0.998;
	gl_Position = gl_ProjectionMatrix * eye;
}
