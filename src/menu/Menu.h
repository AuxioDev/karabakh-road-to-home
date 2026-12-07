#pragma once

#include "raylib.h"
#include <string>
#include <vector>
#include "core/GameState.h"
#include "core/GameConfig.h"

struct MenuButton {
    std::string label;
    GameState   targetState;
    bool        isContinue;   // true = resume from checkpoint instead of a fresh Open()
    Rectangle   bounds;
    bool        hovered;
    float       hoverAlpha;   // 0..1, animated
    float       fadeAlpha;    // 0..1, staggered entrance
    float       fadeDelay;    // seconds before fade-in starts
};

class Menu {
public:
    Menu(int screenW, int screenH, GameConfig* cfg);
    ~Menu();

    void Update(float dt);
    void Draw();

    GameState GetNextState()     const { return nextState; }
    bool      ShouldTransition() const { return shouldTransition; }
    void      ResetTransition()        { shouldTransition = false; }
    bool      ShouldQuit()       const { return shouldQuit; }
    void      SuppressEscOnce()        { escSuppressed = true; }

    // true if the button that triggered the last PLAYING transition was
    // CONTINUE — main.cpp uses this to call Game::ContinueFromSave() instead
    // of Game::Open(). Only meaningful the frame ShouldTransition() reads true.
    bool      WantsContinue()    const { return wantsContinue; }

private:
    void BuildButtons();
    void DrawScene();
    void DrawBackground();
    void DrawTitle();
    void DrawButtons();
    void DrawVersionTag();
    void DrawQuitDialog();

    struct DialogButton {
        Rectangle bounds;
        bool      hovered;
        float     hoverAlpha;
    };

    GameConfig* config;

    int   screenW, screenH;
    float elapsed;

    std::vector<MenuButton> buttons;
    GameState nextState;
    bool      shouldTransition;
    bool      shouldQuit;
    bool      wantsContinue;
    bool      continueAvailable;   // cached SaveSystem::Exists() check, refreshed each Update()

    float titleAlpha;

    Font            warFont;
    bool            fontLoaded;

    Texture2D       bgTexture;
    bool            bgLoaded;

    RenderTexture2D renderTarget;
    Shader          postShader;
    int             shaderTimeLoc;
    int             shaderGrainLoc;
    bool            shaderLoaded;

    bool        quitDialogVisible;
    float       dialogAlpha;
    DialogButton dlgYes, dlgNo;
    bool        escSuppressed;
};
