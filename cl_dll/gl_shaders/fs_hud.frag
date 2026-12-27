#version 130

// Claude Mod: Shapes of the HUD, drawn from formulas so they are sharp in every resolution
// After a change: mod_reloadshaders

uniform sampler2D u_Glyphs;
uniform int u_Shape;	// see the SHAPE_ values in hud_modern.cpp
uniform vec4 u_Rect;
uniform vec4 u_Color;
uniform float u_Radius;
uniform vec2 u_Arc;		// direction (0 = up, clockwise) and half width in radians, or see hit mark and train
uniform float u_Soft;	// width of the edge in pixels

in vec2 v_Pixel;
in vec2 v_UV;
out vec4 color;

float box( vec2 p, vec2 halfSize, float r )
{
	vec2 q = abs( p ) - halfSize + r;
	return length( max( q, 0.0 ) ) + min( max( q.x, q.y ), 0.0 ) - r;
}

// Capsule from a to b
float seg( vec2 p, vec2 a, vec2 b, float r )
{
	vec2 pa = p - a, ba = b - a;
	return length( pa - ba * clamp( dot( pa, ba ) / dot( ba, ba ), 0.0, 1.0 ) ) - r;
}

// Triangle, corners clockwise on the screen
float tri( vec2 p, vec2 a, vec2 b, vec2 c )
{
	vec2 n0 = normalize( vec2( b.y - a.y, a.x - b.x ) );
	vec2 n1 = normalize( vec2( c.y - b.y, b.x - c.x ) );
	vec2 n2 = normalize( vec2( a.y - c.y, c.x - a.x ) );
	return max( dot( p - a, n0 ), max( dot( p - b, n1 ), dot( p - c, n2 ) ) );
}

// Ammo symbols in a square from -1 to 1, y points down
float ammo( int icon, vec2 p )
{
	vec2 m = vec2( abs( p.x ), p.y );	// both halves the same

	if ( icon == 1 )	// shotgun shell
	{
		float hull = box( p - vec2( 0.0, -0.3 ), vec2( 0.4, 0.66 ), 0.1 );
		float brass = min( box( p - vec2( 0.0, 0.68 ), vec2( 0.4, 0.2 ), 0.02 ), box( p - vec2( 0.0, 0.92 ), vec2( 0.5, 0.07 ), 0.02 ) );
		return min( hull, brass );
	}
	if ( icon == 2 )	// crossbow bolt, lying diagonal
	{
		p = vec2( p.x + p.y, p.y - p.x ) * 0.7071;
		m = vec2( abs( p.x ), p.y );
		float d = seg( p, vec2( 0.0, -0.7 ), vec2( 0.0, 1.05 ), 0.075 );
		d = min( d, tri( p, vec2( 0.0, -1.25 ), vec2( 0.27, -0.6 ), vec2( -0.27, -0.6 ) ) );
		d = min( d, seg( m, vec2( 0.0, 0.5 ), vec2( 0.27, 0.8 ), 0.06 ) );
		return min( d, seg( m, vec2( 0.0, 0.8 ), vec2( 0.27, 1.1 ), 0.06 ) );
	}
	if ( icon == 3 )	// rocket
	{
		float t = clamp( ( p.y + 1.0 ) / 0.6, 0.0, 1.0 );
		float d = max( m.x - 0.28 * sqrt( t ), max( -1.0 - p.y, p.y - 0.62 ) );
		d = min( d, tri( m, vec2( 0.26, 0.05 ), vec2( 0.68, 0.8 ), vec2( 0.26, 0.6 ) ) );
		return min( d, box( p - vec2( 0.0, 0.85 ), vec2( 0.17, 0.11 ), 0.03 ) );
	}
	if ( icon == 4 )	// lightning
	{
		float a = tri( p, vec2( 0.3, -1.0 ), vec2( 0.12, 0.18 ), vec2( -0.62, 0.18 ) );
		float b = tri( p, vec2( 0.62, -0.18 ), vec2( -0.3, 1.0 ), vec2( -0.12, -0.18 ) );
		return min( a, b );
	}
	if ( icon == 5 )	// hornet
	{
		float d = length( p - vec2( 0.0, -0.62 ) ) - 0.24;
		d = min( d, seg( p, vec2( 0.0, -0.15 ), vec2( 0.0, 0.3 ), 0.23 ) );
		d = min( d, tri( p, vec2( 0.23, 0.32 ), vec2( 0.0, 1.0 ), vec2( -0.23, 0.32 ) ) );
		return min( d, seg( m, vec2( 0.42, -0.2 ), vec2( 0.8, 0.4 ), 0.15 ) );
	}
	if ( icon == 6 )	// hand grenade
	{
		vec2 q = p - vec2( 0.0, 0.34 );
		float d = ( length( q / vec2( 0.56, 0.64 ) ) - 1.0 ) * 0.56;
		d = min( d, box( p - vec2( 0.0, -0.52 ), vec2( 0.22, 0.16 ), 0.04 ) );
		d = min( d, seg( p, vec2( 0.1, -0.78 ), vec2( 0.5, -0.68 ), 0.09 ) );
		d = min( d, seg( p, vec2( 0.5, -0.68 ), vec2( 0.76, 0.0 ), 0.09 ) );
		return min( d, abs( length( p - vec2( -0.5, -0.66 ) ) - 0.2 ) - 0.06 );
	}
	if ( icon == 7 )	// satchel and tripmine: charge with a lamp
	{
		float d = box( p - vec2( 0.0, 0.22 ), vec2( 0.85, 0.6 ), 0.14 );
		d = max( d, 0.24 - length( p - vec2( 0.0, 0.22 ) ) );
		d = min( d, length( p - vec2( 0.0, 0.22 ) ) - 0.11 );
		return min( d, seg( p, vec2( 0.55, -0.4 ), vec2( 0.55, -0.92 ), 0.07 ) );
	}
						// snark
	float d = ( length( ( p - vec2( 0.0, 0.05 ) ) / vec2( 0.46, 0.56 ) ) - 1.0 ) * 0.46;
	d = max( d, 0.17 - length( p - vec2( 0.0, -0.16 ) ) );
	d = min( d, seg( m, vec2( 0.38, -0.12 ), vec2( 0.86, -0.52 ), 0.07 ) );
	d = min( d, seg( m, vec2( 0.42, 0.14 ), vec2( 0.92, 0.2 ), 0.07 ) );
	return min( d, seg( m, vec2( 0.32, 0.4 ), vec2( 0.72, 0.86 ), 0.07 ) );
}

