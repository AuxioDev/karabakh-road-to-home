#version 330
// Characters, weapons and props: overcast hemisphere light, soft sun, distance fog.
in vec2 fragTexCoord;
in vec3 fragNormal;
out vec4 finalColor;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform vec3 lightTint;      // (1,1,1) outdoors by day

const vec3 kFog = vec3(0.60, 0.61, 0.62);

void main()
{
    vec4 c = texture(texture0, fragTexCoord)*colDiffuse;
    vec3 n = normalize(gl_FrontFacing ? fragNormal : -fragNormal);
    float sun = max(dot(n, normalize(vec3(-0.55, 1.0, -0.40))), 0.0);
    vec3 l = mix(vec3(0.46, 0.44, 0.42), vec3(0.74, 0.77, 0.82), 0.5 + 0.5*n.y) + sun*vec3(0.36, 0.34, 0.30);
    float fog = 0.75*smoothstep(35.0, 150.0, 1.0/gl_FragCoord.w);
    finalColor = vec4(mix(c.rgb*l, kFog, fog)*lightTint, c.a);
}
