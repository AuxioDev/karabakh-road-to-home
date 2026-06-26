#pragma once
#include "raylib.h"
#include "core/GameConfig.h"
#include <vector>
#include <functional>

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
    float    adsAmount = 0.f;   // 0 = hip, 1 = ADS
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

    // Ground-height provider: returns terrain Y at a world (x,z).
    using GroundFn = std::function<float(float, float)>;

    void    Init(Vector3 spawnPos, float spawnYaw, float worldExtent);
    void    Update(float dt, const GameConfig& cfg,
                   const std::vector<BoundingBox>& colliders,
                   const GroundFn& ground);
    Vector3 GetForward() const;
    Vector3 GetRight()   const;
    bool    IsAlive()    const { return hp > 0.f; }
    void    TakeDamage(float dmg);

private:
    float worldExtent = 70.f;   // playfield half-size; movement is clamped to it

    float CurrentEyeHeight() const;
    void  UpdateLook(float dt, const GameConfig& cfg);
    void  UpdateMove(float dt, const GameConfig& cfg,
                     const std::vector<BoundingBox>& colliders,
                     const GroundFn& ground);
    void  ResolveColliders(const std::vector<BoundingBox>& colliders);
};
