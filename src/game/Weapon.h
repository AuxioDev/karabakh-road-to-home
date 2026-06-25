#pragma once

enum class WeaponState { IDLE, RELOADING };

struct Weapon {
    int         ammo         = 30;
    int         ammoReserve  = 120;
    int         magSize      = 30;
    float       fireRate     = 10.f;    // shots per second
    float       fireCooldown = 0.f;
    float       reloadTime   = 2.0f;
    float       reloadTimer  = 0.f;
    float       damage       = 25.f;
    float       range        = 300.f;
    WeaponState state        = WeaponState::IDLE;
    float       recoilY      = 0.f;

    void Init();
    void Update(float dt);
    bool TryFire();
    void StartReload();
    bool CanFire()     const;
    bool IsReloading() const { return state == WeaponState::RELOADING; }
};
