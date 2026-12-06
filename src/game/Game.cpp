#include "game/Game.h"
#include "core/DevArgs.h"
#include "game/Props.h"
#include "core/Audio.h"
#include "raymath.h"
#include <cmath>

static int* BuildAzCodepoints(int& count) {
    static int cps[512];
    count = 0;
    for (int i = 32; i < 127; i++) cps[count++] = i;
    // Full Azerbaijani Latin alphabet extras
    int az[] = {
        0x00C7, 0x00E7,  // Ç ç
        0x00D6, 0x00F6,  // Ö ö
        0x00DC, 0x00FC,  // Ü ü
        0x011E, 0x011F,  // Ğ ğ
        0x0130, 0x0131,  // İ ı
        0x015E, 0x015F,  // Ş ş
        0x018F, 0x0259,  // Ə ə
    };
    for (int c : az) cps[count++] = c;
    return cps;
}

// Mirrors DrawIndoorSet's local `at()` lambda so particle emitters can be
// seeded at the same scene-relative points (tea glass, pavement) without
// duplicating that lambda's scope.
static Vector3 SceneAt(Vector3 origin, float yawDeg, float fFwd, float fRight, float y) {
    float   yr    = yawDeg * DEG2RAD;
    Vector3 fwd   = { sinf(yr), 0.f, cosf(yr) };
    Vector3 right = { cosf(yr), 0.f, -sinf(yr) };
    Vector3 p     = origin;
    p = Vector3Add(p, Vector3Scale(fwd, fFwd));
    p = Vector3Add(p, Vector3Scale(right, fRight));
    p.y += y;
    return p;
}

