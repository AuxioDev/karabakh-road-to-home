#version 330

// Script direction (Act I, kitchen): "Фокус на стакане армуду... эффект
// размытия глубины резкости (DOF)" — focus on the tea glass with a strong
// depth-of-field blur. This project has no depth buffer to sample (raylib's
// default RenderTexture2D doesn't expose one as a texture), so this fakes it
// with a radial soft-focus blur: sharp around a fixed focus point (the tea
// glass sits just off-center in the opening framing), increasingly blurred
// toward the edges. Not true per-object DOF, but reads as shallow focus for
// a single held shot.

in vec2 fragTexCoord;
in vec4 fragColor;

out vec4 finalColor;

uniform sampler2D texture0;
uniform vec2      resolution;
uniform float      intensity;   // 0..1, eased in/out by the caller

void main()
{
    vec2 uv = fragTexCoord;

    vec2  aspect = vec2(resolution.x / resolution.y, 1.0);
    vec2  focus  = vec2(0.5, 0.46);
    float d      = length((uv - focus) * aspect);
    float blurAmt = smoothstep(0.05, 0.42, d) * intensity;

    if (blurAmt <= 0.001) {
        finalColor = texture(texture0, uv);
        return;
    }

    vec2  texel = 1.0 / resolution;
    vec4  sum   = vec4(0.0);
    float total = 0.0;
    for (int x = -2; x <= 2; x++) {
        for (int y = -2; y <= 2; y++) {
            vec2 off = vec2(float(x), float(y)) * texel * (1.0 + blurAmt * 9.0);
            sum += texture(texture0, uv + off);
            total += 1.0;
        }
    }
    finalColor = sum / total;
}
