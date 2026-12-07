#version 330
// Immediate-mode geometry: rlgl has already put it in world space.
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexColor;
uniform mat4 mvp;
out vec2 fragTexCoord;
out vec4 fragColor;
out vec3 fragPos;

void main()
{
    fragTexCoord = vertexTexCoord;
    fragColor    = vertexColor;
    fragPos      = vertexPosition;
    gl_Position  = mvp*vec4(vertexPosition, 1.0);
}
