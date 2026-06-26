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

    void Init(Vector3 pos, float startYaw, std::vector<Vector3> wps);
    void Update(float dt, Vector3 playerPos,
                const std::vector<BoundingBox>& levelColliders);
    void Draw()                              const;
    void DrawWithModel(const Model& m)       const;
    void TakeDamage(float dmg);
    bool IsAlive()    const { return hp > 0.f; }
    BoundingBox GetBounds() const;

private:
    bool HasLOS(Vector3 playerPos,
                const std::vector<BoundingBox>& colliders) const;
    void FaceToward(Vector3 target, float dt);
};