// Repeats the shape around the centre, the result points along +y
vec2 fold( vec2 p, float count )
{
	float part = 6.2831853 / count;
	float a = mod( atan( p.x, -p.y ) + part * 0.5, part ) - part * 0.5;
	return length( p ) * vec2( sin( a ), cos( a ) );
}

// Narrow at the top, round at the bottom, for drops and flames. y from -1 to 1
float drop( vec2 p )
{
	float t = clamp( ( p.y + 1.0 ) * 0.5, 0.0, 1.0 );
	return max( ( abs( p.x ) - 1.63 * pow( t, 1.2 ) * pow( 1.0 - t, 0.45 ) ) * 0.8, abs( p.y ) - 1.0 );
}

// Kinds of damage in the order of giDmgFlags, square from -1 to 1
float damage( int icon, vec2 p )
{
	vec2 m = vec2( abs( p.x ), p.y );

	if ( icon == 0 )	// poison: biohazard
	{
		float horns = 1e3, holes = 1e3;
		for ( int i = 0; i < 3; i++ )
		{
			float a = float( i ) * 2.0943951;
			vec2 q = vec2( cos( a ) * p.x - sin( a ) * p.y, sin( a ) * p.x + cos( a ) * p.y );
			float inner = length( q - vec2( 0.0, -0.6 ) ) - 0.4;
			horns = min( horns, max( length( q - vec2( 0.0, -0.46 ) ) - 0.5, -inner ) );
			holes = min( holes, inner );
		}
		float d = max( horns, 0.13 - length( p ) );
		float ring = abs( length( p ) - 0.5 ) - 0.075;
		return min( d, max( ring, 0.07 - abs( holes ) ) );
	}
	if ( icon == 1 )	// acid: drop eats a hole
	{
		float d = drop( ( p - vec2( 0.0, -0.38 ) ) / 0.6 ) * 0.6;
		float plate = box( p - vec2( 0.0, 0.72 ), vec2( 0.95, 0.24 ), 0.04 );
		plate = max( plate, 0.4 - length( p - vec2( 0.0, 0.42 ) ) );
		plate = max( plate, 0.17 - length( p - vec2( -0.42, 0.55 ) ) );
		return min( d, max( plate, 0.14 - length( p - vec2( 0.45, 0.6 ) ) ) );
	}
	if ( icon == 2 )	// cold: snowflake
	{
		vec2 q = fold( p, 6.0 );
		q.x = abs( q.x );
		float d = seg( q, vec2( 0.0, 0.0 ), vec2( 0.0, 0.92 ), 0.07 );
		return min( d, seg( q, vec2( 0.0, 0.5 ), vec2( 0.25, 0.74 ), 0.06 ) );
	}
	if ( icon == 3 )	// drowning: O2
	{
		vec2 q = p - vec2( -0.27, -0.1 );
		float d = abs( length( q / vec2( 0.56, 0.72 ) ) - 1.0 ) * 0.6 - 0.11;
		d = min( d, seg( p, vec2( 0.5, 0.4 ), vec2( 0.58, 0.29 ), 0.065 ) );
		d = min( d, seg( p, vec2( 0.58, 0.29 ), vec2( 0.76, 0.29 ), 0.065 ) );
		d = min( d, seg( p, vec2( 0.76, 0.29 ), vec2( 0.84, 0.42 ), 0.065 ) );
		d = min( d, seg( p, vec2( 0.84, 0.42 ), vec2( 0.5, 0.88 ), 0.065 ) );
		return min( d, seg( p, vec2( 0.5, 0.88 ), vec2( 0.9, 0.88 ), 0.065 ) );
	}
	if ( icon == 4 )	// heat: flame
	{
		vec2 q = vec2( p.x + 0.16 * sin( p.y * 4.2 ) * ( 1.0 - p.y ) * 0.6, p.y );
		float d = drop( q );
		d = min( d, drop( ( p - vec2( -0.5, 0.1 ) ) / vec2( 0.36, 0.55 ) ) * 0.36 );
		d = min( d, drop( ( p - vec2( 0.52, 0.2 ) ) / vec2( 0.34, 0.5 ) ) * 0.34 );
		return max( d, -drop( ( p - vec2( 0.03, 0.55 ) ) / vec2( 0.46, 0.42 ) ) * 0.42 );
	}
	if ( icon == 5 )	// nerve gas: mask
	{
		float d = ( length( ( p - vec2( 0.0, -0.17 ) ) / vec2( 0.74, 0.8 ) ) - 1.0 ) * 0.74;
		d = max( d, 0.25 - length( m - vec2( 0.34, -0.2 ) ) );
		d = max( d, 0.42 - length( p - vec2( 0.0, 0.56 ) ) );
		float canister = length( p - vec2( 0.0, 0.6 ) ) - 0.34;
		canister = max( canister, 0.045 - abs( abs( p.y - 0.6 ) - 0.1 ) + max( m.x - 0.2, 0.0 ) * -1.0 );
		return min( d, canister );
	}
	if ( icon == 6 )	// radiation
	{
		float r = length( p );
		vec2 q = fold( p, 3.0 );
		float d = max( abs( q.x ) * 0.866 - q.y * 0.5, max( 0.32 - r, r - 0.96 ) );
		return min( d, r - 0.18 );
	}
						// electric shock: warning sign
	float d = tri( p, vec2( 0.0, -1.0 ), vec2( 1.08, 0.85 ), vec2( -1.08, 0.85 ) );
	return min( abs( d + 0.07 ) - 0.07, ammo( 4, ( p - vec2( 0.0, 0.26 ) ) / 0.46 ) * 0.46 );
}