Game::Game(int screenW, int screenH, GameConfig* cfg)
    : W(screenW), H(screenH), config(cfg)
{
    if (FileExists("data/fonts/BebasNeue-Regular.ttf")) {
        warFont    = LoadFontEx("data/fonts/BebasNeue-Regular.ttf", 128, nullptr, 0);
        fontLoaded = IsFontValid(warFont);
        if (fontLoaded) SetTextureFilter(warFont.texture, TEXTURE_FILTER_BILINEAR);
    }

    int cpCount = 0;
    int* cps = BuildAzCodepoints(cpCount);
    const char* sysFonts[] = {
        "C:/Windows/Fonts/arial.ttf",
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/calibri.ttf",
    };
    for (const char* path : sysFonts) {
        if (FileExists(path)) {
            azFont = LoadFontEx(path, 128, cps, cpCount);
            if (IsFontValid(azFont)) {
                azFontLoaded = true;
                SetTextureFilter(azFont.texture, TEXTURE_FILTER_BILINEAR);
                break;
            }
        }
    }

    if (FileExists("data/shaders/concussion.fs")) {
        concussionShader = LoadShader(nullptr, "data/shaders/concussion.fs");
        concussionShaderOk = IsShaderValid(concussionShader);
        if (concussionShaderOk) {
            concussionTimeLoc   = GetShaderLocation(concussionShader, "time");
            concussionIntensLoc = GetShaderLocation(concussionShader, "intensity");
        }
    }
    if (FileExists("data/shaders/dof.fs")) {
        dofShader   = LoadShader(nullptr, "data/shaders/dof.fs");
        dofShaderOk = IsShaderValid(dofShader);
        if (dofShaderOk) {
            dofResLoc    = GetShaderLocation(dofShader, "resolution");
            dofIntensLoc = GetShaderLocation(dofShader, "intensity");
        }
    }
    if (FileExists("data/shaders/postprocess.fs")) {
        gradeShader   = LoadShader(nullptr, "data/shaders/postprocess.fs");
        gradeShaderOk = IsShaderValid(gradeShader);
        if (gradeShaderOk) {
            gradeTimeLoc     = GetShaderLocation(gradeShader, "time");
            gradeGrainLoc    = GetShaderLocation(gradeShader, "grainIntensity");
            gradeTintLoc     = GetShaderLocation(gradeShader, "gradeTint");
            gradeContrastLoc = GetShaderLocation(gradeShader, "gradeContrast");
        }
    }

    cutsceneRT   = LoadRenderTexture(W, H);
    cutsceneRTOk = (cutsceneRT.id != 0);

    if (FileExists("data/models/Soldier.glb")) {
        soldierModel  = LoadModel("data/models/Soldier.glb");
        soldierLoaded = (soldierModel.meshCount > 0);
    }

    if (FileExists("data/models/M939Truck.glb")) {
        m939Truck      = LoadModel("data/models/M939Truck.glb");
        m939TruckLoaded = (m939Truck.meshCount > 0);
    }

    if (soldierLoaded) {
        // GPU skinning so enemies can walk without the CPU-skinning memory
        // corruption these ripped GLBs cause. Bind the skinning shader to every
        // material and force a default white texture (the GLB's textures are
        // missing); per-enemy tint is supplied via DrawModelEx.
        soldierSkin   = LoadShader("data/shaders/skinning.vs", "data/shaders/skinning.fs");
        soldierSkinOk = IsShaderValid(soldierSkin);
        if (soldierSkinOk) {
            soldierSkin.locs[SHADER_LOC_BONE_MATRICES] = GetShaderLocation(soldierSkin, "boneMatrices");
            for (int i = 0; i < soldierModel.materialCount; i++)
                soldierModel.materials[i].shader = soldierSkin;

            // Real diffuse textures, extracted from the Hell2025 source project this
            // rig was ripped from (res/textures/compressed/UniSexGuy*.dds, BC7 —
            // decoded to PNG offline with Pillow, same idea as the AK's texconv pass
            // in Weapon.cpp, just a different decoder since these use DX10 BC7 too).
            static const char* kSoldierTexPaths[5] = {
                "data/models/textures/Soldier_Body_ALB.png",
                "data/models/textures/Soldier_Head_ALB.png",
                "data/models/textures/Soldier_Jeans_ALB.png",
                "data/models/textures/Soldier_Eyes_ALB.png",
                "data/models/textures/Soldier_Lashes_ALB.png",
            };
            soldierTexturesLoaded = true;
            for (int i = 0; i < 5; i++) {
                if (!FileExists(kSoldierTexPaths[i])) { soldierTexturesLoaded = false; continue; }
                soldierTextures[i] = LoadTexture(kSoldierTexPaths[i]);
                if (!IsTextureValid(soldierTextures[i])) soldierTexturesLoaded = false;
            }
            if (!soldierTexturesLoaded)
                TraceLog(LOG_WARNING, "SOLDIER: textures missing/invalid, falling back to flat colors");

            // Runtime material index -> soldierTextures[] slot; -1 = flat-color
            // fallback. NOTE: these indices are the glTF file's own material
            // order (0 default/Glock, 1 DefaultMaterial, 2 Skin_Body, ... 12
            // Lower_Teeth — confirmed by parsing Soldier.glb's JSON chunk)
            // shifted by +1, because raylib's glTF loader prepends its own
            // synthetic default material at index 0 (confirmed empirically:
            // soldier_debug.txt dump showed materialCount=14 not 13, and the
            // Glock mesh — file material 0 — landing on runtime material 1).
            // Materials 1/2 are the bundled weapon submeshes (Glock body +
            // its internals/Knife/Shotgun sharing this rig's skeleton) —
            // Enemy::DrawWithModel skips those meshes outright, so their
            // mapping here is moot, but kept -1 for safety if that changes.
            static const int kMatToTexNum[14] = {
                -1,       // 0 raylib's own synthetic default (unused by any mesh)
                -1, -1,   // 1 default (Glock), 2 DefaultMaterial (other weapon parts)
                 0,       // 3 Skin_Body
                 1,       // 4 Skin_Head
                 4,       // 5 Eyelash
                -1,       // 6 Fingernail
                -1,       // 7 Toenail
                 3,       // 8 Eye
                 3,       // 9 Cornea (reuse eye texture)
                -1,       // 10 Tongue
                 2,       // 11 Biker_Jeans
                -1,       // 12 Upper_Teeth
                -1,       // 13 Lower_Teeth
            };
            static const Color kMatFallback[14] = {
                WHITE,                                           // 0 unused
                { 60, 62, 58, 255 }, { 60, 62, 58, 255 },        // weapon parts (filtered out anyway)
                WHITE, WHITE,                                    // body / head (textured)
                WHITE,                                           // eyelash (textured)
                { 200, 170, 140, 255 }, { 200, 170, 140, 255 },  // finger/toe nails
                WHITE, WHITE,                                    // eye / cornea (textured)
                { 170, 70, 70, 255 },                            // tongue
                WHITE,                                           // jeans (textured)
                { 235, 230, 210, 255 }, { 235, 230, 210, 255 },  // upper/lower teeth
            };
            for (int i = 0; i < soldierModel.materialCount && i < 14; i++) {
                int texNum = soldierTexturesLoaded ? kMatToTexNum[i] : -1;
                if (texNum >= 0) {
                    soldierModel.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture = soldierTextures[texNum];
                    soldierModel.materials[i].maps[MATERIAL_MAP_DIFFUSE].color   = WHITE;
                } else {
                    soldierModel.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture.id = rlGetTextureIdDefault();
                    soldierModel.materials[i].maps[MATERIAL_MAP_DIFFUSE].color     = kMatFallback[i];
                }
            }
        }

        // Soldier.glb's own embedded "Scene" clip is static — every bone
        // (root through fingertips) holds an identical transform on every
        // frame, so playing it just holds the T-pose/bind pose forever (this
        // is why enemies/cutscene actors never visibly animated). Real
        // per-frame motion instead comes from data/models/Soldier_Walk.glb:
        // Hell2025's res/animations/UnisexGuy_AKS74U_Walk.fbx (a genuine,
        // separately-authored walk cycle for this same rig) has its keyframes
        // intact but — being an animation-only export with no mesh — assimp's
        // glTF exporter never wrote a "skins" array for it, which raylib's
        // loader requires to resolve animation bones (LoadModelAnimations
        // silently returns 0 clips without one). Fixed by grafting that FBX's
        // aiAnimation onto Soldier.fbx's own mesh+skin before re-exporting
        // (see scratchpad fbxmerge.cpp — not part of the build, offline tool
        // only), which gives assimp a skinned mesh to hang the skin on.
        // Falls back to the (static) embedded clip if the file is missing.
        const char* animPath = FileExists("data/models/Soldier_Walk.glb")
                              ? "data/models/Soldier_Walk.glb"
                              : "data/models/Soldier.glb";
        soldierAnims = LoadModelAnimations(animPath, &soldierAnimCount);
        for (int i = 0; i < soldierAnimCount; i++) {
            if (IsModelAnimationValid(soldierModel, soldierAnims[i])) {
                soldierWalkClip = i;   // first valid clip = walk cycle
                break;
            }
        }
    }

    if (FileExists("data/models/downloaded/ClothedSoldier_JToastie.glb")) {
        civilianModel  = LoadModel("data/models/downloaded/ClothedSoldier_JToastie.glb");
        civilianLoaded = (civilianModel.meshCount > 0);
    }
    if (civilianLoaded) {
        // GPU-skinning this rig via its own animation clip (UpdateModelAnimation-
        // Bones + civilianAnims, as originally wired here) is broken — confirmed
        // by live in-game screenshot (2026-09-09 session) plus an isolated
        // offscreen render: every posed frame collapses arms/legs into a
        // mangled column with the head flipped underneath, not a standing
        // idle. Not this project's skinning shader (Soldier.glb GPU-skins and
        // walks fine through the identical shader) — something about this
        // asset's own joint/weight export. civilianAnims/civilianAnimCount
        // are deliberately never loaded now.
        //
        // Bind pose alone (shader unassigned) is fully and correctly
        // textured — balaclava, jacket, vest, pants, boots all read fine —
        // but is a static T-pose (arms straight out), which reads as
        // obviously broken on screen (confirmed live, 2026-09-09 follow-up).
        // Fix: hand-rolled forward kinematics for JUST the two arm chains —
        // a rigid rotation about each shoulder joint, carrying the whole
        // straight bind-pose arm down to the character's side (elbow/wrist/
        // fingers keep their bind-pose "dead straight" relative angles, so
        // this is one rotation per arm, not a full IK solve). Found
        // empirically (tools/preview_pose.cpp, not part of the build — see
        // plan doc 6.4c) since there was no working animation to start from.
        // Everything else (torso/legs/head) stays untouched at identity, so
        // there's no risk of the whole-body corruption the real clip caused.
        civilianSkin   = LoadShader("data/shaders/skinning.vs", "data/shaders/skinning.fs");
        civilianSkinOk = IsShaderValid(civilianSkin);
        if (civilianSkinOk) {
            civilianSkin.locs[SHADER_LOC_BONE_MATRICES] = GetShaderLocation(civilianSkin, "boneMatrices");
            for (int i = 0; i < civilianModel.materialCount; i++)
                civilianModel.materials[i].shader = civilianSkin;

            // Bone indices from a one-time dump of this exact GLB's skeleton
            // (mixamorig: naming) — won't survive re-exporting/replacing the
            // model. Right arm points -X and left arm +X in bind pose; both
            // rotate 90 deg about Z (about their own shoulder joint) to end
            // up pointing -Y (straight down).
            static const int kRightArmBones[] = { 7, 8, 9, 10, 25, 26, 27, 28, 29, 30, 31, 32 };
            static const int kLeftArmBones[]  = { 16, 17, 18, 22, 23, 33, 34, 35, 36, 37, 38, 39 };
            Vector3 rightPivot = civilianModel.bindPose[7].translation;
            Vector3 leftPivot  = civilianModel.bindPose[16].translation;
            Matrix rightM = MatrixMultiply(MatrixMultiply(
                MatrixTranslate(-rightPivot.x, -rightPivot.y, -rightPivot.z),
                MatrixRotateZ(DEG2RAD * 90.f)),
                MatrixTranslate(rightPivot.x, rightPivot.y, rightPivot.z));
            Matrix leftM = MatrixMultiply(MatrixMultiply(
                MatrixTranslate(-leftPivot.x, -leftPivot.y, -leftPivot.z),
                MatrixRotateZ(DEG2RAD * -90.f)),
                MatrixTranslate(leftPivot.x, leftPivot.y, leftPivot.z));

            for (int mi = 0; mi < civilianModel.meshCount; mi++) {
                Mesh& mesh = civilianModel.meshes[mi];
                if (!mesh.boneMatrices) continue;
                for (int b = 0; b < mesh.boneCount; b++) mesh.boneMatrices[b] = MatrixIdentity();
                for (int b : kRightArmBones) if (b < mesh.boneCount) mesh.boneMatrices[b] = rightM;
                for (int b : kLeftArmBones)  if (b < mesh.boneCount) mesh.boneMatrices[b] = leftM;
            }
        }
    }

    weapon.LoadAssets();
    level.LoadTestLevel();
}

Game::~Game() {
    if (fontLoaded)   UnloadFont(warFont);
    if (azFontLoaded) UnloadFont(azFont);
    if (soldierAnims)  UnloadModelAnimations(soldierAnims, soldierAnimCount);
    if (soldierSkinOk) UnloadShader(soldierSkin);
    if (soldierTexturesLoaded) for (Texture2D& t : soldierTextures) UnloadTexture(t);
    if (soldierLoaded)   UnloadModel(soldierModel);
    if (civilianAnims)   UnloadModelAnimations(civilianAnims, civilianAnimCount);
    if (civilianSkinOk)  UnloadShader(civilianSkin);
    if (civilianLoaded)  UnloadModel(civilianModel);
    if (m939TruckLoaded) UnloadModel(m939Truck);
    if (concussionShaderOk) UnloadShader(concussionShader);
    if (dofShaderOk)        UnloadShader(dofShader);
    if (gradeShaderOk)      UnloadShader(gradeShader);
    if (cutsceneRTOk)       UnloadRenderTexture(cutsceneRT);
    weapon.UnloadAssets();
}

namespace {
    const std::string kSavePath = "data/save.dat";
}

bool Game::HasSave()  { return SaveSystem::Exists(kSavePath); }
void Game::ClearSave() { SaveSystem::Delete(kSavePath); }

