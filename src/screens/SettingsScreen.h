#pragma once
#include "raylib.h"
#include "core/GameConfig.h"
#include <vector>

enum class SettingsTab { CONTROLS, AUDIO, VIDEO };

class SettingsScreen {
public:
    SettingsScreen(int screenW, int screenH, GameConfig* cfg);
    ~SettingsScreen();

    void Update(float dt);
    void Draw();

    bool ShouldClose() const { return shouldClose; }
    void ResetClose()        { shouldClose = false; }
    void Open();

private:
    // ── widget types ─────────────────────────────────────────────────────────
    struct Slider {
        float*      value;
        float       minV, maxV;
        float       dispScale;   // multiply value by this for display
        const char* fmt;         // printf format applied to value*dispScale
        Rectangle   track;
        const char* label;
        bool        dragging   = false;
        float       hoverAlpha = 0.f;
    };

    struct Toggle {
        bool*       value;
        Rectangle   bounds;
        const char* label;
        float       hoverAlpha = 0.f;
        float       knobT      = 0.f;  // 0=OFF, 1=ON, animated
    };

    struct KeyRow {
        KeyboardKey* key;
        const char*  label;
        Rectangle    rowBounds;
        Rectangle    keyBox;
        float        hoverAlpha = 0.f;
    };

    struct TabBtn {
        Rectangle   bounds;
        const char* label;
        float       hoverAlpha = 0.f;
    };

    // ── build ────────────────────────────────────────────────────────────────
    void BuildLayout();
    void BuildControlsRows();
    void BuildAudioSliders();
    void BuildVideoSliders();

    // ── update ───────────────────────────────────────────────────────────────
    static void UpdateSlider(Slider& s, Vector2 mouse, float dt);
    void UpdateControlsTab(Vector2 mouse, float dt);
    void UpdateAudioTab(Vector2 mouse, float dt);
    void UpdateVideoTab(Vector2 mouse, float dt);

    // ── draw ─────────────────────────────────────────────────────────────────
    void DrawSlider(const Slider& s, float alpha) const;
    void DrawToggle(const Toggle& t, float alpha) const;
    void DrawKeyRow(const KeyRow& row, bool rebinding, bool blinkOn, float alpha) const;
    void DrawControlsTab(float fa);
    void DrawAudioTab(float fa) const;
    void DrawVideoTab(float fa) const;

    // ── state ────────────────────────────────────────────────────────────────
    Font        warFont;
    bool        fontLoaded = false;

    int         W, H;
    GameConfig* config;
    SettingsTab activeTab   = SettingsTab::CONTROLS;
    bool        shouldClose = false;
    float       elapsed     = 0.f;
    float       fadeAlpha   = 0.f;

    int   rebindIdx   = -1;
    float rebindBlink = 0.f;

    Rectangle panel     = {};
    float     contentY  = 0.f;

    Rectangle backBtn         = {};
    float     backHoverAlpha  = 0.f;

    std::vector<TabBtn> tabs;
    std::vector<KeyRow> keyRows;
    Slider              sensitivitySlider = {};
    Toggle              invertYToggle     = {};
    std::vector<Slider> audioSliders;
    std::vector<Slider> videoSliders;
};
