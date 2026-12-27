#version 150 compatibility

// Claude Mod: models in the flashlight, same position as the engine
// After a change: mod_reloadshaders

out vec3 modEyePos;		// position relative to the eye

void main()
{
	gl_Position = ftransform();
	gl_TexCoord[0] = gl_TextureMatrix[0] * gl_MultiTexCoord0;
	gl_FrontColor = gl_Color;
	gl_BackColor = gl_Color;

	modEyePos = ( gl_ModelViewMatrix * gl_Vertex ).xyz;
	gl_FogFragCoord = abs( modEyePos.z );
}
