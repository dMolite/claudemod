#version 150 compatibility

// Claude Mod: where the rain hits. See cl_dll/rain_fx.cpp
// After a change: mod_reloadshaders

in vec4 v_Color;
in vec2 v_Place;
flat in vec3 v_State;	// age 0 to 1, kind, random
out vec4 color;

float Ring( float dist, float radius, float width )
{
	float d = ( dist - radius ) / width;
	return exp( -d * d );
}

void main()
{
	float age = v_State.x;
	float alpha = 0.0;

	if ( v_State.y < 0.5 )
	{
		// A few drops fly up and fall down again
		for ( int i = 0; i < 5; i++ )
		{
			vec3 r = fract( sin( ( v_State.z + float( i ) ) * vec3( 12.99, 78.23, 37.72 ) ) * 4375.85 );
			vec2 drop = vec2( ( r.x * 2.0 - 1.0 ) * 0.9 * age, ( 0.35 + 0.6 * r.y ) * 4.0 * age * ( 1.0 - age ) );
			vec2 d = ( v_Place - drop ) / ( vec2( 0.075, 0.05 ) * ( 0.6 + 0.6 * r.z ) );
			alpha += exp( -dot( d, d ) );
		}
		alpha = min( alpha, 1.0 ) * 0.6 * ( 1.0 - age * age );
	}
	else if ( v_State.y < 1.5 )
	{
		// Wet spot
		alpha = Ring( length( v_Place ), 0.15 + 0.6 * age, 0.2 ) * 0.30 * ( 1.0 - age );
	}
	else
	{
		// Rings on water, the second one follows
		float dist = length( v_Place );
		float radius = 0.9 * sqrt( age );
		alpha = Ring( dist, radius, 0.05 ) + 0.5 * Ring( dist, radius - 0.25, 0.04 ) * step( 0.25, radius );
		alpha *= 0.38 * ( 1.0 - age ) * ( 1.0 - smoothstep( 0.9, 1.0, dist ) );
	}

	color = vec4( v_Color.rgb, v_Color.a * alpha );
}
