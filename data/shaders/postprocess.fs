#version 330

in vec2 fragTexCoord;
in vec4 fragColor;

uniform sampler2D texture0;
uniform float time;
uniform float grainIntensity;

// Per-act colour grade — Game.cpp sets these per cutscene scene (see
// Game::GetGradeForScene); the main menu (Menu.cpp) never touches them, so
// both leave them at the neutral defaults set right after LoadShader().
// gradeTint multiplies colour (1,1,1 = no change), gradeContrast pivots
// around mid-grey (1.0 = no change) — kept deliberately simple (no LUT)
// rather than a scene-specific shader per act.
uniform vec3  gradeTint;
uniform float gradeContrast;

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

    // Per-act grade — contrast pivots around mid-grey, then tint multiplies.
    col.rgb = (col.rgb - 0.5) * gradeContrast + 0.5;
    col.rgb *= gradeTint;
    col.rgb = clamp(col.rgb, 0.0, 1.0);

    finalColor = col;
}
