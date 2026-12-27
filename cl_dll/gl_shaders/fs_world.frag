#extension GL_ARB_explicit_uniform_location : require

layout(location = 0) in vec4 inColor;
layout(location = 1) in vec3 modEyePos;   // Claude Mod: position relative to the eye
layout(location = 0) out vec4 color;

//There doesn't seem to be a way for us to get at the fixed-function GL_FOG enabled state, so use a manual uniform
uniform bool fogEnabled;
uniform uint fogMode;	// 0: Linear, 1: Exp, 2: Exp2

#define TEXTURE_ALBEDO 0
#define TEXTURE_ALBEDO_MASK (1 << TEXTURE_ALBEDO)

#define TEXTURE_LIGHTMAP 1
#define TEXTURE_LIGHTMAP_MASK (1 << TEXTURE_LIGHTMAP)

#define TEXTURE_DETAIL 2
#define TEXTURE_DETAIL_MASK (1 << TEXTURE_DETAIL)

#if (TEXTURE_MASK & TEXTURE_ALBEDO_MASK)
layout(binding = 0) uniform sampler2D albedoSampler;
#endif

#if (TEXTURE_MASK & TEXTURE_LIGHTMAP_MASK)
layout(binding = 1) uniform sampler2D lightmapSampler;
#endif

#if (TEXTURE_MASK & TEXTURE_DETAIL_MASK)
layout(binding = 2) uniform sampler2D detailSampler;
#endif

// Claude Mod: light haze in the distance, the flashlight and the fog of the weather, the rest of this file is the original of the engine.
// After a change: mod_reloadshaders
#define HAZE_AMOUNT     0.20                        // most haze far away, 0 = off (original look)
#define HAZE_DENSITY    0.0004                      // higher = haze starts closer
#define HAZE_COLOR      vec3( 0.42, 0.46, 0.50 )

#if ( ( TEXTURE_MASK & TEXTURE_ALBEDO_MASK ) && ( TEXTURE_MASK & TEXTURE_LIGHTMAP_MASK ) )
// Flashlight, filled by the client in cl_dll/world_light.cpp. Eye space.
layout(std140, binding = 12) uniform ModFlashlight
{
    vec3 lampPos;
    float lampBrightness;   // 0 = off
    vec3 lampDir;
    float lampCosOuter;
    vec3 lampColor;
    float lampCosInner;
    float lampFalloff;
    float lampReach;
};

// WorldLight_At in the client has the same formula for models
vec3 Flashlight()
{
    vec3 toLamp = lampPos - modEyePos;
    float dist = max( length( toLamp ), 1.0 );
    toLamp /= dist;

    // Surfaces are flat, so the change of the position gives the normal. It has to face the viewer.
    vec3 normal = cross( dFdx( modEyePos ), dFdy( modEyePos ) );
    normal *= inversesqrt( max( dot( normal, normal ), 1.0e-20 ) );
    if ( dot( normal, modEyePos ) > 0.0 )
        normal = -normal;

    // A bit softer than real, otherwise the floor ahead stays dark
    float facing = dot( normal, toLamp );
    facing = facing > 0.0 ? 0.25 + 0.75 * facing : 0.0;

    float cone = smoothstep( lampCosOuter, lampCosInner, dot( -toLamp, lampDir ) );
    float d = dist / lampFalloff;
    float r = min( dist / lampReach, 1.0 );
    float fade = 1.0 - r * r * r * r;

    return lampColor * ( lampBrightness * facing * cone * fade * fade / ( 1.0 + d * d ) );
}
#endif

// Claude Mod: fog of the weather, filled by cl_dll/fog.cpp
layout(binding = 15) uniform sampler2D modFogMap;
layout(std140, binding = 13) uniform ModFog
{
    vec4 fogToWorld[3];        // from eye space
    vec4 fogGrid;            // corner of the map, cells per unit
};

// How far the view goes through open air. Fog stays out of rooms, see cl_dll/fog_map.cpp:
// for each place of the map two sections that are below the sky.
bool FogOutside( vec3 pos )
{
    ivec2 cell = clamp( ivec2( ( pos.xy - fogGrid.xy ) * fogGrid.z ), ivec2( 0 ), textureSize( modFogMap, 0 ) - 1 );
    vec4 open = texelFetch( modFogMap, cell, 0 );    // two bottoms, two tops
    return any( bvec2( pos.z >= open.x && pos.z <= open.z, pos.z >= open.y && pos.z <= open.w ) );
}

