#version 330

// Script direction (Act IV, hospital): "Картинка двоится, цвета
// инвертированы, звук идет как из-под воды" — double vision, an oscillating
// colour inversion, and a chromatic-aberration smear standing in for the
// "underwater" disorientation the low-pass audio effect would otherwise carry
// (this project has no real-time audio filtering, so the visual side alone
// has to sell the concussion).

in vec2 fragTexCoord;
in vec4 fragColor;

out vec4 finalColor;

uniform sampler2D texture0;
uniform float time;        // seconds since the concussion window started
uniform float intensity;   // 0..1, eased in/out by the caller

void main()
{
    vec2 uv = fragTexCoord;

    float doubleOffset = 0.012 * intensity;
    vec2 uvA = uv + vec2(doubleOffset, 0.0);
    vec2 uvB = uv - vec2(doubleOffset, 0.0);

    float caOffset = 0.006 * intensity;
    vec4 colA;
    colA.r = texture(texture0, uvA + vec2(caOffset, 0.0)).r;
    colA.g = texture(texture0, uvA).g;
    colA.b = texture(texture0, uvA - vec2(caOffset, 0.0)).b;
    colA.a = 1.0;

    vec4 colB = texture(texture0, uvB);
    vec3 col  = mix(colA.rgb, colB.rgb, 0.5);

    float lum   = dot(col, vec3(0.299, 0.587, 0.114));
    vec3  desat = mix(col, vec3(lum), 0.45 * intensity);

    float invAmt   = intensity * 0.45 * (0.5 + 0.5 * sin(time * 2.6));
    vec3  inverted = mix(desat, vec3(1.0) - desat, invAmt);

    finalColor = vec4(inverted, 1.0);
}