void Game::SaveCheckpoint() {
    // AWAIT_SIGNATURE/AWAIT_EPILOGUE are one-frame hand-offs to Story, DONE
    // is the epilogue's end, and KITCHEN is where a fresh game already
    // starts — none of these are useful (or, for the AWAIT_* pair, even
    // resumable — ContinueFromSave doesn't know how to re-enter Story)
    // resume points, so skip the write.
    if (narrativeStage == NarrativeStage::KITCHEN ||
        narrativeStage == NarrativeStage::AWAIT_SIGNATURE ||
        narrativeStage == NarrativeStage::AWAIT_EPILOGUE ||
        narrativeStage == NarrativeStage::DONE)
        return;

    SaveSystem::SaveData sd;
    sd.stage = (int)narrativeStage;
    SaveSystem::Save(kSavePath, sd);
}

void Game::ContinueFromSave() {
    SaveSystem::SaveData sd;
    if (!SaveSystem::Load(kSavePath, sd)) { Open(); return; }

    // Same reset block as Open(), minus the narrativeStage/cutscene lines
    // (chosen below by the loaded checkpoint instead of always KITCHEN).
    returnToMenu = false;
    paused       = false;
    dead         = false;
    fadeAlpha    = 0.f;
    hitFlash     = 0.f;
    deadFade     = 0.f;
    objective    = "ELIMINATE ALL HOSTILES";
    victory      = false;
    victoryTimer = -1.f;
    togrulCutsceneFired = false;
    needsStorySignature = false;
    needsStoryEpilogue  = false;

    level.LoadTestLevel();
    player.Init(level.playerSpawn.position, level.playerSpawn.yawDeg, level.Extent());
    weapon.Init();
    weapon.StartDraw();
    SpawnEnemies();

    Vector3 origin = level.playerSpawn.position;
    float   yaw    = level.playerSpawn.yawDeg;

    NarrativeStage stage = (NarrativeStage)sd.stage;
    switch (stage) {
        case NarrativeStage::LIVINGROOM:
            narrativeStage = stage;
            cutscene.Load("act2_livingroom", origin, yaw);
            cutscene.Start();
            break;
        case NarrativeStage::BOULEVARD:
            narrativeStage = stage;
            cutscene.Load("act2_boulevard", origin, yaw);
            cutscene.Start();
            break;
        case NarrativeStage::TRUCK:
            narrativeStage = stage;
            cutscene.Load("act3_truck", origin, yaw);
            cutscene.Start();
            break;
        case NarrativeStage::BATTLE:
            // Real gameplay, no cutscene to (re)start — Toğrul's scripted
            // death is allowed to fire again (togrulCutsceneFired reset
            // above), same as a fresh arrival at this stage.
            narrativeStage = stage;
            break;
        case NarrativeStage::HOSPITAL:
            narrativeStage = stage;
            cutscene.Load("act4_hospital", origin, yaw);
            cutscene.Start();
            break;
        case NarrativeStage::REUNION:
            narrativeStage = stage;
            cutscene.Load("act5_reunion", origin, yaw);
            cutscene.Start();
            break;
        default:
            // Corrupt/unexpected value on disk — behave like a fresh game
            // rather than getting stuck.
            narrativeStage = NarrativeStage::KITCHEN;
            cutscene.Load("act1_kitchen", origin, yaw);
            cutscene.Start();
            break;
    }

    CaptureCursor();
}

void Game::Open() {
    returnToMenu = false;
    paused       = false;
    dead         = false;
    fadeAlpha    = 0.f;
    hitFlash     = 0.f;
    deadFade     = 0.f;
    objective    = "ELIMINATE ALL HOSTILES";
    victory      = false;
    victoryTimer = -1.f;
    togrulCutsceneFired  = false;
    needsStorySignature  = false;
    needsStoryEpilogue   = false;

    // Rebuild terrain props, spawn points and triggers for a fresh playthrough.
    level.LoadTestLevel();

    player.Init(level.playerSpawn.position, level.playerSpawn.yawDeg, level.Extent());
    weapon.Init();
    weapon.StartDraw();
    SpawnEnemies();

    // Act I opens the narrative chain (see NarrativeStage / AdvanceNarrative):
    // Fərid's kitchen -> [Story: enlistment] -> living room -> boulevard ->
    // real gameplay unlocks. Anchored to the level's spawn point/yaw — it
    // doesn't matter narratively, but keeps every indoor scene's coordinates
    // predictable.
    narrativeStage = NarrativeStage::KITCHEN;
    cutscene.Load("act1_kitchen", level.playerSpawn.position, level.playerSpawn.yawDeg);
    cutscene.Start();

    CaptureCursor();
}

void Game::OpenBattle() {
    Open();
    cutscene.Skip();
    while (cutscene.IsActive()) cutscene.Update(0.1f);   // Skip() only starts the fade-out
    narrativeStage = NarrativeStage::BATTLE;

    const DevArgs::Args& dev = DevArgs::Get();
    if (dev.hasView) {
        player.Init({ dev.viewX, level.HeightAt(dev.viewX, dev.viewZ), dev.viewZ },
                    dev.viewYaw, level.Extent());
        player.pitch = dev.viewPitch;
    }
}

void Game::CaptureCursor() {
    if (!DevArgs::Get().Unattended()) DisableCursor();
}

void Game::ReleaseCursor() {
    // EnableCursor() also recentres the OS pointer, so skip it if it was never captured.
    if (!DevArgs::Get().Unattended()) EnableCursor();
}

void Game::AdvanceNarrative() {
    Vector3 origin = level.playerSpawn.position;
    float   yaw    = level.playerSpawn.yawDeg;

    switch (narrativeStage) {
        case NarrativeStage::KITCHEN:
            narrativeStage      = NarrativeStage::AWAIT_SIGNATURE;
            needsStorySignature = true;
            break;
        case NarrativeStage::LIVINGROOM:
            narrativeStage = NarrativeStage::BOULEVARD;
            cutscene.Load("act2_boulevard", origin, yaw);
            cutscene.Start();
            break;
        case NarrativeStage::BOULEVARD:
            narrativeStage = NarrativeStage::TRUCK;
            cutscene.Load("act3_truck", origin, yaw);
            cutscene.Start();
            break;
        case NarrativeStage::TRUCK:
            // Script: "ПЕРЕХОД В ГЕЙМПЛЕЙ" — hand control to the player.
            narrativeStage = NarrativeStage::BATTLE;
            break;
        case NarrativeStage::HOSPITAL:
            narrativeStage = NarrativeStage::REUNION;
            cutscene.Load("act5_reunion", origin, yaw);
            cutscene.Start();
            break;
        case NarrativeStage::REUNION:
            narrativeStage     = NarrativeStage::AWAIT_EPILOGUE;
            needsStoryEpilogue = true;
            break;
        default:
            break;   // BATTLE (Toğrul's death ends here too), AWAIT_*, DONE
    }

    SaveCheckpoint();
}

void Game::ContinueAfterSignature() {
    needsStorySignature = false;
    narrativeStage       = NarrativeStage::LIVINGROOM;
    cutscene.Load("act2_livingroom", level.playerSpawn.position, level.playerSpawn.yawDeg);
    cutscene.Start();
    CaptureCursor();   // back to cutscenes/gameplay — undoes Story's EnableCursor()
    SaveCheckpoint();
}

void Game::OpenOutroNarrative() {
    narrativeStage = NarrativeStage::HOSPITAL;
    cutscene.Load("act4_hospital", level.playerSpawn.position, level.playerSpawn.yawDeg);
    cutscene.Start();
    SaveCheckpoint();
}

void Game::SpawnEnemies() {
    enemies.clear();
    combatFx.Reset();
    for (const auto& sp : level.enemySpawns) {
        float yr   = DEG2RAD * sp.yawDeg;
        float wx   = sp.position.x + sinf(yr) * 8.f;
        float wz   = sp.position.z + cosf(yr) * 8.f;
        // Clamp patrol target inside the playfield, then plant it on the terrain.
        float lim  = level.Extent() - 2.f;
        wx = Clamp(wx, -lim, lim);
        wz = Clamp(wz, -lim, lim);
        Vector3 wp2 = { wx, level.HeightAt(wx, wz), wz };
        Enemy e;
        e.Init(sp.position, sp.yawDeg, { sp.position, wp2 });
        e.sightRange = sp.sightRange;
        enemies.push_back(e);
    }
}

