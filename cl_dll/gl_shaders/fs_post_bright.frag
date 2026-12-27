#version 130

// Claude Mod: Bloom 1: half size, only what is brighter than the threshold. White stays 1.
// After a change: mod_reloadshaders

uniform sampler2D u_Source;
uniform float u_Threshold;
in vec2 v_UV;
out vec4 color;

void main()
{
	vec3 c = texture( u_Source, v_UV ).rgb;
	float level = max( c.r, max( c.g, c.b ) );
	float amount = smoothstep( u_Threshold, 1.0, level );
	color = vec4( c * amount, 1.0 );
}
