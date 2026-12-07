#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
in vec3 fragPos;
out vec4 finalColor;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform vec3 lightTint;

const vec3 kFog = vec3(0.60, 0.61, 0.62);

void main()
{
    vec4 c = texture(texture0, fragTexCoord)*fragColor*colDiffuse;
    vec3 n = cross(dFdx(fragPos), dFdy(fragPos));      // flat normal, toward the camera
    n = n/max(length(n), 1e-9);
    float sun = max(dot(n, normalize(vec3(-0.55, 1.0, -0.40))), 0.0);
    float l = mix(0.62, 0.92, 0.5 + 0.5*n.y) + 0.28*sun;
    float fog = 0.75*smoothstep(35.0, 150.0, 1.0/gl_FragCoord.w);
    finalColor = vec4(mix(c.rgb*l, kFog, fog)*lightTint, c.a);
}
