#pragma once
#include "raylib.h"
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

    bool        returnToMenu = false;
    bool        paused       = false;
    bool        dead         = false;
    float       fadeAlpha    = 0.f;
    float       hitFlash     = 0.f;
    float       deadFade     = 0.f;
    std::string objective;
};
