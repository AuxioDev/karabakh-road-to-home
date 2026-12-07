#pragma once
#include "raylib.h"
#include "core/GameConfig.h"
#include <vector>
#include <functional>

// One frame of player intent, read from the devices by PlayerInput::Read or
// scripted by the self-test.
struct PlayerInput {
    bool    forward = false, backward = false, left = false, right = false;
    bool    sprint  = false, crouch   = false, jump = false, ads   = false;
    Vector2 look    = {};   // mouse delta, pixels

    bool Moving() const { return forward || backward || left || right; }
    static PlayerInput Read(const GameConfig& cfg);
};

struct Player {
    Camera3D camera    = {};
    Vector3  foot      = {};    // physics position; the camera is derived from it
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
    float    bobOffset = 0.f;   // camera only, never fed back into foot
    float    recoilPitch = 0.f;   // degrees
    float    recoilYaw   = 0.f;
    float    eyeHeight = kEyeHeight;   // eases between standing and crouched

    static constexpr float kEyeHeight   = 1.75f;
    static constexpr float kCrouchEye   = 1.1f;
    static constexpr float kWalkSpeed   = 3.8f;
    static constexpr float kSprintSpeed = 6.5f;
    static constexpr float kCrouchSpeed = 1.9f;
    static constexpr float kGravity     = -18.f;
    static constexpr float kJumpVel     = 4.84f;   // apex v^2/2g = 0.65 m
    static constexpr float kRadius      = 0.35f;
    static constexpr float kRecoilUp     = 0.6f;    // degrees per shot
    static constexpr float kRecoilSide   = 0.25f;   // degrees per shot, either way
    static constexpr float kRecoilReturn = 3.44f;   // 1/s: 70% back in 0.35 s
    static constexpr float kCrouchTime  = 0.18f;    // seconds, full stand <-> crouch
    static constexpr float kStepDown    = 0.3f;     // stay on the ground over drops up to this
    // Steepest rise (height/run, ~21 deg) that can be walked up. The valley
    // floor stays under 0.08, the rim is 0.4-0.7: lower values cut off the
    // northern nest position, at 0.45 gaps open up in the rim.
    static constexpr float kMaxSlope    = 0.38f;

    // Ground-height provider: returns terrain Y at a world (x,z).
    using GroundFn = std::function<float(float, float)>;

    void    Init(Vector3 spawnPos, float spawnYaw, float worldExtent);
    void    Update(float dt, const GameConfig& cfg, const PlayerInput& in,
                   const std::vector<BoundingBox>& colliders,
                   const GroundFn& ground);
    // Per-shot kick: an offset on top of the look angles that decays by itself,
    // so it never fights the player's own aim.
    void    AddRecoil();
    float   ViewYaw()   const { return yaw + recoilYaw; }
    float   ViewPitch() const;
    Vector3 GetForward() const;   // where the view points, recoil included
    Vector3 GetRight()   const;
    bool    IsAlive()    const { return hp > 0.f; }
    void    TakeDamage(float dmg);

private:
    float worldExtent = 70.f;   // playfield half-size; movement is clamped to it

    float CurrentEyeHeight() const;
    void  UpdateLook(float dt, const GameConfig& cfg, const PlayerInput& in);
    void  UpdateMove(float dt, const PlayerInput& in,
                     const std::vector<BoundingBox>& colliders,
                     const GroundFn& ground);
    Vector3 LimitSlope(Vector3 step, const GroundFn& ground) const;
    void  UpdateCamera();
    void  ResolveColliders(const std::vector<BoundingBox>& colliders);
};
