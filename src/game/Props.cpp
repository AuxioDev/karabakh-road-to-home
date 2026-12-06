#include "game/Props.h"
#include "raymath.h"
#include "rlgl.h"
#include <cmath>
#include <initializer_list>

// Deterministic 0..1 hash — same (seed,i) always gives the same value, so a
// prop's "random" shape variant is stable across frames without storing any
// generated data (mirrors Level.cpp's own Hash2, kept separate rather than
// shared since Props deliberately has no dependency on Level).
static float Hash01(unsigned int seed, int i) {
    unsigned int n = seed * 374761393u + (unsigned int)i * 668265263u;
    n = (n ^ (n >> 13)) * 1274126177u;
    n =  n ^ (n >> 16);
    return (float)(n & 0x7fffffffu) / (float)0x7fffffff;
}

static Color Shade(Color c, float k) {
    return { (unsigned char)Clamp(c.r * k, 0.f, 255.f), (unsigned char)Clamp(c.g * k, 0.f, 255.f),
             (unsigned char)Clamp(c.b * k, 0.f, 255.f), c.a };
}

// Blocks side by side along X that together fill a w x d x h box, so what
// stops a bullet is also what the player sees.
static void DrawBlockRow(Vector3 floorPos, float w, float d, float h, float blockLen,
                         float maxTurn, Color base, unsigned int seed) {
    int   n    = (int)fmaxf(2.f, w / blockLen + 0.5f);
    float step = w / n;
    for (int i = 0; i < n; i++) {
        float bh = h * (0.90f + 0.12f * Hash01(seed, i * 6 + 100));
        float bd = d * (0.88f + 0.12f * Hash01(seed, i * 6 + 101));
        rlPushMatrix();
        rlTranslatef(floorPos.x - w * 0.5f + (i + 0.5f) * step, floorPos.y + bh * 0.5f - 0.1f, floorPos.z);
        rlRotatef((Hash01(seed, i * 6 + 102) - 0.5f) * 2.f * maxTurn, 0.f, 1.f, 0.f);
        rlRotatef((Hash01(seed, i * 6 + 103) - 0.5f) * maxTurn, 0.f, 0.f, 1.f);
        DrawCube({ 0.f, 0.f, 0.f }, step * 1.06f, bh + 0.2f, bd,
                 Shade(base, 0.82f + 0.3f * Hash01(seed, i * 6 + 104)));
        DrawCubeWires({ 0.f, 0.f, 0.f }, step * 1.06f, bh + 0.2f, bd, { 40, 38, 34, 90 });
        rlPopMatrix();
    }
}

namespace Props {

void DrawArmuduGlass(Vector3 basePos, float scale) {
    float y = basePos.y;
    // Each segment is a tapered frustum from the current height to
    // current+h; advances `y` as it goes so the stack lines up seamlessly.
    auto seg = [&](float h, float r0, float r1, Color c) {
        Vector3 a = { basePos.x, y, basePos.z };
        Vector3 b = { basePos.x, y + h * scale, basePos.z };
        DrawCylinderEx(a, b, r0 * scale, r1 * scale, 14, c);
        y += h * scale;
    };

    Color glass = { 214, 228, 232, 130 };
    float waistTopY;
    seg(0.010f, 0.020f, 0.028f, glass);   // foot
    seg(0.020f, 0.028f, 0.050f, glass);   // lower bulge
    waistTopY = y;
    seg(0.028f, 0.050f, 0.031f, glass);   // waist, narrowing
    seg(0.030f, 0.031f, 0.048f, glass);   // flare back out to the rim

    // Tea fill, inset slightly in radius so it reads as liquid inside the
    // glass rather than a second glass — the Act I DOF focus point.
    DrawCylinderEx({ basePos.x, waistTopY, basePos.z }, { basePos.x, y - 0.006f * scale, basePos.z },
                    0.044f * scale, 0.040f * scale, 14, { 168, 92, 28, 220 });
}

void DrawTable(Vector3 floorPos, float w, float l, float legHeight, float topThickness, Color color) {
    Color legColor = { (unsigned char)(color.r * 0.85f), (unsigned char)(color.g * 0.85f),
                        (unsigned char)(color.b * 0.85f), color.a };

    float topY = floorPos.y + legHeight;
    DrawCube({ floorPos.x, topY + topThickness * 0.5f, floorPos.z }, w, topThickness, l, color);

    float legT = 0.05f;
    float lx = w * 0.5f - legT * 0.6f;
    float lz = l * 0.5f - legT * 0.6f;
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2)
            DrawCube({ floorPos.x + sx * lx, floorPos.y + legHeight * 0.5f, floorPos.z + sz * lz },
                      legT, legHeight, legT, legColor);
}

