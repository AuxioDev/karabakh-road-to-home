#include "game/Player.h"
#include "raymath.h"
#include <cmath>

PlayerInput PlayerInput::Read(const GameConfig& cfg) {
    PlayerInput in;
    in.forward  = IsKeyDown(cfg.keyForward);
    in.backward = IsKeyDown(cfg.keyBackward);
    in.left     = IsKeyDown(cfg.keyLeft);
    in.right    = IsKeyDown(cfg.keyRight);
    in.sprint   = IsKeyDown(cfg.keySprint);
    in.crouch   = IsKeyDown(cfg.keyCrouch);
    in.jump     = IsKeyDown(cfg.keyJump);
    in.ads      = IsMouseButtonDown(MOUSE_RIGHT_BUTTON);   // aim down sights
    in.look     = GetMouseDelta();
    return in;
}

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

    recoilPitch = 0.f;
    recoilYaw   = 0.f;
    eyeHeight = kEyeHeight;
    foot      = spawnPos;

    camera.up         = { 0.f, 1.f, 0.f };
    camera.fovy       = 75.f;
    camera.projection = CAMERA_PERSPECTIVE;
    UpdateCamera();
}

void Player::UpdateCamera() {
    camera.position = { foot.x, foot.y + eyeHeight + bobOffset, foot.z };
    camera.target   = Vector3Add(camera.position, GetForward());
}

float Player::CurrentEyeHeight() const {
    return crouching ? kCrouchEye : kEyeHeight;
}

void Player::AddRecoil() {
    recoilPitch += kRecoilUp;
    recoilYaw   += kRecoilSide * (float)GetRandomValue(-1000, 1000) / 1000.f;
}

float Player::ViewPitch() const {
    return Clamp(pitch + recoilPitch, -89.f, 89.f);
}

Vector3 Player::GetForward() const {
    float yr = DEG2RAD * ViewYaw();
    float pr = DEG2RAD * ViewPitch();
    return { cosf(pr) * sinf(yr), sinf(pr), cosf(pr) * cosf(yr) };
}

Vector3 Player::GetRight() const {
    float yr = DEG2RAD * yaw;
    return { -cosf(yr), 0.f, sinf(yr) };
}

void Player::UpdateLook(float dt, const GameConfig& cfg, const PlayerInput& in) {
    float keep = expf(-kRecoilReturn * dt);
    recoilPitch *= keep;
    recoilYaw   *= keep;

    float adsTarget = in.ads ? 1.f : 0.f;
    adsAmount = Lerp(adsAmount, adsTarget, dt * 14.f);

    // Sensitivity reduced while ADSing for precision
    Vector2 md   = in.look;
    float   sens = cfg.mouseSensitivity * 0.08f * (1.f - adsAmount * 0.35f);
    yaw   -= md.x * sens;
    pitch += (cfg.invertY ? md.y : -md.y) * sens;
    pitch  = Clamp(pitch, -89.f, 89.f);
    if (yaw >  360.f) yaw -= 360.f;
    if (yaw <    0.f) yaw += 360.f;
}

// On ground steeper than kMaxSlope the step loses its uphill part, so the rim
// can't be climbed (or jumped up). Downhill and sideways stay free: nobody can
// get stuck on a slope.
Vector3 Player::LimitSlope(Vector3 step, const GroundFn& ground) const {
    if (!ground) return step;
    const float e  = 0.75f;
    float tx = foot.x + step.x, tz = foot.z + step.z;
    float gx = (ground(tx + e, tz) - ground(tx - e, tz)) / (2.f * e);
    float gz = (ground(tx, tz + e) - ground(tx, tz - e)) / (2.f * e);
    float g  = sqrtf(gx * gx + gz * gz);
    if (g <= kMaxSlope) return step;

    float here = ground(foot.x, foot.z);
    if (ground(tx, tz) <= here) return step;

    gx /= g;
    gz /= g;
    float uphill = step.x * gx + step.z * gz;
    if (uphill > 0.f) {
        step.x -= gx * uphill;
        step.z -= gz * uphill;
    }
    // Rest of the rise (curved contour): slide back down by that much.
    float rise = ground(foot.x + step.x, foot.z + step.z) - here;
    if (rise > 0.f) {
        step.x -= gx * rise / g;
        step.z -= gz * rise / g;
    }
    return step;
}

void Player::UpdateMove(float dt, const PlayerInput& in,
                         const std::vector<BoundingBox>& colliders,
                         const GroundFn& ground) {
    bool mF       = in.forward;
    bool mB       = in.backward;
    bool mL       = in.left;
    bool mR       = in.right;
    crouching     = in.crouch;
    sprinting     = in.sprint && mF && !crouching;
    bool doJump   = in.jump && grounded && !crouching;

    float eyeStep = (kEyeHeight - kCrouchEye) / kCrouchTime * dt;
    eyeHeight    += Clamp(CurrentEyeHeight() - eyeHeight, -eyeStep, eyeStep);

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

    Vector3 step = LimitSlope(Vector3Scale(dir, speed * dt), ground);
    foot.x += step.x;
    foot.z += step.z;

    // Keep the player on the terrain mesh (avoid walking off into the void).
    float lim = worldExtent - 1.f;
    foot.x = Clamp(foot.x, -lim, lim);
    foot.z = Clamp(foot.z, -lim, lim);

    // Vertical: gravity + jump, with the ground following the terrain height.
    float groundY = ground ? ground(foot.x, foot.z) : 0.f;

    if (doJump) {
        velY     = kJumpVel;
        grounded = false;
    }
    // Exact for constant gravity, so the jump apex doesn't depend on FPS.
    foot.y += velY * dt + 0.5f * kGravity * dt * dt;
    velY   += kGravity * dt;

    if (foot.y <= groundY || (grounded && foot.y - groundY < kStepDown)) {
        foot.y   = groundY;
        velY     = 0.f;
        grounded = true;
    } else {
        grounded = false;
    }

    ResolveColliders(colliders);
    UpdateCamera();
}

void Player::ResolveColliders(const std::vector<BoundingBox>& colliders) {
    float footY = foot.y;
    float topY  = foot.y + eyeHeight;

    for (const auto& box : colliders) {
        if (topY < box.min.y || footY > box.max.y) continue;

        float cx = (box.min.x + box.max.x) * 0.5f;
        float cz = (box.min.z + box.max.z) * 0.5f;
        float ex = (box.max.x - box.min.x) * 0.5f + kRadius;
        float ez = (box.max.z - box.min.z) * 0.5f + kRadius;

        float dx = foot.x - cx;
        float dz = foot.z - cz;

        if (fabsf(dx) < ex && fabsf(dz) < ez) {
            float ox = ex - fabsf(dx);
            float oz = ez - fabsf(dz);
            if (ox < oz)
                foot.x += (dx < 0.f ? -ox : ox);
            else
                foot.z += (dz < 0.f ? -oz : oz);
        }
    }
}

void Player::Update(float dt, const GameConfig& cfg, const PlayerInput& in,
                    const std::vector<BoundingBox>& colliders,
                    const GroundFn& ground) {
    UpdateLook(dt, cfg, in);
    UpdateMove(dt, in, colliders, ground);
}

void Player::TakeDamage(float dmg) {
    hp = fmaxf(0.f, hp - dmg);
}