void Game::OnTrigger(const std::string& id) {
    if (id == "zone_alpha")
        objective = "PUSH FORWARD";
}

void Game::HandleShooting(bool triggerHeld) {
    if ((IsKeyPressed(config->keyReload) || weapon.ammo == 0) && weapon.StartReload())
        Audio::PlaySfx("reload");

    bool pressed   = triggerHeld && !triggerWasHeld;
    triggerWasHeld = triggerHeld;
    if (pressed && weapon.ammo == 0 && !weapon.IsReloading()) Audio::PlaySfx("dry_fire");

    while (triggerHeld && weapon.TryFire()) {
        // The bullet goes where the gun points now; the kick moves the next one.
        float   spread = weapon.SpreadDeg(player.adsAmount, player.sprinting);
        Ray     ray    = { player.camera.position, Combat::SpreadDir(player.GetForward(), spread) };
        player.AddRecoil();

        Combat::BulletHit hit = Combat::FirePlayerBullet(ray, weapon.range, weapon.damage, level, enemies);
        Audio::PlaySfx("player_shot", 3);
        if (hit.hit) {
            combatFx.Impact(hit.point, hit.normal);
            Audio::PlaySfxAt("impact_dirt", 3, hit.point, 6.f);
        }
        if (hit.killed) Audio::PlaySfxAt("body_fall", 1, enemies[hit.enemy].position, 8.f);
    }
}

void Game::UpdateFootsteps() {
    Vector3 d = Vector3Subtract(player.foot, lastFoot);
    lastFoot  = player.foot;
    if (!player.grounded) return;
    float moved = sqrtf(d.x * d.x + d.z * d.z);
    if (moved > 1.f) return;   // respawn, not a step
    stepDistance += moved;
    float stride = player.sprinting ? 2.1f : (player.crouching ? 1.2f : 1.6f);
    if (stepDistance >= stride) {
        stepDistance = 0.f;
        Audio::PlaySfx("step_dirt", 4, player.crouching ? 0.5f : 1.f);
    }
}

void Game::UpdateSoundState() {
    if (narrativeStage == NarrativeStage::BATTLE) Audio::PlayAmbience("wind_loop");
    else                                          Audio::StopAmbience();

    // The reload itself freezes while paused or in a cutscene; death or a
    // restart (weapon.Init) drops it.
    if (!weapon.IsReloading() || dead) {
        if (Audio::PlayingVoices("reload") > 0 && (dead || weapon.action == WeaponAction::DRAWING))
            Audio::StopSfx("reload");
        reloadSoundPaused = false;
        return;
    }
    bool frozen = paused || debugMenuOpen || cutscene.IsActive();
    if (frozen != reloadSoundPaused) {
        Audio::PauseSfx("reload", frozen);
        reloadSoundPaused = frozen;
    }
}

void Game::UpdateEnemies(float dt) {
    EnemyTarget target;
    target.eye     = player.camera.position;
    target.chest   = { target.eye.x, target.eye.y - 0.4f, target.eye.z };
    target.evasive = player.crouching || player.sprinting;

    std::vector<Combat::EnemyShot> shots;
    float damage = Combat::UpdateEnemies(dt, target, level, enemies, shots);
    for (const auto& s : shots) {
        combatFx.EnemyShot(s.from, s.to);
        Audio::PlaySfxAt("enemy_shot", 3, s.from, 12.f, 0.6f);
        if (s.hitWorld) {
            combatFx.Impact(s.to, s.normal);
            Audio::PlaySfxAt("impact_dirt", 3, s.to, 6.f);
        }
        if (!s.hitPlayer) {
            // A near miss whizzes past on the side it passed.
            Vector3 d = Vector3Subtract(s.to, s.from);
            float   t = Vector3DotProduct(Vector3Subtract(target.eye, s.from), d)
                      / fmaxf(Vector3LengthSqr(d), 0.001f);
            Vector3 nearest = Vector3Add(s.from, Vector3Scale(d, t));
            if (t > 0.f && t < 1.f && Vector3Distance(nearest, target.eye) < 3.f)
                Audio::PlaySfxAt("bullet_whiz", 3, nearest, 3.f);
        }
    }
    if (damage > 0.f) {
        player.TakeDamage(damage);
        hitFlash = 0.3f;
        if (hurtSoundCooldown <= 0.f) {
            Audio::PlaySfx("player_hurt", 2);
            hurtSoundCooldown = 0.4f;
        }
    }

    bool anyAlive  = false;
    int  killCount = 0;
    for (const auto& e : enemies) {
        if (e.IsAlive()) anyAlive = true;
        else              killCount++;
    }
    if (!anyAlive && !enemies.empty()) {
        objective = "AREA CLEAR";
        if (victoryTimer < 0.f) victoryTimer = 3.f;   // grace period before cutting to Story
    }

    // Act III's scripted Toğrul death (see Cutscene.cpp's "togrul_death") —
    // fires once, after the first couple of kills, standing in for the
    // script's "grenade takes out the machine-gun nest" beat.
    if (!togrulCutsceneFired && killCount >= 2) {
        togrulCutsceneFired = true;
        Vector3 origin = { player.camera.position.x, player.camera.position.y, player.camera.position.z };
        origin.y = level.HeightAt(origin.x, origin.z);
        cutscene.Load("togrul_death", origin, player.yaw);
        cutscene.Start();
    }
}

void Game::GoToMenu() {
    // Single exit path: reset transient play state and hand control back to main().
    paused       = false;
    dead         = false;
    returnToMenu = true;
    Audio::StopSfx("reload");
    Audio::StopAmbience();
    ReleaseCursor();
}

