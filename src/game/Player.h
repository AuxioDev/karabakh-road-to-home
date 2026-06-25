#pragma once
#include "raylib.h"
#include "core/GameConfig.h"
#include <vector>

struct Player {
    Camera3D camera    = {};
    float    yaw       = 180.f;
    float    pitch     = 0.f;
    float    velY      = 0.f;
    bool     grounded  = true;
    bool     crouching = false;
    bool     sprinting = false;
    float    hp        = 100.f;
    float    maxHp     = 100.f;
    float    bobTimer  = 0.f;
    float    bobOffset = 0.f;

    static constexpr float kEyeHeight   = 1.75f;
    static constexpr float kCrouchEye   = 1.1f;
    static constexpr float kWalkSpeed   = 5.f;
    static constexpr float kSprintSpeed = 9.f;
    static constexpr float kCrouchSpeed = 2.5f;
    static constexpr float kGravity     = -18.f;
    static constexpr float kJumpVel     = 6.f;
    static constexpr float kRadius      = 0.35f;

    void    Init(Vector3 spawnPos, float spawnYaw);
    void    Update(float dt, const GameConfig& cfg,
                   const std::vector<BoundingBox>& colliders);
    Vector3 GetForward() const;
    Vector3 GetRight()   const;
    bool    IsAlive()    const { return hp > 0.f; }
    void    TakeDamage(float dmg);

private:
    float CurrentEyeHeight() const;
    void  UpdateLook(float dt, const GameConfig& cfg);
    void  UpdateMove(float dt, const GameConfig& cfg,
                     const std::vector<BoundingBox>& colliders);
    void  ResolveColliders(const std::vector<BoundingBox>& colliders);
};
