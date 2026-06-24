#pragma once

#include "raylib.h"
#include <string>
#include <vector>
#include "core/GameState.h"

struct MenuButton {
    std::string label;
    GameState   targetState;
    Rectangle   bounds;
    bool        hovered;
    float       hoverAlpha;   // 0..1, animated
    float       fadeAlpha;    // 0..1, staggered entrance
    float       fadeDelay;    // seconds before fade-in starts
};

class Menu {
public:
    Menu(int screenW, int screenH);
    ~Menu();

    void Update(float dt);
    void Draw();

    GameState GetNextState()     const { return nextState; }
    bool      ShouldTransition() const { return shouldTransition; }
    void      ResetTransition()        { shouldTransition = false; }

private:
    void BuildButtons();
    void DrawScene();
    void DrawBackground();
    void DrawTitle();
    void DrawButtons();
    void DrawVersionTag();

    int   screenW, screenH;
    float elapsed;

    std::vector<MenuButton> buttons;
    GameState nextState;
    bool      shouldTransition;

    float titleAlpha;

    RenderTexture2D renderTarget;
    Shader          postShader;
    int             shaderTimeLoc;
    int             shaderGrainLoc;
    bool            shaderLoaded;
};
