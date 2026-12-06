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

    // ── Visual state (read by DrawViewModel) ─────────────
    float recoilPitch  = 0.f;   // gun model tilt only; the view kick is Player::AddRecoil
    float swayX        = 0.f;   // world-space lateral offset, screen-space feel
    float swayY        = 0.f;
    float animTimer    = 0.f;   // time accumulator for animation stepping

    // Procedural view-model motion — neither gun path (real AK rig, whose
    // only clip is a mislabeled single "Scene" pose, or the procedural
    // fallback) has an actual fire/reload animation, so these drive the
    // whole view-model (gun + hands together) by translating `pos` in
    // DrawViewModel instead. See Update() for how each evolves.
    float fireKick   = 0.f;   // 1 on each shot, decays fast — punch back+up
    float reloadDip  = 0.f;   // 0..1 hump over the reload window — dips down+back

    // Muzzle flash: a short-lived procedural flare drawn at the barrel tip on
    // every shot (see TryFire / DrawMuzzleFlash). No sprite asset needed.
    float muzzleFlashTimer = 0.f;
    static constexpr float kMuzzleFlashTime = 0.06f;

    // ── Model & animations ───────────────────────────────
    // Swap the path to a .glb/.gltf when model is available.
    // Falls back to procedural shape if meshCount == 0 after load.
    Model model       = {};
    bool  modelLoaded = false;

    // Auto-fit: computed from the model bounding box at load so the view model
    // is a sane real-world size regardless of how the GLB was exported.
    float   modelScale  = 1.f;            // uniform scale applied to the mesh
    Vector3 modelCenter = { 0.f, 0.f, 0.f };  // local-space centroid (pivot fix)

    // GPU skinning: the rig's CPU skinning data corrupts memory via
    // UpdateModelAnimation, so we pose it on the GPU (UpdateModelAnimationBones +
    // a skinning vertex shader) which only touches bone-matrix uniforms.
    Shader skinShader  = {};
    bool   skinLoaded  = false;
    int    animFrame   = 0;

    // Real AK textures (converted offline from the original rip's BC7 DDS —
    // raylib's DDS loader only handles DXT1/3/5 — via texconv to plain PNG;
    // see data/models/textures/). One diffuse texture per AKS74U_0..4 material
    // group; LoadAssets maps runtime material indices onto these.
    Texture2D akTextures[5]  = {};
    bool      akTexturesLoaded = false;

    // Real hand mesh (data/models/downloaded/RiggedHand_JToastie.glb —
    // J-Toastie, poly.pizza, CC-BY 3.0) replacing the old boxy procedural
    // fists (DrawProceduralHands, kept below as the fallback if this fails
    // to load). Drawn in its bind pose only, twice, at hand-tuned rigid
    // transforms (see DrawRealHands) — GPU-skinning it through the shared
    // skinning shader collapsed every vertex to the origin for this asset
    // (bone matrices came back effectively uninitialised despite its one
    // animation clip loading and validating fine; not worth chasing further
    // since the bind pose alone — fingers spread, proper 5-finger geometry —
    // already reads far better than the old boxes).
    Model handModel       = {};
    bool  handModelLoaded = false;

    // Each array holds one ModelAnimation loaded from a separate animation file.
    ModelAnimation* animIdle      = nullptr; int animIdleCount   = 0; int frameIdle   = 0;
    ModelAnimation* animFire      = nullptr; int animFireCount   = 0; int frameFire   = 0;
    ModelAnimation* animReload    = nullptr; int animReloadCount = 0; int frameReload = 0;
    ModelAnimation* animWalk      = nullptr; int animWalkCount   = 0; int frameWalk   = 0;

    void Init();
    void LoadAssets();
    void UnloadAssets();

    // triggerHeld keeps the fire clock running between shots.
    // isMoving: drives walk animation. mouseDelta: drives sway.
    void Update(float dt, bool triggerHeld, bool isMoving, Vector2 mouseDelta);

    // Must be called inside BeginMode3D / EndMode3D with rlDisableDepthTest
    // active. With depth test off, the real model's meshes self-sort by
    // drawing back-to-front each frame (computed in here) instead of relying
    // on the depth buffer, so overlapping parts don't show through each other.
    void DrawViewModel(Vector3 camPos, float yaw, float pitch,
                       float adsAmount, float playerBob);

    bool TryFire();   // call in a loop: a long frame can owe more than one shot
    float SpreadDeg(float adsAmount, bool sprinting) const;   // cone half-angle
    bool StartReload();   // true if a reload began
    void StartDraw();
    bool CanFire()     const;
    bool IsReloading() const { return action == WeaponAction::RELOADING; }
    bool IsReady()     const { return action == WeaponAction::IDLE || action == WeaponAction::FIRING; }

private:
    void DrawProcedural(Vector3 pos, float yawDeg, float pitchDeg) const;
    // Procedural low-poly hands gripping the weapon (see .cpp for why: the
    // real rig's own arm/hand meshes are corrupted source geometry and are
    // excluded entirely, and the procedural gun never had hands either —
    // left the view-model as a gun floating with no arms attached).
    void DrawProceduralHands(Vector3 pos, float yawDeg, float pitchDeg) const;
    // Real hand mesh, used instead of DrawProceduralHands when handModelLoaded.
    void DrawRealHands(Vector3 pos, float yawDeg, float pitchDeg) const;
    void DrawMuzzleFlash(Vector3 muzzlePos, Vector3 fwd, Vector3 right, Vector3 up) const;
};
