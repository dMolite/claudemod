#version 150 compatibility

// Claude Mod: falling rain and snow. See cl_dll/rain_fx.cpp
// After a change: mod_reloadshaders

#extension GL_ARB_explicit_attrib_location : require
layout(location = 0) in vec4 seed;	// the same for all six corners of a drop

#define GRID	256
#define CELL	8.0
#define SPEEDS	4

uniform sampler2D u_Grid;		// for each place: where the rain ends and where it starts
uniform vec3 u_Eye;
uniform vec3 u_Box;				// size
uniform vec3 u_Offset[SPEEDS];	// how far the drops have moved, in boxes
uniform vec2 u_Slope;			// sideways per unit of height
uniform vec3 u_Drop;			// width, length, alpha. Snow: length = how far a flake swings
uniform vec3 u_Light;
uniform bool u_Snow;
uniform float u_Time;
uniform bool u_Fog;
uniform float u_Pixel;			// size of a pixel at distance 1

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
out vec2 v_Place;	// across -1 to 1, along 0 (tip) to 1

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
	const vec2 corners[6] = vec2[6]( vec2( -1, 0 ), vec2( 1, 0 ), vec2( 1, 1 ), vec2( -1, 0 ), vec2( 1, 1 ), vec2( -1, 1 ) );
	v_Place = corners[gl_VertexID % 6];
	v_Color = vec4( 0.0 );
	gl_Position = vec4( 0.0, 0.0, 2.0, 1.0 );	// outside, not drawn

	vec3 local = fract( seed.xyz + u_Offset[int( seed.w * SPEEDS )] ) - 0.5;
	vec3 tip = u_Eye + local * u_Box;
	if ( u_Snow )
	{
		// Two swings of different speed, no two flakes do the same. Before the look at the
		// grid, so that no flake swings through a wall.
		vec3 phase = 6.2832 * fract( seed.xyz * vec3( 91.0, 57.0, 73.0 ) );
		float pace = 0.6 + 0.8 * fract( seed.w * 53.0 );
		tip.xy += u_Drop.y * ( vec2( sin( u_Time * pace + phase.x ), cos( u_Time * pace * 0.8 + phase.y ) )
			+ 0.4 * vec2( sin( u_Time * pace * 2.3 + phase.z ), cos( u_Time * pace * 2.7 + phase.x ) ) );
		tip.z += u_Drop.y * 0.3 * sin( u_Time * pace * 1.7 + phase.y );
	}

	// Is this place open? The strictest of the four cells around, so that nothing comes through walls.
	vec2 place = ( tip.xy - u_Slope * tip.z ) / CELL;
	vec2 center = ( u_Eye.xy - u_Slope * u_Eye.z ) / CELL;
	if ( any( greaterThan( abs( place - center ), vec2( GRID / 2 - 2 ) ) ) )
		return;
	ivec2 cell = ivec2( floor( place - 0.5 ) );
	vec2 a = texelFetch( u_Grid, cell & ( GRID - 1 ), 0 ).xy;
	vec2 b = texelFetch( u_Grid, ( cell + ivec2( 1, 0 ) ) & ( GRID - 1 ), 0 ).xy;
	vec2 c = texelFetch( u_Grid, ( cell + ivec2( 0, 1 ) ) & ( GRID - 1 ), 0 ).xy;
	vec2 d = texelFetch( u_Grid, ( cell + ivec2( 1, 1 ) ) & ( GRID - 1 ), 0 ).xy;
	float bottom = max( max( a.x, b.x ), max( c.x, d.x ) );
	float top = min( min( a.y, b.y ), min( c.y, d.y ) );
	if ( tip.z < bottom || tip.z > top )
		return;

	vec3 up = normalize( vec3( u_Slope, 1.0 ) );
	float size = fract( seed.w * 37.0 );
	size = u_Snow ? 0.5 + size * size : 0.7 + 0.6 * size;
	vec3 pos = tip;
	vec3 toDrop = tip - u_Eye;
	float dist = length( toDrop );
	vec3 side = cross( up, toDrop );
	side /= max( length( side ), 0.001 );

	// Never thinner than a pixel, that would flicker. More transparent instead.
	float width = u_Drop.x * size;
	float drawn = max( width, u_Pixel * dist );
	pos += side * ( drawn * 0.5 * v_Place.x );
	if ( u_Snow )
	{
		up = normalize( cross( toDrop, side ) );
		pos += up * ( drawn * ( v_Place.y - 0.5 ) );
	}
	else
		pos += up * ( u_Drop.y * size * v_Place.y );

	float alpha = u_Drop.z * min( width / drawn * 1.6, 1.0 );
	alpha *= u_Snow ? smoothstep( 25.0, 80.0, dist ) : smoothstep( 20.0, 70.0, dist );
	alpha *= 1.0 - smoothstep( 0.35, 0.5, max( length( local.xy ), abs( local.z ) ) );

	// Rain is outside and close, no need to look for rooms as in fs_world.frag
	if ( u_Fog )
		alpha *= exp( -pow( 2.0 * max( dist - gl_Fog.start, 0.0 ) / ( gl_Fog.end - gl_Fog.start ), 2.0 ) );

	vec4 eye = gl_ModelViewMatrix * vec4( pos, 1.0 );
	vec3 light = u_Light * 1.1 + vec3( 0.07, 0.075, 0.08 );
	if ( lampBrightness > 0.0 )
		light += Flashlight( eye.xyz ) * 0.8;

	if ( u_Snow )
		light *= 1.3;
	v_Color = vec4( min( light * vec3( 0.90, 0.96, 1.0 ), 1.0 ), alpha );
	gl_Position = gl_ProjectionMatrix * eye;
}