void DrawChair(Vector3 floorPos, float yawDeg, Color color) {
    Color legColor = { (unsigned char)(color.r * 0.85f), (unsigned char)(color.g * 0.85f),
                        (unsigned char)(color.b * 0.85f), color.a };

    rlPushMatrix();
    rlTranslatef(floorPos.x, floorPos.y, floorPos.z);
    rlRotatef(yawDeg, 0.f, 1.f, 0.f);

    float seatH = 0.45f, seatW = 0.40f, seatD = 0.40f, legT = 0.035f;
    DrawCube({ 0.f, seatH, 0.f }, seatW, 0.04f, seatD, color);
    DrawCube({ 0.f, seatH + 0.22f, -seatD * 0.5f + legT * 0.5f }, seatW, 0.40f, 0.04f, color);

    float lx = seatW * 0.5f - legT * 0.6f, lz = seatD * 0.5f - legT * 0.6f;
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2)
            DrawCube({ sx * lx, seatH * 0.5f, sz * lz }, legT, seatH, legT, legColor);

    rlPopMatrix();
}

void DrawBench(Vector3 floorPos, float yawDeg, Color color) {
    Color legColor = { (unsigned char)(color.r * 0.7f), (unsigned char)(color.g * 0.7f),
                        (unsigned char)(color.b * 0.7f), color.a };

    rlPushMatrix();
    rlTranslatef(floorPos.x, floorPos.y, floorPos.z);
    rlRotatef(yawDeg, 0.f, 1.f, 0.f);

    float seatH = 0.42f, len = 1.6f, depth = 0.38f, plankT = 0.05f;
    DrawCube({ 0.f, seatH, 0.f }, len, plankT, depth, color);
    DrawCube({ 0.f, seatH + 0.30f, -depth * 0.5f + 0.02f }, len, 0.28f, 0.04f, color);

    float sxs[2] = { -1.f, 1.f };
    for (float sx : sxs)
        DrawCube({ sx * (len * 0.5f - 0.10f), seatH * 0.5f, 0.f }, 0.06f, seatH, depth * 0.85f, legColor);

    rlPopMatrix();
}

void DrawStreetlamp(Vector3 basePos, float height, Color poleColor, Color glowColor) {
    DrawCylinderEx(basePos, { basePos.x, basePos.y + height, basePos.z }, 0.035f, 0.028f, 10, poleColor);

    Vector3 headPos = { basePos.x, basePos.y + height + 0.05f, basePos.z };
    DrawCube(headPos, 0.14f, 0.10f, 0.14f, poleColor);
    DrawSphere({ headPos.x, headPos.y - 0.02f, headPos.z }, 0.09f, glowColor);
}

void DrawCrtTv(Vector3 floorPos, float yawDeg, Color bodyColor, Color screenGlow) {
    Color standColor = { (unsigned char)(bodyColor.r * 0.6f), (unsigned char)(bodyColor.g * 0.6f),
                          (unsigned char)(bodyColor.b * 0.6f), bodyColor.a };

    rlPushMatrix();
    rlTranslatef(floorPos.x, floorPos.y, floorPos.z);
    rlRotatef(yawDeg, 0.f, 1.f, 0.f);

    float standH = 0.35f, bodyW = 0.42f, bodyH = 0.34f, bodyD = 0.36f;
    DrawCube({ 0.f, standH * 0.5f, 0.f }, 0.30f, standH, 0.28f, standColor);
    DrawCube({ 0.f, standH + bodyH * 0.5f, 0.f }, bodyW, bodyH, bodyD, bodyColor);
    // Screen face, offset onto the +Z side so it reads from the front.
    DrawCube({ 0.f, standH + bodyH * 0.52f, bodyD * 0.5f - 0.005f }, bodyW * 0.78f, bodyH * 0.72f, 0.01f, screenGlow);

    rlPopMatrix();
}

