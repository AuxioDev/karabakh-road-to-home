#include "game/Game.h"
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

    if (FileExists("data/models/Soldier.glb")) {
        soldierModel  = LoadModel("data/models/Soldier.glb");
        soldierLoaded = (soldierModel.meshCount > 0);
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
            for (int i = 0; i < soldierModel.materialCount; i++) {
                soldierModel.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture.id = rlGetTextureIdDefault();
                soldierModel.materials[i].maps[MATERIAL_MAP_DIFFUSE].color     = WHITE;
                soldierModel.materials[i].shader = soldierSkin;
            }
        }

        soldierAnims = LoadModelAnimations("data/models/Soldier.glb", &soldierAnimCount);
        for (int i = 0; i < soldierAnimCount; i++) {
            if (IsModelAnimationValid(soldierModel, soldierAnims[i])) {
                soldierWalkClip = i;   // first valid clip = walk cycle
                break;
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
    if (soldierLoaded) UnloadModel(soldierModel);
    weapon.UnloadAssets();
}

void Game::Open() {
    returnToMenu = false;
    paused       = false;
    dead         = false;
    fadeAlpha    = 0.f;
    hitFlash     = 0.f;
    deadFade     = 0.f;
    objective    = "ELIMINATE ALL HOSTILES";

    // Rebuild terrain props, spawn points and triggers for a fresh playthrough.
    level.LoadTestLevel();

    player.Init(level.playerSpawn.position, level.playerSpawn.yawDeg, level.Extent());
    weapon.Init();
    weapon.StartDraw();
    SpawnEnemies();

    DisableCursor();
}

void Game::SpawnEnemies() {
    enemies.clear();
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
        enemies.push_back(e);
    }
}

void Game::OnTrigger(const std::string& id) {
    if (id == "zone_alpha")
        objective = "PUSH FORWARD";
}

void Game::HandleShooting() {
    bool wantFire   = IsMouseButtonDown(MOUSE_LEFT_BUTTON);
    bool wantReload = IsKeyPressed(config->keyReload);

    if (wantReload) weapon.StartReload();
    if (weapon.ammo == 0 && !weapon.IsReloading()) weapon.StartReload();

    if (wantFire && weapon.TryFire()) {
        Ray ray = { player.camera.position, player.GetForward() };

        float closestDist = weapon.range;
        int   hitIdx      = -1;
        for (int i = 0; i < (int)enemies.size(); i++) {
            if (!enemies[i].IsAlive()) continue;
            auto hit = GetRayCollisionBox(ray, enemies[i].GetBounds());
            if (hit.hit && hit.distance < closestDist) {
                closestDist = hit.distance;
                hitIdx      = i;
            }
        }
        if (hitIdx >= 0)
            enemies[hitIdx].TakeDamage(weapon.damage);
    }
}

void Game::UpdateEnemies(float dt) {
    // Use approximate chest position so LOS to player feels fair
    Vector3 playerPos = {
        player.camera.position.x,
        player.camera.position.y - 0.4f,
        player.camera.position.z
    };

    for (auto& e : enemies) {
        e.Update(dt, playerPos, level.Colliders());
        // Keep the enemy planted on the terrain surface.
        e.position.y = level.HeightAt(e.position.x, e.position.z);

        if (e.IsAlive() && e.firedThisFrame) {
            e.firedThisFrame = false;
            player.TakeDamage(e.attackDamage);
            hitFlash = 0.3f;
        }
    }

    bool anyAlive = false;
    for (const auto& e : enemies)
        if (e.IsAlive()) { anyAlive = true; break; }
    if (!anyAlive && !enemies.empty())
        objective = "AREA CLEAR";
}

void Game::GoToMenu() {
    // Single exit path: reset transient play state and hand control back to main().
    paused       = false;
    dead         = false;
    returnToMenu = true;
    EnableCursor();
}

void Game::Update(float dt) {
    fadeAlpha = Clamp(fadeAlpha + dt * 3.f, 0.f, 1.f);

    if (dead) {
        deadFade = Clamp(deadFade + dt * 1.2f, 0.f, 1.f);
        if (IsKeyPressed(KEY_ENTER)) Open();
        if (IsKeyPressed(KEY_M))     GoToMenu();
        return;
    }

    hitFlash = fmaxf(0.f, hitFlash - dt * 3.5f);

    if (IsKeyPressed(config->keyPause)) {
        paused = !paused;
        if (paused) EnableCursor();
        else        DisableCursor();
    }

    if (paused) {
        // Pause-menu input lives here (not in Draw) so it is handled exactly once.
        if (IsKeyPressed(KEY_M)) GoToMenu();
        return;
    }

    player.Update(dt, *config, level.Colliders(),
                  [this](float x, float z) { return level.HeightAt(x, z); });

    // Determine whether player is moving (for weapon walk animation)
    bool playerMoving = IsKeyDown(config->keyForward) || IsKeyDown(config->keyBackward)
                     || IsKeyDown(config->keyLeft)    || IsKeyDown(config->keyRight);
    weapon.Update(dt, playerMoving, GetMouseDelta());

    // Apply weapon recoil kick to player pitch
    if (weapon.recoilPitch > 0.1f) {
        player.pitch += weapon.recoilPitch * dt * 60.f;
        player.pitch  = Clamp(player.pitch, -89.f, 89.f);
    }

    HandleShooting();
    UpdateEnemies(dt);

    // Advance the shared soldier walk cycle (GPU skinning) so enemies visibly
    // stride instead of sliding as statues. One shared pose for all enemies.
    if (soldierSkinOk && soldierWalkClip >= 0) {
        soldierAnimTimer += dt;
        if (soldierAnimTimer >= 1.f / 30.f) {
            soldierAnimTimer -= 1.f / 30.f;
            ModelAnimation& a = soldierAnims[soldierWalkClip];
            soldierAnimFrame  = (soldierAnimFrame + 1) % a.frameCount;
            UpdateModelAnimationBones(soldierModel, a, soldierAnimFrame);
        }
    }

    level.CheckTriggers(player.camera.position,
                        [this](const std::string& id){ OnTrigger(id); });

    if (!player.IsAlive()) {
        dead = true;
        EnableCursor();
    }
}

void Game::Draw() {
    BeginDrawing();
    ClearBackground({ 44, 50, 60, 255 });   // overcast sky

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
    EndMode3D();

    // ── Viewmodel pass (depth-test disabled so weapon is always on top) ──────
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
        weapon.DrawViewModel(player.camera.position, player.yaw, player.pitch,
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

    // TEMP screenshots: frame 5 (drawing in), 60 (idle), 120 (2s settled)
    static int _sf = 0;
    ++_sf;
    if (_sf ==   5) TakeScreenshot("weapon_f005.png");
    if (_sf ==  60) TakeScreenshot("weapon_f060.png");
    if (_sf == 120) TakeScreenshot("weapon_f120.png");

    EndDrawing();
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
