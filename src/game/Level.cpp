#include "game/Level.h"
#include "game/Props.h"
#include "game/WorldArt.h"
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
    for (const auto& box : covers) {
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
    WorldArt::SetupTerrain(terrain);
}

// ─────────────────────────────────────────────────────────────────────────────
// Props (cover) + spawns + triggers — rebuilt each load, sit on the terrain
// ─────────────────────────────────────────────────────────────────────────────

static const Color C_COVER = { 66, 58, 40, 255 };

void Level::PlaceProps() {
    props.clear();
    covers.clear();

    // Layout and the reasons for it: docs/production/02-level-design.md 6.2.
    // Heights: 1.2 m (shoot over, crouch behind) or 2.4 m (blocks sight).
    // Never 1.35-1.8 m: the player would see over it and not be seen.
    struct CoverDef { float x, z, w, d, h; int kind; };
    static const CoverDef kCovers[] = {
        // Approach and orchard
        {  -3.f,   38.f,  4.0f, 0.5f, 1.2f, 1 },   // K1
        {   4.f,   31.f,  3.0f, 1.2f, 1.2f, 0 },   // K2
        {  -5.f,   24.f,  3.0f, 0.5f, 1.2f, 1 },   // K3
        {   3.f,   19.f,  3.4f, 1.4f, 1.2f, 2 },   // K4
        {  -6.f,    8.f,  3.0f, 1.2f, 1.2f, 0 },   // K5
        {   7.f,    6.f,  3.0f, 1.2f, 1.2f, 0 },   // K6
        // Ruined house: one opening south, two north
        {  -5.5f,  -1.f,  5.0f, 0.5f, 2.4f, 3 },   // V1
        {   4.5f,  -1.f,  5.0f, 0.5f, 2.4f, 3 },   // V2
        {  -8.f,   -5.f,  0.5f, 8.0f, 2.4f, 3 },   // V3
        {   7.f,   -5.f,  0.5f, 8.0f, 2.4f, 3 },   // V4
        {  -0.25f, -9.f,  7.5f, 0.5f, 2.4f, 3 },   // V5
        // Yard
        {  -6.f,  -13.f,  3.0f, 0.5f, 1.2f, 1 },   // K7
        {   6.f,  -13.f,  3.0f, 0.5f, 1.2f, 1 },   // K8
        {  -1.f,  -19.f,  4.0f, 1.4f, 1.2f, 2 },   // K9
        {  -4.f,  -25.f,  3.0f, 1.2f, 1.2f, 0 },   // K10
        {   5.f,  -26.f,  3.0f, 1.2f, 1.2f, 0 },   // K11
        { -20.f,  -17.f,  4.0f, 1.4f, 2.4f, 2 },   // H1
        {  18.f,  -19.f,  4.0f, 1.4f, 2.4f, 2 },   // H2
        // Nest
        {  -9.f,  -30.f,  4.0f, 1.2f, 1.2f, 2 },   // P
        {   0.f,  -42.f,  4.0f, 0.5f, 1.2f, 1 },   // N
        // The truck in the ditch by the start
        {   6.f,   55.f,  7.0f, 3.0f, 3.0f, 4 },   // T
    };
    for (const auto& c : kCovers) {
        float hw = c.w * 0.5f, hd = c.d * 0.5f;
        float gy = HeightAt(c.x, c.z), low = gy;   // reach the ground at every corner
        for (float sx : { -hw, hw })
            for (float sz : { -hd, hd }) low = fminf(low, HeightAt(c.x + sx, c.z + sz));
        props.push_back({ { { c.x - hw, low,      c.z - hd },
                            { c.x + hw, gy + c.h, c.z + hd } }, C_COVER, c.kind });
        covers.push_back(props.back().bounds);
    }

    const float kFar = 200.f;
    blockers = covers;
    blockers.push_back({ { -kFar, -kFar, -kFar }, { kMinX, kFar,  kFar } });
    blockers.push_back({ { kMaxX, -kFar, -kFar }, {  kFar, kFar,  kFar } });
    blockers.push_back({ { -kFar, -kFar, -kFar }, {  kFar, kFar, kMinZ } });
    blockers.push_back({ { -kFar, -kFar, kMaxZ }, {  kFar, kFar,  kFar } });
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

        // Keep the combat corridor clear: a bush there looks like cover and isn't.
        if (fabsf(x) < 10.f && z > -40.f && z < 50.f) continue;
        bool overlaps = false;
        for (const auto& b : covers)
            overlaps = overlaps || (x > b.min.x - 1.f && x < b.max.x + 1.f &&
                                    z > b.min.z - 1.f && z < b.max.z + 1.f);
        if (overlaps) continue;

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

        // No other trees on the northern slope: the landmark stands alone.
        if (kind == 1 && z < -30.f) kind = 2;

        float scale = 0.7f + Hash2(i * 7 + 5, 61) * 0.7f;
        float yaw   = Hash2(i * 11 + 9, 29) * 360.f;
        unsigned int seed = (unsigned int)(i * 2654435761u + 1);

        decor.push_back({ { x, y, z }, scale, yaw, kind, seed });
    }

    // Landmark: the dead tree above the nest, a little left of the
    // house as seen from the start.
    decor.push_back({ { -5.f, HeightAt(-5.f, -51.f), -51.f }, 5.5f, 0.f, 1, 4u });
}

