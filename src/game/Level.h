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
};

struct LevelProp {
    BoundingBox bounds;
    Color       color;
};

class Level {
public:
    void LoadTestLevel();
    void Draw() const;
    void CheckTriggers(Vector3 playerPos,
                       std::function<void(const std::string&)> cb);

    const std::vector<BoundingBox>& Colliders() const { return colliders; }

    SpawnPoint              playerSpawn;
    std::vector<SpawnPoint> enemySpawns;

private:
    std::vector<LevelProp>     props;
    std::vector<TriggerVolume> triggers;
    std::vector<BoundingBox>   colliders;

    float floorSize = 60.f;
};
