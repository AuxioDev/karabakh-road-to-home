#include "game/Weapon.h"
#include "core/DevArgs.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

static void WLog(const char* msg) {
    if (!DevArgs::DebugTools()) return;
    FILE* f = fopen("weapon_debug.txt", "a");
    if (f) { fprintf(f, "%s\n", msg); fflush(f); fclose(f); }
}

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
    ammoReserve  = 90;
    fireCooldown = 0.f;
    reloadTimer  = 0.f;
    recoilPitch  = 0.f;
    spreadBloom  = 0.f;
    sinceShot    = 10.f;
    swayX        = 0.f;
    swayY        = 0.f;
    animTimer    = 0.f;
    frameIdle = frameFire = frameReload = frameWalk = 0;
    action    = WeaponAction::DRAWING;
    drawTimer = kDrawTime;
}

void Weapon::LoadAssets() {
    WLog("LoadAssets: start");

    // Independent of the AK model below (loads/fails on its own) — see
    // Weapon.h's field comment for why it's drawn in bind pose only.
    const char* handPath = "data/models/downloaded/RiggedHand_JToastie.glb";
    if (FileExists(handPath)) {
        handModel = LoadModel(handPath);
        handModelLoaded = handModel.meshCount > 0;
        if (!handModelLoaded) TraceLog(LOG_WARNING, "WEAPON: hand model loaded 0 meshes, using procedural fallback");
    } else {
        TraceLog(LOG_WARNING, "WEAPON: hand model not found, using procedural fallback");
    }

    // Forced off — confirmed by live in-game screenshot (2026-09-08 session,
    // via a temporary F2/F9 debug hook, not part of the shipped build) that
    // this rig renders canted almost vertical with a garish mis-UV'd white/
    // orange patch, not the "holding pose, just untextured" state the older
    // in-code comments below describe. That matches this file's own
    // isBrokenArmMat/mis-skinned-submesh notes — this was already broken in
    // the last commit, not something this session's changes caused. Restores
    // the documented working state (procedural gun) rather than shipping a
    // visibly broken view-model; someone re-enabling this should re-verify
    // with an actual screenshot first, not just "it compiles and loads".
    constexpr bool kUseRealAkModel = false;
    const char* modelPath = "data/models/AKS74U.glb";
    if (!kUseRealAkModel || !FileExists(modelPath)) {
        if (kUseRealAkModel) TraceLog(LOG_WARNING, "WEAPON: AKS74U.glb not found, using procedural fallback");
        return;
    }

    WLog("LoadAssets: LoadModel");
    model = LoadModel(modelPath);
    WLog("LoadAssets: LoadModel done");
    if (model.meshCount == 0) {
        TraceLog(LOG_WARNING, "WEAPON: AKS74U.glb loaded 0 meshes, using procedural fallback");
        return;
    }

    WLog("LoadAssets: LoadShader");
    skinShader = LoadShader("data/shaders/skinning.vs", "data/shaders/skinning.fs");
    WLog("LoadAssets: LoadShader done");
    if (!IsShaderValid(skinShader)) {
        TraceLog(LOG_WARNING, "WEAPON: skinning shader invalid, using procedural fallback");
        UnloadModel(model);
        return;
    }
    skinShader.locs[SHADER_LOC_BONE_MATRICES] = GetShaderLocation(skinShader, "boneMatrices");

    // No texture files ship with this rip as-is (.mtl points at the original
    // author's absolute disk paths, .fbx has no embedded image data). The real
    // ones DO exist though — found in the original "Hell2025" source project
    // this was ripped from, as BC7-compressed DDS (raylib's DDS loader only
    // understands DXT1/3/5, not the BC7/DX10 header), so they were converted
    // offline with Microsoft's texconv (DirectXTex) to plain PNG at 1024x1024
    // into data/models/textures/. Load them; fall back to a flat-color palette
    // per material if anything's missing so this never hard-fails.
    static const char* kAkTexPaths[5] = {
        "data/models/textures/AKS74U_0_ALB.png",
        "data/models/textures/AKS74U_1_ALB.png",
        "data/models/textures/AKS74U_2_ALB.png",
        "data/models/textures/AKS74U_3_ALB.png",
        "data/models/textures/AKS74U_4_ALB.png",
    };
    akTexturesLoaded = true;
    for (int i = 0; i < 5; i++) {
        if (!FileExists(kAkTexPaths[i])) { akTexturesLoaded = false; continue; }
        akTextures[i] = LoadTexture(kAkTexPaths[i]);
        if (!IsTextureValid(akTextures[i])) akTexturesLoaded = false;
    }
    if (!akTexturesLoaded)
        TraceLog(LOG_WARNING, "WEAPON: AK textures missing/invalid, falling back to flat colors");

    // Flat-color fallback, kept for materials with no texture (indices 0-3:
    // the unused default slot plus the broken arm/hand/junk-cube materials,
    // none of which get drawn anyway — see the mesh filtering below) and for
    // the whole model if texture loading failed above. Order matches
    // AKS74U.mtl (same assimp conversion produced the .glb): skin/glove arms,
    // then AK metal/furniture parts.
    static const Color kMatPalette[] = {
        { 92, 80, 60, 255 },   // 0: unused default slot
        { 92, 80, 60, 255 },   // 1: manniquen1_2      — arm/glove (excluded)
        { 40, 42, 36, 255 },   // 2: Mat_FemaleArm_Nail2 — hand/glove (excluded)
        { 48, 52, 44, 255 },   // 3: DefaultMaterial — the 2 junk gizmo cubes (excluded)
        { 40, 40, 36, 255 },   // 4: AKS74U_3
        { 60, 56, 40, 255 },   // 5: AKS74U_1
        { 32, 34, 28, 255 },   // 6: AKS74U_4 — furniture (polymer/wood)
        { 48, 52, 44, 255 },   // 7: AKS74U_0
        { 92, 80, 60, 255 },   // 8: AKS74U_2
    };
    constexpr int kMatPaletteCount = sizeof(kMatPalette) / sizeof(kMatPalette[0]);

    // Runtime material index -> akTextures[] slot, empirically confirmed (see
    // LoadAssets comment further down on mat==1/2 exclusion): -1 = no texture,
    // use the flat-color fallback instead.
    static const int kMatToTexNum[9] = { -1, -1, -1, -1, 3, 1, 4, 0, 2 };

    for (int i = 0; i < model.materialCount; i++) {
        int texNum = (akTexturesLoaded && i < 9) ? kMatToTexNum[i] : -1;
        if (texNum >= 0) {
            model.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture = akTextures[texNum];
            model.materials[i].maps[MATERIAL_MAP_DIFFUSE].color   = WHITE;
        } else {
            model.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture.id = rlGetTextureIdDefault();
            model.materials[i].maps[MATERIAL_MAP_DIFFUSE].color     = kMatPalette[i % kMatPaletteCount];
        }
        model.materials[i].shader = skinShader;
    }

    // Auto-fit: compute uniform scale so the largest dimension is ~0.5 units,
    // and store the bounding-box centroid for pivot correction.
    //
    // GetModelBoundingBox() over the WHOLE model is skewed by two stray 36-vert,
    // exactly-200-unit cube meshes sitting far off at (~+-1000, ~500, ~1200) —
    // leftover collision/gizmo proxies from the FBX rip, not part of the visible
    // rig (confirmed via per-mesh GetMeshBoundingBox: real meshes range from 552
    // to 80592 verts and cluster within roughly +-65 units; the two proxies are
    // the only 36-vert meshes and sit ~15x further out). Including them shrank
    // the auto-fit scale ~17x, rendering the AK as an almost invisible speck.
    //
    // Separately, mesh[0]/mesh[1] (materials manniquen1_2/Mat_FemaleArm_Nail2 —
    // the arm+hand skin) have corrupted vertex data from the rip: confirmed by
    // forcing identity bone matrices (pure bind pose, no skinning at all) and
    // seeing the same grotesquely stretched sleeve/fingers — so it's bad source
    // geometry, not a skinning bug. The AK parts themselves render cleanly.
    // Drop material indices 1 and 2 everywhere (fit + draw) and show gun-only.
    constexpr int kMinFitVerts = 200;
    auto isBrokenArmMat = [](int matIdx) { return matIdx == 1 || matIdx == 2; };
    BoundingBox bb = { { 1e9f, 1e9f, 1e9f }, { -1e9f, -1e9f, -1e9f } };
    bool haveBox = false;
    for (int mi = 0; mi < model.meshCount; mi++) {
        if (model.meshes[mi].vertexCount < kMinFitVerts) continue;
        if (isBrokenArmMat(model.meshMaterial[mi])) continue;
        BoundingBox mbb = GetMeshBoundingBox(model.meshes[mi]);
        bb.min = Vector3Min(bb.min, mbb.min);
        bb.max = Vector3Max(bb.max, mbb.max);
        haveBox = true;
    }
    if (!haveBox) bb = GetModelBoundingBox(model);

    Vector3     size = { bb.max.x - bb.min.x, bb.max.y - bb.min.y, bb.max.z - bb.min.z };
    float maxDim = fmaxf(fmaxf(size.x, size.y), size.z);
    modelScale  = (maxDim > 0.001f) ? (0.5f / maxDim) : 1.f;
    modelCenter = {
        (bb.min.x + bb.max.x) * 0.5f,
        (bb.min.y + bb.max.y) * 0.5f,
        (bb.min.z + bb.max.z) * 0.5f
    };
    TraceLog(LOG_INFO, "WEAPON: bounds=(%.1f,%.1f,%.1f)-(%.1f,%.1f,%.1f) maxDim=%.1f scale=%.5f center=(%.1f,%.1f,%.1f)",
             bb.min.x, bb.min.y, bb.min.z, bb.max.x, bb.max.y, bb.max.z,
             maxDim, modelScale, modelCenter.x, modelCenter.y, modelCenter.z);

    // Load animations from the main GLB (embedded); the separate *_Idle/Fire/etc.
    // GLBs convert to 0 clips and are only tried as optional supplements.
    WLog("LoadAssets: TryLoadAnims idle");
    TryLoadAnims(modelPath,                       &animIdle,   &animIdleCount);
    WLog("LoadAssets: TryLoadAnims fire");
    TryLoadAnims("data/models/AKS74U_Fire.glb",   &animFire,   &animFireCount);
    WLog("LoadAssets: TryLoadAnims reload");
    TryLoadAnims("data/models/AKS74U_Reload.glb", &animReload, &animReloadCount);
    WLog("LoadAssets: TryLoadAnims walk");
    TryLoadAnims("data/models/AKS74U_Walk.glb",   &animWalk,   &animWalkCount);
    WLog("LoadAssets: all anims done");

    TraceLog(LOG_INFO, "WEAPON: AKS74U loaded — meshes=%d mats=%d anims(idle=%d fire=%d reload=%d walk=%d) scale=%.5f",
             model.meshCount, model.materialCount,
             animIdleCount, animFireCount, animReloadCount, animWalkCount,
             modelScale);
    {
        char _buf[128];
        snprintf(_buf, sizeof(_buf), "LoadAssets: model.boneCount=%d animIdle[0].boneCount=%d",
            model.boneCount, animIdleCount > 0 ? animIdle[0].boneCount : -1);
        WLog(_buf);
    }

    // If no animations loaded the skinning shader bone matrices stay uninitialised,
    // which collapses all vertices to origin. Fall back to the default raylib shader
    // so the model at least renders in its bind/T-pose.
    if (animIdleCount == 0) {
        WLog("LoadAssets: no anims, fallback shader");
        TraceLog(LOG_WARNING, "WEAPON: no animations found — falling back to default shader (bind pose)");
        for (int i = 0; i < model.materialCount; i++)
            model.materials[i].shader = {};
        UnloadShader(skinShader);
        skinShader = {};
        skinLoaded = false;
    } else {
        WLog("LoadAssets: UpdateModelAnimationBones prime");
        UpdateModelAnimationBones(model, animIdle[0], 0);
        WLog("LoadAssets: prime done");
        skinLoaded = true;
    }

    WLog("LoadAssets: done, modelLoaded=true");
    modelLoaded = true;
}

