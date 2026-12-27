#version 150 compatibility

// Claude Mod: models in the flashlight. Light of the engine plus the cone of the lamp.
// Only used while the lamp is on. After a change: mod_reloadshaders

uniform sampler2D u_Texture;
uniform int u_FogMode;		// 0: off, 1: linear, 2: exp, 3: exp2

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

void main()
{
	vec4 albedo = texture2D( u_Texture, gl_TexCoord[0].xy );
	color = albedo * gl_Color;
	color.rgb += albedo.rgb * Flashlight();

	if ( u_FogMode != 0 )
	{
		float fog = ( gl_Fog.end - gl_FogFragCoord ) * gl_Fog.scale;
		if ( u_FogMode == 2 )
			fog = exp( -gl_Fog.density * gl_FogFragCoord );
		else if ( u_FogMode == 3 )
			fog = exp( -pow( gl_Fog.density * gl_FogFragCoord, 2.0 ) );

		color.rgb = mix( gl_Fog.color.rgb, min( color.rgb, 1.0 ), clamp( fog, 0.0, 1.0 ) );
	}
}
