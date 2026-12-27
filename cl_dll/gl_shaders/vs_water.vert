#version 150 compatibility

// Claude Mod: water surface, on top of the one of the engine. See cl_dll/water_surface.cpp
// After a change: mod_reloadshaders

#extension GL_ARB_explicit_attrib_location : require
layout(location = 0) in vec3 position;

uniform vec3 u_Origin;		// of the entity
uniform float u_WaveScale;	// height of the waves, negative when seen from below
uniform vec2 u_WaveTime;

out vec3 v_World;
out float v_Depth;

float TableSine( float index )
{
	return 8.0 * sin( mod( floor( index ), 256.0 ) * 6.2831853 / 256.0 ) + 8.0;
}

void main()
{
	// Same waves as in the engine
	vec3 pos = position;
	pos.z += u_WaveScale * ( 0.8 * TableSine( pos.x * 5.0 + u_WaveTime.x - pos.y ) + TableSine( pos.x + pos.y + u_WaveTime.y ) );

	v_World = pos + u_Origin;
	vec4 eye = gl_ModelViewMatrix * vec4( v_World, 1.0 );
	v_Depth = abs( eye.z );

	// A bit closer on the same line of sight, so it lies on top of the water of the engine
	eye.xyz *= 0.997;
	gl_Position = gl_ProjectionMatrix * eye;
}
