#version 130

// Claude Mod: One triangle that covers the whole viewport, needs no vertex buffer
// After a change: mod_reloadshaders

out vec2 v_UV;

void main()
{
	v_UV = vec2( gl_VertexID == 1 ? 2.0 : 0.0, gl_VertexID == 2 ? 2.0 : 0.0 );
	gl_Position = vec4( v_UV * 2.0 - 1.0, 0.0, 1.0 );
}
