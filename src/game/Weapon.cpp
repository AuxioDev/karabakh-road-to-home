#include "game/Weapon.h"
#include "raymath.h"
#include "rlgl.h"
#include <cmath>

// ─────────────────────────────────────────────────────────────────────────────
// Helpers
// ─────────────────────────────────────────────────────────────────────────────

static bool TryLoadAnims(const char* path, ModelAnimation** out, int* outCount) {
    if (!FileExists(path)) return false;
    int count = 0;
    ModelAnimation* a = LoadModelAnimations(path, &count);
    if (!a || count == 0) return false;
    *out      = a;
    *outCount = count;
    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// Public API
// ─────────────────────────────────────────────────────────────────────────────

void Weapon::Init() {
    ammo         = magSize;
    ammoReserve  = 120;
    fireCooldown = 0.f;
    reloadTimer  = 0.f;
    recoilPitch  = 0.f;
    swayX        = 0.f;
    swayY        = 0.f;
    animTimer    = 0.f;
    frameIdle = frameFire = frameReload = frameWalk = 0;
    action    = WeaponAction::DRAWING;
    drawTimer = kDrawTime;
}

void Weapon::LoadAssets() {
    // NOTE: data/models/AKS74U.glb is a ripped first-person rig that does not work
    // here — its textures reference absolute paths from the original author's
    // machine (all fail to load), it is bind-posed as a wide T-pose in millimetre
    // units, and its materials render nothing. We therefore draw a clean
    // procedural AK (see DrawProcedural) instead. To use a real model later, load
    // it here, set modelLoaded = true, and supply a matching scale.
    modelLoaded = false;
}

void Weapon::UnloadAssets() {
    if (modelLoaded) UnloadModel(model);
    if (animIdle)    UnloadModelAnimations(animIdle,   animIdleCount);
    if (animFire)    UnloadModelAnimations(animFire,   animFireCount);
    if (animReload)  UnloadModelAnimations(animReload, animReloadCount);
    if (animWalk)    UnloadModelAnimations(animWalk,   animWalkCount);
}

void Weapon::StartDraw() {
    action    = WeaponAction::DRAWING;
    drawTimer = kDrawTime;
    frameIdle = frameFire = frameReload = frameWalk = 0;
}

bool Weapon::CanFire() const {
    return action == WeaponAction::IDLE && ammo > 0 && fireCooldown <= 0.f;
}

bool Weapon::TryFire() {
    if (!CanFire()) return false;
    ammo--;
    fireCooldown = 1.f / fireRate;
    recoilPitch  = 2.8f;          // degrees, kick upward
    action       = WeaponAction::FIRING;
    frameFire    = 0;
    return true;
}

void Weapon::StartReload() {
    if (action == WeaponAction::RELOADING) return;
    if (ammo == magSize || ammoReserve == 0) return;
    action      = WeaponAction::RELOADING;
    reloadTimer = reloadTime;
    frameReload = 0;
}

// ─────────────────────────────────────────────────────────────────────────────
// Update
// ─────────────────────────────────────────────────────────────────────────────

void Weapon::Update(float dt, bool isMoving, Vector2 mouseDelta) {
    fireCooldown = fmaxf(0.f, fireCooldown - dt);

    // Recoil recovery — smooth exponential decay
    recoilPitch = Lerp(recoilPitch, 0.f, dt * 12.f);

    // Weapon sway — lags behind mouse movement, dampens to zero
    float targetSwayX = -mouseDelta.x * 0.6f;
    float targetSwayY =  mouseDelta.y * 0.6f;
    swayX = Lerp(swayX, targetSwayX, dt * 6.f);
    swayY = Lerp(swayY, targetSwayY, dt * 6.f);
    swayX = Clamp(swayX, -4.f, 4.f);
    swayY = Clamp(swayY, -3.f, 3.f);

    // State machine
    switch (action) {
        case WeaponAction::DRAWING:
            drawTimer -= dt;
            if (drawTimer <= 0.f) {
                drawTimer = 0.f;
                action    = WeaponAction::IDLE;
            }
            break;

        case WeaponAction::FIRING:
            if (fireCooldown <= 0.f)
                action = WeaponAction::IDLE;
            break;

        case WeaponAction::RELOADING:
            reloadTimer -= dt;
            if (reloadTimer <= 0.f) {
                int needed = magSize - ammo;
                int take   = (ammoReserve >= needed) ? needed : ammoReserve;
                ammo        += take;
                ammoReserve -= take;
                action       = WeaponAction::IDLE;
            }
            break;

        case WeaponAction::IDLE:
            break;
    }

    TickAnimation(isMoving, dt);
}

void Weapon::TickAnimation(bool isMoving, float dt) {
    if (!modelLoaded) return;

    // Advance animation at ~30 fps regardless of game FPS
    animTimer += dt;
    if (animTimer < 1.f / 30.f) return;
    animTimer -= 1.f / 30.f;

    switch (action) {
        case WeaponAction::IDLE:
            if (isMoving && animWalk && animWalkCount > 0) {
                frameWalk = (frameWalk + 1) % animWalk[0].frameCount;
                UpdateModelAnimation(model, animWalk[0], frameWalk);
            } else if (animIdle && animIdleCount > 0) {
                frameIdle = (frameIdle + 1) % animIdle[0].frameCount;
                UpdateModelAnimation(model, animIdle[0], frameIdle);
            }
            break;
        case WeaponAction::FIRING:
            if (animFire && animFireCount > 0) {
                frameFire = (frameFire + 1) % animFire[0].frameCount;
                UpdateModelAnimation(model, animFire[0], frameFire);
            }
            break;
        case WeaponAction::RELOADING:
            if (animReload && animReloadCount > 0) {
                frameReload = (frameReload + 1) % animReload[0].frameCount;
                UpdateModelAnimation(model, animReload[0], frameReload);
            }
            break;
        default: break;
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Draw
// ─────────────────────────────────────────────────────────────────────────────

void Weapon::DrawViewModel(Vector3 camPos, float yaw, float pitch,
                           float adsAmount, float playerBob) const {
    float yr = DEG2RAD * yaw;
    float pr = DEG2RAD * pitch;

    // Camera basis in world space (matches Player coordinate convention)
    Vector3 fwd   = { cosf(pr)*sinf(yr),  sinf(pr),            cosf(pr)*cosf(yr)  };
    Vector3 right = { -cosf(yr),           0.f,                 sinf(yr)           };
    Vector3 up    = { -sinf(yr)*sinf(pr),  cosf(pr),           -cosf(yr)*sinf(pr)  };

    // Hip position: slightly right, down, forward
    Vector3 hipOff = {
        right.x*0.15f + up.x*(-0.12f) + fwd.x*0.28f,
        right.y*0.15f + up.y*(-0.12f) + fwd.y*0.28f,
        right.z*0.15f + up.z*(-0.12f) + fwd.z*0.28f
    };
    // ADS position: centred, same forward
    Vector3 adsOff = {
        fwd.x*0.30f + up.x*(-0.05f),
        fwd.y*0.30f + up.y*(-0.05f),
        fwd.z*0.30f + up.z*(-0.05f)
    };
    Vector3 offset = Vector3Lerp(hipOff, adsOff, adsAmount);

    // Add sway (mouse lag)
    offset.x += right.x*swayX*0.003f + up.x*swayY*0.003f;
    offset.y += right.y*swayX*0.003f + up.y*swayY*0.003f + playerBob*0.4f;
    offset.z += right.z*swayX*0.003f + up.z*swayY*0.003f;

    // Draw enter animation: weapon slides up from below
    if (action == WeaponAction::DRAWING && drawTimer > 0.f) {
        float t = 1.f - drawTimer / kDrawTime;         // 0 → 1
        float drop = (1.f - t * t) * 0.25f;            // ease-in drop
        offset.x -= up.x * drop;
        offset.y -= up.y * drop;
        offset.z -= up.z * drop;
    }

    Vector3 pos = Vector3Add(camPos, offset);

    DrawProcedural(pos, yaw, pitch);
}

// Procedural AKS-74U silhouette. Oriented with rlTranslatef/rlRotatef (which use
// rlgl's per-vertex CPU transform) rather than rlMultMatrixf — the latter only
// sets the batch modelview, which is reset by rlPopMatrix before the batch is
// flushed, so the geometry would render at the wrong place (or not at all).
// Gun local space: +Z barrel-forward, +Y up, +X right.
void Weapon::DrawProcedural(Vector3 pos, float yawDeg, float pitchDeg) const {
    rlPushMatrix();
    rlTranslatef(pos.x, pos.y, pos.z);
    rlRotatef(yawDeg,                      0.f, 1.f, 0.f);  // face view yaw
    rlRotatef(-pitchDeg - recoilPitch,     1.f, 0.f, 0.f);  // view pitch + recoil kick
    rlScalef(1.3f, 1.3f, 1.3f);                             // a touch more prominent

    Color gunMetal = { 48,  52,  44, 255 };
    Color darkMet  = { 32,  34,  28, 255 };
    Color grip     = { 24,  20,  16, 255 };

    // Receiver / body  (barrel runs along local +Z)
    DrawCube({ 0.f,   0.f,    0.06f }, 0.045f, 0.072f, 0.52f, gunMetal);
    // Barrel
    DrawCube({ 0.f,   0.008f, 0.36f }, 0.020f, 0.020f, 0.22f, darkMet);
    // Magazine
    DrawCube({ 0.f,  -0.09f,  0.04f }, 0.038f, 0.16f,  0.055f, darkMet);
    // Pistol grip
    DrawCube({ 0.f,  -0.07f, -0.12f }, 0.034f, 0.10f,  0.038f, grip);
    // Stock
    DrawCube({ 0.f,  -0.018f,-0.30f }, 0.038f, 0.060f, 0.18f,  gunMetal);
    // Front sight
    DrawCube({ 0.f,   0.026f, 0.45f }, 0.008f, 0.024f, 0.012f, darkMet);
    // Rear sight
    DrawCube({ 0.f,   0.026f,-0.06f }, 0.008f, 0.018f, 0.028f, darkMet);

    rlPopMatrix();
}
