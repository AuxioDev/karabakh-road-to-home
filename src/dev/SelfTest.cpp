#include "dev/SelfTest.h"
#include "core/Audio.h"
#include "game/Combat.h"
#include "game/Level.h"
#include "game/Player.h"
#include "game/Weapon.h"
#include "raylib.h"
#include "raymath.h"
#include <cmath>
#include <cstdarg>
#include <chrono>
#include <cstdio>
#include <thread>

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

EnemyTarget StandingTarget(Vector3 foot) {
    EnemyTarget t;
    t.eye   = { foot.x, foot.y + Player::kEyeHeight, foot.z };
    t.chest = { foot.x, foot.y + Player::kEyeHeight - 0.4f, foot.z };
    return t;
}

// ── Row 2: one world ray for bullets and sight ───────────────────────────────

// Does a bullet from the player's eye at `from` reach an enemy's chest at `at`,
// and does that enemy (facing the player) see the player within 3 s?
void ShootAndSee(const Level& level, Vector3 from, Vector3 at, bool& damaged, bool& seen) {
    std::vector<Enemy> es(1);
    float yaw = RAD2DEG * atan2f(from.x - at.x, from.z - at.z);
    es[0].Init(at, yaw, {});
    es[0].sightRange = 60.f;

    Vector3 eye = { from.x, from.y + 1.75f, from.z };
    Combat::BulletHit h = Combat::TraceBullet(Toward(eye, { at.x, at.y + 1.1f, at.z }), 300.f, level, es);
    damaged = h.enemy == 0;

    seen = false;
    for (int i = 0; i < 180; i++) {
        es[0].Update(1.f / 60.f, StandingTarget(from), level);
        if (es[0].state != EnemyState::PATROL) seen = true;
    }
}

