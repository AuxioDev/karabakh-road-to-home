#include "dev/SelfTest.h"
#include "game/Combat.h"
#include "game/Level.h"
#include "game/Player.h"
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

// ── Row 3: movement ──────────────────────────────────────────────────────────

float PathSpeed(PlayerInput in, float dt) {
    Player p;
    p.Init({}, 180.f, 500.f);
    GameConfig cfg;
    int n = (int)(2.f / dt);
    for (int i = 0; i < n; i++) p.Update(dt, cfg, in, {}, [](float, float) { return 0.f; });
    return Vector3Length(p.foot) / (n * dt);
}

void TestMovement(const Level& level) {
    GameConfig  cfg;
    const float dt   = 1.f / 60.f;
    auto        flat = [](float, float) { return 0.f; };
    auto        land = [&](float x, float z) { return level.HeightAt(x, z); };

    PlayerInput walk, sprint, crouch;
    walk.forward = sprint.forward = crouch.forward = true;
    sprint.sprint = crouch.crouch = true;
    float w = PathSpeed(walk, dt), s = PathSpeed(sprint, dt), c = PathSpeed(crouch, dt);
    Check("speeds 3.8 / 6.5 / 1.9", fabsf(w - 3.8f) < 0.02f && fabsf(s - 6.5f) < 0.02f && fabsf(c - 1.9f) < 0.02f,
          "%.2f %.2f %.2f", w, s, c);

    for (int fps : { 30, 60, 144 }) {
        Player p;
        p.Init({}, 180.f, 500.f);
        PlayerInput in;
        in.jump = true;
        float apex = 0.f;
        for (int i = 0; i < fps; i++) {
            p.Update(1.f / fps, cfg, in, {}, flat);
            in.jump = false;
            apex = fmaxf(apex, p.foot.y);
        }
        Check("jump apex about 0.65 m", fabsf(apex - 0.65f) < 0.03f && p.grounded, "%d fps: %.3f m", fps, apex);
    }

    // Sprint across the real terrain and jump 20 times at varied bob phases.
    {
        Player p;
        p.Init(OnGround(level, 0.f, 30.f), 90.f, level.Extent());
        int   jumped = 0, airborneWalking = 0;
        float bobbed = 0.f;
        for (int k = 0; k < 20; k++) {
            p.yaw = k % 2 ? 90.f : 270.f;
            for (int i = 0; i < 40 + k; i++) {
                p.Update(dt, cfg, sprint, {}, land);
                if (!p.grounded) airborneWalking++;
                bobbed = fmaxf(bobbed, fabsf(p.bobOffset));
            }
            PlayerInput in = sprint;
            in.jump = true;
            p.Update(dt, cfg, in, {}, land);
            if (p.velY > 0.f) jumped++;
            for (int i = 0; i < 60; i++) p.Update(dt, cfg, sprint, {}, land);
        }
        Check("jump while sprinting 20 of 20", jumped == 20 && airborneWalking == 0 && bobbed > 0.05f,
              "%d jumps, %d frames airborne without jumping", jumped, airborneWalking);
    }

    // Crouch eases instead of snapping.
    {
        Player p;
        p.Init({}, 180.f, 500.f);
        PlayerInput in;
        in.crouch = true;
        float prev = p.camera.position.y, biggest = 0.f;
        for (int i = 0; i < 30; i++) {
            p.Update(dt, cfg, in, {}, flat);
            biggest = fmaxf(biggest, prev - p.camera.position.y);
            prev = p.camera.position.y;
        }
        Check("crouch is smooth", biggest < 0.08f && fabsf(prev - Player::kCrouchEye) < 0.001f,
              "biggest step %.3f m, ends at %.2f m", biggest, prev);
    }

    // Try to get out of the valley: every heading, straight and zigzag, always
    // sprinting and jumping, for a minute each.
    {
        float highest = 0.f, farthest = 0.f;
        for (int h = 0; h < 72; h++) {
            for (int style = 0; style < 4; style++) {
                Player p;
                p.Init(OnGround(level, 0.f, 30.f), h * 5.f, level.Extent());
                PlayerInput in = sprint;
                in.jump = style % 2 == 1;
                for (int i = 0; i < 60 * 60; i++) {
                    if (style >= 2) p.yaw = h * 5.f + ((i / 90) % 2 ? 55.f : -55.f);
                    p.Update(dt, cfg, in, level.Colliders(), land);
                }
                highest  = fmaxf(highest, level.HeightAt(p.foot.x, p.foot.z));
                farthest = fmaxf(farthest, sqrtf(p.foot.x * p.foot.x + p.foot.z * p.foot.z));
            }
        }
        Check("valley rim can't be climbed", highest < 9.f && farthest < 55.f,
              "288 one-minute runs: highest %.1f m (rim 18-22), farthest %.1f m", highest, farthest);
    }

    // And never stuck: from any point, walking to the centre gets to the floor.
    {
        SetRandomSeed(5);
        int stuck = 0;
        for (int k = 0; k < 300; k++) {
            Player p;
            p.Init(OnGround(level, (float)GetRandomValue(-70, 70), (float)GetRandomValue(-70, 70)),
                   0.f, level.Extent());
            for (int i = 0; i < 60 * 40; i++) {
                p.yaw = RAD2DEG * atan2f(-p.foot.x, -p.foot.z);
                p.Update(dt, cfg, walk, {}, land);
            }
            if (sqrtf(p.foot.x * p.foot.x + p.foot.z * p.foot.z) > 32.f) stuck++;
        }
        Check("not stuck on slopes", stuck == 0, "%d of 300 starts stuck", stuck);
    }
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
    TestMovement(level);

    printf("%s (%d failed)\n", failures ? "SELFTEST FAILED" : "SELFTEST OK", failures);
    return failures;
}

} // namespace SelfTest