void Game::Update(float dt) {
    UpdateSoundState();

    if (DevArgs::DebugTools() && IsKeyPressed(KEY_F1)) debugMenuOpen = !debugMenuOpen;
    if (debugMenuOpen) {
        static const char* kSceneIds[7] = {
            "act1_kitchen", "act2_livingroom", "act2_boulevard", "act3_truck",
            "togrul_death", "act4_hospital",   "act5_reunion",
        };
        for (int i = 0; i < 7; i++) {
            if (IsKeyPressed(KEY_ONE + i)) {
                Vector3 origin = player.camera.position;
                origin.y = level.HeightAt(origin.x, origin.z);
                cutscene.Load(kSceneIds[i], origin, player.yaw);
                cutscene.Start();
                debugCutsceneMode = true;
                debugMenuOpen     = false;
                break;
            }
        }
        if (IsKeyPressed(KEY_ESCAPE)) debugMenuOpen = false;
        return;
    }

    fadeAlpha = Clamp(fadeAlpha + dt * 3.f, 0.f, 1.f);

    // Advance the shared soldier pose (walk cycle) unconditionally — both
    // patrolling enemies and any cutscene actor below draw with this same
    // shared-bone Soldier.glb instance, so it must stay posed even while
    // gameplay itself is frozen for a cutscene.
    if (soldierSkinOk && soldierWalkClip >= 0) {
        soldierAnimTimer += dt;
        if (soldierAnimTimer >= 1.f / 30.f) {
            soldierAnimTimer -= 1.f / 30.f;
            ModelAnimation& a = soldierAnims[soldierWalkClip];
            soldierAnimFrame  = (soldierAnimFrame + 1) % a.frameCount;
            UpdateModelAnimationBones(soldierModel, a, soldierAnimFrame);
        }
    }

    // Same idea for the civilian rig's idle loop (Mother/Leyla) — shared
    // bone pose, so it must keep advancing even while a cutscene has
    // gameplay itself frozen.
    if (civilianSkinOk && civilianAnimCount > 0) {
        civilianAnimTimer += dt;
        if (civilianAnimTimer >= 1.f / 30.f) {
            civilianAnimTimer -= 1.f / 30.f;
            ModelAnimation& a = civilianAnims[0];
            civilianAnimFrame  = (civilianAnimFrame + 1) % a.frameCount;
            UpdateModelAnimationBones(civilianModel, a, civilianAnimFrame);
        }
    }

    if (cutscene.IsActive()) {
        cutscene.Update(dt);

        // (Re)seed the atmospheric particle emitters whenever the active
        // scene changes — steam over the tea glass in the kitchen, rain over
        // the boulevard. particleSceneId guards against reseeding every
        // frame while the same scene is still playing.
        const std::string& sceneNow = cutscene.SceneId();
        if (sceneNow != particleSceneId) {
            particleSceneId = sceneNow;
            if (sceneNow == "act1_kitchen") {
                Vector3 glass = SceneAt(cutscene.Origin(), cutscene.OriginYaw(), 1.0f, 0.f, 0.90f);
                kitchenSteam.Reset(ParticleKind::STEAM, glass, 24);
            } else if (sceneNow == "act2_boulevard") {
                Vector3 area = SceneAt(cutscene.Origin(), cutscene.OriginYaw(), 1.0f, 0.f, 0.f);
                boulevardRain.Reset(ParticleKind::RAIN, area, 220);
            }
        }
        if (sceneNow == "act1_kitchen")       kitchenSteam.Update(dt);
        else if (sceneNow == "act2_boulevard") boulevardRain.Update(dt);

        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_SPACE))
            cutscene.Skip();
        if (!cutscene.IsActive()) {
            // A debug-menu jump (F1) shouldn't feed into the real chain —
            // it can fire scenes wildly out of NarrativeStage order.
            if (debugCutsceneMode) debugCutsceneMode = false;
            else                   AdvanceNarrative();
        }
        return;
    }

    // Hand-off frame(s): the narrative chain just raised a needsStory* flag
    // and is waiting for main.cpp to switch to GameState::STORY — freeze
    // here so nothing (HUD, a glimpse of the level) flashes in between.
    if (narrativeStage == NarrativeStage::AWAIT_SIGNATURE ||
        narrativeStage == NarrativeStage::AWAIT_EPILOGUE)
        return;

    if (victoryTimer >= 0.f) {
        victoryTimer -= dt;
        if (victoryTimer <= 0.f) victory = true;
    }

    if (dead) {
        deadFade = Clamp(deadFade + dt * 1.2f, 0.f, 1.f);
        // Resume at the last checkpoint (see SaveCheckpoint/ContinueFromSave)
        // instead of always restarting the entire narrative chain from Act I
        // — dying during Act III's battle used to send the player all the
        // way back to the kitchen.
        if (IsKeyPressed(KEY_ENTER)) {
            if (DevArgs::Get().stage == "battle") OpenBattle();
            else                                  ContinueFromSave();
        }
        if (IsKeyPressed(KEY_M))     GoToMenu();
        return;
    }

    hitFlash = fmaxf(0.f, hitFlash - dt * 3.5f);

    if (IsKeyPressed(config->keyPause)) {
        paused = !paused;
        if (paused) ReleaseCursor();
        else        CaptureCursor();
    }

    if (paused) {
        // Pause-menu input lives here (not in Draw) so it is handled exactly once.
        if (IsKeyPressed(KEY_M)) GoToMenu();
        return;
    }

    // Unattended screenshot runs ignore whatever the mouse is doing.
    PlayerInput in;
    if (!DevArgs::Get().Unattended()) in = PlayerInput::Read(*config);

    player.Update(dt, *config, in, level.Colliders(),
                  [this](float x, float z) { return level.HeightAt(x, z); });

    bool triggerHeld = DevArgs::Get().Unattended() ? DevArgs::Get().autofire
                     : IsMouseButtonDown(MOUSE_LEFT_BUTTON) || DevArgs::Get().autofire;
    weapon.Update(dt, triggerHeld, in.Moving(), in.look);

    hurtSoundCooldown = fmaxf(0.f, hurtSoundCooldown - dt);
    Audio::SetListener(player.camera.position, player.GetRight());
    UpdateFootsteps();

    combatFx.Update(dt);
    HandleShooting(triggerHeld);
    UpdateEnemies(dt);

    level.CheckTriggers(player.camera.position,
                        [this](const std::string& id){ OnTrigger(id); });

    if (!player.IsAlive()) {
        dead = true;
        ReleaseCursor();
    }
}

void Game::Draw() {
    BeginDrawing();
    ClearBackground({ 44, 50, 60, 255 });
    // Cheap sky: a vertical gradient instead of one flat fill reads as an
    // overcast sky with real depth (darker zenith, hazy pale horizon) rather
    // than a solid-colour backdrop — costs one fullscreen quad.
    DrawRectangleGradientV(0, 0, W, H, { 40, 46, 58, 255 }, { 152, 150, 138, 255 });

    if (debugMenuOpen) {
        DrawDebugSceneMenu();
        DevArgs::EndFrame();
        return;
    }

    // Same hand-off guard as Update(): nothing meaningful to draw while
    // waiting one frame for main.cpp to switch to GameState::STORY.
    if (narrativeStage == NarrativeStage::AWAIT_SIGNATURE ||
        narrativeStage == NarrativeStage::AWAIT_EPILOGUE) {
        ClearBackground(BLACK);
        DevArgs::EndFrame();
        return;
    }

    if (cutscene.IsActive()) {
        DrawCutscene();
        DevArgs::EndFrame();
        return;
    }

    // ── World pass ───────────────────────────────────────────────────────────
    // ADS zooms the world FOV; viewmodel uses a fixed separate FOV below.
    Camera3D worldCam  = player.camera;
    worldCam.fovy      = Lerp(75.f, 55.f, player.adsAmount);

    BeginMode3D(worldCam);
        level.Draw();
        for (const auto& e : enemies) {
            if (soldierLoaded) e.DrawWithModel(soldierModel);
            else               e.Draw();
        }
        combatFx.Draw();
    EndMode3D();

    // ── Viewmodel pass (depth-test disabled so weapon is always on top) ──────
    // Self-occlusion between the weapon's own overlapping meshes (receiver/mag/
    // stock etc.) is handled by draw ORDER instead (Weapon::DrawViewModel sorts
    // its meshes back-to-front each frame) rather than the depth buffer — a
    // real depth-only clear isn't reachable from here without pulling in raw
    // GL headers, which clash with raylib.h's own symbol names (Rectangle,
    // CloseWindow, ShowCursor, ...) on Windows.
    rlDrawRenderBatchActive();   // flush world geometry before changing GL state

    Camera3D vmCam = player.camera;
    vmCam.fovy     = 70.f;      // fixed viewmodel FOV, independent of ADS zoom
    BeginMode3D(vmCam);
        // BeginMode3D re-enables depth testing internally, so disable it *here*
        // (after the Begin) to keep the weapon from being occluded by the world.
        rlDisableDepthTest();
        // The view-model orientation basis is left-handed (mirror), which would
        // otherwise cull every front face — disable backface culling for it.
        rlDisableBackfaceCulling();
        weapon.DrawViewModel(player.camera.position, player.ViewYaw(), player.ViewPitch(),
                             player.adsAmount, player.bobOffset);
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
    EndMode3D();
    // EndMode3D leaves depth testing disabled — exactly what the 2D HUD wants,
    // otherwise HUD pixels get depth-clipped against the world buffer.

    // HUD
    float reloadProg = weapon.IsReloading()
        ? 1.f - (weapon.reloadTimer / weapon.reloadTime) : 0.f;

    hud.Draw(W, H,
             player.hp, player.maxHp,
             weapon.ammo, weapon.ammoReserve,
             weapon.IsReloading(), reloadProg,
             objective, warFont, fontLoaded,
             player.adsAmount);

    // Hit vignette
    if (hitFlash > 0.01f) {
        unsigned char va = (unsigned char)(115 * hitFlash);
        DrawRectangle(0,    0,    W,  80, { 180, 10, 10, va });
        DrawRectangle(0,    H-80, W,  80, { 180, 10, 10, va });
        DrawRectangle(0,    0,    80, H,  { 180, 10, 10, va });
        DrawRectangle(W-80, 0,    80, H,  { 180, 10, 10, va });
    }

    // Fade in from black on level load
    if (fadeAlpha < 1.f)
        DrawRectangle(0, 0, W, H,
                      { 0, 0, 0, (unsigned char)(255 * (1.f - fadeAlpha)) });

    if (paused) DrawPauseOverlay();
    if (dead)   DrawDeathScreen();

    DevArgs::EndFrame();
}

