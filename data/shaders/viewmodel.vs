#version 330
// lit_skin.vs for the view model.
#define MAX_BONE_NUM 128
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexBoneIds;
in vec4 vertexBoneWeights;
uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 boneMatrices[MAX_BONE_NUM];
out vec2 fragTexCoord;
out vec3 fragNormal;

void main()
{
    mat4 m = vertexBoneWeights.x*boneMatrices[int(vertexBoneIds.x)]
           + vertexBoneWeights.y*boneMatrices[int(vertexBoneIds.y)]
           + vertexBoneWeights.z*boneMatrices[int(vertexBoneIds.z)]
           + vertexBoneWeights.w*boneMatrices[int(vertexBoneIds.w)];
    fragTexCoord = vertexTexCoord;
    fragNormal   = mat3(matModel)*mat3(m)*vertexNormal;
    gl_Position  = mvp*m*vec4(vertexPosition, 1.0);
    // Squeezed into the nearest 5% of the depth range: never cut by a wall, yet still sorted by itself.
    gl_Position.z = gl_Position.z*0.05 - 0.95*gl_Position.w;
}
