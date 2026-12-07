#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
uniform mat4 mvp;
uniform mat4 matModel;
out vec2 fragTexCoord;
out vec3 fragPos;

void main()
{
    fragTexCoord = vertexTexCoord;
    fragPos      = vec3(matModel*vec4(vertexPosition, 1.0));
    gl_Position  = mvp*vec4(vertexPosition, 1.0);
}