void DrawHospitalBed(Vector3 floorPos, float yawDeg, Color frameColor, Color sheetColor) {
    rlPushMatrix();
    rlTranslatef(floorPos.x, floorPos.y, floorPos.z);
    rlRotatef(yawDeg, 0.f, 1.f, 0.f);

    float frameH = 0.42f, len = 1.9f, width = 0.75f, legT = 0.05f;
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2)
            DrawCube({ sx * (width * 0.5f - 0.05f), frameH * 0.5f, sz * (len * 0.5f - 0.10f) },
                      legT, frameH, legT, frameColor);

    DrawCube({ 0.f, frameH, 0.f }, width, 0.05f, len, frameColor);
    DrawCube({ 0.f, frameH + 0.09f, 0.f }, width * 0.9f, 0.12f, len * 0.95f, sheetColor);
    DrawCube({ 0.f, frameH + 0.30f, -len * 0.5f }, width, 0.36f, 0.04f, frameColor);   // headboard
    DrawCube({ 0.f, frameH + 0.20f,  len * 0.5f }, width, 0.16f, 0.04f, frameColor);   // footboard

    rlPopMatrix();
}

void DrawIvStand(Vector3 basePos, float height) {
    Color metal = { 190, 192, 196, 255 };

    // Tripod foot — three short struts radiating out near the ground.
    for (int i = 0; i < 3; i++) {
        float a = (float)i * 120.f * DEG2RAD;
        Vector3 foot = { basePos.x + cosf(a) * 0.18f, basePos.y + 0.02f, basePos.z + sinf(a) * 0.18f };
        DrawCylinderEx(basePos, foot, 0.012f, 0.012f, 6, { 170, 172, 175, 255 });
    }

    Vector3 top = { basePos.x, basePos.y + height, basePos.z };
    DrawCylinderEx(basePos, top, 0.014f, 0.014f, 8, metal);

    Vector3 hookEnd = { top.x + 0.14f, top.y, top.z };
    DrawCylinderEx(top, hookEnd, 0.008f, 0.008f, 6, metal);

    Vector3 bagPos = { hookEnd.x, hookEnd.y - 0.14f, hookEnd.z };
    DrawCube(bagPos, 0.09f, 0.16f, 0.04f, { 225, 232, 235, 180 });
}

void DrawRing(Vector3 center, float scale, Color metalColor) {
    const int   segments = 20;
    const float majorR   = 0.011f * scale;   // ring radius
    const float tubeR    = 0.0018f * scale;  // band thickness

    Vector3 prev = { center.x + majorR, center.y, center.z };
    for (int i = 1; i <= segments; i++) {
        float   a   = (float)i / (float)segments * 2.0f * PI;
        Vector3 cur = { center.x + cosf(a) * majorR, center.y, center.z + sinf(a) * majorR };
        DrawCylinderEx(prev, cur, tubeR, tubeR, 6, metalColor);
        prev = cur;
    }
}

void DrawChevron(Vector3 pos, float yawDeg, float scale, Color patchColor) {
    Color border = { (unsigned char)(patchColor.r * 0.55f), (unsigned char)(patchColor.g * 0.55f),
                      (unsigned char)(patchColor.b * 0.55f), patchColor.a };

    rlPushMatrix();
    rlTranslatef(pos.x, pos.y, pos.z);
    rlRotatef(yawDeg, 0.f, 1.f, 0.f);

    float w = 0.050f * scale, h = 0.035f * scale, t = 0.004f * scale;
    DrawCube({ 0.f, 0.f, 0.f }, w, h, t, patchColor);
    DrawCubeWires({ 0.f, 0.f, 0.f }, w, h, t, border);
    // Faint diagonal stitch line, just enough to read as an embroidered
    // patch rather than a flat card at this scale.
    DrawCube({ 0.f, 0.f, t * 0.55f }, w * 0.55f, h * 0.12f, 0.001f * scale, border);

    rlPopMatrix();
}

