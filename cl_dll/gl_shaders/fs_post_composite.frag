#version 130

// Claude Mod: Last step: waves under water, hits, death, sharpening, bloom, colour correction and vignette, written back to the picture
// After a change: mod_reloadshaders

uniform sampler2D u_Scene;
uniform sampler2D u_Bloom;
uniform float u_BloomAmount;
uniform vec4 u_Grade;	// brightness, contrast, saturation, temperature
uniform vec2 u_Vignette;	// strength, start

// From cl_dll/screen_fx.cpp. 0 = off, then the picture stays exactly the same.
uniform vec2 u_Texel;		// size of a pixel
uniform float u_Sharpen;	// 0 to 1
uniform float u_Water;		// 0 to 2
uniform vec3 u_WaterTint;
uniform vec4 u_WavePhase;
uniform vec4 u_Body;		// hit, shift of colours, little health, death: 0 to 2

#define WAVE_SIZE		0.009	// longest shift in picture heights
#define EDGE_BLUR		0.006	// radius in the corners, in picture heights
#define COLOR_SHIFT		0.007	// colours drift apart in the corners after a hit, part of the picture
#define DEATH_BLUR		0.9		// part of EDGE_BLUR, everywhere

in vec2 v_UV;
out vec4 color;

// The centre stays in place, otherwise the crosshair would not fit any more.
// Nothing moves across the border either, so no edge of the picture gets visible.
vec2 Waves( vec2 uv, float dist )
{
	float aspect = u_Texel.y / u_Texel.x;
	vec2 p = vec2( uv.x * aspect, uv.y );
	vec2 shift;
	shift.x = 0.6 * sin( p.y * 9.0 + u_WavePhase.x ) + 0.4 * sin( p.y * 17.0 - p.x * 5.0 + u_WavePhase.y );
	shift.y = 0.6 * sin( p.x * 8.0 + u_WavePhase.z ) + 0.4 * sin( p.x * 15.0 + p.y * 6.0 - u_WavePhase.w );
	shift.x /= aspect;
	shift *= smoothstep( vec2( 0.0 ), vec2( 0.08 ), min( uv, 1.0 - uv ) );
	return uv + shift * ( WAVE_SIZE * u_Water * smoothstep( 0.02, 0.5, dist ) );
}

vec3 Blur( vec2 uv, float radius )
{
	vec2 r = vec2( radius * u_Texel.x / u_Texel.y, radius );
	vec2 d = r * 0.70710678;
	vec2 h = r * 0.5;
	vec3 c = texture( u_Scene, uv ).rgb * 2.0;
	c += texture( u_Scene, uv + vec2( h.x, 0.0 ) ).rgb + texture( u_Scene, uv - vec2( h.x, 0.0 ) ).rgb;
	c += texture( u_Scene, uv + vec2( 0.0, h.y ) ).rgb + texture( u_Scene, uv - vec2( 0.0, h.y ) ).rgb;
	c += texture( u_Scene, uv + d ).rgb + texture( u_Scene, uv - d ).rgb;
	c += texture( u_Scene, uv + vec2( d.x, -d.y ) ).rgb + texture( u_Scene, uv + vec2( -d.x, d.y ) ).rgb;
	return c / 10.0;
}

// Less where there is hardly room up to black or white. The result never leaves
// the range of the neighbours, so edges get no bright or dark lines.
vec3 Sharpen( vec3 c, vec2 uv, float amount )
{
	vec3 a = texture( u_Scene, uv + vec2( 0.0, u_Texel.y ) ).rgb;
	vec3 b = texture( u_Scene, uv - vec2( 0.0, u_Texel.y ) ).rgb;
	vec3 d = texture( u_Scene, uv + vec2( u_Texel.x, 0.0 ) ).rgb;
	vec3 e = texture( u_Scene, uv - vec2( u_Texel.x, 0.0 ) ).rgb;
	vec3 low = min( c, min( min( a, b ), min( d, e ) ) );
	vec3 high = max( c, max( max( a, b ), max( d, e ) ) );

	vec3 room = sqrt( clamp( min( low, 1.0 - high ) / max( high, 1.0 / 255.0 ), 0.0, 1.0 ) );
	float w = -0.2 * amount * min( room.r, min( room.g, room.b ) );
	return clamp( ( c + ( a + b + d + e ) * w ) / ( 1.0 + 4.0 * w ), low, high );
}

