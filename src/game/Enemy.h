#pragma once
#include "raylib.h"
#include <vector>

class Level;

// PATROL -> ALERT (reaction delay) -> ATTACK while the player is in sight,
// SEARCH the last known position once lost, then back to PATROL.
enum class EnemyState { PATROL, ALERT, ATTACK, SEARCH, DEAD };

// What an enemy can perceive of the player this frame.
struct EnemyTarget {
    Vector3 eye     = {};
    Vector3 chest   = {};
    bool    evasive = false;   // crouching or sprinting: harder to hit
};

enum class HitZone { NONE, HEAD, TORSO, LIMB };

struct Enemy {
    Vector3    position      = {};
    float      yaw           = 0.f;
    float      hp            = 100.f;
    EnemyState state         = EnemyState::PATROL;

    std::vector<Vector3> waypoints;
    int   wpIdx        = 0;

    // ── Tuning ───────────────────────────────────────────────────────────────
    float moveSpeed    = 2.5f;
    float searchSpeed  = 3.2f;
    float sightRange   = 45.f;   // while unaware; per spawn, see SpawnPoint
    float attackRange  = 60.f;   // also how far an alerted enemy sees
    float attackDamage = 12.f;

    static constexpr float kViewHalfAngle   = 55.f;   // degrees, unaware
    static constexpr float kAlertHalfAngle  = 90.f;   // degrees, alerted
    static constexpr float kNoticeRange     = 3.f;    // felt even from behind
    static constexpr float kSenseInterval   = 0.15f;  // seconds between sight checks
    static constexpr float kReactionTime    = 0.6f;
    static constexpr float kLoseSightTime   = 1.2f;   // ATTACK -> SEARCH
    static constexpr float kMinSearchTime   = 0.5f;   // no ALERT/SEARCH flicker at cover edges
    static constexpr float kLookAroundTime  = 5.f;    // at the last known position
    static constexpr float kSearchTimeout   = 25.f;
    static constexpr int   kBurstShots      = 4;
    static constexpr float kBurstRate       = 8.f;    // shots/second
    static constexpr float kPauseMin        = 1.2f;
    static constexpr float kPauseMax        = 2.0f;
    static constexpr float kRadius          = 0.4f;

    // ── Blackboard ───────────────────────────────────────────────────────────
    bool    canSee       = false;
    Vector3 lastKnown    = {};     // where the player was last seen or heard
    bool    hasToken     = false;  // may fire aimed shots (see Combat::UpdateEnemies)
    bool    warningBurst = true;   // the first burst of an engagement always misses
    int     shotsFired   = 0;      // bullets that left the muzzle this frame

    // Death fall: no baked death animation exists for this rig (Soldier.glb's
    // own clip is static and Hell2025 — the source project — doesn't ship one
    // for a humanoid either, only per-creature ones like Shark_Die), so the
    // keel-over is driven procedurally by this timer instead of bone poses —
    // see DrawWithModel.
    float deathTimer     = 0.f;
    float deathFallSign  = 1.f;   // +1/-1, randomized per death for variety
    static constexpr float kDeathFallTime = 0.5f;

    void Init(Vector3 pos, float startYaw, std::vector<Vector3> wps);
    void Update(float dt, const EnemyTarget& target, const Level& level);
    void Draw()                              const;
    // tintOverride: nullptr (default) picks the usual state-based combat
    // tint; pass a colour to force it — used by cutscene actors standing in
    // for a specific character (see Game::DrawCutscene).
    void DrawWithModel(const Model& m, const Color* tintOverride = nullptr) const;
    void TakeDamage(float dmg);
    // Something gave the player away (a shot, a hit, a neighbour's death).
    void Alert(Vector3 source);
    bool BurstDone()  const { return burstLeft <= 0; }
    bool IsAlive()    const { return hp > 0.f; }
    // The most vital body part on a ray's path and where the ray enters; boxes turned with the body's yaw.
    HitZone     HitTest(Ray ray, float& distance) const;
    Vector3     Eye()       const { return { position.x, position.y + 1.5f, position.z }; }
    Vector3     Muzzle()    const;

private:
    float stateTime    = 0.f;
    float senseTimer   = 0.f;
    float reactTimer   = 0.f;
    float unseenTime   = 0.f;
    float searchTimer  = 0.f;
    float lookTimer    = 0.f;
    float pauseTimer   = 0.f;
    float shotTimer    = 0.f;
    int   burstLeft    = 0;

    // Local obstacle avoidance
    float avoidSide    = 1.f;
    float bestDist     = 1e9f;   // closest to the current goal so far
    float stuckTimer   = 0.f;

    bool Perceive(const EnemyTarget& target, const Level& level) const;
    void EnterState(EnemyState next);
    void UpdateFire(float dt);
    // Walks around cover; true on arrival, or when no more progress is possible.
    bool MoveToward(Vector3 goal, float speed, float dt, const Level& level);
    void FaceToward(Vector3 target, float dt);
};
