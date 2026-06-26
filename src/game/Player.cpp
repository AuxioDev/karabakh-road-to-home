#include "game/Player.h"
#include "raymath.h"
#include <cmath>

void Player::Init(Vector3 spawnPos, float spawnYaw, float extent) {
    worldExtent = extent;
    yaw       = spawnYaw;
    pitch     = 0.f;
    velY      = 0.f;
    grounded  = true;
    crouching = false;
    sprinting = false;
    hp        = maxHp;
    bobTimer  = 0.f;
    bobOffset = 0.f;

    camera.position   = { spawnPos.x, spawnPos.y + kEyeHeight, spawnPos.z };
    camera.up         = { 0.f, 1.f, 0.f };
    camera.fovy       = 75.f;
    camera.projection = CAMERA_PERSPECTIVE;
    camera.target     = Vector3Add(camera.position, GetForward());
}

float Player::CurrentEyeHeight() const {
    return crouching ? kCrouchEye : kEyeHeight;
}

Vector3 Player::GetForward() const {
    float yr = DEG2RAD * yaw;
    float pr = DEG2RAD * pitch;
    return { cosf(pr) * sinf(yr), sinf(pr), cosf(pr) * cosf(yr) };
}

Vector3 Player::GetRight() const {
    float yr = DEG2RAD * yaw;
    return { -cosf(yr), 0.f, sinf(yr) };
}

void Player::UpdateLook(float dt, const GameConfig& cfg) {
    // ADS: right mouse button
    float adsTarget = IsMouseButtonDown(MOUSE_RIGHT_BUTTON) ? 1.f : 0.f;
    adsAmount = Lerp(adsAmount, adsTarget, dt * 14.f);

    // Sensitivity reduced while ADSing for precision
    Vector2 md   = GetMouseDelta();
    float   sens = cfg.mouseSensitivity * 0.08f * (1.f - adsAmount * 0.35f);
    yaw   -= md.x * sens;
    pitch += (cfg.invertY ? md.y : -md.y) * sens;
    pitch  = Clamp(pitch, -89.f, 89.f);
    if (yaw >  360.f) yaw -= 360.f;
    if (yaw <    0.f) yaw += 360.f;
}

void Player::UpdateMove(float dt, const GameConfig& cfg,
                         const std::vector<BoundingBox>& colliders,
                         const GroundFn& ground) {
    float eyeH = CurrentEyeHeight();
    Vector3 foot = {
        camera.position.x,
        camera.position.y - eyeH,
        camera.position.z
    };

    bool mF       = IsKeyDown(cfg.keyForward);
    bool mB       = IsKeyDown(cfg.keyBackward);
    bool mL       = IsKeyDown(cfg.keyLeft);
    bool mR       = IsKeyDown(cfg.keyRight);
    crouching     = IsKeyDown(cfg.keyCrouch);
    sprinting     = IsKeyDown(cfg.keySprint) && mF && !crouching;
    bool doJump   = IsKeyDown(cfg.keyJump)   && grounded && !crouching;

    float speed = crouching ? kCrouchSpeed : (sprinting ? kSprintSpeed : kWalkSpeed);

    float   yr    = DEG2RAD * yaw;
    Vector3 fwd   = { sinf(yr), 0.f, cosf(yr) };
    Vector3 right = { -cosf(yr), 0.f, sinf(yr) };

    Vector3 dir = { 0.f, 0.f, 0.f };
    if (mF) dir = Vector3Add(dir, fwd);
    if (mB) dir = Vector3Subtract(dir, fwd);
    if (mR) dir = Vector3Add(dir, right);
    if (mL) dir = Vector3Subtract(dir, right);

    float dlen = Vector3Length(dir);
    if (dlen > 0.001f) dir = Vector3Scale(dir, 1.f / dlen);

    // Head bob
    bool moving = dlen > 0.001f && grounded;
    if (moving) {
        float bspd = sprinting ? 14.f : (crouching ? 6.f : 10.f);
        float bamp = sprinting ? 0.06f : (crouching ? 0.02f : 0.04f);
        bobTimer += dt * bspd;
        bobOffset = sinf(bobTimer) * bamp;
    } else {
        bobOffset = Lerp(bobOffset, 0.f, dt * 8.f);
    }

    foot.x += dir.x * speed * dt;
    foot.z += dir.z * speed * dt;

    // Keep the player on the terrain mesh (avoid walking off into the void).
    float lim = worldExtent - 1.f;
    foot.x = Clamp(foot.x, -lim, lim);
    foot.z = Clamp(foot.z, -lim, lim);

    // Vertical: gravity + jump, with the ground following the terrain height.
    float groundY = ground ? ground(foot.x, foot.z) : 0.f;

    if (doJump) velY = kJumpVel;
    velY   += kGravity * dt;
    foot.y += velY * dt;

    if (foot.y <= groundY) {
        foot.y   = groundY;
        velY     = 0.f;
        grounded = true;
    } else {
        grounded = false;
    }

    eyeH = CurrentEyeHeight();
    camera.position = { foot.x, foot.y + eyeH + bobOffset, foot.z };
    ResolveColliders(colliders);
    camera.target = Vector3Add(camera.position, GetForward());
}

void Player::ResolveColliders(const std::vector<BoundingBox>& colliders) {
    float eyeH  = CurrentEyeHeight();
    float footY = camera.position.y - eyeH;
    float topY  = camera.position.y;

    for (const auto& box : colliders) {
        if (topY < box.min.y || footY > box.max.y) continue;

        float cx = (box.min.x + box.max.x) * 0.5f;
        float cz = (box.min.z + box.max.z) * 0.5f;
        float ex = (box.max.x - box.min.x) * 0.5f + kRadius;
        float ez = (box.max.z - box.min.z) * 0.5f + kRadius;

        float dx = camera.position.x - cx;
        float dz = camera.position.z - cz;

        if (fabsf(dx) < ex && fabsf(dz) < ez) {
            float ox = ex - fabsf(dx);
            float oz = ez - fabsf(dz);
            if (ox < oz)
                camera.position.x += (dx < 0.f ? -ox : ox);
            else
                camera.position.z += (dz < 0.f ? -oz : oz);
        }
    }
    camera.target = Vector3Add(camera.position, GetForward());
}

void Player::Update(float dt, const GameConfig& cfg,
                    const std::vector<BoundingBox>& colliders,
                    const GroundFn& ground) {
    UpdateLook(dt, cfg);
    UpdateMove(dt, cfg, colliders, ground);
}

void Player::TakeDamage(float dmg) {
    hp = fmaxf(0.f, hp - dmg);
}