void main()
{
	// Distance is 0 in the centre and 1 in the corners
	float dist = length( v_UV * 2.0 - 1.0 ) * 0.70710678;

	vec2 uv = v_UV;
	float blur = 0.0;
	if ( u_Water > 0.0 )
	{
		uv = Waves( uv, dist );
		blur = min( u_Water, 1.0 ) * smoothstep( 0.25, 0.9, dist );
	}

	blur = max( blur, DEATH_BLUR * min( u_Body.w, 1.0 ) );

	vec3 c = texture( u_Scene, uv ).rgb;
	if ( u_Sharpen > 0.0 )
		c = Sharpen( c, uv, u_Sharpen * ( 1.0 - blur ) );
	if ( blur > 0.0 )
		c = mix( c, Blur( uv, EDGE_BLUR * blur ), min( blur * 4.0, 1.0 ) );

	float edge = smoothstep( 0.2, 1.0, dist );
	if ( u_Body.y > 0.0 )
	{
		// Only towards the centre, so nothing comes from outside of the picture.
		// Adds the difference: starts softly also with sharpening.
		vec2 drift = ( 0.5 - uv ) * ( 2.0 * COLOR_SHIFT * u_Body.y * edge );
		vec3 plain = texture( u_Scene, uv ).rgb;
		c.r = clamp( c.r + texture( u_Scene, uv + drift * 2.0 ).r - plain.r, 0.0, 1.0 );
		c.g = clamp( c.g + texture( u_Scene, uv + drift ).g - plain.g, 0.0, 1.0 );
	}

	// Screen blend, does not burn out
	vec3 bloom = clamp( texture( u_Bloom, uv ).rgb * u_BloomAmount, 0.0, 1.0 );
	c = 1.0 - ( 1.0 - c ) * ( 1.0 - bloom );
	if ( u_Water > 0.0 )
		c *= mix( vec3( 1.0 ), u_WaterTint, u_Water );
	c *= u_Grade.x;
	c = ( c - 0.4 ) * u_Grade.y + 0.4;
	c = mix( vec3( dot( c, vec3( 0.299, 0.587, 0.114 ) ) ), c, u_Grade.z );
	c *= vec3( 1.0 + 0.15 * u_Grade.w, 1.0, 1.0 - 0.15 * u_Grade.w );

	if ( u_Body.x + u_Body.y + u_Body.z + u_Body.w > 0.0 )
	{
		vec4 body = min( u_Body * vec4( 0.55, 0.12, 0.30, 0.90 ), vec4( 0.9, 0.3, 0.6, 1.0 ) );

		// Grey first, so the red of a hit stays visible with little health
		float gray = max( body.z * ( 0.5 + 0.5 * edge ), body.w );
		c = mix( c, vec3( dot( c, vec3( 0.299, 0.587, 0.114 ) ) ), gray );
		c *= mix( vec3( 1.0 ), vec3( 0.80, 0.25, 0.20 ), body.x * edge );
		c *= ( 1.0 - body.y * edge ) * ( 1.0 - body.z * edge );
		c *= 1.0 - body.w * ( 0.45 + 0.35 * edge );
	}

	c *= 1.0 - u_Vignette.x * smoothstep( u_Vignette.y, 1.0, dist );

	// Less than half a colour step of noise, hides banding in dark gradients
	float noise = fract( 52.9829189 * fract( dot( gl_FragCoord.xy, vec2( 0.06711056, 0.00583715 ) ) ) );
	color = vec4( c + ( noise - 0.5 ) * 0.8 / 255.0, 1.0 );
}
