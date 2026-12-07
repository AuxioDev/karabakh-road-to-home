#version 330
in vec3 fragDir;
out vec4 finalColor;
uniform sampler2D texture0;     // equirectangular

const vec3 kFog = vec3(0.60, 0.61, 0.62);

void main()
{
    vec3 d = normalize(fragDir);
    vec2 uv = vec2(atan(d.z, d.x)/6.2831853 + 0.5, acos(clamp(d.y, -1.0, 1.0))/3.14159265);
    vec3 c = textureLod(texture0, uv, 0.0).rgb;
    finalColor = vec4(mix(c, kFog, smoothstep(0.25, 0.02, d.y)), 1.0);
}
