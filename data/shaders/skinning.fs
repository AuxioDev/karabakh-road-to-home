#version 330

// Input vertex attributes (from vertex shader)
in vec2 fragTexCoord;
in vec4 fragColor;

// Output fragment color
out vec4 finalColor;

uniform sampler2D texture0;
uniform vec4 colDiffuse;

void main()
{
    vec4 texelColor = texture(texture0, fragTexCoord);
    // Ignore vertex colors (fragColor): ripped GLB models often carry zero/black
    // vertex colors that would make the mesh invisible when multiplied through.
    // Tinting is handled entirely by colDiffuse (set from the DrawModel tint arg).
    finalColor = texelColor*colDiffuse;
}
