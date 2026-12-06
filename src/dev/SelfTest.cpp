#include "dev/SelfTest.h"
#include "game/Combat.h"
#include "game/Level.h"
#include "raylib.h"
#include "raymath.h"
#include <cmath>
#include <cstdarg>
#include <cstdio>

namespace {

int failures = 0;

void Check(const char* name, bool ok, const char* fmt, ...) {
    char    detail[256];
    va_list va;
    va_start(va, fmt);
    vsnprintf(detail, sizeof(detail), fmt, va);
    va_end(va);
    printf("%s  %-44s %s\n", ok ? "PASS" : "FAIL", name, detail);
    if (!ok) failures++;
}

Vector3 OnGround(const Level& level, float x, float z, float up = 0.f) {
    return { x, level.HeightAt(x, z) + up, z };
}

Ray Toward(Vector3 from, Vector3 to) {
    return { from, Vector3Normalize(Vector3Subtract(to, from)) };
}

// ── Row 2: one world ray for bullets and sight ───────────────────────────────

// Does a bullet from the player's eye at `from` reach an enemy's chest at `at`,
// and does that enemy (facing the player) see the player within 3 s?
void ShootAndSee(const Level& level, Vector3 from, Vector3 at, bool& damaged, bool& seen) {
    std::vector<Enemy> es(1);
    float yaw = RAD2DEG * atan2f(from.x - at.x, from.z - at.z);
    es[0].Init(at, yaw, {});
    es[0].detectionRange = 60.f;

    Vector3 eye = { from.x, from.y + 1.75f, from.z };
    Combat::BulletHit h = Combat::TraceBullet(Toward(eye, { at.x, at.y + 1.1f, at.z }), 300.f, level, es);
    damaged = h.enemy == 0;

    seen = false;
    for (int i = 0; i < 180; i++) {
        es[0].Update(1.f / 60.f, { eye.x, eye.y - 0.4f, eye.z }, level);
        if (es[0].state != EnemyState::PATROL) seen = true;
    }
}

void TestRaycast(const Level& level) {
    bool dmg, seen;
    // The 2.4 x 2.4 x 1.8 m rock at (24, -4), player to the south.
    ShootAndSee(level, OnGround(level, 24.f, 12.f), OnGround(level, 24.f, -6.f), dmg, seen);
    Check("enemy behind rock: no damage, no sight", !dmg && !seen, "damaged=%d seen=%d", dmg, seen);
    ShootAndSee(level, OnGround(level, 20.f, 12.f), OnGround(level, 20.f, -6.f), dmg, seen);
    Check("same distance, clear line: both work", dmg && seen, "damaged=%d seen=%d", dmg, seen);

    Combat::BulletHit wall = Combat::TraceBullet(
        Toward(OnGround(level, 24.f, 12.f, 1.75f), OnGround(level, 24.f, -6.f, 1.1f)), 300.f, level, {});
    Check("bullet lands on the rock face", wall.hit && fabsf(wall.point.z + 2.8f) < 0.05f, "z=%.2f", wall.point.z);

    // Terrain only: walk over random pairs, keep one blocked by a hill and
    // confirm by brute-force height sampling that the hill is really there.
    int hills = 0, hillBad = 0, clears = 0, clearBad = 0;
    SetRandomSeed(3);
    for (int i = 0; i < 20000 && (hills < 30 || clears < 30); i++) {
        auto rnd = [] { return (float)GetRandomValue(-700, 700) / 10.f; };
        Vector3 a = OnGround(level, rnd(), rnd()), b = OnGround(level, rnd(), rnd());
        float d = Vector3Distance(a, b);
        if (d < 15.f || d > 45.f) continue;
        Vector3 ea = { a.x, a.y + 1.75f, a.z }, cb = { b.x, b.y + 1.1f, b.z };
        bool box = false;
        for (const auto& c : level.Colliders()) {
            Vector3 p = { 3.f, 3.f, 3.f };
            BoundingBox big = { Vector3Subtract(c.min, p), Vector3Add(c.max, p) };
            RayCollision rc = GetRayCollisionBox(Toward(ea, cb), big);
            if (rc.hit && rc.distance < d + 3.f) box = true;
        }
        if (box) continue;
        float lowest = 1e9f;   // clearance of the sight line over the ground
        for (int k = 1; k < 1000; k++) {
            Vector3 p = Vector3Lerp(ea, cb, k / 1000.f);
            lowest = fminf(lowest, p.y - level.HeightAt(p.x, p.z));
        }
        if (lowest < -0.5f && hills < 30) {
            hills++;
            ShootAndSee(level, a, b, dmg, seen);
            if (dmg || seen) hillBad++;
        } else if (lowest > 0.6f && clears < 30) {
            clears++;
            ShootAndSee(level, a, b, dmg, seen);
            if (!dmg || !seen) clearBad++;
        }
    }
    Check("enemy behind hill: no damage, no sight", hills >= 5 && !hillBad, "%d pairs, %d bad", hills, hillBad);
    Check("open ground: both work", clears >= 5 && !clearBad, "%d pairs, %d bad", clears, clearBad);
}

} // namespace

namespace SelfTest {

int Run() {
    SetTraceLogLevel(LOG_WARNING);
    failures = 0;

    SetRandomSeed(7);
    int a = GetRandomValue(0, 1000000), b = GetRandomValue(0, 1000000);
    SetRandomSeed(7);
    Check("seed repeats random sequence",
          a == GetRandomValue(0, 1000000) && b == GetRandomValue(0, 1000000), "%d %d", a, b);

    Level level;
    level.LoadTestLevel();
    TestRaycast(level);

    printf("%s (%d failed)\n", failures ? "SELFTEST FAILED" : "SELFTEST OK", failures);
    return failures;
}

} // namespace SelfTest
