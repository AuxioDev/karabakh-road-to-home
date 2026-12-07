#include "game/Weapon.h"
#include "raymath.h"
#include <cmath>

void Weapon::Init() {
    ammo         = magSize;
    ammoReserve  = 90;
    fireCooldown = 0.f;
    reloadTimer  = 0.f;
    recoilPitch  = 0.f;
    spreadBloom  = 0.f;
    sinceShot    = 10.f;
    swayX        = 0.f;
    swayY        = 0.f;
    animTimer    = 0.f;
    action    = WeaponAction::DRAWING;
    drawTimer = kDrawTime;
}

void Weapon::StartDraw() {
    action    = WeaponAction::DRAWING;
    drawTimer = kDrawTime;
}

bool Weapon::CanFire() const {
    return IsReady() && ammo > 0 && fireCooldown <= 0.f;
}

bool Weapon::TryFire() {
    if (!CanFire()) return false;
    ammo--;
    fireCooldown    += 1.f / fireRate;   // += keeps the frame's remainder: same rate at any FPS
    spreadBloom      = fminf(spreadBloom + kSpreadPerShot, kBloomMax);
    sinceShot        = 0.f;
    recoilPitch      = 1.4f;          // degrees, gun model only
    action           = WeaponAction::FIRING;
    muzzleFlashTimer = kMuzzleFlashTime;
    fireKick         = 1.f;
    return true;
}

float Weapon::SpreadDeg(float adsAmount, bool sprinting) const {
    return Lerp(kSpreadHip, kSpreadAds, Clamp(adsAmount, 0.f, 1.f)) + spreadBloom
         + (sprinting ? kSpreadSprint : 0.f);
}

bool Weapon::StartReload() {
    if (action == WeaponAction::RELOADING) return false;
    if (ammo == magSize || ammoReserve == 0) return false;
    action      = WeaponAction::RELOADING;
    reloadTimer = reloadTime;
    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// Update
// ─────────────────────────────────────────────────────────────────────────────

void Weapon::Update(float dt, bool triggerHeld, bool isMoving, Vector2 mouseDelta) {
    // While the trigger is held the clock may run below zero: TryFire adds the
    // interval back. Otherwise it stops at zero, so idle time banks no shots.
    fireCooldown -= dt;
    if (!triggerHeld || !IsReady() || ammo == 0) fireCooldown = fmaxf(0.f, fireCooldown);

    sinceShot += dt;
    if (sinceShot > kBloomDelay) spreadBloom = fmaxf(0.f, spreadBloom - kBloomRecover * dt);

    muzzleFlashTimer = fmaxf(0.f, muzzleFlashTimer - dt);

    // Recoil recovery — smooth exponential decay
    recoilPitch = Lerp(recoilPitch, 0.f, dt * 12.f);
    // Fire kick — snappier than recoilPitch's recovery so it reads as a
    // punch, not a lean.
    fireKick = Lerp(fireKick, 0.f, dt * 18.f);
    animTimer += dt;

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
}