void DrawRockCluster(Vector3 floorPos, float w, float d, float h, unsigned int seed) {
    Color rockBase = { 96, 92, 84, 255 };
    DrawBlockRow(floorPos, w, d, h, 1.1f, 9.f, rockBase, seed);

    // Loose stones around the foot of it.
    h *= 0.45f;
    const int n = 5;
    for (int i = 0; i < n; i++) {
        float rx = (Hash01(seed, i * 3 + 0) - 0.5f) * w * 0.7f;
        float rz = (Hash01(seed, i * 3 + 1) - 0.5f) * d * 0.7f;
        float rs = 0.55f + Hash01(seed, i * 3 + 2) * 0.5f;
        float bh = h * rs;
        float bw = d * (0.35f + 0.25f * rs);
        float bd = d * (0.35f + 0.25f * rs);
        float tiltY = Hash01(seed, i * 7 + 1) * 360.f;
        float tiltX = (Hash01(seed, i * 7 + 2) - 0.5f) * 18.f;
        float shade = 0.75f + Hash01(seed, i * 7 + 3) * 0.35f;
        Color c = { (unsigned char)Clamp(rockBase.r * shade, 0.f, 255.f),
                    (unsigned char)Clamp(rockBase.g * shade, 0.f, 255.f),
                    (unsigned char)Clamp(rockBase.b * shade, 0.f, 255.f), 255 };

        rlPushMatrix();
        rlTranslatef(floorPos.x + rx, floorPos.y + bh * 0.5f, floorPos.z + rz);
        rlRotatef(tiltY, 0.f, 1.f, 0.f);
        rlRotatef(tiltX, 1.f, 0.f, 0.f);
        DrawCube({ 0.f, 0.f, 0.f }, bw, bh, bd, c);
        DrawCubeWires({ 0.f, 0.f, 0.f }, bw, bh, bd, { 40, 38, 34, 90 });
        rlPopMatrix();
    }
}

void DrawSandbagWall(Vector3 floorPos, float w, float d, float h, float yawDeg, unsigned int seed) {
    Color bagA = { 108, 96, 66, 255 };
    Color bagB = { 94, 82, 56, 255 };

    rlPushMatrix();
    rlTranslatef(floorPos.x, floorPos.y, floorPos.z);
    rlRotatef(yawDeg, 0.f, 1.f, 0.f);

    // Courses of bags filling w x d x h exactly: the collider is the same box.
    int   rows   = (int)fmaxf(1.f, h / 0.28f + 0.5f);
    int   count  = (int)fmaxf(2.f, w / 0.55f + 0.5f);
    float rowH   = h / rows;
    float bagLen = w / count;

    for (int r = 0; r < rows; r++) {
        // Odd courses are shifted half a bag, with half bags at the ends.
        int bags = (r % 2) ? count + 1 : count;
        for (int i = 0; i < bags; i++) {
            float x0 = -w * 0.5f + (i - ((r % 2) ? 0.5f : 0.f)) * bagLen;
            float x1 = fminf(x0 + bagLen, w * 0.5f);
            x0 = fmaxf(x0, -w * 0.5f);
            Color c = Shade((i + r) % 2 ? bagA : bagB, 0.88f + 0.24f * Hash01(seed, r * 31 + i));
            float mid = (x0 + x1) * 0.5f, half = (x1 - x0) * 0.5f + 0.02f;
            rlPushMatrix();
            rlTranslatef(mid, rowH * (r + 0.5f), 0.f);
            rlScalef(1.f, rowH * 0.58f, d * 0.5f);
            // Two tapered halves: a stuffed bag, pinched at the seams.
            DrawCylinderEx({ -half, 0.f, 0.f }, { 0.f, 0.f, 0.f }, 0.78f, 1.f, 10, c);
            DrawCylinderEx({ 0.f, 0.f, 0.f }, { half, 0.f, 0.f }, 1.f, 0.78f, 10, c);
            rlPopMatrix();
        }
    }
    rlPopMatrix();
}

void DrawRubblePile(Vector3 floorPos, float w, float d, float h, unsigned int seed) {
    Color concrete = { 118, 114, 106, 255 };
    DrawBlockRow(floorPos, w, d, h, 0.8f, 5.f, Shade(concrete, 0.82f), seed);

    const int n = 6;
    for (int i = 0; i < n; i++) {
        float rx     = (Hash01(seed, i * 5 + 0) - 0.5f) * w * 0.8f;
        float rz     = (Hash01(seed, i * 5 + 1) - 0.5f) * d * 0.8f;
        float slabW  = w * (0.25f + Hash01(seed, i * 5 + 2) * 0.35f);
        float slabD  = d * (0.25f + Hash01(seed, i * 5 + 3) * 0.35f);
        float slabT  = h * (0.12f + Hash01(seed, i * 5 + 4) * 0.10f);
        float by     = h * Hash01(seed, i * 9 + 1) * 0.8f;
        float tiltZ  = (Hash01(seed, i * 9 + 2) - 0.5f) * 40.f;
        float tiltX  = (Hash01(seed, i * 9 + 3) - 0.5f) * 30.f;
        float rotY   = Hash01(seed, i * 9 + 4) * 360.f;
        float shade  = 0.8f + Hash01(seed, i * 9 + 5) * 0.3f;
        Color c = { (unsigned char)Clamp(concrete.r * shade, 0.f, 255.f),
                    (unsigned char)Clamp(concrete.g * shade, 0.f, 255.f),
                    (unsigned char)Clamp(concrete.b * shade, 0.f, 255.f), 255 };

        rlPushMatrix();
        rlTranslatef(floorPos.x + rx, floorPos.y + by + slabT * 0.5f, floorPos.z + rz);
        rlRotatef(rotY, 0.f, 1.f, 0.f);
        rlRotatef(tiltX, 1.f, 0.f, 0.f);
        rlRotatef(tiltZ, 0.f, 0.f, 1.f);
        DrawCube({ 0.f, 0.f, 0.f }, slabW, slabT, slabD, c);
        rlPopMatrix();
    }
}