void Game::DrawDeathScreen() {
    unsigned char bgA = (unsigned char)(210 * deadFade);
    DrawRectangle(0, 0, W, H, { 0, 0, 0, bgA });

    if (deadFade < 0.15f) return;   // let the fade start before text appears

    float textAlpha = Clamp((deadFade - 0.15f) / 0.85f, 0.f, 1.f);
    unsigned char ta = (unsigned char)(255 * textAlpha);

    Font& f = azFontLoaded ? azFont : GetFontDefault();

    // Main text — azFont used because Bebas Neue has no lowercase or Azerbaijani glyphs
    const char* main  = "Vətən sağ olsun!";
    float       mfs   = 88.f;
    Color       gold  = { 210, 185, 118, ta };
    {
        Vector2 sz = MeasureTextEx(f, main, mfs, 2);
        DrawTextEx(f, main,
                   { W * 0.5f - sz.x * 0.5f, H * 0.5f - sz.y * 0.5f - 40.f },
                   mfs, 2, gold);
    }

    // Subtitle
    const char* sub   = "SEN ŞƏHID OLDUN";
    float       sfs   = 22.f;
    Color       olive = { 130, 134, 112, (unsigned char)(180 * textAlpha) };
    {
        Vector2 sz = MeasureTextEx(f, sub, sfs, 1);
        DrawTextEx(f, sub,
                   { W * 0.5f - sz.x * 0.5f, H * 0.5f + 58.f },
                   sfs, 1, olive);
    }

    // Controls hint
    const char* hint = "ENTER  -  YENİDƏN        M  -  ƏSAS MENYU";
    float       hfs  = 15.f;
    Color       dim  = { 160, 160, 160, (unsigned char)(160 * textAlpha) };
    {
        Vector2 sz = MeasureTextEx(f, hint, hfs, 1);
        DrawTextEx(f, hint,
                   { W * 0.5f - sz.x * 0.5f, H * 0.75f },
                   hfs, 1, dim);
    }
}

void Game::DrawPauseOverlay() {
    DrawRectangle(0, 0, W, H, { 0, 0, 0, 145 });

    const char* title = "PAUSED";
    float       tfs   = 64.f;
    if (fontLoaded) {
        Vector2 sz = MeasureTextEx(warFont, title, tfs, 2);
        DrawTextEx(warFont, title,
                   { W * 0.5f - sz.x * 0.5f, H * 0.5f - sz.y * 0.5f - 24.f },
                   tfs, 2, { 210, 185, 118, 245 });
    } else {
        DrawText(title,
                 W/2 - MeasureText(title, (int)tfs)/2, H/2 - 46, (int)tfs,
                 { 210, 185, 118, 245 });
    }

    const char* sub = "ESC  -  RESUME        M  -  MAIN MENU";
    float       sfs = 17.f;
    if (fontLoaded) {
        Vector2 sz = MeasureTextEx(warFont, sub, sfs, 1);
        DrawTextEx(warFont, sub,
                   { W * 0.5f - sz.x * 0.5f, H * 0.5f + 26.f },
                   sfs, 1, { 130, 134, 112, 200 });
    } else {
        DrawText(sub,
                 W/2 - MeasureText(sub, (int)sfs)/2, H/2 + 26, (int)sfs,
                 { 130, 134, 112, 200 });
    }
}

// Low-poly primitive blockouts standing in for the interior/urban locations
// this project has no 3D models for (kitchen, living room, boulevard,
// hospital bunker, reunion courtyard) — in keeping with the level's own
// cover-box props (see Level::PlaceProps) rather than a different visual
// language. fFwd/fRight/y mirror the exact "at()" helper Cutscene::Load uses
// for that sceneId's camera/actor keys, so walls line up with where the
// actors and camera actually are.
void Game::DrawIndoorSet(const std::string& sceneId, Vector3 origin, float originYawDeg) const {
    float   yr    = originYawDeg * DEG2RAD;
    Vector3 fwd   = { sinf(yr), 0.f, cosf(yr) };
    Vector3 right = { cosf(yr), 0.f, -sinf(yr) };
    auto at = [&](float fFwd, float fRight, float y) -> Vector3 {
        Vector3 p = origin;
        p = Vector3Add(p, Vector3Scale(fwd, fFwd));
        p = Vector3Add(p, Vector3Scale(right, fRight));
        p.y += y;
        return p;
    };
    auto box = [&](float fFwd, float fRight, float y, float w, float h, float l, Color c) {
        DrawCube(at(fFwd, fRight, y), w, h, l, c);
    };

    if (sceneId == "act1_kitchen") {
        Color wall = { 58, 46, 36, 255 }, floor = { 40, 32, 26, 255 }, wood = { 70, 48, 30, 255 };
        box(1.2f, 0.f, -0.05f, 7.f, 0.1f, 6.f, floor);                       // floor
        box(3.6f, 0.f, 1.5f,   7.f, 3.f,  0.2f, wall);                       // back wall
        box(3.55f, 1.6f, 1.6f, 0.1f, 1.4f, 1.6f, { 210, 175, 120, 220 });    // window (warm dawn glow)
        Props::DrawTable(at(1.0f, 0.f, 0.f), 1.4f, 0.9f, 0.72f, 0.04f, wood);
        Props::DrawArmuduGlass(at(1.0f, 0.f, 0.76f), 1.6f);                 // the Act I DOF focus object
        Props::DrawChair(at(0.30f, 0.f, 0.f),  90.f, wood);
        Props::DrawChair(at(1.70f, 0.f, 0.f), -90.f, wood);
    } else if (sceneId == "act2_livingroom") {
        Color wall = { 44, 34, 26, 255 }, floor = { 30, 24, 20, 255 }, wood = { 66, 44, 28, 255 };
        box(1.5f, 0.f, -0.05f, 7.f, 0.1f, 6.f, floor);
        box(4.0f, 0.f, 1.5f,   7.f, 3.f,  0.2f, wall);
        box(1.8f, -0.8f, 0.38f, 1.6f, 0.76f, 1.0f, wood);                    // table
        DrawSphere(at(2.6f, -0.8f, 2.4f), 0.12f, { 230, 200, 140, 220 });    // dim lamp glow
    } else if (sceneId == "act2_boulevard") {
        Color pave = { 18, 20, 26, 255 }, sea = { 8, 12, 20, 255 }, rail = { 26, 28, 30, 255 };
        box(1.0f, 0.f, -0.05f, 8.f, 0.1f, 4.f, pave);                        // wet pavement
        box(4.0f, 0.f, -0.02f, 8.f, 0.06f, 10.f, sea);                       // dark sea beyond
        for (int i = -3; i <= 3; i++)
            box(2.9f, (float)i * 0.8f, 0.55f, 0.06f, 1.1f, 0.06f, rail);     // railing posts
        box(2.9f, 0.f, 1.05f, 0.06f, 0.06f, 5.2f, rail);                     // rail top
        Props::DrawStreetlamp(at(-0.5f, -3.2f, 0.f), 3.2f, { 30, 30, 32, 255 }, { 235, 220, 160, 230 });
        Props::DrawBench(at(1.0f, -2.8f, 0.f), 0.f, rail);
    } else if (sceneId == "act3_truck") {
        Color bed = { 26, 24, 22, 255 }, rail = { 20, 18, 16, 255 }, canvas = { 34, 30, 26, 255 };
        box(1.0f, 0.f, -0.05f, 3.2f, 0.1f, 5.5f, bed);                       // truck bed floor
        box(1.0f, -1.6f, 0.5f, 0.1f, 1.0f, 5.5f, rail);                      // left side rail
        box(1.0f,  1.6f, 0.5f, 0.1f, 1.0f, 5.5f, rail);                      // right side rail
        box(-1.7f, 0.f, 0.9f, 0.1f, 1.8f, 3.2f, rail);                       // cab back wall
        box(1.0f, 0.f, 1.7f, 3.2f, 0.06f, 5.5f, canvas);                     // canvas roof (brezent)
    } else if (sceneId == "act4_hospital") {
        Color wall = { 30, 12, 10, 255 }, floor = { 20, 9, 8, 255 }, table = { 60, 60, 62, 255 };
        box(1.4f, 0.f, -0.05f, 6.f, 0.1f, 5.f, floor);
        box(3.4f, 0.f, 1.4f,   6.f, 2.8f, 0.2f, wall);
        Props::DrawHospitalBed(at(1.6f, 0.f, 0.f), 0.f, table, { 200, 200, 195, 255 });
        Props::DrawIvStand(at(2.5f, 1.0f, 0.f), 1.5f);
        DrawSphere(at(1.6f, 0.f, 2.3f), 0.10f, { 235, 225, 200, 230 });      // bare bulb
    } else if (sceneId == "act5_reunion") {
        Color ground = { 60, 56, 40, 255 }, facade = { 78, 70, 56, 255 };
        box(2.0f, 0.f, -0.05f, 9.f, 0.1f, 8.f, ground);
        box(5.5f, 0.f, 3.f,    9.f, 6.f, 0.3f, facade);                      // building facade
        for (int row = 0; row < 3; row++)
            for (int col = -3; col <= 3; col++)
                box(5.4f, (float)col * 1.1f, 1.5f + row * 1.6f, 0.5f, 0.7f, 0.05f,
                    { 200, 190, 150, 200 });                                  // balcony windows
        static const Color flagColors[3] = { { 60,140,210,255 }, { 200,40,40,255 }, { 60,160,90,255 } };
        for (int i = 0; i < 3; i++)
            box(5.2f, -2.f + i * 2.f, 3.6f, 0.5f, 0.9f, 0.04f, flagColors[i]); // flags on balconies
    }
}

