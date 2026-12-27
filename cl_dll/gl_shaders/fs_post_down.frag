#version 130

// Claude Mod: Bloom 2: blur and shrink to the next smaller level (dual filter)
// After a change: mod_reloadshaders

uniform sampler2D u_Source;
uniform vec2 u_Texel;
in vec2 v_UV;
out vec4 color;

void main()
{
	vec3 c = texture( u_Source, v_UV ).rgb * 4.0;
	c += texture( u_Source, v_UV + u_Texel * vec2( -1.0, -1.0 ) ).rgb;
	c += texture( u_Source, v_UV + u_Texel * vec2(  1.0, -1.0 ) ).rgb;
	c += texture( u_Source, v_UV + u_Texel * vec2( -1.0,  1.0 ) ).rgb;
	c += texture( u_Source, v_UV + u_Texel * vec2(  1.0,  1.0 ) ).rgb;
	color = vec4( c / 8.0, 1.0 );
}
