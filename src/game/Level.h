#pragma once
#include "raylib.h"
#include <vector>
#include <string>
#include <functional>

struct TriggerVolume {
    BoundingBox bounds;
    std::string id;
    bool        fired = false;
};

struct SpawnPoint {
    Vector3 position;
    float   yawDeg;
    float   sightRange = 45.f;   // enemy spawns: how far it notices the player
};

struct LevelProp {
    BoundingBox bounds;
    Color       color;
    // 0=rock cluster, 1=sandbag wall, 2=rubble pile — see Level::Draw /
    // Props::DrawRockCluster & co. Purely a visual pick; `bounds` (the
    // actual collider) is unaffected by which one draws.
    int         kind = 0;
};

// Non-collider ground clutter (Level::PlaceDecor) — bushes/dead trees/small
// rocks scattered across the valley purely for visual density; never
// checked against movement or line-of-sight.
struct DecorProp {
    Vector3      pos;
    float        scale;
    float        yawDeg;
    int          kind;   // 0=bush, 1=dead tree, 2=small rock
    unsigned int seed;
};

class Level {
public:
    ~Level();

    void LoadTestLevel();
    void Draw() const;
    void CheckTriggers(Vector3 playerPos,
                       std::function<void(const std::string&)> cb);

    const std::vector<BoundingBox>& Colliders() const { return colliders; }

    // Terrain queries
    float HeightAt(float x, float z) const;   // world ground height (Y) at (x,z)
    // Nearest hit of a ray (unit direction) against cover boxes and terrain
    // within maxDist — the one test for both bullets and enemy sight.
    RayCollision Raycast(Ray ray, float maxDist) const;
    bool  LineClear(Vector3 from, Vector3 to) const;
    float Extent() const { return terrainExtent; }  // half-size of the playfield

    SpawnPoint              playerSpawn;
    std::vector<SpawnPoint> enemySpawns;

private:
    // ── Heightmap terrain ────────────────────────────────────────────────────
    Model     terrain        = {};
    bool      terrainLoaded  = false;
    Texture2D terrainTex     = {};
    bool      terrainTexOk   = false;

    std::vector<float> heights;        // normalized [0,1], hmN × hmN, row-major
    int     hmN          = 192;        // heightmap resolution
    float   terrainExtent = 75.f;      // playfield spans [-extent, +extent] in X/Z
    float   terrainMaxH   = 22.f;      // peak height in world units
    Vector3 terrainOffset = {};        // model translation (centres the mesh)

    void  GenerateHeights();   // CPU part, also used without a window (--selftest)
    void  GenerateTerrain();
    void  UnloadTerrain();
    float SampleNorm(float fx, float fz) const;   // bilinear, normalized height

    // ── Props / gameplay ─────────────────────────────────────────────────────
    std::vector<LevelProp>     props;
    std::vector<DecorProp>     decor;
    std::vector<TriggerVolume> triggers;
    std::vector<BoundingBox>   colliders;

    void PlaceProps();
    void PlaceDecor();
};
