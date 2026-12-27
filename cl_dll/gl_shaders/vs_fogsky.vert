#version 150 compatibility

// Claude Mod: box in front of the sky for the fog. See cl_dll/fog.cpp
// After a change: mod_reloadshaders

uniform vec3 u_Eye;
uniform float u_Box;	// half size

out vec3 v_Direction;

void main()
{
	// Two triangles on each of the six sides
	const vec2 corners[6] = vec2[6]( vec2( -1, -1 ), vec2( 1, -1 ), vec2( 1, 1 ), vec2( -1, -1 ), vec2( 1, 1 ), vec2( -1, 1 ) );
	int side = gl_VertexID / 6;
	vec3 p = vec3( corners[gl_VertexID % 6], ( side & 1 ) == 0 ? 1.0 : -1.0 );
	p = side < 2 ? p : side < 4 ? p.yzx : p.zxy;

	v_Direction = p;
	gl_Position = gl_ProjectionMatrix * gl_ModelViewMatrix * vec4( u_Eye + p * u_Box, 1.0 );
}
