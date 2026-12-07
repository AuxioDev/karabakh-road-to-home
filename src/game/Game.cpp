#include "game/Game.h"
#include "core/DevArgs.h"
#include "game/CharacterModel.h"
#include "game/Props.h"
#include "game/WorldArt.h"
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
        0x2014,          // em dash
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

    WorldArt::Load();
    Characters::Load();
    viewModel.Load();
    level.LoadTestLevel();
}

Game::~Game() {
    if (fontLoaded)   UnloadFont(warFont);
    if (azFontLoaded) UnloadFont(azFont);
    if (concussionShaderOk) UnloadShader(concussionShader);
    if (dofShaderOk)        UnloadShader(dofShader);
    if (gradeShaderOk)      UnloadShader(gradeShader);
    if (cutsceneRTOk)       UnloadRenderTexture(cutsceneRT);
    viewModel.Unload();
    Characters::Unload();
    WorldArt::Unload();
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

void Game::OpenScene(const std::string& sceneId, float time) {
    Open();
    cutscene.Load(sceneId, level.playerSpawn.position, level.playerSpawn.yawDeg);
    cutscene.Start();
    if (!cutscene.IsActive()) TraceLog(LOG_WARNING, "DEV: unknown scene %s", sceneId.c_str());
    while (cutscene.IsActive() && cutscene.Time() < time) cutscene.Update(1.f / 60.f);
    debugCutsceneMode = true;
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
    for (auto& e : enemies) Characters::UpdateEnemy(e, dt);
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
    const DevArgs::Args& dev = DevArgs::Get();
    if (!dev.Unattended()) in = PlayerInput::Read(*config);
    in.ads = in.ads || dev.ads;

    auto due = [&](float at) { return at >= 0.f && devTime < at && devTime + dt >= at; };
    if (due(dev.reloadAt)) { weapon.ammo = fminf(weapon.ammo, 10); weapon.StartReload(); }
    if (due(dev.killAt)) {
        Enemy* nearest = nullptr;
        for (auto& e : enemies)
            if (e.IsAlive() && (!nearest || Vector3Distance(e.position, player.foot) < Vector3Distance(nearest->position, player.foot)))
                nearest = &e;
        if (nearest) nearest->TakeDamage(1000.f);
    }
    devTime += dt;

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
    // Behind a missing sky texture: a vertical gradient instead of one flat fill reads as an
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
        WorldArt::SetLight({ 1.f, 1.f, 1.f });
        WorldArt::DrawSky(worldCam);
        level.Draw();
        for (const auto& e : enemies) {
            float r = e.IsAlive() ? 0.55f : 0.9f;
            WorldArt::DrawShadow(e.position, r, r, [this](float x, float z) { return level.HeightAt(x, z); });
            Characters::DrawEnemy(e);
        }
        combatFx.Draw(worldCam);
    EndMode3D();

    // ── Viewmodel pass ───────────────────────────────────────────────────────
    rlDrawRenderBatchActive();   // flush world geometry before changing GL state

    Camera3D vmCam = player.camera;
    vmCam.fovy     = ViewModel::Fov(player.adsAmount);
    BeginMode3D(vmCam);
        rlDisableBackfaceCulling();
        viewModel.Draw(weapon, player.camera, player.adsAmount, player.bobOffset);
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
    using WorldArt::Prop;
    // Back wall at fBack, side walls at +-half.
    auto room = [&](float fBack, float half, float h, Color c, bool cracked) {
        auto wall = [&](float fFwd, float fRight, float y, float w, float ht, float l, Color col) {
            if (cracked) WorldArt::DrawBox(at(fFwd, fRight, y), { w, ht, l }, WorldArt::Tex::PLASTER, 2.4f, col);
            else         box(fFwd, fRight, y, w, ht, l, col);
        };
        wall(fBack, 0.f, h * 0.5f, half * 2.f, h, 0.2f, c);
        for (float side : { -half, half }) wall(fBack - 4.f, side, h * 0.5f, 0.2f, h, 8.f, c);
    };
    const float toCamera = originYawDeg + 180.f;

    if (sceneId == "act1_kitchen") {
        Color floor = { 96, 74, 56, 255 }, wood = { 112, 78, 50, 255 };
        box(1.2f, 0.f, -0.05f, 7.f, 0.1f, 6.f, floor);                       // floor
        room(3.6f, 3.5f, 3.f, { 196, 180, 148, 255 }, false);
        box(3.49f, 1.6f, 1.6f, 1.7f, 1.5f, 0.04f, { 92, 66, 44, 255 });      // window frame
        box(3.47f, 1.6f, 1.6f, 1.5f, 1.3f, 0.04f, { 255, 214, 150, 255 });   // dawn behind it
        box(3.1f, -0.6f, 0.35f, 1.0f, 0.7f, 0.6f, wood);                     // TV stand
        WorldArt::DrawProp(Prop::TV, at(3.1f, -0.6f, 0.7f), toCamera);
        Props::DrawTable(at(1.0f, 0.f, 0.f), 1.4f, 0.9f, 0.72f, 0.04f, wood);
        Props::DrawArmuduGlass(at(1.0f, 0.f, 0.76f), 1.6f);                 // the Act I DOF focus object
        Props::DrawChair(at(0.30f, 0.f, 0.f),  90.f, wood);
        Props::DrawChair(at(1.70f, 0.f, 0.f), -90.f, wood);
    } else if (sceneId == "act2_livingroom") {
        Color floor = { 84, 64, 50, 255 };
        box(1.5f, 0.f, -0.05f, 7.f, 0.1f, 6.f, floor);
        room(4.0f, 3.5f, 3.f, { 176, 152, 124, 255 }, false);
        WorldArt::DrawProp(Prop::SOFA,  at(3.3f, -0.6f, 0.f), toCamera);
        WorldArt::DrawProp(Prop::TABLE, at(1.9f, -1.0f, 0.f), toCamera);
        DrawSphere(at(2.6f, -0.8f, 2.4f), 0.12f, { 230, 200, 140, 220 });    // dim lamp glow
    } else if (sceneId == "act2_boulevard") {
        Color pave = { 74, 78, 88, 255 }, sea = { 34, 48, 70, 255 }, rail = { 84, 88, 92, 255 };
        box(-2.0f, 0.f, -0.05f, 30.f, 0.1f, 10.f, pave);                        // wet pavement
        box(63.f, 0.f, -0.6f, 300.f, 0.06f, 120.f, sea);                       // dark sea beyond
        for (int i = -12; i <= 12; i++)
            box(2.9f, (float)i * 0.8f, 0.55f, 0.06f, 1.1f, 0.06f, rail);     // railing posts
        box(2.9f, 0.f, 1.05f, 20.f, 0.06f, 0.06f, rail);                     // rail top
        Props::DrawStreetlamp(at(-0.5f, -3.2f, 0.f), 3.2f, { 30, 30, 32, 255 }, { 235, 220, 160, 230 });
        Props::DrawBench(at(1.0f, -2.8f, 0.f), 0.f, rail);
    } else if (sceneId == "act3_truck") {
        Color bed = { 88, 80, 66, 255 }, rail = { 78, 82, 58, 255 }, canvas = { 104, 100, 76, 255 };
        box(1.0f, 0.f, -0.05f, 3.2f, 0.1f, 5.5f, bed);                       // truck bed floor
        box(1.0f, -1.6f, 0.5f, 0.1f, 1.0f, 5.5f, rail);                      // left side rail
        box(1.0f,  1.6f, 0.5f, 0.1f, 1.0f, 5.5f, rail);                      // right side rail
        box(-1.7f, 0.f, 0.9f, 3.2f, 1.8f, 0.1f, rail);                       // cab back wall
        box(1.0f, 0.f, 2.1f, 3.2f, 0.06f, 5.5f, canvas);                     // canvas roof (brezent)
        for (float side : { -1.f, 1.f }) {
            box(1.0f, side * 1.575f, 1.75f, 0.05f, 0.7f, 5.5f, canvas);      // its sides, half rolled up
            for (float f : { -0.4f, 1.2f, 2.8f }) box(f, side * 1.6f, 1.5f, 0.06f, 1.2f, 0.06f, rail);
            box(1.0f, side * 1.05f, 0.40f, 0.45f, 0.06f, 5.4f, { 110, 86, 58, 255 });   // benches
        }
        WorldArt::DrawProp(Prop::CRATES, at(3.3f, 0.f, 0.f), toCamera, 0.6f);
    } else if (sceneId == "act4_hospital") {
        Color floor = { 78, 66, 60, 255 }, table = { 60, 60, 62, 255 };
        box(1.4f, 0.f, -0.05f, 6.f, 0.1f, 5.f, floor);
        room(3.4f, 3.f, 2.8f, { 168, 140, 126, 255 }, true);
        Props::DrawHospitalBed(at(1.6f, 0.f, 0.f), 0.f, table, { 200, 200, 195, 255 });
        Props::DrawIvStand(at(2.5f, 1.0f, 0.f), 1.5f);
        DrawSphere(at(1.6f, 0.f, 2.3f), 0.10f, { 235, 225, 200, 230 });      // bare bulb
    } else if (sceneId == "act5_reunion") {
        Color ground = { 138, 128, 106, 255 };
        box(2.0f, 0.f, -0.05f, 60.f, 0.1f, 60.f, ground);
        box(5.5f, 0.f, 3.5f, 26.f, 7.f, 0.3f, { 206, 190, 156, 255 });      // building facade
        for (int row = 0; row < 3; row++)
            for (int col = -5; col <= 5; col++)
                box(5.34f, (float)col * 1.9f, 1.5f + row * 1.9f, 0.8f, 1.1f, 0.05f,
                    { 78, 92, 104, 255 });                                  // balcony windows
        static const Color kFlag[3] = { { 0, 146, 188, 255 }, { 206, 24, 52, 255 }, { 63, 156, 53, 255 } };
        for (int f = -2; f <= 2; f++)                                        // flags on balconies
            for (int i = 0; i < 3; i++)
                box(5.30f, f * 1.9f + 0.95f, 3.05f - i * 0.22f, 1.0f, 0.22f, 0.04f, kFlag[i]);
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

// Brightness and colour of the light on the set.
static Vector3 SceneLight(const std::string& scene) {
    if (scene == "act1_kitchen")    return { 1.25f, 1.12f, 0.95f };
    if (scene == "act2_livingroom") return { 1.10f, 0.94f, 0.76f };
    if (scene == "act2_boulevard")  return { 0.72f, 0.80f, 1.00f };
    if (scene == "act3_truck")      return { 0.78f, 0.82f, 0.95f };
    if (scene == "act4_hospital")   return { 1.15f, 0.96f, 0.88f };
    if (scene == "act5_reunion")    return { 1.25f, 1.18f, 1.05f };
    return { 1.f, 1.f, 1.f };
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
    Vector3 light = SceneLight(scene);
    WorldArt::SetLight(light);
    ClearBackground({ (unsigned char)(140 * light.x), (unsigned char)(142 * light.y), (unsigned char)(144 * light.z), 255 });

    BeginMode3D(cam);
        if (truckEstablishing) {
            Vector3 o = cutscene.Origin();
            WorldArt::BeginProps();
            DrawCube({ o.x, o.y - 0.05f, o.z }, 400.f, 0.1f, 400.f, { 92, 84, 66, 255 });
            WorldArt::EndProps();
            WorldArt::DrawProp(WorldArt::Prop::TRUCK, o, 180.f);
        } else if (indoor) {
            if (scene == "act5_reunion") WorldArt::DrawSky(cam);
            WorldArt::BeginProps();
            DrawIndoorSet(scene, cutscene.Origin(), cutscene.OriginYaw());
            WorldArt::EndProps();
        } else {
            WorldArt::DrawSky(cam);
            level.Draw();
        }
        // Nobody is in the truck's exterior shot: their places belong to the interior set.
        if (!truckEstablishing)
            for (size_t i = 0; i < cutscene.Actors().size(); i++) {
                const CutsceneActor& a = cutscene.Actors()[i];
                if (!a.dead) WorldArt::DrawShadow(a.position, 0.5f, 0.5f);
                Characters::DrawActor(scene.c_str(), (int)i, a, cutscene.Time());
            }
        if (scene == "act1_kitchen")       kitchenSteam.Draw();
        else if (scene == "act2_boulevard") boulevardRain.Draw();
        else if (scene == "togrul_death" && cutscene.Time() >= 11.0f) {
            // Matches Cutscene.cpp's chevPos (bodyPos + {0,0.16,0}) exactly —
            // duplicated here rather than exposed through Cutscene, same
            // pattern as SceneAt's other callers (see this file's header
            // comment on SceneAt).
            Vector3 chevPos = SceneAt(cutscene.Origin(), cutscene.OriginYaw(), 2.5f, 0.6f, 0.40f);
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