void TestRaycast(const Level& level) {
    bool dmg, seen;
    // H1, the 4 x 1.4 x 2.4 m rubble at (-20, -17), player to the south.
    ShootAndSee(level, OnGround(level, -20.f, -1.f), OnGround(level, -20.f, -19.f), dmg, seen);
    Check("enemy behind rubble: no damage, no sight", !dmg && !seen, "damaged=%d seen=%d", dmg, seen);
    ShootAndSee(level, OnGround(level, -14.f, -1.f), OnGround(level, -14.f, -19.f), dmg, seen);
    Check("same distance, clear line: both work", dmg && seen, "damaged=%d seen=%d", dmg, seen);

    Combat::BulletHit wall = Combat::TraceBullet(
        Toward(OnGround(level, -20.f, -1.f, 1.75f), OnGround(level, -20.f, -19.f, 1.1f)), 300.f, level, {});
    Check("bullet lands on the rubble face", wall.hit && fabsf(wall.point.z + 16.3f) < 0.05f, "z=%.2f", wall.point.z);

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
        for (const auto& c : level.Covers()) {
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
                    p.Update(dt, cfg, in, level.Covers(), land);   // slope alone, no edge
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

// ── Row 4: enemy AI ──────────────────────────────────────────────────────────

bool InsideCollider(const Level& level, Vector3 p) {
    for (const auto& b : level.Covers())
        if (p.x > b.min.x && p.x < b.max.x && p.z > b.min.z && p.z < b.max.z) return true;
    return false;
}

std::vector<Enemy> LevelEnemies(const Level& level) {   // as Game::SpawnEnemies
    std::vector<Enemy> es;
    for (const auto& sp : level.enemySpawns) {
        float yr = DEG2RAD * sp.yawDeg;
        Enemy e;
        e.Init(sp.position, sp.yawDeg,
               { sp.position, OnGround(level, sp.position.x + sinf(yr) * 8.f, sp.position.z + cosf(yr) * 8.f) });
        e.sightRange = sp.sightRange;
        es.push_back(e);
    }
    return es;
}

// Seconds until `count` enemies `dist` m away kill a player who just stands
// there, counted from the moment he becomes visible.
float TimeToDie(const Level& level, int count, float dist, bool evasive, unsigned seed, int& maxTokens) {
    SetRandomSeed(seed);
    Vector3 foot = OnGround(level, -16.f, 22.f);   // open ground, no cover between
    std::vector<Enemy> es(count);
    for (int i = 0; i < count; i++) {
        float a = DEG2RAD * (180.f + (i - (count - 1) * 0.5f) * 14.f);
        es[i].Init(OnGround(level, foot.x + sinf(a) * dist, foot.z + cosf(a) * dist), RAD2DEG * a + 180.f, {});
    }
    EnemyTarget t = StandingTarget(foot);
    t.evasive = evasive;
    float hp = 100.f;
    for (int f = 0; f < 60 * 120; f++) {
        std::vector<Combat::EnemyShot> shots;
        hp -= Combat::UpdateEnemies(1.f / 60.f, t, level, es, shots);
        int tokens = 0;
        for (const auto& e : es) tokens += e.hasToken;
        maxTokens = tokens > maxTokens ? tokens : maxTokens;
        if (hp <= 0.f) return f / 60.f;
    }
    return 120.f;
}

float MeanTimeToDie(const Level& level, int count, float dist, bool evasive, int* tokens = nullptr) {
    float sum = 0.f;
    int   maxTokens = 0;
    for (unsigned s = 1; s <= 200; s++) sum += TimeToDie(level, count, dist, evasive, s, maxTokens);
    if (tokens) *tokens = maxTokens;
    return sum / 200.f;
}

void TestAwareness(const Level& level) {
    const float dt = 1.f / 60.f;
    std::vector<Combat::EnemyShot> shots;

    auto notices = [&](float dist, float yaw, float sight) {
        SetRandomSeed(1);
        std::vector<Enemy> es(1);
        es[0].Init(OnGround(level, 0.f, 24.f - dist), yaw, {});
        es[0].sightRange = sight;
        EnemyTarget t = StandingTarget(OnGround(level, 0.f, 24.f));
        for (int i = 0; i < 60; i++) Combat::UpdateEnemies(dt, t, level, es, shots);
        return es[0].state != EnemyState::PATROL;
    };
    bool front = notices(15.f, 0.f, 45.f), side = notices(15.f, 50.f, 45.f);
    bool back  = notices(15.f, 100.f, 45.f), cut = notices(15.f, 0.f, 12.f);
    Check("sight cone and per-spawn range", front && side && !back && !cut,
          "15 m: front %d, 50 deg %d, 100 deg %d, range 12 m %d", front, side, back, cut);

    // A shot into the air from 40 m, enemy facing away.
    Vector3     foot = OnGround(level, 4.f, 24.f);
    EnemyTarget t    = StandingTarget(foot);
    Ray         up   = { t.eye, { 0.f, 1.f, 0.f } };
    SetRandomSeed(1);
    std::vector<Enemy> es(1);
    es[0].Init(OnGround(level, 4.f, -16.f), 180.f, {});
    Combat::FirePlayerBullet(up, 300.f, 25.f, level, es);
    float alerted = -1.f, acting = -1.f;
    for (int f = 0; f < 120; f++) {
        if (alerted < 0.f && es[0].state != EnemyState::PATROL) alerted = f * dt;
        if (acting < 0.f && alerted >= 0.f && es[0].state != EnemyState::ALERT) acting = f * dt;
        Combat::UpdateEnemies(dt, t, level, es, shots);
    }
    Check("shot from 40 m alerts within 1 s", alerted >= 0.f && alerted < 1.f && acting >= 0.f && acting < 1.f,
          "alert at %.2f s, acting at %.2f s", alerted, acting);

    es[0].Init(OnGround(level, 4.f, -65.f), 180.f, {});
    Combat::FirePlayerBullet(up, 300.f, 25.f, level, es);
    Check("shot from 89 m is not heard", es[0].state == EnemyState::PATROL, "-");

    // Hit and neighbour's death from 90+ m, beyond hearing.
    Ray ray = Toward(OnGround(level, 4.f, 73.f, 30.f), OnGround(level, 4.f, -16.f, 1.1f));
    es.resize(2);
    es[0].Init(OnGround(level, 4.f, -16.f), 180.f, {});
    es[1].Init(OnGround(level, 20.f, -16.f), 180.f, {});
    Combat::FirePlayerBullet(ray, 300.f, 25.f, level, es);
    Check("a hit alerts the one hit", es[0].hp == 75.f && es[0].state == EnemyState::ALERT &&
          es[1].state == EnemyState::PATROL, "hp %.0f", es[0].hp);
    bool killed = Combat::FirePlayerBullet(ray, 300.f, 100.f, level, es).killed;
    Check("a death alerts the neighbour", killed && es[1].state == EnemyState::ALERT, "killed=%d", killed);

    // Lost player: last known position, look around, go home.
    SetRandomSeed(2);
    es.resize(1);
    Vector3 home = OnGround(level, 4.f, -2.f), heardAt = OnGround(level, -2.f, 18.f);
    es[0].Init(home, 180.f, { home });
    es[0].Alert(heardAt);
    EnemyTarget away = StandingTarget(OnGround(level, 24.f, -70.f));
    float closest = 1e9f;
    for (int f = 0; f < 60 * 40; f++) {
        Combat::UpdateEnemies(dt, away, level, es, shots);
        closest = fminf(closest, Vector3Distance(es[0].position, heardAt));
    }
    float left = Vector3Distance(es[0].position, home);
    Check("searches last known position, returns", closest < 1.f && left < 1.f && es[0].state == EnemyState::PATROL,
          "got within %.2f m, ended %.2f m from post", closest, left);
}

void TestFights(const Level& level) {
    const float dt = 1.f / 60.f;
    std::vector<Combat::EnemyShot> shots;

    // Sniping, one enemy dropped every 2 s with perfect aim: from the spawn
    // slope (part of the yard is out of earshot there) and from K4 in the orchard.
    struct Nest { const char* name; Vector3 foot; };
    for (const Nest& n : { Nest{ "sniping from spawn draws return fire", level.playerSpawn.position },
                           Nest{ "sniping from K4 draws return fire", OnGround(level, 3.f, 21.f) } }) {
        int   worstShots = 1000, mostKills = 0;
        float worstAlert = 0.f, damage = 0.f;
        EnemyTarget t = StandingTarget(n.foot);
        for (unsigned seed = 1; seed <= 20; seed++) {
            SetRandomSeed(seed);
            std::vector<Enemy> es = LevelEnemies(level);
            std::vector<bool> hears;
            for (auto& e : es) hears.push_back(Vector3Distance(e.position, t.eye) < Combat::kHearShotRange - 1.f);
            shots.clear();
            float alerted = 99.f;
            for (int f = 0; f < 60 * 10; f++) {
                if (f % 120 == 0) {
                    for (auto& e : es) {
                        // Chest, or the head if that is all that shows over cover.
                        Vector3 aim = { e.position.x, e.position.y + 1.1f, e.position.z };
                        if (!level.LineClear(t.eye, aim)) aim.y += 0.6f;
                        if (!e.IsAlive() || !level.LineClear(t.eye, aim)) continue;
                        for (int k = 0; k < 4; k++)
                            Combat::FirePlayerBullet(Toward(t.eye, aim), 300.f, 34.f, level, es);
                        break;
                    }
                }
                damage += Combat::UpdateEnemies(dt, t, level, es, shots);
                bool all = true;
                for (size_t i = 0; i < es.size(); i++)
                    all = all && (!hears[i] || es[i].state != EnemyState::PATROL);
                if (all) alerted = fminf(alerted, f * dt);
            }
            int kills = 0;
            for (auto& e : es) kills += !e.IsAlive();
            mostKills  = kills > mostKills ? kills : mostKills;
            worstShots = (int)shots.size() < worstShots ? (int)shots.size() : worstShots;
            worstAlert = fmaxf(worstAlert, alerted);
        }
        Check(n.name, worstShots >= 8 && worstAlert < 1.f,
              "20 runs: at least %d enemy shots, all in earshot alert in %.2f s, at most %d kills, mean damage %.0f",
              worstShots, worstAlert, mostKills, damage / 20.f);
    }

    // Player keeps moving in and out of sight for a minute.
    int inside = 0, flicker = 0, maxTokens = 0, transitions = 0;
    for (unsigned seed = 1; seed <= 20; seed++) {
        SetRandomSeed(seed);
        std::vector<Enemy> es = LevelEnemies(level);
        Vector3 spots[4] = { OnGround(level, -5.f, 25.f), OnGround(level, 0.f, -5.f),      // K3, house,
                             OnGround(level, 3.f, 20.5f), OnGround(level, -20.f, -19.f) };   // K4, H1
        std::vector<std::vector<float>> times(es.size());
        for (int f = 0; f < 60 * 60; f++) {
            std::vector<EnemyState> before;
            for (auto& e : es) before.push_back(e.state);
            EnemyTarget t = StandingTarget(spots[(f / 300 + seed) % 4]);
            if (f % 240 == 0)
                Combat::FirePlayerBullet({ t.eye, { 0.f, 1.f, 0.f } }, 300.f, 25.f, level, es);
            Combat::UpdateEnemies(dt, t, level, es, shots);
            int tokens = 0;
            for (size_t i = 0; i < es.size(); i++) {
                if (InsideCollider(level, es[i].position)) inside++;
                tokens += es[i].hasToken;
                if (es[i].state == before[i]) continue;
                transitions++;
                times[i].push_back(f * dt);
                size_t n = times[i].size();
                if (n > 2 && times[i][n - 1] - times[i][n - 3] < 1.f) flicker++;
            }
            maxTokens = tokens > maxTokens ? tokens : maxTokens;
        }
    }
    Check("enemies never inside cover", inside == 0, "%d enemy-frames", inside);
    Check("no state flicker (over 2 changes/s)", flicker == 0, "%d of %d changes", flicker, transitions);
    Check("at most 2 aimed shooters of 5", maxTokens == 2, "max %d", maxTokens);

    // Around every cover box, from 8 sides.
    int bad = 0, routes = 0;
    for (const auto& b : level.Covers()) {
        float cx = (b.min.x + b.max.x) * 0.5f, cz = (b.min.z + b.max.z) * 0.5f;
        for (int k = 0; k < 8; k++) {
            float   a    = k * 45.f * DEG2RAD;
            Vector3 goal = OnGround(level, cx - sinf(a) * 5.f, cz - cosf(a) * 5.f);
            Vector3 from = OnGround(level, cx + sinf(a) * 5.f, cz + cosf(a) * 5.f);
            if (InsideCollider(level, goal) || InsideCollider(level, from)) continue;
            if (fminf(goal.z, from.z) < Level::kMinZ || fmaxf(goal.z, from.z) > Level::kMaxZ) continue;
            std::vector<Enemy> es(1);
            es[0].Init(from, 0.f, { goal });
            es[0].sightRange = 0.f;
            float got = 1e9f;
            EnemyTarget t = StandingTarget(OnGround(level, 70.f, 70.f));
            for (int f = 0; f < 60 * 12; f++) {
                Combat::UpdateEnemies(dt, t, level, es, shots);
                got = fminf(got, Vector3Distance(es[0].position, goal));
            }
            routes++;
            if (got > 1.f) bad++;
        }
    }
    Check("walks around cover", bad == 0, "%d of %d routes failed", bad, routes);

    bool  hit = false;
    float firstShot = 99.f;
    for (unsigned seed = 1; seed <= 50; seed++) {
        SetRandomSeed(seed);
        std::vector<Enemy> es(1);
        es[0].Init(OnGround(level, 0.f, 18.f), 0.f, {});
        EnemyTarget t = StandingTarget(OnGround(level, 0.f, 24.f));
        shots.clear();
        for (int f = 0; f < 600 && shots.size() < 4; f++) {
            Combat::UpdateEnemies(dt, t, level, es, shots);
            if (!shots.empty()) firstShot = fminf(firstShot, f * dt);
        }
        for (const auto& s : shots) hit = hit || s.hitPlayer;
    }
    Check("reaction, then a missed first burst", !hit && firstShot >= 0.6f && firstShot < 0.9f,
          "50 runs, first shot at %.2f s", firstShot);

    int   tokens = 0;
    float two    = MeanTimeToDie(level, 2, 15.f, false);
    Check("two shooters at 15 m kill in 8-12 s", two >= 8.f && two <= 12.f, "mean %.1f s over 200 runs", two);
    float five = MeanTimeToDie(level, 5, 15.f, false, &tokens);
    Check("five are no deadlier than two", fabsf(five - two) < 2.f && tokens == 2, "mean %.1f s", five);
    printf("INFO  time to die: 1 at 15 m %.1f s; 2 at 8 m %.1f s; 2 at 35 m %.1f s; 2 at 15 m crouched %.1f s\n",
           MeanTimeToDie(level, 1, 15.f, false), MeanTimeToDie(level, 2, 8.f, false),
           MeanTimeToDie(level, 2, 35.f, false), MeanTimeToDie(level, 2, 15.f, true));
}

// ── Row 7: the blockout (02-level-design.md 6.2) ─────────────────────────────

// Seconds for the real player to walk the route, or -1 at the first leg that
// can't be walked (reported in badLeg).
float WalkRoute(const Level& level, Vector3 start, const std::vector<Vector2>& route, bool sprint, int& badLeg) {
    GameConfig  cfg;
    PlayerInput in;
    in.forward = true;
    in.sprint  = sprint;
    Player p;
    p.Init(start, 180.f, level.Extent());
    const float dt = 1.f / 60.f;
    float       t  = 0.f;
    for (size_t i = 0; i < route.size(); i++) {
        float leg = 0.f;
        while (hypotf(route[i].x - p.foot.x, route[i].y - p.foot.z) > 0.4f) {
            p.yaw = RAD2DEG * atan2f(route[i].x - p.foot.x, route[i].y - p.foot.z);
            p.Update(dt, cfg, in, level.Colliders(), [&](float x, float z) { return level.HeightAt(x, z); });
            leg += dt;
            if (leg > 15.f) { badLeg = (int)i; return -1.f; }
        }
        t += leg;
    }
    return t;
}

void TestBlockout(const Level& level) {
    Vector3 start = level.playerSpawn.position;

    // Start -> CP1 -> orchard -> house -> one of the north exits -> yard -> nest.
    const std::vector<Vector2> toHouse = { { 0.f, 44.f }, { 0.f, 30.f }, { -1.f, 18.f }, { 0.f, 5.f }, { -0.5f, -5.f } };
    const std::vector<Vector2> toNest  = { { 2.5f, -19.f }, { 0.f, -26.f }, { 0.f, -34.f }, { 0.f, -41.f } };
    const std::vector<Vector2> exits[2] = { { { -5.9f, -7.f }, { -5.9f, -11.f }, { -3.f, -13.f }, { 2.5f, -16.f } },
                                            { {  5.1f, -7.f }, {  5.1f, -11.f }, {  2.5f, -13.f } } };
    for (int x = 0; x < 2; x++) {
        std::vector<Vector2> route = toHouse;
        route.insert(route.end(), exits[x].begin(), exits[x].end());
        route.insert(route.end(), toNest.begin(), toNest.end());
        int   bad  = -1;
        float walk = WalkRoute(level, start, route, false, bad);
        float run  = WalkRoute(level, start, route, true, bad);
        Check(x ? "start to nest by the right exit" : "start to nest by the left exit", walk > 0.f && run > 0.f,
              "walk %.0f s, run %.0f s, blocked at leg %d", walk, run, bad);
    }
    // From the yard to the slab, the flanks and Togrul's place, from the house on.
    for (Vector2 to : { Vector2{ -9.f, -28.9f }, Vector2{ -13.f, -17.f }, Vector2{ 13.f, -18.f }, Vector2{ 8.f, -34.f } }) {
        int   bad = -1;
        float t   = WalkRoute(level, OnGround(level, 2.5f, -16.f), { { 2.5f, -22.f }, to }, false, bad);
        Check("yard to a later story point", t > 0.f, "(%.0f, %.0f) in %.0f s", to.x, to.y, t);
    }

    // Heights, as seen from the ground at the middle of each piece.
    int forbidden = 0, odd = 0;
    for (const auto& b : level.Covers()) {
        float x = (b.min.x + b.max.x) * 0.5f, z = (b.min.z + b.max.z) * 0.5f;
        float h = b.max.y - level.HeightAt(x, z);
        if (h > 1.35f && h < 1.8f) forbidden++;
        if (fabsf(h - 1.2f) > 0.01f && h < 2.2f) odd++;
    }
    Check("cover is 1.2 m or over 2.2 m", forbidden == 0 && odd == 0, "%d pieces, %d of 1.35-1.8 m, %d other",
          (int)level.Covers().size(), forbidden, odd);

    // Nothing within a metre of a spawn, a checkpoint or a planned wave spawn.
    std::vector<Vector2> spots = { { start.x, start.z }, { 0.f, 44.f }, { 1.f, -4.f }, { -1.f, -17.f }, { 8.f, -34.f },
                                   { -6.f, 6.f }, { 7.f, 4.f }, { -4.f, -27.f }, { 5.f, -28.f }, { -22.f, -19.f },
                                   { 20.f, -21.f }, { -13.f, -17.f }, { 13.f, -18.f }, { -1.f, -43.5f }, { 1.f, -43.5f } };
    for (const auto& sp : level.enemySpawns) spots.push_back({ sp.position.x, sp.position.z });
    int   close   = 0;
    float nearest = 1e9f;
    for (Vector2 s : spots)
        for (const auto& b : level.Colliders()) {
            float dx = fmaxf(fmaxf(b.min.x - s.x, s.x - b.max.x), 0.f);
            float dz = fmaxf(fmaxf(b.min.z - s.y, s.y - b.max.z), 0.f);
            float d  = hypotf(dx, dz);
            nearest = fminf(nearest, d);
            if (d < 0.9f) close++;
        }
    Check("spawns clear of every collider", close == 0, "%d spots, nearest collider %.1f m", (int)spots.size(), nearest);

    // Nobody notices the player at the start or the first checkpoint.
    int noticed = 0;
    for (Vector3 at : { start, OnGround(level, 0.f, 44.f) }) {
        SetRandomSeed(1);
        std::vector<Enemy> es = LevelEnemies(level);
        std::vector<Combat::EnemyShot> shots;
        for (int f = 0; f < 60 * 30; f++) Combat::UpdateEnemies(1.f / 60.f, StandingTarget(at), level, es, shots);
        for (auto& e : es) noticed += e.state != EnemyState::PATROL;
    }
    Check("quiet at the start and CP1", noticed == 0, "%d noticed in 30 s", noticed);

    // Crouched 0.8 m behind K3 and K4: hidden from both orchard posts; standing: not.
    int open = 0, hidden = 0;
    for (Vector3 at : { OnGround(level, -5.f, 25.05f), OnGround(level, 3.f, 20.5f) })
        for (Vector3 post : { OnGround(level, -6.f, 6.f, 1.5f), OnGround(level, 7.f, 4.f, 1.5f) }) {
            auto sees = [&](float up) { return level.LineClear(post, { at.x, at.y + up, at.z }); };
            if (sees(Player::kCrouchEye) || sees(Player::kCrouchEye - 0.4f)) open++;
            if (!sees(Player::kEyeHeight)) hidden++;
        }
    Check("low cover hides a crouch, not a stand", open == 0 && hidden == 0,
          "of 4 lines: %d see a crouch, %d lose a stand", open, hidden);

    // The edge: sprinting every way from the start, the house and the yard.
    float worst = 0.f;
    for (Vector3 from : { start, OnGround(level, 0.f, 15.f), OnGround(level, 10.f, -20.f), OnGround(level, -20.f, -40.f) })
        for (int h = 0; h < 72; h++) {
            GameConfig  cfg;
            PlayerInput in;
            in.forward = in.sprint = true;
            Player p;
            p.Init(from, h * 5.f, level.Extent());
            for (int i = 0; i < 60 * 25; i++) {
                p.Update(1.f / 60.f, cfg, in, level.Colliders(), [&](float x, float z) { return level.HeightAt(x, z); });
                worst = fmaxf(worst, fmaxf(fmaxf(Level::kMinX - p.foot.x, p.foot.x - Level::kMaxX),
                                           fmaxf(Level::kMinZ - p.foot.z, p.foot.z - Level::kMaxZ)));
            }
        }
    // An enemy called to the corners and beyond.
    for (Vector2 to : { Vector2{ 60.f, 0.f }, Vector2{ -60.f, -60.f }, Vector2{ 60.f, 70.f }, Vector2{ 0.f, -70.f } }) {
        std::vector<Enemy> es(1);
        std::vector<Combat::EnemyShot> shots;
        es[0].Init(OnGround(level, 20.f, 20.f), 0.f, { OnGround(level, to.x, to.y) });
        es[0].sightRange = 0.f;
        for (int f = 0; f < 60 * 40; f++) {
            Combat::UpdateEnemies(1.f / 60.f, StandingTarget(start), level, es, shots);
            Vector3 q = es[0].position;
            worst = fmaxf(worst, fmaxf(fmaxf(Level::kMinX - q.x, q.x - Level::kMaxX),
                                       fmaxf(Level::kMinZ - q.z, q.z - Level::kMaxZ)));
        }
    }
    Check("player and enemies stay in the playfield", worst <= 0.f, "furthest out %.2f m", worst);

    // Bullets pass over the edge: it stops movement only.
    RayCollision rc = level.Raycast({ OnGround(level, 31.f, 0.f, 12.f), { 1.f, 0.f, 0.f } }, 5.f);
    Check("the edge doesn't stop bullets", !rc.hit, "-");

    // First shot from K4: where the hunt leads and whether the yard can get there.
    for (unsigned seed = 1; seed <= 3; seed++) {
        SetRandomSeed(seed);
        std::vector<Enemy> es = LevelEnemies(level);
        std::vector<Combat::EnemyShot> shots;
        EnemyTarget t = StandingTarget(OnGround(level, 3.f, 20.5f));
        Combat::FirePlayerBullet({ t.eye, { 0.f, 1.f, 0.f } }, 300.f, 25.f, level, es);
        std::vector<float> seen(es.size(), -1.f);
        for (int f = 0; f < 60 * 60; f++) {
            Combat::UpdateEnemies(1.f / 60.f, t, level, es, shots);
            for (size_t i = 0; i < es.size(); i++)
                if (seen[i] < 0.f && es[i].state == EnemyState::ATTACK) seen[i] = f / 60.f;
        }
        printf("INFO  shot from K4, seed %u: enemies open fire at", seed);
        for (float v : seen) printf(" %.0f", v);
        printf(" s (-1 = never)\n");
    }
}

// ── Row 5: the gun ───────────────────────────────────────────────────────────

void TestGun(const Level& level) {
    GameConfig cfg;

    for (int fps : { 30, 60, 144 }) {
        Weapon w;
        w.Init();
        for (int i = 0; i < fps; i++) w.Update(1.f / fps, false, false, {});   // raise the gun
        int shots = 0;
        for (int i = 0; i < fps * 10; i++) {
            w.ammo = w.magSize;
            w.Update(1.f / fps, true, false, {});
            while (w.TryFire()) shots++;
        }
        Check("100 +-1 shots in 10 s", shots >= 99 && shots <= 101, "%d fps: %d", fps, shots);
    }
    {
        Weapon w;
        w.Init();
        for (int i = 0; i < 60 * 5; i++) w.Update(1.f / 60.f, false, false, {});
        w.Update(1.f / 60.f, true, false, {});
        int burst = 0;
        while (w.TryFire()) burst++;
        Check("idle time banks no shots; reserve 90", burst == 1 && w.ammoReserve == 90, "%d shot, %d reserve", burst, w.ammoReserve);
    }

    // Recoil: one shot, then a whole magazine held down.
    for (int fps : { 30, 144 }) {
        SetRandomSeed(1);
        Player p;
        p.Init({}, 180.f, 500.f);
        auto run = [&](float sec) {
            for (int i = 0; i < (int)(sec * fps + 0.5f); i++)
                p.Update(1.f / fps, cfg, {}, {}, [](float, float) { return 0.f; });
        };
        auto up = [&] { return RAD2DEG * asinf(p.GetForward().y); };
        p.AddRecoil();
        float kick = up();
        run(0.35f);
        float kept = up() / kick;
        Check("0.6 deg kick, 70% back in 0.35 s", fabsf(kick - 0.6f) < 0.01f && fabsf(kept - 0.3f) < 0.04f,
              "%d fps: %.2f deg, %.0f%% left", fps, kick, kept * 100.f);
        float top = 0.f;
        for (int i = 0; i < 30; i++) {
            p.AddRecoil();
            top = fmaxf(top, up());
            run(0.1f);
        }
        run(1.4f);
        float fwdX = fabsf(RAD2DEG * asinf(p.GetForward().x));
        Check("aim returns after a full magazine", top < 2.5f && up() < 0.05f && fwdX < 0.05f,
              "%d fps: peak %.1f deg, 1.5 s later %.2f up %.2f side", fps, top, up(), fwdX);
    }

    // Spread cone.
    {
        SetRandomSeed(4);
        Vector3 fwd = Vector3Normalize({ 0.3f, 0.2f, -1.f });
        float   maxA = 0.f;
        int     inner = 0;
        for (int i = 0; i < 4000; i++) {
            float a = RAD2DEG * acosf(Clamp(Vector3DotProduct(fwd, Combat::SpreadDir(fwd, 1.5f)), -1.f, 1.f));
            maxA = fmaxf(maxA, a);
            if (a < 0.75f) inner++;   // half the radius = a quarter of a disc's area
        }
        Check("spread is an even disc", maxA <= 1.52f && maxA > 1.4f && inner > 900 && inner < 1100,
              "max %.2f deg, %d of 4000 in the inner half", maxA, inner);

        Weapon w;
        w.Init();
        for (int i = 0; i < 60; i++) w.Update(1.f / 60.f, false, false, {});
        float hip = w.SpreadDeg(0.f, false), ads = w.SpreadDeg(1.f, false), run = w.SpreadDeg(0.f, true);
        w.TryFire();
        float after = w.SpreadDeg(1.f, false);
        for (int i = 0; i < 60; i++) w.Update(1.f / 60.f, false, false, {});
        float rested = w.SpreadDeg(1.f, false);
        Check("spread hip 1.5, ADS 0.1, +0.15 shot, +1 run",
              fabsf(hip - 1.5f) < 0.001f && fabsf(ads - 0.1f) < 0.001f && fabsf(run - 2.5f) < 0.001f &&
              fabsf(after - 0.25f) < 0.001f && fabsf(rested - 0.1f) < 0.001f,
              "%.2f %.2f %.2f %.2f, rested %.2f", hip, ads, run, after, rested);
    }

    // Hit zones, from the front, the side and behind.
    int wrong = 0;
    for (float yaw : { 0.f, 90.f, 180.f, 217.f }) {
        auto shotsToKill = [&](float y, float side) {
            std::vector<Enemy> es(1);
            es[0].Init(OnGround(level, 0.f, 10.f), yaw, {});
            float yr = yaw * DEG2RAD;
            Vector3 at = OnGround(level, cosf(yr) * side, 10.f - sinf(yr) * side);
            at.y = es[0].position.y + y;
            Vector3 eye = OnGround(level, 0.f, 24.f, 1.75f);
            for (int n = 1; n <= 10; n++)
                if (Combat::FirePlayerBullet(Toward(eye, at), 300.f, Weapon{}.damage, level, es).killed) return n;
            return 0;
        };
        int head = shotsToKill(1.7f, 0.f), torso = shotsToKill(1.2f, 0.f), leg = shotsToKill(0.5f, 0.1f);
        if (head != 1 || torso != 3 || leg != 4) {
            wrong++;
            printf("      yaw %.0f: head %d torso %d leg %d\n", yaw, head, torso, leg);
        }
    }
    Check("shots to kill: head 1, torso 3, leg 4", wrong == 0, "4 angles, %d wrong", wrong);
}

// ── Row 6: sound. Real device, real time, master volume 0 (inaudible): the mix
// is measured before the master volume is applied. ──────────────────────────

void Pause(double sec) {   // raylib's WaitTime needs a window
    std::this_thread::sleep_for(std::chrono::duration<double>(sec));
}

struct Meter {
    double sum[2] = {};
    long   frames = 0;
    float  peak   = 0.f;
} meter;

void MeterCallback(void* data, unsigned int frames) {   // audio thread, raylib's lock held
    float* s = (float*)data;
    for (unsigned int i = 0; i < frames; i++)
        for (int c = 0; c < 2; c++) {
            meter.sum[c] += s[i * 2 + c] * s[i * 2 + c];
            meter.peak = fmaxf(meter.peak, fabsf(s[i * 2 + c]));
        }
    meter.frames += frames;
}

void Listen(const GameConfig& cfg, float sec, float* left, float* right) {
    DetachAudioMixedProcessor(MeterCallback);
    meter = {};
    AttachAudioMixedProcessor(MeterCallback);
    for (float t = 0.f; t < sec; t += 0.02f) {
        Audio::Update(cfg);
        Pause(0.02);
    }
    DetachAudioMixedProcessor(MeterCallback);
    double n = meter.frames > 0 ? (double)meter.frames : 1.0;
    if (left)  *left  = (float)sqrt(meter.sum[0] / n);
    if (right) *right = (float)sqrt(meter.sum[1] / n);
}

void TestAudio() {
    GameConfig cfg;
    cfg.masterVolume = 0.f;
    Audio::Init();
    if (!IsAudioDeviceReady() || !FileExists("data/audio/sfx/player_shot_1.wav")) {
        printf("SKIP  audio (no device, or not run next to data/)\n");
        return;
    }
    Audio::Update(cfg);

    static const char* kFiles[] = {
        "player_shot_1", "player_shot_2", "player_shot_3", "enemy_shot_1", "enemy_shot_2", "enemy_shot_3",
        "bullet_whiz_1", "bullet_whiz_2", "bullet_whiz_3", "impact_dirt_1", "impact_dirt_2", "impact_dirt_3",
        "step_dirt_1", "step_dirt_2", "step_dirt_3", "step_dirt_4", "reload", "dry_fire",
        "player_hurt_1", "player_hurt_2", "body_fall" };
    int mute = 0;
    for (const char* f : kFiles) {
        Audio::PlaySfx(f);
        if (Audio::PlayingVoices(f) != 1) { mute++; printf("      %s does not play\n", f); }
        Audio::StopSfx(f);
    }
    Audio::PlaySfx("no_such_file");
    Audio::PlaySfx("no_such_file", 3);
    Audio::PlaySfxAt("no_such_file", 1, {}, 5.f);
    Audio::PlayAmbience("no_such_file");
    Audio::PlayMusic("data/audio/music/no_such_file.ogg");
    Audio::StopAmbience();
    Audio::Update(cfg);
    Check("all files play, missing ones are silent", mute == 0, "%d of 21 mute", mute);

    meter = {};
    AttachAudioMixedProcessor(MeterCallback);
    int most = 0;
    for (int i = 0; i < 10; i++) {
        Audio::PlaySfx("player_shot", 3);
        most = (int)fmaxf((float)most, (float)Audio::PlayingVoices("player_shot", 3));
        Pause(0.09);
    }
    DetachAudioMixedProcessor(MeterCallback);
    Check("10 shots/s overlap, none cut off", most >= 9, "%d sounding at once, peak %.2f at 100%% master", most, meter.peak * 0.7f);
    Pause(1.2);

    float l, r, l2, r2, near, far;
    Audio::SetListener({}, { 1.f, 0.f, 0.f });
    Audio::PlaySfxAt("enemy_shot_1", 1, { -10.f, 0.f, 0.f }, 12.f);
    Listen(cfg, 0.4f, &l, &r);
    Audio::StopSfx("enemy_shot_1");
    Audio::PlaySfxAt("enemy_shot_1", 1, { 10.f, 0.f, 0.f }, 12.f);
    Listen(cfg, 0.4f, &l2, &r2);
    Audio::StopSfx("enemy_shot_1");
    Check("left sounds left, right sounds right", l > r * 2.f && r2 > l2 * 2.f,
          "left/right level %.4f/%.4f and %.4f/%.4f", l, r, l2, r2);

    Audio::PlaySfxAt("enemy_shot_1", 1, { 0.f, 0.f, 5.f }, 12.f);
    Listen(cfg, 0.4f, &near, nullptr);
    Audio::StopSfx("enemy_shot_1");
    Audio::PlaySfxAt("enemy_shot_1", 1, { 0.f, 0.f, 50.f }, 12.f);
    Listen(cfg, 0.4f, &far, nullptr);
    Audio::StopSfx("enemy_shot_1");
    Check("distant shots are quieter", far > 0.f && far < near * 0.5f, "5 m %.4f, 50 m %.4f", near, far);

    // Sliders. Master is checked with nothing playing.
    GameConfig half = cfg;
    half.masterVolume = 0.5f;
    Audio::Update(half);
    float master = GetMasterVolume();
    Audio::Update(cfg);
    float full, low, off;
    Audio::PlayAmbience("wind_loop");
    Listen(cfg, 1.f, &full, nullptr);
    cfg.sfxVolume = 0.3f;
    Listen(cfg, 1.f, &low, nullptr);      // same stream, slider moved while it plays
    cfg.sfxVolume = 0.f;
    Audio::Update(cfg);
    Pause(0.3);
    Listen(cfg, 0.5f, &off, nullptr);
    Check("sliders act on playing sound", fabsf(master - 0.35f) < 0.01f && full > 0.f && low < full * 0.6f && off < 1e-6f,
          "master 50%% = %.2f; wind at sfx 100/30/0%%: %.4f %.4f %.4f", master, full, low, off);
    Audio::StopAmbience();
    cfg.sfxVolume = 1.f;

    float loud, quiet;   // any wav will do as music
    Audio::PlayMusic("data/audio/sfx/wind_loop.wav");
    Listen(cfg, 1.f, &loud, nullptr);
    cfg.musicVolume = 0.f;
    Audio::Update(cfg);
    Pause(0.3);
    Listen(cfg, 0.5f, &quiet, nullptr);
    Audio::StopMusic();
    Check("music slider", loud > 0.f && quiet < 1e-6f, "70%% %.4f, 0%% %.4f", loud, quiet);

    Audio::Update(cfg);
    Audio::PlaySfx("reload");
    Pause(0.3);
    Audio::PauseSfx("reload", true);
    Pause(0.2);
    int held = Audio::PlayingVoices("reload");
    Audio::PauseSfx("reload", false);
    Pause(0.1);
    int back = Audio::PlayingVoices("reload");
    Audio::StopSfx("reload");
    Check("reload sound pauses, resumes, stops", !held && back == 1 && !Audio::PlayingVoices("reload"), "-");
    Audio::Shutdown();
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
    TestAwareness(level);
    TestFights(level);
    TestBlockout(level);
    TestGun(level);
    TestAudio();

    printf("%s (%d failed)\n", failures ? "SELFTEST FAILED" : "SELFTEST OK", failures);
    return failures;
}

} // namespace SelfTest
