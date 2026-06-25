#include "game/Weapon.h"
#include "raymath.h"

void Weapon::Init() {
    ammo         = magSize;
    ammoReserve  = 120;
    fireCooldown = 0.f;
    reloadTimer  = 0.f;
    state        = WeaponState::IDLE;
    recoilY      = 0.f;
}

bool Weapon::CanFire() const {
    return state == WeaponState::IDLE && ammo > 0 && fireCooldown <= 0.f;
}

bool Weapon::TryFire() {
    if (!CanFire()) return false;
    ammo--;
    fireCooldown = 1.f / fireRate;
    recoilY      = -16.f;
    return true;
}

void Weapon::StartReload() {
    if (state == WeaponState::RELOADING) return;
    if (ammo == magSize || ammoReserve == 0) return;
    state       = WeaponState::RELOADING;
    reloadTimer = reloadTime;
}

void Weapon::Update(float dt) {
    fireCooldown = fmaxf(0.f, fireCooldown - dt);
    recoilY      = Lerp(recoilY, 0.f, dt * 14.f);

    if (state == WeaponState::RELOADING) {
        reloadTimer -= dt;
        if (reloadTimer <= 0.f) {
            int needed = magSize - ammo;
            int take   = (ammoReserve >= needed) ? needed : ammoReserve;
            ammo        += take;
            ammoReserve -= take;
            state        = WeaponState::IDLE;
        }
    }
}
