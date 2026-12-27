#version 130

// Claude Mod: Bloom 3: blur and add to the next bigger level (dual filter)
// After a change: mod_reloadshaders

uniform sampler2D u_Source;
uniform vec2 u_Texel;
in vec2 v_UV;
out vec4 color;

void main()
{
	vec2 h = u_Texel * 0.5;
	vec3 c = texture( u_Source, v_UV + vec2( -2.0 * h.x, 0.0 ) ).rgb;
	c += texture( u_Source, v_UV + vec2( 2.0 * h.x, 0.0 ) ).rgb;
	c += texture( u_Source, v_UV + vec2( 0.0, -2.0 * h.y ) ).rgb;
	c += texture( u_Source, v_UV + vec2( 0.0, 2.0 * h.y ) ).rgb;
	c += texture( u_Source, v_UV + vec2( -h.x, -h.y ) ).rgb * 2.0;
	c += texture( u_Source, v_UV + vec2( h.x, -h.y ) ).rgb * 2.0;
	c += texture( u_Source, v_UV + vec2( -h.x, h.y ) ).rgb * 2.0;
	c += texture( u_Source, v_UV + vec2( h.x, h.y ) ).rgb * 2.0;
	color = vec4( c / 12.0, 1.0 );
}
