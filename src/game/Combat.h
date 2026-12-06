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
    HitZone zone     = HitZone::NONE;
    bool    killed   = false;
};

struct EnemyShot {
    Vector3 from       = {};
    Vector3 to         = {};      // where the bullet stopped
    Vector3 normal     = {};
    bool    hitPlayer  = false;
    bool    hitWorld   = false;
};

constexpr float kHearShotRange  = 80.f;
constexpr float kNeighbourRange = 25.f;   // notices a death this close
constexpr int   kMaxAimed       = 2;      // attack tokens

// Chance that one aimed enemy bullet hits a player in plain sight.
float EnemyAccuracy(float dist, bool evasive);

float ZoneMultiplier(HitZone zone);

// Random direction inside a cone of half-angle spreadDeg, even over its disc.
Vector3 SpreadDir(Vector3 forward, float spreadDeg);

// First thing a player's bullet meets: cover, terrain or a living enemy.
BulletHit TraceBullet(Ray ray, float range, const Level& level,
                      const std::vector<Enemy>& enemies);

// One player bullet (unit direction): trace, damage, and everyone who hears, feels or sees it
// reacts.
BulletHit FirePlayerBullet(Ray ray, float range, float damage, const Level& level,
                           std::vector<Enemy>& enemies);

// Runs every enemy for a frame, hands out the attack tokens and resolves their
// bullets (appended to shots). Returns the damage done to the player.
float UpdateEnemies(float dt, const EnemyTarget& target, const Level& level,
                    std::vector<Enemy>& enemies, std::vector<EnemyShot>& shots);

} // namespace Combat
