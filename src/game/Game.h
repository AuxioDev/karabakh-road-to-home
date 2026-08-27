#pragma once
#include "raylib.h"
#include "rlgl.h"
#include "core/GameConfig.h"
#include "game/Player.h"
#include "game/Level.h"
#include "game/Weapon.h"
#include "game/Enemy.h"
#include "game/Hud.h"
#include <vector>
#include <string>

class Game {
public:
    Game(int screenW, int screenH, GameConfig* cfg);
    ~Game();

    void Open();        // call each time the PLAYING state is entered
    void Update(float dt);
    void Draw();

    bool ShouldReturnToMenu() const { return returnToMenu; }
    void ResetReturn()              { returnToMenu = false; }

private:
    void HandleShooting();
    void UpdateEnemies(float dt);
    void OnTrigger(const std::string& id);
    void SpawnEnemies();
    void DrawPauseOverlay();
    void DrawDeathScreen();
    void GoToMenu();    // cleanly exit play state back to the main menu

    int         W, H;
    GameConfig* config;

    Font warFont;
    bool fontLoaded   = false;
    Font azFont;
    bool azFontLoaded = false;

    Player             player;
    Level              level;
    Weapon             weapon;
    std::vector<Enemy> enemies;
    Hud                hud;

    // Shared soldier model rendered for all enemies.
    // Replace Soldier.fbx with Soldier.glb (GLTF) for Raylib to load it.
    Model soldierModel;
    bool  soldierLoaded = false;

    // GPU-skinned walk animation for enemies (avoids the CPU-skinning memory
    // corruption seen with these ripped GLBs). One shared model → one shared
    // pose, advanced each frame so patrolling enemies visibly walk.
    Shader          soldierSkin      = {};
    bool            soldierSkinOk    = false;
    ModelAnimation* soldierAnims     = nullptr;
    int             soldierAnimCount = 0;
    int             soldierWalkClip  = -1;
    float           soldierAnimTimer = 0.f;
    int             soldierAnimFrame = 0;

    bool        returnToMenu = false;
    bool        paused       = false;
    bool        dead         = false;
    float       fadeAlpha    = 0.f;
    float       hitFlash     = 0.f;
    float       deadFade     = 0.f;
    std::string objective;
};