void Game::DrawDebugSceneMenu() {
    DrawRectangle(0, 0, W, H, { 0, 0, 0, 210 });

    const char* title = "DEBUG: JUMP TO CUTSCENE  (F1 / ESC to close)";
    Font&       tf     = fontLoaded ? warFont : GetFontDefault();
    float       tfs     = 22.f;
    Vector2     tsz     = MeasureTextEx(tf, title, tfs, 1);
    DrawTextEx(tf, title, { W * 0.5f - tsz.x * 0.5f, H * 0.28f }, tfs, 1, { 210, 185, 118, 255 });

    static const char* kLabels[7] = {
        "1 - act1_kitchen",  "2 - act2_livingroom", "3 - act2_boulevard", "4 - act3_truck",
        "5 - togrul_death",  "6 - act4_hospital",   "7 - act5_reunion",
    };
    float fs = 20.f, y = H * 0.28f + 50.f;
    for (const char* label : kLabels) {
        Vector2 sz = MeasureTextEx(tf, label, fs, 1);
        DrawTextEx(tf, label, { W * 0.5f - sz.x * 0.5f, y }, fs, 1, { 220, 210, 195, 230 });
        y += fs + 12.f;
    }
}

Game::SceneGrade Game::GetGradeForScene(const std::string& sceneId) {
    if (sceneId == "act1_kitchen")    return { { 1.06f, 1.00f, 0.90f }, 1.05f };   // warm dawn
    if (sceneId == "act2_livingroom") return { { 1.02f, 0.98f, 0.92f }, 1.03f };   // warm, dim indoor
    if (sceneId == "act2_boulevard")  return { { 0.90f, 0.97f, 1.08f }, 1.06f };   // cool sea night
    if (sceneId == "act3_truck")      return { { 0.97f, 0.95f, 0.92f }, 1.10f };   // dusty convoy dark
    if (sceneId == "togrul_death")    return { { 0.92f, 0.94f, 0.90f }, 1.15f };   // bleak, desaturated
    if (sceneId == "act4_hospital")   return { { 1.05f, 0.92f, 0.90f }, 1.08f };   // clinical red
    if (sceneId == "act5_reunion")    return { { 1.08f, 1.00f, 0.85f }, 1.04f };   // warm golden triumph
    return { { 1.f, 1.f, 1.f }, 1.f };
}

