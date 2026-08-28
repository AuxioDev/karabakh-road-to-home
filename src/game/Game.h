#pragma once
#include "raylib.h"
#include "rlgl.h"
#include "core/GameConfig.h"
#include "game/Player.h"
#include "game/Level.h"
#include "game/Weapon.h"
#include "game/Enemy.h"
#include "game/Hud.h"
#include "game/Cutscene.h"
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

    // Signals the Jebrail battle (Act III's MIT-POINT) is won — all spawned
    // enemies dead — so main.cpp can hand off to Story's Act IV/V beats.
    bool IsVictory()   const { return victory; }
    void ResetVictory()      { victory = false; }

private:
    void HandleShooting();
    void UpdateEnemies(float dt);
    void OnTrigger(const std::string& id);
    void SpawnEnemies();
    void DrawPauseOverlay();
    void DrawDeathScreen();
    void DrawCutscene();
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
    Cutscene           cutscene;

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

    // Real UniSexGuy diffuse textures (same offline BC7-DDS-to-PNG conversion
    // as the AK's — see Weapon.cpp — sourced from the Hell2025 rip this rig
    // came from). One texture per body-part material group; see LoadAssets-
    // style wiring in the constructor for the material-index -> slot mapping.
    Texture2D soldierTextures[5]      = {};
    bool      soldierTexturesLoaded   = false;

    bool        returnToMenu = false;
    bool        paused       = false;
    bool        dead         = false;
    float       fadeAlpha    = 0.f;
    float       hitFlash     = 0.f;
    float       deadFade     = 0.f;
    std::string objective;

    // Victory hand-off to Story (Act IV) — a short grace period after the
    // last enemy falls so "AREA CLEAR" is actually readable before the cut.
    bool  victory      = false;
    float victoryTimer = -1.f;   // -1 = not counting down

    // Toğrul's scripted death (Act III) fires once, partway through the
    // fight — see UpdateEnemies and Cutscene.cpp's "togrul_death" scene.
    bool togrulCutsceneFired = false;
};
