#version 330

in vec2 fragTexCoord;
in vec4 fragColor;

uniform sampler2D texture0;
uniform float time;
uniform float grainIntensity;

out vec4 finalColor;

float rand(vec2 co) {
    return fract(sin(dot(co, vec2(12.9898, 78.233))) * 43758.5453);
}

void main() {
    vec2 uv  = fragTexCoord;
    vec4 col = texture(texture0, uv) * fragColor;

    // Film grain
    float grain = (rand(uv * 512.0 + fract(time * 29.7)) - 0.5) * grainIntensity;
    col.rgb = clamp(col.rgb + grain, 0.0, 1.0);

    // Vignette
    vec2  d   = uv - 0.5;
    float vig = 1.0 - dot(d, d) * 3.2;
    col.rgb  *= clamp(vig, 0.0, 1.0);

    finalColor = col;
}
