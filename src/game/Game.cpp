#include "game/Game.h"
#include "raymath.h"
#include <cmath>

Game::Game(int screenW, int screenH, GameConfig* cfg)
    : W(screenW), H(screenH), config(cfg)
{
    if (FileExists("data/fonts/BebasNeue-Regular.ttf")) {
        warFont    = LoadFontEx("data/fonts/BebasNeue-Regular.ttf", 128, nullptr, 0);
        fontLoaded = IsFontValid(warFont);
        if (fontLoaded) SetTextureFilter(warFont.texture, TEXTURE_FILTER_BILINEAR);
    }
    level.LoadTestLevel();
}

Game::~Game() {
    if (fontLoaded) UnloadFont(warFont);
}

void Game::Open() {
    returnToMenu = false;
    paused       = false;
    fadeAlpha    = 0.f;
    hitFlash     = 0.f;
    objective    = "ELIMINATE ALL HOSTILES";

    player.Init(level.playerSpawn.position, level.playerSpawn.yawDeg);
    weapon.Init();
    SpawnEnemies();

    // Reset triggers so they fire again each playthrough
    level.LoadTestLevel();

    DisableCursor();
}

void Game::SpawnEnemies() {
    enemies.clear();
    for (const auto& sp : level.enemySpawns) {
        float yr   = DEG2RAD * sp.yawDeg;
        Vector3 wp2 = {
            sp.position.x + sinf(yr) * 8.f,
            sp.position.y,
            sp.position.z + cosf(yr) * 8.f
        };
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

void Game::Update(float dt) {
    fadeAlpha = Clamp(fadeAlpha + dt * 3.f, 0.f, 1.f);
    hitFlash  = fmaxf(0.f, hitFlash - dt * 3.5f);

    if (IsKeyPressed(config->keyPause)) {
        paused = !paused;
        if (paused) EnableCursor();
        else        DisableCursor();
    }

    if (paused) return;

    player.Update(dt, *config, level.Colliders());
    weapon.Update(dt);
    HandleShooting();
    UpdateEnemies(dt);
    level.CheckTriggers(player.camera.position,
                        [this](const std::string& id){ OnTrigger(id); });
}

void Game::Draw() {
    BeginDrawing();
    ClearBackground({ 44, 50, 60, 255 });   // overcast sky

    BeginMode3D(player.camera);
        level.Draw();
        for (const auto& e : enemies) e.Draw();
    EndMode3D();

    // HUD
    float reloadProg = weapon.IsReloading()
        ? 1.f - (weapon.reloadTimer / weapon.reloadTime) : 0.f;

    hud.Draw(W, H,
             player.hp, player.maxHp,
             weapon.ammo, weapon.ammoReserve,
             weapon.IsReloading(), reloadProg,
             objective, warFont, fontLoaded);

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

    EndDrawing();

    // Player died → return to menu
    if (!player.IsAlive()) {
        EnableCursor();
        returnToMenu = true;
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

    if (IsKeyPressed(KEY_M)) {
        EnableCursor();
        returnToMenu = true;
    }
}