float flashlight( vec2 p, bool on )
{
	float d = box( p - vec2( -0.56, 0.0 ), vec2( 0.42, 0.19 ), 0.06 );
	float cone = mix( 0.19, 0.4, clamp( ( p.x + 0.12 ) / 0.34, 0.0, 1.0 ) );
	d = min( d, max( abs( p.y ) - cone, abs( p.x - 0.07 ) - 0.21 ) );
	if ( on )
	{
		vec2 m = vec2( p.x, abs( p.y ) );
		d = min( d, seg( m, vec2( 0.48, 0.0 ), vec2( 0.93, 0.0 ), 0.07 ) );
		d = min( d, seg( m, vec2( 0.44, 0.32 ), vec2( 0.82, 0.62 ), 0.07 ) );
	}
	return d;
}

void main()
{
	vec2 size = u_Rect.zw;
	vec2 p = v_Pixel - size * 0.5;
	float d = 0.0;
	float alpha = 1.0;

	if ( u_Shape == 0 )			// text
	{
		color = vec4( u_Color.rgb, u_Color.a * texture( u_Glyphs, v_UV ).r );
		return;
	}
	else if ( u_Shape == 1 )	// rounded box
	{
		d = box( p, size * 0.5, u_Radius );
	}
	else if ( u_Shape == 2 )	// medical cross
	{
		vec2 arm = vec2( size.x * 0.5, size.y * 0.17 );
		d = min( box( p, arm, u_Radius ), box( p, arm.yx, u_Radius ) );
	}
	else if ( u_Shape == 3 )	// shield
	{
		vec2 q = vec2( abs( p.x ), p.y ) / ( size * 0.5 );
		float side = 0.84 * ( q.y < 0.0 ? 1.0 : sqrt( max( 0.0, 1.0 - q.y * q.y ) ) );
		float top = -0.8 - 0.2 * ( 1.0 - min( q.x / 0.84, 1.0 ) );
		d = max( q.x - side, max( top - q.y, q.y - 1.0 ) ) * size.x * 0.5;
	}
	else if ( u_Shape == 30 )	// arc that points to an attacker
	{
		float a = abs( mod( atan( p.x, -p.y ) - u_Arc.x + 3.1415927, 6.2831853 ) - 3.1415927 ) / u_Arc.y;
		float thick = u_Radius * ( u_Arc.y > 3.0 ? 0.6 : 1.0 - a * a );
		d = abs( length( p ) - size.x * 0.5 + u_Radius ) - thick;
		if ( a >= 1.0 )
			d = u_Soft;
	}
	else if ( u_Shape == 33 )	// hit mark: four strokes, u_Arc is start and end
	{
		d = seg( abs( p ), vec2( u_Arc.x ), vec2( u_Arc.y ), u_Radius );
	}
	else if ( u_Shape == 34 )	// arrow of the train display, u_Arc.x is 1 for up and -1 for down
	{
		vec2 edge = size * 0.5 - u_Radius;
		d = seg( vec2( abs( p.x ), p.y * u_Arc.x ), vec2( 0.0, -edge.y ), edge, u_Radius );
	}
	else if ( u_Shape > 30 )
	{
		d = flashlight( p / ( size.y * 0.5 ), u_Shape == 32 ) * size.y * 0.5;
	}
	else if ( u_Shape >= 20 )
	{
		d = damage( u_Shape - 20, p / ( size.y * 0.5 ) ) * size.y * 0.5;
	}
	else if ( u_Shape > 4 )		// ammo symbols
	{
		d = ammo( u_Shape - 4, p / ( size.y * 0.5 ) ) * size.y * 0.5;
	}
	else						// cartridge
	{
		float halfWidth = size.x * 0.5;
		float tip = -size.y * 0.5 + size.y * 0.42;
		vec2 q = vec2( abs( p.x ), p.y );
		// Pointed bullet above, case with a small gap below
		float t = clamp( ( p.y + size.y * 0.5 ) / ( size.y * 0.42 ), 0.0, 1.0 );
		float bullet = max( q.x - halfWidth * 0.82 * sqrt( t ), max( p.y - tip, -size.y * 0.5 - p.y ) );
		float gap = size.y * 0.07;
		float brass = max( q.x - halfWidth, max( tip + gap - p.y, p.y - size.y * 0.5 ) );
		d = min( bullet, brass );
	}

	alpha = clamp( 0.5 - d / u_Soft, 0.0, 1.0 );
	color = vec4( u_Color.rgb, u_Color.a * alpha * alpha * ( 3.0 - 2.0 * alpha ) );
}