void Game::DrawCutscene() {
    Camera3D cam = cutscene.GetCamera();
    const std::string& scene = cutscene.SceneId();
    // act3_truck's first 3s are a real-model exterior establishing shot (see
    // Cutscene.cpp's truckWide/truckClose camKeys) before cutting to the
    // existing interior box-bed set for the ambush dialogue.
    bool truckEstablishing = (scene == "act3_truck" && cutscene.Time() < 3.0f);
    bool indoor = (scene != "togrul_death") && !truckEstablishing;   // battlefield scenes keep the terrain

    // Act IV's concussion effect (double vision/inversion — see data/shaders/
    // concussion.fs) needs the whole frame as a texture to distort, so only
    // this scene, only during its surgery-line window, detours through a
    // render texture; every other scene keeps drawing straight to the
    // backbuffer exactly as before.
    bool useConcussion = concussionShaderOk && cutsceneRTOk &&
                          scene == "act4_hospital" && cutscene.Time() < 9.6f;
    // Act I's fake DOF (see data/shaders/dof.fs) — the script's opening
    // "focus on the tea glass" beat, before the TV alarm really takes over.
    bool useDof = dofShaderOk && cutsceneRTOk &&
                  scene == "act1_kitchen" && cutscene.Time() < 3.0f;
    // Per-act colour grade (see GetGradeForScene) — fills in for every other
    // moment of every cutscene, so DOF/concussion (each already their own
    // deliberately more extreme look) take priority over it when active
    // rather than stacking two full-frame passes.
    bool useGrade  = gradeShaderOk && cutsceneRTOk && !useConcussion && !useDof;
    bool useEffect = useConcussion || useDof || useGrade;
    if (useEffect) {
        BeginTextureMode(cutsceneRT);
        // Render textures aren't auto-cleared between frames — without this
        // any part of the scene the camera doesn't cover (open space beyond
        // the geometry, very visible in the kitchen's wide establishing
        // shot) stays transparent from the *previous* frame's leftover
        // alpha, letting the real backbuffer clear color bleed through once
        // composited below instead of showing this scene's own backdrop.
        ClearBackground({ 44, 50, 60, 255 });
    }

    BeginMode3D(cam);
        if (truckEstablishing) {
            if (m939TruckLoaded) DrawModel(m939Truck, cutscene.Origin(), 1.f, WHITE);
        } else if (indoor) {
            DrawIndoorSet(scene, cutscene.Origin(), cutscene.OriginYaw());
        } else {
            level.Draw();
        }
        // Actors reuse Enemy::DrawWithModel purely for its posing/mesh-
        // filtering logic (skip the bundled weapon submeshes, apply the
        // shared skinned Soldier.glb) — this isn't a real Enemy, just a
        // convenient way to draw the same rig. dead actors (Toğrul's body)
        // reuse the DEAD pose fully settled (see Enemy::kDeathFallTime);
        // everyone else stands in a neutral (PATROL) pose, tinted per
        // character (see Cutscene.cpp) since there's only the one rig.
        // Skipped during the truck's exterior establishing shot — Toğrul/
        // Vasif haven't been cut to yet, and their positions are authored
        // relative to the interior box set, not this wide exterior framing.
        if (soldierLoaded && !truckEstablishing) {
            for (const auto& a : cutscene.Actors()) {
                // Civilian actors (Mother/Leyla) draw with their own rig and
                // its own per-part material colours — not Enemy::DrawWithModel,
                // which always forces a flat tint over every mesh (fine for
                // the textured military rig, but would wash this one's
                // jacket/vest/pants palette into a single flat colour).
                if (a.civilian && civilianLoaded) {
                    Matrix matRot    = MatrixRotate({ 0.f, 1.f, 0.f }, (a.yawDeg + 180.f) * DEG2RAD);
                    Matrix matTrans  = MatrixTranslate(a.position.x, a.position.y, a.position.z);
                    Matrix transform = MatrixMultiply(civilianModel.transform, MatrixMultiply(matRot, matTrans));
                    for (int i = 0; i < civilianModel.meshCount; i++) {
                        int mat = civilianModel.meshMaterial[i];
                        DrawMesh(civilianModel.meshes[i], civilianModel.materials[mat], transform);
                    }
                    continue;
                }
                Enemy actor;
                actor.position = a.position;
                actor.yaw      = a.yawDeg + 180.f;   // scene yaws were authored with the model reversed
                if (a.dead) {
                    actor.state      = EnemyState::DEAD;
                    actor.yaw        = 0.f;   // the body's framing was authored unrotated
                    actor.deathTimer = Enemy::kDeathFallTime;
                } else {
                    actor.state = EnemyState::PATROL;
                }
                bool hasTint = (a.tint.r != 255 || a.tint.g != 255 || a.tint.b != 255 || a.tint.a != 255);
                actor.DrawWithModel(soldierModel, hasTint ? &a.tint : nullptr);
            }
        }
        if (scene == "act1_kitchen")       kitchenSteam.Draw();
        else if (scene == "act2_boulevard") boulevardRain.Draw();
        else if (scene == "togrul_death" && cutscene.Time() >= 11.0f) {
            // Matches Cutscene.cpp's chevPos (bodyPos + {0,0.16,0}) exactly —
            // duplicated here rather than exposed through Cutscene, same
            // pattern as SceneAt's other callers (see this file's header
            // comment on SceneAt).
            Vector3 chevPos = SceneAt(cutscene.Origin(), cutscene.OriginYaw(), 2.5f, 0.6f, 0.16f);
            Props::DrawChevron(chevPos, cutscene.OriginYaw() + 40.f, 1.3f, { 90, 40, 35, 255 });
        } else if (scene == "act5_reunion" && cutscene.Time() >= 15.3f) {
            Vector3 handPos = SceneAt(cutscene.Origin(), cutscene.OriginYaw(), 1.8f, -0.9f, 1.05f);
            Props::DrawRing(Vector3Add(handPos, { 0.03f, 0.f, 0.f }), 1.6f);
            Props::DrawChevron(Vector3Add(handPos, { -0.05f, 0.05f, 0.f }), cutscene.OriginYaw(), 1.3f,
                                { 90, 40, 35, 255 });
        }
    EndMode3D();
    // BeginMode3D re-enables depth testing internally; disable it before the
    // 2D overlay below or the letterbox bars/subtitle get depth-clipped
    // against the 3D pass's depth buffer — the same contamination bug
    // documented for the HUD (see Game::Draw's viewmodel pass comment).
    rlDisableDepthTest();
    EndShaderMode();   // force back to raylib's default shader after the custom skinning shader

    // Effects apply to the 3D world only, never the subtitle/letterbox — the
    // player must always be able to read the line as written (see the
    // cursor/text-visibility fix elsewhere in this project's history). So the
    // RT capture ends here, right after the 3D pass, and gets composited to
    // the backbuffer immediately; everything below draws straight on top,
    // crisp and undistorted.
    if (useEffect) {
        EndTextureMode();
        Rectangle src = { 0, 0, (float)W, -(float)H };   // render textures store upside-down

        if (useConcussion) {
            // Eases in over the first 0.3s, holds, eases out over the last
            // 1.2s before the "48 hours later" cut — never a hard on/off snap.
            float t   = cutscene.Time();
            float in  = Clamp(t / 0.3f, 0.f, 1.f);
            float out = Clamp((9.4f - t) / 1.2f, 0.f, 1.f);
            float intensity = fminf(in, out);

            SetShaderValue(concussionShader, concussionTimeLoc, &t, SHADER_UNIFORM_FLOAT);
            SetShaderValue(concussionShader, concussionIntensLoc, &intensity, SHADER_UNIFORM_FLOAT);
            BeginShaderMode(concussionShader);
                DrawTextureRec(cutsceneRT.texture, src, { 0, 0 }, WHITE);
            EndShaderMode();
        } else if (useDof) {
            // eases in over 0.3s, holds, eases out over the last 0.8s before
            // the TV alarm/dialogue takes over the frame.
            float t   = cutscene.Time();
            float in  = Clamp(t / 0.3f, 0.f, 1.f);
            float out = Clamp((3.0f - t) / 0.8f, 0.f, 1.f);
            float intensity = fminf(in, out);
            Vector2 res = { (float)W, (float)H };

            SetShaderValue(dofShader, dofResLoc, &res, SHADER_UNIFORM_VEC2);
            SetShaderValue(dofShader, dofIntensLoc, &intensity, SHADER_UNIFORM_FLOAT);
            BeginShaderMode(dofShader);
                DrawTextureRec(cutsceneRT.texture, src, { 0, 0 }, WHITE);
            EndShaderMode();
        } else {
            // useGrade: no scripted effect active this frame — just the
            // scene's own grain/vignette/colour grade (see GetGradeForScene).
            float t = cutscene.Time();
            SceneGrade grade = GetGradeForScene(scene);
            float grain = 0.035f;

            SetShaderValue(gradeShader, gradeTimeLoc, &t, SHADER_UNIFORM_FLOAT);
            SetShaderValue(gradeShader, gradeGrainLoc, &grain, SHADER_UNIFORM_FLOAT);
            SetShaderValue(gradeShader, gradeTintLoc, &grade.tint, SHADER_UNIFORM_VEC3);
            SetShaderValue(gradeShader, gradeContrastLoc, &grade.contrast, SHADER_UNIFORM_FLOAT);
            BeginShaderMode(gradeShader);
                DrawTextureRec(cutsceneRT.texture, src, { 0, 0 }, WHITE);
            EndShaderMode();
        }
    }

    // Letterbox bars — the usual cinematic framing cue, also doubles as a
    // clear "you're not in control right now" signal.
    int barH = (int)(H * 0.10f);
    DrawRectangle(0, 0, W, barH, BLACK);
    DrawRectangle(0, H - barH, W, barH, BLACK);

    const CutsceneLine* line = cutscene.CurrentLine();
    if (line) {
        Font& f = azFontLoaded ? azFont : GetFontDefault();
        std::string full = line->speaker.empty()
                          ? line->text
                          : (line->speaker + ":  " + line->text);
        float fs = 24.f, maxW = W * 0.72f;

        // Word-wrap: the script's dialogue lines run to full paragraphs (far
        // longer than a typical one-line subtitle), which otherwise run off
        // both edges of the screen at this font size.
        std::vector<std::string> wrapped;
        {
            std::string word, current;
            for (size_t i = 0; i <= full.size(); i++) {
                if (i == full.size() || full[i] == ' ') {
                    if (!word.empty()) {
                        std::string trial = current.empty() ? word : current + " " + word;
                        if (MeasureTextEx(f, trial.c_str(), fs, 1).x > maxW && !current.empty()) {
                            wrapped.push_back(current);
                            current = word;
                        } else {
                            current = trial;
                        }
                        word.clear();
                    }
                } else {
                    word += full[i];
                }
            }
            if (!current.empty()) wrapped.push_back(current);
        }

        float lineH = fs + 6.f;
        float blockH = wrapped.size() * lineH;
        float y0 = H - barH - blockH - 22.f;
        float widest = 0.f;
        for (const auto& ln : wrapped)
            widest = fmaxf(widest, MeasureTextEx(f, ln.c_str(), fs, 1).x);
        DrawRectangle((int)(W * 0.5f - widest * 0.5f - 16), (int)(y0 - 8), (int)(widest + 32), (int)(blockH + 16), { 0, 0, 0, 150 });
        float ty = y0;
        for (const auto& ln : wrapped) {
            Vector2 sz = MeasureTextEx(f, ln.c_str(), fs, 1);
            DrawTextEx(f, ln.c_str(), { W * 0.5f - sz.x * 0.5f, ty }, fs, 1, { 230, 224, 200, 255 });
            ty += lineH;
        }
    }

    const char* hint = "ENTER / ESC  -  SKIP";
    float       hfs  = 14.f;
    Font&       hf   = fontLoaded ? warFont : GetFontDefault();
    Vector2     hsz  = MeasureTextEx(hf, hint, hfs, 1);
    DrawTextEx(hf, hint,
               { W - hsz.x - 24.f, H - barH * 0.5f - hsz.y * 0.5f },
               hfs, 1, { 200, 200, 200, 180 });

    // Scene-to-scene fade (see Cutscene::FadeAlpha) — drawn last, over
    // everything above, whichever path produced it.
    float fade = cutscene.FadeAlpha();
    if (fade > 0.001f)
        DrawRectangle(0, 0, W, H, { 0, 0, 0, (unsigned char)(255.f * fade) });
}
