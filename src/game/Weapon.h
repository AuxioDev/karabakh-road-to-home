#pragma once
#include "raylib.h"

enum class WeaponAction {
    DRAWING,    // weapon slides up on spawn / respawn
    IDLE,       // ready to fire, no movement
    FIRING,     // shot fired, brief lock-out
    RELOADING   // full reload in progress
};

struct Weapon {
    // ── Stats ────────────────────────────────────────────
    int   ammo         = 30;
    int   ammoReserve  = 90;
    int   magSize      = 30;
    float fireRate     = 10.f;       // shots/second
    float fireCooldown = 0.f;        // until the next scheduled shot; below 0 = due
    float reloadTime   = 2.4f;       // length of reload.wav
    float reloadTimer  = 0.f;
    float damage       = 34.f;     // torso; see Combat::ZoneMultiplier
    float range        = 300.f;

    static constexpr float kSpreadHip      = 1.5f;    // degrees
    static constexpr float kSpreadAds      = 0.1f;
    static constexpr float kSpreadPerShot  = 0.15f;
    static constexpr float kSpreadSprint   = 1.0f;
    static constexpr float kBloomMax       = 1.5f;
    static constexpr float kBloomDelay     = 0.2f;    // seconds without a shot
    static constexpr float kBloomRecover   = 4.f;     // degrees/second after that
    float spreadBloom  = 0.f;
    float sinceShot    = 10.f;

    // ── State ────────────────────────────────────────────
    WeaponAction action    = WeaponAction::DRAWING;
    float        drawTimer = 0.f;
    static constexpr float kDrawTime = 0.52f;

    // ── Visual state (read by ViewModel) ─────────────
    float recoilPitch  = 0.f;   // gun model tilt only; the view kick is Player::AddRecoil
    float swayX        = 0.f;   // world-space lateral offset, screen-space feel
    float swayY        = 0.f;
    float animTimer    = 0.f;   // clock of the idle clip

    float fireKick   = 0.f;   // 1 on each shot, decays fast

    float muzzleFlashTimer = 0.f;
    static constexpr float kMuzzleFlashTime = 0.06f;

    void Init();

    // triggerHeld keeps the fire clock running between shots.
    // isMoving: drives walk animation. mouseDelta: drives sway.
    void Update(float dt, bool triggerHeld, bool isMoving, Vector2 mouseDelta);

    bool TryFire();   // call in a loop: a long frame can owe more than one shot
    float SpreadDeg(float adsAmount, bool sprinting) const;   // cone half-angle
    bool StartReload();   // true if a reload began
    void StartDraw();
    bool CanFire()     const;
    bool IsReloading() const { return action == WeaponAction::RELOADING; }
    bool IsReady()     const { return action == WeaponAction::IDLE || action == WeaponAction::FIRING; }
};
