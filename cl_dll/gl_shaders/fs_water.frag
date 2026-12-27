#version 150 compatibility

// Claude Mod: what a water surface reflects. The water itself comes from the engine. See cl_dll/water_surface.cpp
// After a change: mod_reloadshaders

#define LOOK_DOWN	0.04	// reflection when looking straight down
#define GRAZING		0.80	// additional reflection at flat angles
#define SLOPE		0.055	// of each ripple

uniform sampler2D u_Picture;	// last frame
uniform mat4 u_LastView;		// world to screen in the last frame
uniform vec3 u_Eye;
uniform float u_Side;			// 1 = seen from above, -1 = from below
uniform float u_Strength;		// 0 to 2
uniform float u_Ripples[8];
uniform int u_FogMode;			// 0: off, 1: linear, 2: exp, 3: exp2, 4: of the weather

in vec3 v_World;
in float v_Depth;
out vec4 color;

// Slope of the surface. Ripples too small for the distance fade out, they would flicker.
vec2 Slope( vec2 pos, float pixel )
{
	const vec3 ripples[8] = vec3[8](	// direction, waves per unit * 2 pi
		vec3( 0.96, 0.28, 0.045 ), vec3( -0.45, 0.89, 0.071 ), vec3( 0.60, -0.80, 0.105 ), vec3( -0.92, -0.39, 0.150 ),
		vec3( 0.20, 0.98, 0.210 ), vec3( 0.84, 0.54, 0.290 ), vec3( -0.71, 0.70, 0.390 ), vec3( 0.37, -0.93, 0.520 ) );

	vec2 slope = vec2( 0.0 );
	for ( int i = 0; i < 8; i++ )
	{
		// Bent by the ripples before, otherwise the pattern would be too regular
		float angle = dot( pos + slope * 60.0, ripples[i].xy ) * ripples[i].z + u_Ripples[i];
		float blurred = pixel * ripples[i].z;
		slope += ripples[i].xy * ( cos( angle ) * SLOPE / ( 1.0 + blurred * blurred * 4.0 ) );
	}
	return slope;
}

// This place in the world in the last picture. a = 0 if it was not visible.
vec4 LastPicture( vec3 pos )
{
	vec4 clip = u_LastView * vec4( pos, 1.0 );
	if ( clip.w <= 1.0 )
		return vec4( 0.0 );

	// A bit past the sides the pixels of the edge are still better than nothing
	vec2 uv = clip.xy / clip.w * 0.5 + 0.5;
	vec2 border = smoothstep( vec2( -0.25, 0.0 ), vec2( 0.0, 0.10 ), min( uv, 1.0 - uv ) );
	uv = clamp( uv, 0.0, 1.0 );

	// Slightly blurred, fine patterns would flicker in the waves
	vec2 r = 2.0 / vec2( textureSize( u_Picture, 0 ) );
	vec3 c = textureLod( u_Picture, uv + vec2( r.x, 0.5 * r.y ), 0.0 ).rgb;
	c += textureLod( u_Picture, uv + vec2( -0.5 * r.x, r.y ), 0.0 ).rgb;
	c += textureLod( u_Picture, uv + vec2( -r.x, -0.5 * r.y ), 0.0 ).rgb;
	c += textureLod( u_Picture, uv + vec2( 0.5 * r.x, -r.y ), 0.0 ).rgb;
	return vec4( c * 0.25, border.x * border.y );
}

uniform sampler2D modFogMap;
layout(std140) uniform ModFog
{
	vec4 fogToWorld[3];		// from eye space
	vec4 fogGrid;			// corner of the map, cells per unit
};

// How far the view goes through open air. Fog stays out of rooms, see cl_dll/fog_map.cpp:
// for each place of the map two sections that are below the sky.
bool FogOutside( vec3 pos )
{
	ivec2 cell = clamp( ivec2( ( pos.xy - fogGrid.xy ) * fogGrid.z ), ivec2( 0 ), textureSize( modFogMap, 0 ) - 1 );
	vec4 open = texelFetch( modFogMap, cell, 0 );	// two bottoms, two tops
	return any( bvec2( pos.z >= open.x && pos.z <= open.z, pos.z >= open.y && pos.z <= open.w ) );
}

float FogPath( vec3 from, vec3 to )
{
	const int STEPS = 24;
	const int REFINE = 5;
	vec3 dir = to - from;
	float dist = length( dir );
	if ( dist <= gl_Fog.start )
		return 0.0;		// no fog there anyway

	float sum = 0.0;
	bool was = FogOutside( from );
	for ( int i = 0; i < STEPS; i++ )
	{
		float first = float( i ) / float( STEPS ), last = float( i + 1 ) / float( STEPS );
		bool now = FogOutside( from + dir * last );
		if ( now == was )
		{
			sum += now ? last - first : 0.0;
			continue;
		}

		// Somewhere in between is the door
		float a = first, b = last;
		for ( int r = 0; r < REFINE; r++ )
		{
			float m = ( a + b ) * 0.5;
			if ( FogOutside( from + dir * m ) == was )
				a = m;
			else
				b = m;
		}
		sum += was ? ( a + b ) * 0.5 - first : last - ( a + b ) * 0.5;
		was = now;
	}
	return sum * dist;
}

void main()
{
	vec2 slope = Slope( v_World.xy, max( length( dFdx( v_World.xy ) ), length( dFdy( v_World.xy ) ) ) );
	vec3 normal = normalize( vec3( -slope, 1.0 ) ) * u_Side;
	vec3 toWater = v_World - u_Eye;
	float dist = length( toWater );
	vec3 ray = toWater / max( dist, 0.001 );

	// Fresnel, a bit wider than real because rooms are seen from close
	float facing = clamp( -dot( ray, normal ), 0.0, 1.0 );
	float fresnel = min( ( LOOK_DOWN + GRAZING * pow( 1.0 - facing, 4.0 ) ) * u_Strength, 0.95 );

	// The depth of the picture is unknown: guess that the room behind is as far away as the water
	vec3 mirrored = reflect( ray, normal );
	mirrored.z = u_Side * max( mirrored.z * u_Side, 0.02 );
	vec4 picture = LastPicture( v_World + mirrored * max( dist, 200.0 ) );

	float fog = 1.0;
	if ( u_FogMode == 1 )
		fog = ( gl_Fog.end - v_Depth ) * gl_Fog.scale;
	else if ( u_FogMode == 2 )
		fog = exp( -gl_Fog.density * v_Depth );
	else if ( u_FogMode == 3 )
		fog = exp( -pow( gl_Fog.density * v_Depth, 2.0 ) );
	else if ( u_FogMode == 4 )
		fog = exp( -pow( 2.0 * max( FogPath( u_Eye, v_World ) - gl_Fog.start, 0.0 ) / ( gl_Fog.end - gl_Fog.start ), 2.0 ) );

	color = vec4( picture.rgb, picture.a * fresnel * clamp( fog, 0.0, 1.0 ) );
}
