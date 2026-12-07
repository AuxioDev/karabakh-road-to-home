#version 330
// The baked height-band colour map, with tiled ground photos for detail.
in vec2 fragTexCoord;
in vec3 fragPos;
out vec4 finalColor;
uniform sampler2D texture0;     // colour map, hill shading included
uniform sampler2D texGrass;
uniform sampler2D texGround;
uniform sampler2D texRock;

const vec3 kFog = vec3(0.60, 0.61, 0.62);

// A photo relative to its own average colour (the smallest mip).
vec3 detail(sampler2D t, vec2 uv) { return texture(t, uv).rgb/max(textureLod(t, uv, 10.0).rgb, 0.04); }

void main()
{
    vec3 base = texture(texture0, fragTexCoord).rgb;
    vec3 n = abs(normalize(cross(dFdx(fragPos), dFdy(fragPos))));
    float patches = texture(texGround, fragPos.xz/37.0).g + 0.6*texture(texGrass, fragPos.zx/91.0).g;
    float bare = smoothstep(0.38, 0.62, patches);

    // Two scales per layer hide the tiling.
    vec3 grass  = 0.6*detail(texGrass,  fragPos.xz/2.6) + 0.4*detail(texGrass,  fragPos.zx/11.0);
    vec3 ground = 0.6*detail(texGround, fragPos.xz/3.0) + 0.4*detail(texGround, fragPos.zx/13.0);
    // Rock is projected along the steepest axis, so slopes do not stretch it.
    vec3 w = pow(n, vec3(4.0)); w /= w.x + w.y + w.z;
    vec3 rock = w.x*detail(texRock, fragPos.zy/5.0) + w.y*detail(texRock, fragPos.xz/5.0) + w.z*detail(texRock, fragPos.xy/5.0);

    vec3 d = mix(grass, ground, bare);
    d = mix(vec3(dot(d, vec3(0.30, 0.59, 0.11))), d, 0.6);
    vec3 tone = mix(vec3(1.0), vec3(1.08, 1.0, 0.90), bare);      // bare soil is warmer than grass
    float steep = smoothstep(0.90, 0.72, n.y);
    d = mix(d, rock, steep);
    tone = mix(tone, vec3(1.05), steep);

    vec3 c = base*tone*clamp(d, 0.0, 2.2)*1.12;
    c = mix(c, dot(c, vec3(0.30, 0.59, 0.11))*vec3(1.16, 1.04, 0.80), 0.55);   // dry autumn grass
    float fog = 0.75*smoothstep(35.0, 150.0, 1.0/gl_FragCoord.w);
    finalColor = vec4(mix(c, kFog, fog), 1.0);
}