void Level::LoadTestLevel() {
    GenerateTerrain();   // one-time GPU build; cheap no-op afterwards

    triggers.clear();
    enemySpawns.clear();

    PlaceProps();
    PlaceDecor();

    // On the south slope by the truck, the whole route in view. It is too steep
    // to climb back up: from here the only way is down.
    playerSpawn = { { 0.f, HeightAt(0.f, 53.f), 53.f }, 180.f };

    // Each walks 8 m along its yaw and back (Game::SpawnEnemies). A shot is
    // heard at 80 m, so in the orchard the first one wakes all five, and the
    // yard comes round the house. Stand-in until the waves are triggered.
    auto post = [&](float x, float z, float yaw) {
        enemySpawns.push_back({ { x, HeightAt(x, z), z }, yaw, 30.f });
    };
    post( -6.f,   6.f,  50.f);   // orchard pair
    post(  7.f,   4.f, 310.f);
    post( -4.f, -27.f,   0.f);   // yard
    post(  5.f, -28.f,   0.f);
    post(  8.f, -22.f, 270.f);

    // Inside the house.
    triggers.push_back({
        { { -8.f, 0.f, -9.f }, { 7.f, 6.f, -1.f } },
        "zone_alpha"
    });
}

// ─────────────────────────────────────────────────────────────────────────────
// Draw
// ─────────────────────────────────────────────────────────────────────────────

void Level::Draw() const {
    if (terrainLoaded)
        DrawModel(terrain, { 0.f, 0.f, 0.f }, 1.f, WHITE);

    WorldArt::BeginProps();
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
            case 1: {
                Props::DrawSandbagWall(floorPos, w, d, h, 0.f, seed);
                // Ammunition on the ground behind it, on alternate ends.
                float   side = seed % 2 ? 1.f : -1.f;
                Vector3 box  = { floorPos.x + side * (w * 0.5f - 0.5f), 0.f, p.bounds.max.z + 0.35f };
                box.y = HeightAt(box.x, box.z);
                WorldArt::DrawProp(WorldArt::Prop::AMMO_BOX, box, side * 20.f);
                break;
            }
            case 2:  Props::DrawRubblePile(floorPos, w, d, h, seed);       break;
            case 3:  Props::DrawRuinWall(floorPos, w, d, h, seed);         break;
            case 4: {
                // Tilted with the slope it slid down, long side along X.
                Vector3 at   = { floorPos.x, HeightAt(floorPos.x, floorPos.z), floorPos.z };
                float   rise = HeightAt(at.x, at.z + 1.f) - HeightAt(at.x, at.z - 1.f);
                float   roll = -RAD2DEG * atan2f(rise, 2.f);
                if (WorldArt::HasProp(WorldArt::Prop::TRUCK))
                    WorldArt::DrawProp(WorldArt::Prop::TRUCK, { at.x, at.y - 0.25f, at.z }, 0.f, 1.f, roll);
                else
                    Props::DrawTruckPlaceholder(at, roll);
                break;
            }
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
    WorldArt::EndProps();

    for (const auto& p : props) {
        float hw = (p.bounds.max.x - p.bounds.min.x) * 0.5f, hd = (p.bounds.max.z - p.bounds.min.z) * 0.5f;
        WorldArt::DrawShadow({ p.bounds.min.x + hw, 0.f, p.bounds.min.z + hd }, hw + 0.7f, hd + 0.7f,
                             [this](float x, float z) { return HeightAt(x, z); });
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