float FogPath( vec3 from, vec3 to )
{
    const int STEPS = 24;
    const int REFINE = 5;
    vec3 dir = to - from;
    float dist = length( dir );
    if ( dist <= gl_Fog.start )
        return 0.0;        // no fog there anyway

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
#if (TEXTURE_MASK & TEXTURE_ALBEDO_MASK)
    vec4 albedo = texture2D(albedoSampler, gl_TexCoord[0].xy);
#endif

#if (TEXTURE_MASK & TEXTURE_LIGHTMAP_MASK)
    // Josh:
    // Magic number from the original overbright code.
    vec3 lightmap = texture2D(lightmapSampler, gl_TexCoord[1].xy).rgb * (128.0f / 192.0f);
#endif

#if ( ( TEXTURE_MASK & TEXTURE_ALBEDO_MASK ) && ( TEXTURE_MASK & TEXTURE_LIGHTMAP_MASK ) )
    // Josh:
    // From the original blend eqn for overbrights.
    vec3 diffuse = albedo.rgb * lightmap.rgb + lightmap.rgb * albedo.rgb;
    if ( lampBrightness > 0.0 )   // Claude Mod
        diffuse += albedo.rgb * Flashlight();
    color = vec4(diffuse.rgb, albedo.a);
#elif ( TEXTURE_MASK & TEXTURE_LIGHTMAP_MASK )
    color = vec4(lightmap.rgb, 1.0f);
#elif ( TEXTURE_MASK & TEXTURE_ALBEDO_MASK )
    color = vec4(albedo.rgb, albedo.a);
#else
    color = vec4(1.0f);
#endif

#if (TEXTURE_MASK & TEXTURE_DETAIL_MASK)
    // Josh:
    // From DetailTexture.cpp -> MODULATE and SCALE * 2
    vec3 detail = texture2D(detailSampler, gl_TexCoord[2].xy).rgb;
    color.rgb = color.rgb * detail * 2.0f;
#endif

    color *= inColor;

    // Claude Mod: only lightmapped surfaces. Unlit ones may be blended additively (glass, effects)
    // and would start to glow. Weaker in the dark. Maps with their own fog keep only that.
#if ( ( TEXTURE_MASK & TEXTURE_ALBEDO_MASK ) && ( TEXTURE_MASK & TEXTURE_LIGHTMAP_MASK ) )
    if ( !fogEnabled )
    {
        float hazeDepth = gl_FogFragCoord * HAZE_DENSITY;
        float haze = HAZE_AMOUNT * ( 1.0 - exp( -hazeDepth * hazeDepth ) );
        float lit = clamp( dot( lightmap, vec3( 0.299, 0.587, 0.114 ) ) * 2.0, 0.15, 1.0 );
        color.rgb = mix( min( color.rgb, 1.0 ), HAZE_COLOR * lit, haze );
    }
#endif
	
    if ( fogEnabled )
    {
        float fogFactor;
        if ( fogMode == 2 ) // Exp2
        {
            // Claude Mod: only the weather uses this mode, with its own formula. Same in fs_model.frag.
            vec3 fogPos = vec4( modEyePos, 1.0 ) * mat3x4( fogToWorld[0], fogToWorld[1], fogToWorld[2] );
            vec3 fogEye = vec3( fogToWorld[0].w, fogToWorld[1].w, fogToWorld[2].w );
            float fogDepth = 2.0 * max( FogPath( fogEye, fogPos ) - gl_Fog.start, 0.0 ) / ( gl_Fog.end - gl_Fog.start );
            fogFactor = exp( -fogDepth * fogDepth );
        }
        else if ( fogMode == 1 )	// Exp
        {
            fogFactor = exp( -gl_Fog.density * gl_FogFragCoord );
        }
        else	// Linear
        {
            fogFactor = ( gl_Fog.end - gl_FogFragCoord ) * gl_Fog.scale;
        }
		
        fogFactor = clamp( fogFactor, 0, 1 );
        color.xyz = mix( gl_Fog.color.xyz, color.xyz, fogFactor );
    }
}