void DrawRuinWall(Vector3 floorPos, float w, float d, float h, unsigned int seed) {
    const Color plaster = { 168, 156, 132, 255 };
    const Color stone   = { 116, 104, 86, 255 };
    const Color crack   = { 58, 52, 44, 255 };

    bool  alongX = w >= d;
    float len    = alongX ? w : d, thick = alongX ? d : w;

    rlPushMatrix();
    rlTranslatef(floorPos.x, floorPos.y, floorPos.z);
    if (!alongX) rlRotatef(90.f, 0.f, 1.f, 0.f);

    DrawCube({ 0.f, h * 0.5f, 0.f }, len, h, thick, plaster);
    DrawCube({ 0.f, 0.2f, 0.f }, len + 0.04f, 0.5f, thick + 0.06f, stone);   // footing

    // Ragged top: bare masonry broken off at different heights.
    int   n    = (int)(len / 0.5f);
    float step = len / n;
    for (int i = 0; i < n; i++) {
        float t = 0.06f + 0.5f * Hash01(seed, i + 10) * Hash01(seed, i / 3 + 60);
        DrawCube({ -len * 0.5f + (i + 0.5f) * step, h + t * 0.5f, 0.f }, step, t, thick * 0.9f,
                 Shade(stone, 0.85f + 0.3f * Hash01(seed, i + 30)));
    }

    // Both faces: patches of fallen plaster, then a crack zigzagging down.
    for (int side = -1; side <= 1; side += 2) {
        int   k = side < 0 ? 200 : 300;
        float z = side * thick * 0.5f;
        for (int i = 0; i < (int)(len * 0.6f) + 1; i++) {
            float pw = 0.4f + 0.7f * Hash01(seed, k + i * 4), ph = 0.3f + 0.6f * Hash01(seed, k + i * 4 + 1);
            float x  = (Hash01(seed, k + i * 4 + 2) - 0.5f) * (len - pw);
            float y  = 0.45f + ph * 0.5f + Hash01(seed, k + i * 4 + 3) * (h - ph - 0.5f);
            DrawCube({ x, y, z }, pw, ph, 0.03f, stone);
        }
        for (int c = 0; c < 1 + (int)(len / 4.f); c++) {
            float x = (Hash01(seed, k + 60 + c) - 0.5f) * (len - 1.2f), y = h;
            for (int i = 0; i < 5; i++) {
                float nx = x + (Hash01(seed, k + 70 + c * 8 + i) - 0.5f) * 0.6f;
                float ny = y - h * 0.16f;
                DrawCylinderEx({ x, y, z }, { nx, ny, z }, 0.035f - i * 0.005f, 0.03f - i * 0.005f, 4, crack);
                x = nx;
                y = ny;
            }
        }
    }
    rlPopMatrix();
}

