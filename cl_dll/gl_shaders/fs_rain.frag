#version 150 compatibility

// Claude Mod: falling rain and snow. See cl_dll/rain_fx.cpp
// After a change: mod_reloadshaders

uniform bool u_Snow;

in vec4 v_Color;
in vec2 v_Place;
out vec4 color;

void main()
{
	if ( u_Snow )
	{
		vec2 p = vec2( v_Place.x, v_Place.y * 2.0 - 1.0 );
		color = vec4( v_Color.rgb, v_Color.a * ( 1.0 - smoothstep( 0.25, 1.0, dot( p, p ) ) ) );
		return;
	}

	// Soft edges, the end of the streak fades out
	float shape = ( 1.0 - v_Place.x * v_Place.x ) * smoothstep( 0.0, 0.08, v_Place.y ) * ( 1.0 - v_Place.y );
	color = vec4( v_Color.rgb, v_Color.a * shape * 1.5 );
}
