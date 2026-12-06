#include "game/Level.h"
#include "game/Props.h"
#include "raymath.h"
#include <cmath>

// ─────────────────────────────────────────────────────────────────────────────
// Value-noise helpers (deterministic fbm) for terrain generation
// ─────────────────────────────────────────────────────────────────────────────

static float Hash2(int x, int y) {
    int n = x * 374761393 + y * 668265263;
    n = (n ^ (n >> 13)) * 1274126177;
    n =  n ^ (n >> 16);
    return (float)(n & 0x7fffffff) / (float)0x7fffffff;   // [0,1]
}

static float SmoothNoise(float x, float y) {
    int   xi = (int)floorf(x), yi = (int)floorf(y);
    float xf = x - xi,         yf = y - yi;
    float u  = xf * xf * (3.f - 2.f * xf);
    float v  = yf * yf * (3.f - 2.f * yf);
    float a = Hash2(xi,     yi);
    float b = Hash2(xi + 1, yi);
    float c = Hash2(xi,     yi + 1);
    float d = Hash2(xi + 1, yi + 1);
    return Lerp(Lerp(a, b, u), Lerp(c, d, u), v);
}

static float Fbm(float x, float y) {
    float sum = 0.f, amp = 0.5f, freq = 1.f, norm = 0.f;
    for (int o = 0; o < 5; o++) {
        sum  += amp * SmoothNoise(x * freq, y * freq);
        norm += amp;
        amp  *= 0.5f;
        freq *= 2.f;
    }
    return sum / norm;   // [0,1]
}