void DrawTruckPlaceholder(Vector3 floorPos, float rollDeg) {
    const Color body  = { 74, 78, 54, 255 };
    const Color dark  = { 34, 34, 30, 255 };
    const Color cloth = { 92, 92, 66, 255 };

    rlPushMatrix();
    rlTranslatef(floorPos.x, floorPos.y - 0.15f, floorPos.z);   // wheels dug in
    rlRotatef(rollDeg, 1.f, 0.f, 0.f);

    DrawCube({ 0.f, 0.85f, 0.f }, 6.8f, 0.25f, 1.0f, dark);               // frame
    DrawCube({ 1.1f, 1.95f, 0.f }, 4.4f, 1.95f, 2.2f, cloth);             // covered bed
    DrawCubeWires({ 1.1f, 1.95f, 0.f }, 4.4f, 1.95f, 2.2f, dark);
    DrawCube({ 1.1f, 1.2f, 0.f }, 4.5f, 0.5f, 2.3f, body);
    DrawCube({ -1.8f, 1.65f, 0.f }, 1.3f, 1.4f, 2.1f, body);              // cab
    DrawCube({ -1.8f, 1.95f, 0.f }, 1.34f, 0.5f, 1.8f, dark);             // side/front glass
    DrawCube({ -2.45f, 1.95f, 0.f }, 0.06f, 0.5f, 1.8f, dark);
    DrawCube({ -2.9f, 1.3f, 0.f }, 1.0f, 0.75f, 1.6f, body);              // hood
    for (float x : { -2.8f, 1.2f, 2.5f })
        for (float z : { -1.0f, 1.0f })
            DrawCylinderEx({ x, 0.5f, z - 0.16f }, { x, 0.5f, z + 0.16f }, 0.52f, 0.52f, 14, dark);
    rlPopMatrix();
}

void DrawBush(Vector3 basePos, float scale, unsigned int seed) {
    Color foliage = { 70, 78, 46, 255 };
    Color stem    = { 58, 48, 34, 255 };

    DrawCylinderEx(basePos, { basePos.x, basePos.y + 0.12f * scale, basePos.z },
                    0.02f * scale, 0.015f * scale, 5, stem);

    int n = 3 + (int)(Hash01(seed, 0) * 2.f);
    for (int i = 0; i < n; i++) {
        float a = Hash01(seed, i * 3 + 1) * 2.f * PI;
        float r = 0.06f * scale + Hash01(seed, i * 3 + 2) * 0.05f * scale;
        Vector3 c = { basePos.x + cosf(a) * r * 0.4f,
                      basePos.y + (0.10f + Hash01(seed, i * 3 + 3) * 0.08f) * scale,
                      basePos.z + sinf(a) * r * 0.4f };
        DrawSphere(c, r, foliage);
    }
}

void DrawDeadTree(Vector3 basePos, float scale, float yawDeg, unsigned int seed) {
    Color bark = { 46, 38, 30, 255 };

    rlPushMatrix();
    rlTranslatef(basePos.x, basePos.y, basePos.z);
    rlRotatef(yawDeg, 0.f, 1.f, 0.f);

    float trunkH = (1.6f + Hash01(seed, 0) * 1.4f) * scale;
    DrawCylinderEx({ 0.f, 0.f, 0.f }, { 0.f, trunkH, 0.f }, 0.09f * scale, 0.035f * scale, 6, bark);

    int branches = 3 + (int)(Hash01(seed, 1) * 3.f);
    for (int i = 0; i < branches; i++) {
        float t      = 0.45f + Hash01(seed, i * 4 + 2) * 0.5f;
        float by     = trunkH * t;
        float ang    = Hash01(seed, i * 4 + 3) * 2.f * PI;
        float len    = (0.35f + Hash01(seed, i * 4 + 4) * 0.4f) * scale;
        float upTilt = 0.4f + Hash01(seed, i * 4 + 5) * 0.5f;

        Vector3 start = { 0.f, by, 0.f };
        Vector3 dir   = Vector3Normalize({ cosf(ang), upTilt, sinf(ang) });
        Vector3 end   = Vector3Add(start, Vector3Scale(dir, len));
        DrawCylinderEx(start, end, 0.025f * scale, 0.008f * scale, 5, bark);
    }
    rlPopMatrix();
}

void DrawRockSmall(Vector3 basePos, float scale, unsigned int seed) {
    Color c = { 100, 96, 88, 255 };
    int n = 2 + (int)(Hash01(seed, 0) * 2.f);
    for (int i = 0; i < n; i++) {
        float s    = (0.5f + Hash01(seed, i * 3 + 1) * 0.5f) * scale;
        float rx   = (Hash01(seed, i * 3 + 2) - 0.5f) * 0.06f * scale;
        float rz   = (Hash01(seed, i * 3 + 3) - 0.5f) * 0.06f * scale;
        float rotY = Hash01(seed, i * 3 + 4) * 360.f;

        rlPushMatrix();
        rlTranslatef(basePos.x + rx, basePos.y + s * 0.18f, basePos.z + rz);
        rlRotatef(rotY, 0.f, 1.f, 0.f);
        DrawCube({ 0.f, 0.f, 0.f }, s * 0.30f, s * 0.22f, s * 0.26f, c);
        rlPopMatrix();
    }
}

}  // namespace Props
