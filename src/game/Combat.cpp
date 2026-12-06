#include "game/Combat.h"
#include "raymath.h"
#include <cmath>

namespace Combat {

static float Rand(float lo, float hi) {
    return lo + (hi - lo) * (float)GetRandomValue(0, 10000) / 10000.f;
}

float EnemyAccuracy(float dist, bool evasive) {
    // 0.25 at mid range (design doc: 0.20, which gave 13 s): two shooters at
    // 15 m have to kill in 8-12 s including the reaction and the missed burst.
    float a = dist < 10.f ? 0.35f : (dist < 25.f ? 0.25f : 0.08f);
    return evasive ? a * 0.5f : a;
}

BulletHit TraceBullet(Ray ray, float range, const Level& level,
                      const std::vector<Enemy>& enemies) {
    BulletHit    out;
    RayCollision world = level.Raycast(ray, range);
    if (world.hit) {
        out.hit      = true;
        out.distance = world.distance;
        out.point    = world.point;
        out.normal   = world.normal;
    }

    float closest = world.hit ? world.distance : range;
    for (int i = 0; i < (int)enemies.size(); i++) {
        if (!enemies[i].IsAlive()) continue;
        RayCollision hit = GetRayCollisionBox(ray, enemies[i].GetBounds());
        if (hit.hit && hit.distance < closest) {
            closest      = hit.distance;
            out.hit      = true;
            out.distance = hit.distance;
            out.point    = hit.point;
            out.normal   = hit.normal;
            out.enemy    = i;
        }
    }
    return out;
}

BulletHit FirePlayerBullet(Ray ray, float range, float damage, const Level& level,
                           std::vector<Enemy>& enemies) {
    BulletHit hit = TraceBullet(ray, range, level, enemies);

    for (auto& e : enemies)
        if (Vector3Distance(e.position, ray.position) < kHearShotRange) e.Alert(ray.position);

    if (hit.enemy >= 0) {
        Enemy& victim = enemies[hit.enemy];
        victim.TakeDamage(damage);
        if (victim.IsAlive()) {
            victim.Alert(ray.position);
        } else {
            hit.killed = true;
            for (auto& e : enemies)
                if (e.state == EnemyState::PATROL &&
                    Vector3Distance(e.position, victim.position) < kNeighbourRange)
                    e.Alert(victim.position);
        }
    }
    return hit;
}

// A holder keeps its token until it stops attacking; free ones go to the
// nearest attackers.
static void AssignTokens(const EnemyTarget& target, std::vector<Enemy>& enemies) {
    int held = 0;
    for (auto& e : enemies) {
        if (e.state != EnemyState::ATTACK) e.hasToken = false;
        if (e.hasToken) held++;
    }
    for (; held < kMaxAimed; held++) {
        Enemy* best     = nullptr;
        float  bestDist = 1e9f;
        for (auto& e : enemies) {
            if (e.state != EnemyState::ATTACK || e.hasToken) continue;
            float d = Vector3Distance(e.position, target.chest);
            if (d < bestDist) { bestDist = d; best = &e; }
        }
        if (!best) break;
        best->hasToken = true;
    }
}

static EnemyShot ResolveShot(const Enemy& e, const EnemyTarget& target, const Level& level) {
    EnemyShot s;
    s.from = e.Muzzle();
    float dist = Vector3Distance(e.Eye(), target.chest);

    bool aimed = e.hasToken && !e.warningBurst;
    if (aimed && Rand(0.f, 1.f) < EnemyAccuracy(dist, target.evasive)) {
        // Sight is checked a few times a second; the player may have ducked since.
        bool chest = level.LineClear(s.from, target.chest);
        if (chest || level.LineClear(s.from, target.eye)) {
            s.hitPlayer = true;
            s.to        = chest ? target.chest : target.eye;
            return s;
        }
    }

    // Miss: past the player on either side, high or into the ground in front,
    // aimed at where the enemy believes the player is.
    Vector3 aim  = e.lastKnown;
    Vector3 dir  = Vector3Normalize(Vector3Subtract(aim, s.from));
    Vector3 side = { dir.z, 0.f, -dir.x };
    float   lat  = Rand(0.5f, aimed ? 1.2f : 2.0f) * (GetRandomValue(0, 1) ? 1.f : -1.f);
    aim   = Vector3Add(aim, Vector3Scale(side, lat));
    aim.y += Rand(-1.0f, 0.9f);

    const float  kReach = 120.f;
    Ray          ray = { s.from, Vector3Normalize(Vector3Subtract(aim, s.from)) };
    RayCollision rc  = level.Raycast(ray, kReach);
    s.hitWorld = rc.hit;
    s.to       = rc.hit ? rc.point : Vector3Add(ray.position, Vector3Scale(ray.direction, kReach));
    s.normal   = rc.normal;
    return s;
}

float UpdateEnemies(float dt, const EnemyTarget& target, const Level& level,
                    std::vector<Enemy>& enemies, std::vector<EnemyShot>& shots) {
    float damage = 0.f;
    AssignTokens(target, enemies);
    for (auto& e : enemies) {
        e.Update(dt, target, level);
        // Keep the enemy planted on the terrain surface.
        e.position.y = level.HeightAt(e.position.x, e.position.z);

        for (int i = 0; i < e.shotsFired; i++) {
            shots.push_back(ResolveShot(e, target, level));
            if (shots.back().hitPlayer) damage += e.attackDamage;
        }
        if (e.shotsFired > 0 && e.BurstDone()) e.warningBurst = false;
    }
    return damage;
}

} // namespace Combat