static float Smoothstep(float a, float b, float x) {
    float t = Clamp((x - a) / (b - a), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

// Earthy palette blended by normalized height
static Color TerrainColor(float h, float jitter) {
    Color grass = {  74,  92,  48, 255 };   // valley grass
    Color dirt  = {  96,  82,  54, 255 };   // lower slopes
    Color rock  = { 104, 100,  92, 255 };   // bare rock
    Color snow  = { 214, 220, 226, 255 };   // peaks

    Color c;
    if (h < 0.25f) {
        float t = h / 0.25f;
        c = { (unsigned char)Lerp(grass.r, dirt.r, t),
              (unsigned char)Lerp(grass.g, dirt.g, t),
              (unsigned char)Lerp(grass.b, dirt.b, t), 255 };
    } else if (h < 0.62f) {
        float t = (h - 0.25f) / 0.37f;
        c = { (unsigned char)Lerp(dirt.r, rock.r, t),
              (unsigned char)Lerp(dirt.g, rock.g, t),
              (unsigned char)Lerp(dirt.b, rock.b, t), 255 };
    } else {
        float t = Smoothstep(0.62f, 0.92f, h);
        c = { (unsigned char)Lerp(rock.r, snow.r, t),
              (unsigned char)Lerp(rock.g, snow.g, t),
              (unsigned char)Lerp(rock.b, snow.b, t), 255 };
    }
    // subtle per-texel variation so the ground isn't flatly uniform
    float k = 1.f + (jitter - 0.5f) * 0.10f;
    c.r = (unsigned char)Clamp(c.r * k, 0.f, 255.f);
    c.g = (unsigned char)Clamp(c.g * k, 0.f, 255.f);
    c.b = (unsigned char)Clamp(c.b * k, 0.f, 255.f);
    return c;
}

// ─────────────────────────────────────────────────────────────────────────────
// Terrain
// ─────────────────────────────────────────────────────────────────────────────

Level::~Level() {
    UnloadTerrain();
}

void Level::UnloadTerrain() {
    if (terrainTexOk)  { UnloadTexture(terrainTex); terrainTexOk  = false; }
    if (terrainLoaded) { UnloadModel(terrain);      terrainLoaded = false; }
}

float Level::SampleNorm(float fx, float fz) const {
    if (heights.empty()) return 0.f;
    fx = Clamp(fx, 0.f, (float)(hmN - 1));
    fz = Clamp(fz, 0.f, (float)(hmN - 1));
    int   x0 = (int)floorf(fx), z0 = (int)floorf(fz);
    int   x1 = (x0 + 1 < hmN) ? x0 + 1 : x0;
    int   z1 = (z0 + 1 < hmN) ? z0 + 1 : z0;
    float tx = fx - x0, tz = fz - z0;
    float h00 = heights[z0 * hmN + x0];
    float h10 = heights[z0 * hmN + x1];
    float h01 = heights[z1 * hmN + x0];
    float h11 = heights[z1 * hmN + x1];
    return Lerp(Lerp(h00, h10, tx), Lerp(h01, h11, tx), tz);
}

float Level::HeightAt(float x, float z) const {
    float span = 2.f * terrainExtent;
    float fx = (x + terrainExtent) / span * (hmN - 1);
    float fz = (z + terrainExtent) / span * (hmN - 1);
    return SampleNorm(fx, fz) * terrainMaxH;
}

static RayCollision RaycastTerrain(const Level& level, Ray ray, float maxDist) {
    RayCollision out = {};
    // March until the ray dips under the ground, then bisect the crossing.
    // 0.5 m is below the 0.79 m grid cell, so no visible ridge is skipped.
    const float step = 0.5f;
    auto above = [&](float t) {
        Vector3 p = Vector3Add(ray.position, Vector3Scale(ray.direction, t));
        return p.y - level.HeightAt(p.x, p.z);
    };
    float prev = 0.f;
    for (float t = step; prev < maxDist; t += step) {
        t = fminf(t, maxDist);
        Vector3 p = Vector3Add(ray.position, Vector3Scale(ray.direction, t));
        if (fabsf(p.x) > level.Extent() || fabsf(p.z) > level.Extent()) return out;
        if (above(t) < 0.f) {
            float lo = prev, hi = t;
            for (int i = 0; i < 10; i++) {
                float mid = (lo + hi) * 0.5f;
                if (above(mid) < 0.f) hi = mid; else lo = mid;
            }
            out.hit      = true;
            out.distance = lo;
            out.point    = Vector3Add(ray.position, Vector3Scale(ray.direction, lo));
            const float e = 0.5f;
            out.normal = Vector3Normalize({
                level.HeightAt(out.point.x - e, out.point.z) - level.HeightAt(out.point.x + e, out.point.z),
                2.f * e,
                level.HeightAt(out.point.x, out.point.z - e) - level.HeightAt(out.point.x, out.point.z + e) });
            return out;
        }
        prev = t;
    }
    return out;
}

RayCollision Level::Raycast(Ray ray, float maxDist) const {
    RayCollision best = {};
    best.distance = maxDist;
    for (const auto& box : colliders) {
        RayCollision hit = GetRayCollisionBox(ray, box);
        if (hit.hit && hit.distance < best.distance) best = hit;
    }
    RayCollision ground = RaycastTerrain(*this, ray, best.distance);
    return ground.hit ? ground : best;
}

bool Level::LineClear(Vector3 from, Vector3 to) const {
    Vector3 d   = Vector3Subtract(to, from);
    float   len = Vector3Length(d);
    if (len < 0.001f) return true;
    return !Raycast({ from, Vector3Scale(d, 1.f / len) }, len).hit;
}

void Level::GenerateHeights() {
    // Normalized height field: a flat valley basin ringed by peaks. the normalized height field: a flat valley basin ringed by peaks.
    heights.assign(hmN * hmN, 0.f);
    for (int j = 0; j < hmN; j++) {
        for (int i = 0; i < hmN; i++) {
            float nx = (float)i / (hmN - 1);
            float nz = (float)j / (hmN - 1);
            float cx = nx * 2.f - 1.f;            // [-1,1]
            float cz = nz * 2.f - 1.f;
            float r  = sqrtf(cx * cx + cz * cz);  // radial distance from centre

            float rolling = Fbm(nx * 4.f,        nz * 4.f);        // valley undulation
            float ridge   = Fbm(nx * 3.f + 11.f, nz * 3.f + 7.f);  // mountain mass
            float edge    = Smoothstep(0.42f, 1.05f, r);           // rises toward rim

            float h = 0.05f
                    + rolling * 0.09f
                    + edge * (0.52f + 0.48f * ridge);
            heights[j * hmN + i] = Clamp(h, 0.f, 1.f);
        }
    }
}

void Level::GenerateTerrain() {
    if (heights.empty()) GenerateHeights();
    if (terrainLoaded || !IsWindowReady()) return;

    // Build the grayscale image GenMeshHeightmap consumes.
    Image hmImg = GenImageColor(hmN, hmN, BLACK);
    for (int j = 0; j < hmN; j++)
        for (int i = 0; i < hmN; i++) {
            unsigned char v = (unsigned char)(heights[j * hmN + i] * 255.f);
            ImageDrawPixel(&hmImg, i, j, { v, v, v, 255 });
        }

    float span    = 2.f * terrainExtent;
    Mesh  mesh    = GenMeshHeightmap(hmImg, { span, terrainMaxH, span });
    terrain       = LoadModelFromMesh(mesh);
    terrainLoaded = true;
    terrain.transform = MatrixTranslate(-terrainExtent, 0.f, -terrainExtent);
    UnloadImage(hmImg);

    // Bake a hill-shaded colour map (height bands + directional shading) and
    //    map it 1:1 onto the terrain (GenMeshHeightmap UVs span [0,1]).
    float cellW = span / (hmN - 1);
    Vector3 lightDir = Vector3Normalize({ -0.55f, 1.f, -0.40f });
    Image colImg = GenImageColor(hmN, hmN, BLACK);
    for (int j = 0; j < hmN; j++) {
        for (int i = 0; i < hmN; i++) {
            float h  = heights[j * hmN + i];
            int   il = (i > 0) ? i - 1 : i,  ir = (i < hmN - 1) ? i + 1 : i;
            int   jd = (j > 0) ? j - 1 : j,  ju = (j < hmN - 1) ? j + 1 : j;
            float dhx = (heights[j * hmN + ir] - heights[j * hmN + il]) * terrainMaxH;
            float dhz = (heights[ju * hmN + i] - heights[jd * hmN + i]) * terrainMaxH;
            Vector3 n = Vector3Normalize({ -dhx, 2.f * cellW, -dhz });
            float shade = Clamp(Vector3DotProduct(n, lightDir), 0.f, 1.f);
            shade = 0.45f + 0.55f * shade;

            Color c = TerrainColor(h, Hash2(i * 7 + 3, j * 13 + 5));
            c.r = (unsigned char)Clamp(c.r * shade, 0.f, 255.f);
            c.g = (unsigned char)Clamp(c.g * shade, 0.f, 255.f);
            c.b = (unsigned char)Clamp(c.b * shade, 0.f, 255.f);
            ImageDrawPixel(&colImg, i, j, c);
        }
    }
    terrainTex   = LoadTextureFromImage(colImg);
    terrainTexOk = IsTextureValid(terrainTex);
    if (terrainTexOk) {
        SetTextureFilter(terrainTex, TEXTURE_FILTER_BILINEAR);
        terrain.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = terrainTex;
    }
    UnloadImage(colImg);
}

// ─────────────────────────────────────────────────────────────────────────────
// Props (cover) + spawns + triggers — rebuilt each load, sit on the terrain
// ─────────────────────────────────────────────────────────────────────────────

static const Color C_COVER = { 66, 58, 40, 255 };

void Level::PlaceProps() {
    props.clear();
    colliders.clear();

    // Scattered cover (rocks / sandbag emplacements / rubble) across the
    // valley floor. `kind` is purely which Props::Draw* draws it (see
    // Level::Draw) — the collider footprint below is identical regardless.
    struct CoverDef { float x, z, w, d, h; int kind; };
    const CoverDef covers[] = {
        {  -8.f,   4.f, 3.0f, 1.4f, 1.3f, 0 },   // rock
        {   9.f,   2.f, 2.6f, 1.6f, 1.2f, 1 },   // sandbags
        {   0.f,  -6.f, 1.4f, 3.4f, 1.3f, 1 },   // sandbags — forward centre position
        { -16.f, -12.f, 3.6f, 1.4f, 1.5f, 2 },   // rubble
        {   1.f, -12.f, 4.2f, 1.4f, 1.4f, 0 },   // rock
        {  16.f, -13.f, 3.6f, 1.4f, 1.5f, 2 },   // rubble
        {  -9.f, -22.f, 2.2f, 2.2f, 1.7f, 1 },   // sandbags
        {   9.f, -22.f, 2.2f, 2.2f, 1.7f, 1 },   // sandbags
        {   0.f, -28.f, 5.0f, 1.4f, 1.3f, 0 },   // rock
        { -24.f,  -2.f, 2.4f, 2.4f, 1.8f, 2 },   // rubble
        {  24.f,  -4.f, 2.4f, 2.4f, 1.8f, 0 },   // rock
    };
    for (const auto& c : covers) {
        float gy = HeightAt(c.x, c.z);
        LevelProp p {
            { { c.x - c.w * 0.5f, gy,        c.z - c.d * 0.5f },
              { c.x + c.w * 0.5f, gy + c.h,  c.z + c.d * 0.5f } },
            C_COVER,
            c.kind
        };
        props.push_back(p);
        colliders.push_back(p.bounds);
    }
}

// Non-collider ground clutter — bushes, dead trees, small rocks — scattered
// across the valley floor purely for visual density (see the plan doc's
// section 5, item 3: bare procedural terrain + coloured cover boxes was the
// single biggest "looks cheap" contributor since it's on screen for the
// entire real gameplay, not just cutscenes). Deterministic (fixed loop, no
// GetRandomValue) so the same seed always gives the same layout.
void Level::PlaceDecor() {
    decor.clear();
    const int kCount = 56;
    for (int i = 0; i < kCount; i++) {
        float u = Hash2(i * 3 + 1, 17);
        float v = Hash2(i * 3 + 2, 91);
        float x = (u * 2.f - 1.f) * terrainExtent * 0.92f;
        float z = (v * 2.f - 1.f) * terrainExtent * 0.92f;
        float y = HeightAt(x, z);

        // Bias by normalized height: bushes on the flatter valley floor,
        // small rocks and dead trees more common on the higher slopes —
        // mirrors TerrainColor's own height bands so clutter matches the
        // ground it's sitting on instead of looking scattered at random.
        float hNorm = Clamp(y / terrainMaxH, 0.f, 1.f);
        float kindRoll = Hash2(i * 5 + 3, 43);
        int kind;
        if (hNorm < 0.30f)      kind = (kindRoll < 0.75f) ? 0 : 2;   // bush, rare rock
        else if (hNorm < 0.60f) kind = (kindRoll < 0.40f) ? 0 : (kindRoll < 0.75f ? 1 : 2);
        else                    kind = (kindRoll < 0.55f) ? 2 : 1;   // rock-heavy, occasional dead tree

        float scale = 0.7f + Hash2(i * 7 + 5, 61) * 0.7f;
        float yaw   = Hash2(i * 11 + 9, 29) * 360.f;
        unsigned int seed = (unsigned int)(i * 2654435761u + 1);

        decor.push_back({ { x, y, z }, scale, yaw, kind, seed });
    }
}

void Level::LoadTestLevel() {
    GenerateTerrain();   // one-time GPU build; cheap no-op afterwards

    triggers.clear();
    enemySpawns.clear();

    PlaceProps();
    PlaceDecor();

    // Player starts on the valley floor, facing north (-Z) into the basin.
    playerSpawn = { { 0.f, HeightAt(0.f, 30.f), 30.f }, 180.f };

    // Enemy positions sit on the terrain (Y resolved each spawn).
    enemySpawns = {
        { { -15.f, HeightAt(-15.f, -6.f),  -6.f },  90.f },
        { {  15.f, HeightAt( 15.f, -8.f),  -8.f }, 270.f },
        { {   0.f, HeightAt(  0.f, -24.f),-24.f }, 180.f },
        { { -22.f, HeightAt(-22.f,-16.f), -16.f }, 120.f },
        { {  22.f, HeightAt( 22.f,-18.f), -18.f }, 240.f },
    };

    // Story trigger near the centre of the valley.
    triggers.push_back({
        { { -6.f, 0.f, -8.f }, { 6.f, 6.f, -2.f } },
        "zone_alpha"
    });
}

// ─────────────────────────────────────────────────────────────────────────────
// Draw
// ─────────────────────────────────────────────────────────────────────────────

void Level::Draw() const {
    if (terrainLoaded)
        DrawModel(terrain, { 0.f, 0.f, 0.f }, 1.f, WHITE);

    // Cover — same collider footprint as always (see PlaceProps), drawn as
    // a rock cluster / sandbag wall / rubble pile instead of a flat box.
    for (const auto& p : props) {
        float w  = p.bounds.max.x - p.bounds.min.x;
        float h  = p.bounds.max.y - p.bounds.min.y;
        float d  = p.bounds.max.z - p.bounds.min.z;
        Vector3 floorPos = { (p.bounds.min.x + p.bounds.max.x) * 0.5f,
                              p.bounds.min.y,
                              (p.bounds.min.z + p.bounds.max.z) * 0.5f };
        unsigned int seed = (unsigned int)(fabsf(floorPos.x) * 131.f + fabsf(floorPos.z) * 977.f) + 1u;
        switch (p.kind) {
            case 1:  Props::DrawSandbagWall(floorPos, w, d, h, 0.f, seed); break;
            case 2:  Props::DrawRubblePile(floorPos, w, d, h, seed);       break;
            default: Props::DrawRockCluster(floorPos, w, d, h, seed);      break;
        }
    }

    // Non-collider ground clutter (see PlaceDecor).
    for (const auto& dp : decor) {
        switch (dp.kind) {
            case 1:  Props::DrawDeadTree(dp.pos, dp.scale, dp.yawDeg, dp.seed);  break;
            case 2:  Props::DrawRockSmall(dp.pos, dp.scale, dp.seed);           break;
            default: Props::DrawBush(dp.pos, dp.scale, dp.seed);                break;
        }
    }
}

void Level::CheckTriggers(Vector3 playerPos,
                           std::function<void(const std::string&)> cb) {
    for (auto& t : triggers) {
        if (t.fired) continue;
        if (CheckCollisionBoxSphere(t.bounds, playerPos, 0.5f)) {
            t.fired = true;
            cb(t.id);
        }
    }
}