void Weapon::UnloadAssets() {
    if (skinLoaded)  UnloadShader(skinShader);
    if (modelLoaded) UnloadModel(model);
    if (animIdle)    UnloadModelAnimations(animIdle,   animIdleCount);
    if (animFire)    UnloadModelAnimations(animFire,   animFireCount);
    if (animReload)  UnloadModelAnimations(animReload, animReloadCount);
    if (animWalk)    UnloadModelAnimations(animWalk,   animWalkCount);
    if (akTexturesLoaded) for (Texture2D& t : akTextures) UnloadTexture(t);
    if (handModelLoaded)  UnloadModel(handModel);
}

void Weapon::StartDraw() {
    action    = WeaponAction::DRAWING;
    drawTimer = kDrawTime;
    frameIdle = frameFire = frameReload = frameWalk = 0;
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
    frameFire        = 0;
    muzzleFlashTimer = kMuzzleFlashTime;
    fireKick         = 1.f;           // decays in Update() — see DrawViewModel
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
    frameReload = 0;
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
    // Reload dip — a 0->1->0 hump timed to the reload itself (not a free
    // decay) while reloading, eases back to 0 the same way fireKick does
    // once the reload ends early (e.g. interrupted by a menu/cutscene).
    if (action == WeaponAction::RELOADING) {
        float t  = 1.f - Clamp(reloadTimer / reloadTime, 0.f, 1.f);
        reloadDip = sinf(t * PI);
    } else {
        reloadDip = Lerp(reloadDip, 0.f, dt * 10.f);
    }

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

    // GPU skinning pose update — same approach as enemy walk cycle in Game.cpp.
    // Never call UpdateModelAnimation (CPU path) on these ripped GLBs — it corrupts memory.
    //
    // The rig only has ONE embedded clip ("Scene"), and the separate *_Fire/
    // *_Reload/*_Walk GLBs all convert with 0 clips — there is no dedicated idle
    // clip. That single clip's own content IS a reload motion (mag drops out).
    // Free-running it on a 30fps tick regardless of state (the old behaviour)
    // made the weapon appear to spontaneously "reload" every ~4.3s (128 frames)
    // even while just standing still. Now it only advances during an actual
    // reload, driven directly by reload progress (not a free-running tick) so it
    // starts/ends exactly with the action; otherwise it holds the static rest
    // pose primed in LoadAssets.
    if (skinLoaded && animIdleCount > 0) {
        ModelAnimation* clip = &animIdle[0];
        int frame = 0;
        if (action == WeaponAction::RELOADING) {
            float t = 1.f - Clamp(reloadTimer / reloadTime, 0.f, 1.f);
            frame = (int)(t * (clip->frameCount - 1));
        }
        if (frame != frameIdle) {
            frameIdle = frame;
            UpdateModelAnimationBones(model, *clip, frame);
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Draw
// ─────────────────────────────────────────────────────────────────────────────

void Weapon::DrawViewModel(Vector3 camPos, float yaw, float pitch,
                           float adsAmount, float playerBob) {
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

    // Add sway (mouse lag). The camera itself already bobs (Player::camera.position
    // includes bobOffset), so playerBob here is a small EXTRA lag on top of that,
    // not the whole bob — keep both terms subtle. The real AK mesh is much more
    // detailed than the old procedural cubes, so the same world-space jitter reads
    // as far more noticeable "shake" on it; toned down from 0.003/0.4 accordingly.
    offset.x += right.x*swayX*0.0012f + up.x*swayY*0.0012f;
    offset.y += right.y*swayX*0.0012f + up.y*swayY*0.0012f + playerBob*0.15f;
    offset.z += right.z*swayX*0.0012f + up.z*swayY*0.0012f;

    // Draw enter animation: weapon slides up from below
    if (action == WeaponAction::DRAWING && drawTimer > 0.f) {
        float t = 1.f - drawTimer / kDrawTime;
        float drop = (1.f - t * t) * 0.25f;
        offset.x -= up.x * drop;
        offset.y -= up.y * drop;
        offset.z -= up.z * drop;
    }

    Vector3 pos = Vector3Add(camPos, offset);

    // Procedural fire kick + reload dip — move the WHOLE view-model (gun and
    // hands both draw from this same `pos`), since neither gun path has a
    // real fire/reload animation to lean on (see the field comments in
    // Weapon.h and Update()).
    pos = Vector3Add(pos, Vector3Scale(fwd, -fireKick * 0.045f));
    pos = Vector3Add(pos, Vector3Scale(up,   fireKick * 0.020f));
    pos = Vector3Add(pos, Vector3Scale(up,  -reloadDip * 0.100f));
    pos = Vector3Add(pos, Vector3Scale(fwd, -reloadDip * 0.030f));

    Vector3 muzzlePos = pos;  // overwritten below with a precise or approximate point

    if (modelLoaded) {
        // The real AK rig's idle pose is bulkier and slightly canted (authored
        // hold pose) compared to the procedural gun's tuned hip/ADS offsets
        // above, so it needs extra clearance at the hip: pushed further out,
        // lower, and more centred so it isn't cropped by the screen edges.
        // That clearance blends away toward ADS — aiming should pull the gun
        // in close and centred (toward the front sight / "по мушке"), not keep
        // shoving it further from camera.
        Vector3 hipExtra = { fwd.x*0.22f + up.x*(-0.10f) + right.x*(-0.06f),
                              fwd.y*0.22f + up.y*(-0.10f) + right.y*(-0.06f),
                              fwd.z*0.22f + up.z*(-0.10f) + right.z*(-0.06f) };
        Vector3 adsExtra = { fwd.x*0.08f + up.x*(-0.015f),
                              fwd.y*0.08f + up.y*(-0.015f),
                              fwd.z*0.08f + up.z*(-0.015f) };
        pos = Vector3Add(pos, Vector3Lerp(hipExtra, adsExtra, adsAmount));

        // raylib MatrixMultiply(A,B): A applied first, B applied second to vertex.
        // Desired order: axis-fix, then scale (mm→m), then rotate, then translate
        // to world pos. Drawn via DrawMesh() per mesh (not DrawModel/DrawModelEx)
        // so the junk meshes below can be filtered out.
        //
        // matFix: verified via a local-axis probe (temporary debug lines/spheres
        // along local X/Y/Z vs. camera fwd/right/up) that local Z = forward and
        // local Y = up already match the camera basis with no correction needed —
        // but the rig's single embedded animation clip holds the gun canted with
        // its barrel toward local +Y (near-vertical on screen) even at frame 0, so
        // this is the clip's authored hold pose, not a coordinate-system bug.
        // Rotating -90 deg about local X lays the barrel back down toward forward.
        //
        // View pitch is folded into that SAME local-X rotation (rather than a
        // separate matrix) since local X is untouched by the -90 deg fix and
        // still tracks the camera's right/left axis — so tilting further around
        // it makes the barrel look up/down together with the camera, the same
        // way the procedural gun's rlRotatef(-pitch, 1,0,0) already does.
        Matrix matFix = MatrixRotateX((-90.f - pitch) * DEG2RAD);
        Matrix matS = MatrixScale(modelScale, modelScale, modelScale);
        Matrix matR = MatrixRotateY(DEG2RAD * yaw);
        Matrix matT = MatrixTranslate(pos.x, pos.y, pos.z);
        model.transform = MatrixMultiply(MatrixMultiply(MatrixMultiply(matFix, matS), matR), matT);

        // Skip the two stray 36-vert gizmo/collision-proxy meshes and the two
        // corrupted arm/hand meshes (materials 1 and 2 — see LoadAssets comment).
        // DrawModel() has no per-mesh filter, so draw meshes directly.
        //
        // With depth test off (see Game::Draw), overlapping meshes only look
        // right if drawn back-to-front — sort each frame by each mesh's world
        // centroid distance from the camera (cheap: ~11 meshes, one bbox call
        // each) rather than depending on a fixed loop order.
        constexpr int kMinDrawVerts = 200;
        struct MeshOrder { int idx; float distSq; };
        std::array<MeshOrder, 16> order;
        int orderCount = 0;
        for (int mi = 0; mi < model.meshCount && orderCount < (int)order.size(); mi++) {
            if (model.meshes[mi].vertexCount < kMinDrawVerts) continue;
            int mat = model.meshMaterial[mi];
            if (mat == 1 || mat == 2) continue;  // broken arm/hand geometry
            BoundingBox mbb = GetMeshBoundingBox(model.meshes[mi]);
            Vector3 localCenter = { (mbb.min.x+mbb.max.x)*0.5f, (mbb.min.y+mbb.max.y)*0.5f, (mbb.min.z+mbb.max.z)*0.5f };
            Vector3 worldCenter = Vector3Transform(localCenter, model.transform);
            order[orderCount++] = { mi, Vector3DistanceSqr(worldCenter, camPos) };
        }
        std::sort(order.begin(), order.begin() + orderCount,
                  [](const MeshOrder& a, const MeshOrder& b) { return a.distSq > b.distSq; });
        for (int i = 0; i < orderCount; i++) {
            int mi = order[i].idx;
            DrawMesh(model.meshes[mi], model.materials[model.meshMaterial[mi]], model.transform);
        }

        // Muzzle tip, read from the actual mesh geometry instead of guessed: the
        // small mat=6 (AKS74U_4) sub-mesh — front sight / gas block area — has a
        // bounding box of roughly X[-1.3,1.3] Y[3.5,6.3] Z[31.6,40.2] in local
        // (pre-transform) units (see the per-mesh bbox dump used earlier to find
        // the broken arm meshes). Z=40.2 is its forward-most edge, i.e. closest
        // to the muzzle end of the barrel. Transformed through the SAME matrix
        // as the mesh itself, so it tracks pitch/sway/ADS/draw-in exactly.
        Vector3 localMuzzle = { 0.f, 4.9f, 40.2f };
        muzzlePos = Vector3Transform(localMuzzle, model.transform);
    } else {
        DrawProcedural(pos, yaw, pitch);
        // Procedural gun: front sight cube is at local (0, 0.026, 0.45) scaled by
        // 1.3 (see DrawProcedural), and its rotation matches fwd/right/up exactly
        // (same yaw+pitch composition), so no matrix needed — just project the
        // local offset onto the camera basis.
        muzzlePos = Vector3Add(pos, Vector3Add(Vector3Scale(fwd, 0.47f*1.3f), Vector3Scale(up, 0.026f*1.3f)));
    }

    // Drawn after the gun (real mesh or procedural) so — with depth test off
    // for the whole view-model pass, per Game::Draw — the hands render on
    // top, reading as wrapped around the grip/handguard rather than hidden
    // behind them.
    if (handModelLoaded) DrawRealHands(pos, yaw, pitch);
    else                 DrawProceduralHands(pos, yaw, pitch);

    DrawMuzzleFlash(muzzlePos, fwd, right, up);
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

// Procedural low-poly hands — same rlTranslatef/rlRotatef recipe as
// DrawProcedural above (see its header comment on why NOT rlMultMatrixf),
// so this works identically regardless of which gun is actually drawing:
// the real AK rig's own arm/hand meshes are excluded outright (corrupted
// source geometry — see LoadAssets' isBrokenArmMat comment), and the
// procedural gun never had hands either, so up to now the view-model was
// just a gun floating with no arms attached. Deliberately blocky (a
// handful of boxes per fist) — same stylisation level as the gun itself,
// not trying to match the real mesh's exact grip contour.
// Gun local space matches DrawProcedural: +Z barrel-forward, +Y up, +X right.
void Weapon::DrawProceduralHands(Vector3 pos, float yawDeg, float pitchDeg) const {
    rlPushMatrix();
    rlTranslatef(pos.x, pos.y, pos.z);
    rlRotatef(yawDeg,                  0.f, 1.f, 0.f);
    rlRotatef(-pitchDeg - recoilPitch, 1.f, 0.f, 0.f);

    Color glove     = { 64, 58, 46, 255 };
    Color gloveDark = { 44, 40, 32, 255 };

    // Firing hand — wraps the grip/trigger area (matches DrawProcedural's
    // pistol-grip cube at local {0,-0.07,-0.12}).
    Vector3 rHand = { 0.014f, -0.055f, -0.10f };
    DrawCube(rHand,                                            0.034f, 0.050f, 0.075f, glove);      // palm/knuckles
    DrawCube({ rHand.x, rHand.y + 0.030f, rHand.z - 0.010f },  0.030f, 0.018f, 0.050f, gloveDark);   // thumb ridge on top
    DrawCube({ rHand.x, rHand.y + 0.005f, rHand.z + 0.045f },  0.014f, 0.014f, 0.030f, glove);       // trigger finger, forward along the guard

    // Support hand — wraps the handguard/barrel (matches DrawProcedural's
    // barrel cube at local {0,0.008,0.36}).
    Vector3 lHand = { 0.f, -0.010f, 0.32f };
    DrawCube(lHand,                                    0.036f, 0.040f, 0.090f, glove);
    DrawCube({ lHand.x, lHand.y + 0.024f, lHand.z },   0.028f, 0.014f, 0.080f, gloveDark);           // fingers wrapped over the top

    rlPopMatrix();
}

// Real hand mesh (see Weapon.h's field comment) — rigid bind-pose draws, no
// skinning. Positions match DrawProceduralHands' rHand/lHand anchors (same
// grip/handguard cubes in DrawProcedural); orientation was found empirically
// against a cylinder/cube stand-in for the grip and handguard (tools/
// preview_grip.cpp, not part of the build) since the source asset's own
// bind pose lies flat with no inherent "gripping" orientation. The support
// hand is mirrored via a negative Y scale rather than loading a second copy
// — backface culling is already off for the whole view-model pass (see
// Game::Draw), so the flipped winding still renders correctly.
void Weapon::DrawRealHands(Vector3 pos, float yawDeg, float pitchDeg) const {
    rlPushMatrix();
    rlTranslatef(pos.x, pos.y, pos.z);
    rlRotatef(yawDeg,                  0.f, 1.f, 0.f);
    rlRotatef(-pitchDeg - recoilPitch, 1.f, 0.f, 0.f);

    // Brighter than a literal glove-tone match (was 74,66,52) — at that
    // level the hand's flat, unlit shading blended into the gun's own dark
    // silhouette (confirmed via live screenshot, 2026-09-09 session), read
    // as part of the gun rather than a hand wrapped around it.
    Color tint = { 118, 104, 82, 255 };
    constexpr float kHandScale = 0.09f;

    // Firing hand — wraps the pistol grip (DrawProcedural's grip cube at
    // local {0,-0.07,-0.12}).
    rlPushMatrix();
        rlTranslatef(0.014f, -0.055f, -0.10f);
        rlRotatef(90.f, 1.f, 0.f, 0.f);
        rlScalef(kHandScale, kHandScale, kHandScale);
        DrawModel(handModel, { 0.f, 0.f, 0.f }, 1.f, tint);
    rlPopMatrix();

    // Support hand — cups the handguard (DrawProcedural's barrel cube at
    // local {0,0.008,0.36}).
    rlPushMatrix();
        rlTranslatef(0.f, -0.010f, 0.32f);
        rlRotatef(90.f, 0.f, 1.f, 0.f);
        rlScalef(kHandScale, -kHandScale, kHandScale);
        DrawModel(handModel, { 0.f, 0.f, 0.f }, 1.f, tint);
    rlPopMatrix();

    rlPopMatrix();
}

// Procedural muzzle flash — no sprite asset available, so build one from a
// bright additive core plus a few spikes along +-right/+-up/forward. Additive
// blending (BLEND_ADDITIVE) makes overlapping bright shapes glow instead of
// just looking like flat opaque cones.
void Weapon::DrawMuzzleFlash(Vector3 muzzlePos, Vector3 fwd, Vector3 right, Vector3 up) const {
    if (muzzleFlashTimer <= 0.f) return;

    float t    = muzzleFlashTimer / kMuzzleFlashTime;  // 1 -> 0 over its short life
    float s    = 0.05f + 0.05f * t;                    // pop in, shrink out
    Color core = { 255, 250, 220, 255 };
    Color glow = { 255, 170, 60, 200 };

    BeginBlendMode(BLEND_ADDITIVE);
    DrawSphere(muzzlePos, s * 0.45f, core);

    Vector3 spikeDirs[5] = {
        right, Vector3Negate(right), up, Vector3Negate(up), fwd
    };
    for (int i = 0; i < 5; i++) {
        Vector3 tip = Vector3Add(muzzlePos, Vector3Scale(spikeDirs[i], s));
        DrawCylinderEx(muzzlePos, tip, s * 0.28f, 0.f, 6, glow);
    }
    EndBlendMode();
}
