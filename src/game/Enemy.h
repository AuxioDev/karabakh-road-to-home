#pragma once
#include "raylib.h"
#include <vector>

enum class EnemyState { PATROL, ALERT, ATTACK, DEAD };

struct Enemy {
    Vector3    position      = {};
    float      yaw           = 0.f;
    float      hp            = 100.f;
    EnemyState state         = EnemyState::PATROL;

    float alertTimer     = 0.f;
    float attackCooldown = 0.f;
    bool  firedThisFrame = false;

    std::vector<Vector3> waypoints;
    int   wpIdx        = 0;
    float moveSpeed    = 2.5f;
    float detectionRange = 18.f;
    float attackRange    = 22.f;
    float attackDamage   =  8.f;

    // Death fall: no baked death animation exists for this rig (Soldier.glb's
    // own clip is static and Hell2025 — the source project — doesn't ship one
    // for a humanoid either, only per-creature ones like Shark_Die), so the
    // keel-over is driven procedurally by this timer instead of bone poses —
    // see DrawWithModel.
    float deathTimer     = 0.f;
    float deathFallSign  = 1.f;   // +1/-1, randomized per death for variety
    static constexpr float kDeathFallTime = 0.5f;

    void Init(Vector3 pos, float startYaw, std::vector<Vector3> wps);
    void Update(float dt, Vector3 playerPos,
                const std::vector<BoundingBox>& levelColliders);
    void Draw()                              const;
    // tintOverride: nullptr (default) picks the usual state-based combat
    // tint; pass a colour to force it — used by cutscene actors standing in
    // for a specific character (see Game::DrawCutscene).
    void DrawWithModel(const Model& m, const Color* tintOverride = nullptr) const;
    void TakeDamage(float dmg);
    bool IsAlive()    const { return hp > 0.f; }
    BoundingBox GetBounds() const;

private:
    bool HasLOS(Vector3 playerPos,
                const std::vector<BoundingBox>& colliders) const;
    void FaceToward(Vector3 target, float dt);
};
