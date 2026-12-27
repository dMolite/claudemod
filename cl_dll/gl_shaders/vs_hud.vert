#version 130

// Claude Mod: One rectangle of the HUD, given in pixels from the top left corner
// After a change: mod_reloadshaders

uniform vec4 u_Rect;	// x, y, width, height
uniform vec4 u_TexRect;	// left, top, right, bottom
uniform vec2 u_Screen;
uniform float u_Grow;	// extra pixels around the shape for soft edges

out vec2 v_Pixel;	// from the top left corner of the rectangle
out vec2 v_UV;

void main()
{
	vec2 corner = vec2( gl_VertexID & 1, gl_VertexID >> 1 );
	v_Pixel = corner * ( u_Rect.zw + 2.0 * u_Grow ) - u_Grow;
	v_UV = mix( u_TexRect.xy, u_TexRect.zw, corner );
	vec2 pos = ( u_Rect.xy + v_Pixel ) / u_Screen;
	gl_Position = vec4( pos.x * 2.0 - 1.0, 1.0 - pos.y * 2.0, 0.0, 1.0 );
}
