#pragma once
#include "raylib.h"
#include "game/Enemy.h"
#include "game/Level.h"
#include <vector>

// Fight rules shared by Game and the headless self-test: no input, drawing or
// audio calls in here.
namespace Combat {

struct BulletHit {
    bool    hit      = false;
    float   distance = 0.f;
    Vector3 point    = {};
    Vector3 normal   = {};
    int     enemy    = -1;   // index into the enemies vector, -1 = world
};

// First thing a player's bullet meets: cover, terrain or a living enemy.
BulletHit TraceBullet(Ray ray, float range, const Level& level,
                      const std::vector<Enemy>& enemies);

} // namespace Combat
