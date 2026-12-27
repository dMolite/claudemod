#version 150 compatibility

// Claude Mod: models in the flashlight and in the fog. Light of the engine plus the cone of the lamp.
// Only used while the lamp is on or in fog. After a change: mod_reloadshaders

uniform sampler2D u_Texture;
uniform int u_FogMode;		// 0: off, 1: linear, 2: exp, 3: exp2, 4: of the weather

// Same data as ModFlashlight in fs_world.frag. The name has to be different,
// the client looks for the other one to find the world shader.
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

in vec3 modEyePos;
out vec4 color;

// Same cone and falloff as in fs_world.frag
vec3 Flashlight()
{
	vec3 toLamp = lampPos - modEyePos;
	float dist = max( length( toLamp ), 1.0 );
	toLamp /= dist;

	vec3 normal = cross( dFdx( modEyePos ), dFdy( modEyePos ) );
	normal *= inversesqrt( max( dot( normal, normal ), 1.0e-20 ) );
	if ( dot( normal, modEyePos ) > 0.0 )
		normal = -normal;

	// This normal is the same for a whole triangle: keep the difference between triangles small
	float facing = 0.5 + 0.5 * max( dot( normal, toLamp ), 0.0 );

	float cone = smoothstep( lampCosOuter, lampCosInner, dot( -toLamp, lampDir ) );
	float d = dist / lampFalloff;
	float r = min( dist / lampReach, 1.0 );
	float fade = 1.0 - r * r * r * r;

	return lampColor * ( lampBrightness * facing * cone * fade * fade / ( 1.0 + d * d ) );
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
	vec4 albedo = texture2D( u_Texture, gl_TexCoord[0].xy );
	color = albedo * gl_Color;
	if ( lampBrightness > 0.0 )
		color.rgb += albedo.rgb * Flashlight();

	if ( u_FogMode != 0 )
	{
		float fog = ( gl_Fog.end - gl_FogFragCoord ) * gl_Fog.scale;
		if ( u_FogMode == 2 )
			fog = exp( -gl_Fog.density * gl_FogFragCoord );
		else if ( u_FogMode == 3 )
			fog = exp( -pow( gl_Fog.density * gl_FogFragCoord, 2.0 ) );
		else if ( u_FogMode == 4 )
		{
			vec3 pos = vec4( modEyePos, 1.0 ) * mat3x4( fogToWorld[0], fogToWorld[1], fogToWorld[2] );
			vec3 eye = vec3( fogToWorld[0].w, fogToWorld[1].w, fogToWorld[2].w );
			fog = exp( -pow( 2.0 * max( FogPath( eye, pos ) - gl_Fog.start, 0.0 ) / ( gl_Fog.end - gl_Fog.start ), 2.0 ) );
		}

		color.rgb = mix( gl_Fog.color.rgb, min( color.rgb, 1.0 ), clamp( fog, 0.0, 1.0 ) );
	}
}
