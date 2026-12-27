#version 130

// Claude Mod: Last step: bloom, colour correction and vignette, written back to the picture
// After a change: mod_reloadshaders

uniform sampler2D u_Scene;
uniform sampler2D u_Bloom;
uniform float u_BloomAmount;
uniform vec4 u_Grade;	// brightness, contrast, saturation, temperature
uniform vec2 u_Vignette;	// strength, start
in vec2 v_UV;
out vec4 color;

void main()
{
	vec3 c = texture( u_Scene, v_UV ).rgb;

	// Screen blend, does not burn out
	vec3 bloom = clamp( texture( u_Bloom, v_UV ).rgb * u_BloomAmount, 0.0, 1.0 );
	c = 1.0 - ( 1.0 - c ) * ( 1.0 - bloom );
	c *= u_Grade.x;
	c = ( c - 0.4 ) * u_Grade.y + 0.4;
	c = mix( vec3( dot( c, vec3( 0.299, 0.587, 0.114 ) ) ), c, u_Grade.z );
	c *= vec3( 1.0 + 0.15 * u_Grade.w, 1.0, 1.0 - 0.15 * u_Grade.w );

	// Distance is 0 in the centre and 1 in the corners
	float dist = length( v_UV * 2.0 - 1.0 ) * 0.70710678;
	c *= 1.0 - u_Vignette.x * smoothstep( u_Vignette.y, 1.0, dist );

	// Less than half a colour step of noise, hides banding in dark gradients
	float noise = fract( 52.9829189 * fract( dot( gl_FragCoord.xy, vec2( 0.06711056, 0.00583715 ) ) ) );
	color = vec4( c + ( noise - 0.5 ) * 0.8 / 255.0, 1.0 );
}
