#extension GL_ARB_explicit_uniform_location : require

layout(location = 0) in vec4 inColor;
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

// ---------------------------------------------------------------------------
// Claude Mod: industrial look. Change the numbers, then run gl_reloadshaders.
// ---------------------------------------------------------------------------
#define LOOK_ENABLED        1                           // 0 = original look
#define LOOK_KNEE           0.65                        // bright parts are softened above this (0..0.99)
#define LOOK_CONTRAST       0.25                        // 0 = off, 1 = strong
#define LOOK_SHADOW_TINT    vec3( 0.90, 0.98, 1.10 )    // cool shadows, 1 1 1 = neutral
#define LOOK_LIGHT_TINT     vec3( 1.06, 1.01, 0.92 )    // warm lights, 1 1 1 = neutral
#define LOOK_HAZE_AMOUNT    0.20                        // most haze far away, 0 = off
#define LOOK_HAZE_DENSITY   0.0004                      // higher = haze starts closer
#define LOOK_HAZE_COLOR     vec3( 0.42, 0.46, 0.50 )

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

    // Claude Mod: only lightmapped surfaces. Unlit ones may be blended
    // additively (glass, effects) and would start to glow.
#if ( LOOK_ENABLED && ( TEXTURE_MASK & TEXTURE_ALBEDO_MASK ) && ( TEXTURE_MASK & TEXTURE_LIGHTMAP_MASK ) )
    {
        const vec3 lumWeights = vec3( 0.299, 0.587, 0.114 );

        // Soft shoulder instead of hard clipping
        vec3 over = max( color.rgb - LOOK_KNEE, 0.0 ) / ( 1.0 - LOOK_KNEE );
        vec3 c = min( color.rgb, vec3( LOOK_KNEE ) ) + ( 1.0 - LOOK_KNEE ) * ( 1.0 - exp( -over ) );

        // Contrast
        c = mix( c, c * c * ( 3.0 - 2.0 * c ), LOOK_CONTRAST );

        // Cool shadows, warm lights
        c *= mix( LOOK_SHADOW_TINT, LOOK_LIGHT_TINT, smoothstep( 0.05, 0.65, dot( c, lumWeights ) ) );

        // Haze, weaker in the dark. Maps with their own fog keep only that.
        if ( !fogEnabled )
        {
            float d = gl_FogFragCoord * LOOK_HAZE_DENSITY;
            float haze = LOOK_HAZE_AMOUNT * ( 1.0 - exp( -d * d ) );
            float lit = clamp( dot( lightmap, lumWeights ) * 2.0, 0.15, 1.0 );
            c = mix( c, LOOK_HAZE_COLOR * lit, haze );
        }

        color.rgb = c;
    }
#endif
	
    if ( fogEnabled )
    {
        float fogFactor;
        if ( fogMode == 2 ) // Exp2
        {
            fogFactor = exp( -pow( gl_Fog.density * gl_FogFragCoord, 2.0 ) );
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
