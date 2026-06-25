#include "game/Level.h"

static const Color C_FLOOR = {  28,  34,  20, 255 };
static const Color C_WALL  = {  48,  52,  40, 255 };
static const Color C_COVER = {  66,  58,  40, 255 };

static LevelProp MakeProp(float x, float y, float z,
                           float w, float h, float d, Color col) {
    return {
        { { x - w*0.5f, y,     z - d*0.5f },
          { x + w*0.5f, y + h, z + d*0.5f } },
        col
    };
}

void Level::LoadTestLevel() {
    props.clear();
    colliders.clear();
    triggers.clear();
    enemySpawns.clear();

    // Player spawns facing north (-Z)
    playerSpawn = { { 0.f, 0.f, 12.f }, 180.f };

    const float S  = floorSize * 0.5f;
    const float WH = 4.f, WT = 1.f;

    auto addWall = [&](float x, float z, float w, float d) {
        auto p = MakeProp(x, 0.f, z, w, WH, d, C_WALL);
        props.push_back(p);
        colliders.push_back(p.bounds);
    };

    // Border walls
    addWall(  0.f,  S,  floorSize + WT * 2.f, WT);
    addWall(  0.f, -S,  floorSize + WT * 2.f, WT);
    addWall( -S,   0.f, WT, floorSize);
    addWall(  S,   0.f, WT, floorSize);

    // Interior cover — two rows for tactical play
    struct CoverDef { float x, z, w, d, h; };
    const CoverDef covers[] = {
        // Mid-field cover row
        { -8.f,   2.f, 3.2f, 1.2f, 1.2f },
        {  8.f,   2.f, 3.2f, 1.2f, 1.2f },
        {  0.f,  -4.f, 1.2f, 3.2f, 1.2f },
        // Forward cover row
        { -14.f, -10.f, 4.f, 1.2f, 1.4f },
        {   0.f, -10.f, 4.f, 1.2f, 1.4f },
        {  14.f, -10.f, 4.f, 1.2f, 1.4f },
        // Deep cover
        { -8.f,  -20.f, 2.f, 2.f, 1.6f },
        {  8.f,  -20.f, 2.f, 2.f, 1.6f },
        {  0.f,  -20.f, 6.f, 1.2f, 1.2f },
    };
    for (const auto& c : covers) {
        auto p = MakeProp(c.x, 0.f, c.z, c.w, c.h, c.d, C_COVER);
        props.push_back(p);
        colliders.push_back(p.bounds);
    }

    // Enemy spawn points with patrol partner
    enemySpawns = {
        { { -12.f, 0.f, -18.f },  90.f },
        { {  12.f, 0.f, -18.f }, 270.f },
        { {   0.f, 0.f, -24.f }, 180.f },
    };

    // Trigger zone — story hook
    triggers.push_back({
        { { -6.f, 0.f, -8.f }, { 6.f, 3.f, -2.f } },
        "zone_alpha"
    });
}

void Level::Draw() const {
    // Floor
    DrawPlane({ 0.f, 0.f, 0.f }, { floorSize, floorSize }, C_FLOOR);

    // Subtle grid
    Color gc = { 38, 44, 28, 100 };
    float S  = floorSize * 0.5f;
    for (float i = -S; i <= S; i += 5.f) {
        DrawLine3D({ i, 0.01f, -S }, { i, 0.01f,  S }, gc);
        DrawLine3D({ -S, 0.01f, i }, {  S, 0.01f, i }, gc);
    }

    // Props
    for (const auto& p : props) {
        float w  = p.bounds.max.x - p.bounds.min.x;
        float h  = p.bounds.max.y - p.bounds.min.y;
        float d  = p.bounds.max.z - p.bounds.min.z;
        float cx = (p.bounds.min.x + p.bounds.max.x) * 0.5f;
        float cy =  p.bounds.min.y + h * 0.5f;
        float cz = (p.bounds.min.z + p.bounds.max.z) * 0.5f;
        DrawCube({ cx, cy, cz }, w, h, d, p.color);
        DrawCubeWires({ cx, cy, cz }, w, h, d,
                      { p.color.r, p.color.g, p.color.b, 70 });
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
