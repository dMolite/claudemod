#version 130

// Claude Mod: Shapes of the HUD, drawn from formulas so they are sharp in every resolution
// After a change: mod_reloadshaders

uniform sampler2D u_Glyphs;
uniform int u_Shape;	// see the SHAPE_ values in hud_modern.cpp
uniform vec4 u_Rect;
uniform vec4 u_Color;
uniform float u_Radius;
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
