#include "game/ViewModel.h"
#include "game/Weapon.h"
#include "game/WorldArt.h"
#include "raymath.h"
#include <cmath>

// Model placement in camera space: +X left, +Y up, +Z forward.
struct Placement { Vector3 pos, rotDeg; };
static const Placement kHip    = { { -0.10f,  -0.085f, 0.43f }, {  -2.f,  3.f,   0.f } };
static const Placement kAds    = { {  0.001f, -0.008f, 0.32f }, {   0.f,  0.f,   0.f } };
static const Placement kReload = { { -0.06f,  -0.02f,  0.50f }, { -12.f, 18.f, -18.f } };
static const Vector3   kMuzzle = { -0.001f, -0.05f, 0.433f };   // model space, bind pose

static Placement Mix(const Placement& a, const Placement& b, float t) {
    return { Vector3Lerp(a.pos, b.pos, t), Vector3Lerp(a.rotDeg, b.rotDeg, t) };
}

float ViewModel::Fov(float ads) { return Lerp(70.f, 55.f, ads); }

void ViewModel::Load() {
    model.Load("data/models/weapons/akm_fp.glb", WorldArt::ViewModelShader());
    rootBone = model.FindBone("Root");
}

void ViewModel::Unload() { model.Unload(); }

void ViewModel::Draw(const Weapon& w, const Camera3D& cam, float ads, float bob) const {
    if (!model.Ready()) return;

    // Clip, straight from the weapon's own clocks.
    CharacterAnim a;
    int   idle = model.FindClip("Idle"), shoot = model.FindClip("Shoot"), reload = model.FindClip("Reload");
    float reloading = 0.f;
    a.clip = idle;
    a.time = w.animTimer;
    if (w.IsReloading() && reload >= 0) {
        float done = w.reloadTime - w.reloadTimer;
        reloading  = Clamp(fminf(done / 0.25f, w.reloadTimer / 0.3f), 0.f, 1.f);
        a.prevClip = idle;
        a.prevTime = w.animTimer;
        a.clip     = reload;
        a.time     = done / w.reloadTime * model.ClipLength(reload);
        a.loop     = false;
        a.fade     = reloading;
    } else if (shoot >= 0 && w.sinceShot < model.ClipLength(shoot)) {
        a.clip = shoot;
        a.time = w.sinceShot;
        a.loop = false;
    }

    float     smooth = reloading * reloading * (3.f - 2.f * reloading);
    Placement p      = Mix(Mix(kHip, kAds, ads), kReload, smooth);
    float     loose  = 1.f - 0.85f * ads;      // sights stay on the target
    p.pos.x -= w.swayX * 0.0012f * loose;
    p.pos.y += w.swayY * 0.0012f * loose + bob * 0.15f * loose;
    p.pos.z -= w.fireKick * 0.025f;
    p.rotDeg.x -= w.recoilPitch * (0.3f + 0.7f * loose);
    if (w.action == WeaponAction::DRAWING) {
        float t = 1.f - w.drawTimer / Weapon::kDrawTime;
        p.pos.y    -= (1.f - t * t) * 0.25f;
        p.rotDeg.x += (1.f - t) * 20.f;
    }

    Vector3 fwd  = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    Vector3 left = Vector3Normalize(Vector3CrossProduct(cam.up, fwd));
    Vector3 up   = Vector3CrossProduct(fwd, left);
    Matrix  view = MatrixIdentity();
    view.m0 = left.x;  view.m1 = left.y;  view.m2  = left.z;
    view.m4 = up.x;    view.m5 = up.y;    view.m6  = up.z;
    view.m8 = fwd.x;   view.m9 = fwd.y;   view.m10 = fwd.z;
    view.m12 = cam.position.x; view.m13 = cam.position.y; view.m14 = cam.position.z;

    Matrix x = MatrixMultiply(MatrixMultiply(MatrixRotateX(p.rotDeg.x * DEG2RAD), MatrixRotateY(p.rotDeg.y * DEG2RAD)),
                              MatrixRotateZ(p.rotDeg.z * DEG2RAD));
    x = MatrixMultiply(MatrixMultiply(x, MatrixTranslate(p.pos.x, p.pos.y, p.pos.z)), view);
    model.Draw(a, x);

    if (w.muzzleFlashTimer > 0.f) {
        float   t   = w.muzzleFlashTimer / Weapon::kMuzzleFlashTime;
        Vector3 tip = Vector3Transform(model.SkinPoint(a, rootBone, kMuzzle), x);
        float   s   = (0.6f + 0.4f * t) * Lerp(1.f, 0.6f, ads);
        WorldArt::DrawGlow(cam, tip, 0.42f * s, { 255, 130, 40, 150 });
        WorldArt::DrawGlow(cam, tip, 0.18f * s, { 255, 235, 190, 255 });
    }
}
