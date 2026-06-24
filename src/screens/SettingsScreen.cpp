#include "screens/SettingsScreen.h"
#include "core/ConfigIO.h"
#include "raymath.h"
#include <cstdio>
#include <string>

// ── palette ──────────────────────────────────────────────────────────────────
static const Color P_PANEL  = {  10,  11,   9, 248 };
static const Color P_BORDER = {  50,  54,  42, 180 };
static const Color P_RED    = { 148,  14,  14, 255 };
static const Color P_TEXT   = { 132, 136, 116, 230 };
static const Color P_TEXT_H = { 205, 196, 178, 255 };
static const Color P_TRACK  = {  28,  30,  24, 220 };
static const Color P_BTN_BG = {  16,  18,  14, 215 };
static const Color P_HINT   = {  78,  82,  66, 190 };

static Color Wa(Color c, float a) {
    c.a = (unsigned char)(c.a * Clamp(a, 0.f, 1.f));
    return c;
}
static Color Lc(Color a, Color b, float t) {
    return {
        (unsigned char)Lerp((float)a.r, (float)b.r, t),
        (unsigned char)Lerp((float)a.g, (float)b.g, t),
        (unsigned char)Lerp((float)a.b, (float)b.b, t),
        (unsigned char)Lerp((float)a.a, (float)b.a, t),
    };
}

// ── ctor / open ──────────────────────────────────────────────────────────────

SettingsScreen::SettingsScreen(int screenW, int screenH, GameConfig* cfg)
    : W(screenW), H(screenH), config(cfg)
{
    BuildLayout();
}

void SettingsScreen::Open() {
    fadeAlpha         = 0.f;
    elapsed           = 0.f;
    rebindIdx         = -1;
    rebindBlink       = 0.f;
    backHoverAlpha    = 0.f;
    shouldClose       = false;
    sensitivitySlider.dragging = false;
    for (auto& s : audioSliders) s.dragging = false;
    for (auto& s : videoSliders) s.dragging = false;
    invertYToggle.knobT = config->invertY ? 1.f : 0.f;
}

// ── layout ───────────────────────────────────────────────────────────────────

void SettingsScreen::BuildLayout() {
    constexpr float kPW = 860.f, kPH = 560.f, kTabH = 44.f;
    panel    = { (W - kPW) * 0.5f, (H - kPH) * 0.44f, kPW, kPH };
    contentY = panel.y + kTabH;

    float tw = kPW / 3.f;
    const char* tabLabels[] = { "CONTROLS", "AUDIO", "VIDEO" };
    for (int i = 0; i < 3; i++)
        tabs.push_back({ { panel.x + i * tw, panel.y, tw, kTabH }, tabLabels[i] });

    backBtn = { panel.x + 22.f, panel.y + kPH - 48.f, 120.f, 36.f };

    BuildControlsRows();
    BuildAudioSliders();
    BuildVideoSliders();
}

void SettingsScreen::BuildControlsRows() {
    struct Def { const char* label; KeyboardKey* key; };
    const Def defs[12] = {
        { "FORWARD",   &config->keyForward   },
        { "BACKWARD",  &config->keyBackward  },
        { "LEFT",      &config->keyLeft      },
        { "RIGHT",     &config->keyRight     },
        { "SPRINT",    &config->keySprint    },
        { "CROUCH",    &config->keyCrouch    },
        { "JUMP",      &config->keyJump      },
        { "RELOAD",    &config->keyReload    },
        { "INTERACT",  &config->keyInteract  },
        { "INVENTORY", &config->keyInventory },
        { "MAP",       &config->keyMap       },
        { "PAUSE",     &config->keyPause     },
    };

    constexpr float kRowH = 34.f, kRowGap = 7.f, kKeyBoxW = 108.f, kKeyBoxH = 28.f;
    float halfW  = (panel.width - 40.f) * 0.5f;
    float col1X  = panel.x + 18.f;
    float col2X  = col1X + halfW + 4.f;
    float startY = contentY + 20.f;

    for (int i = 0; i < 12; i++) {
        float cx = (i < 6) ? col1X : col2X;
        float ry = startY + (i % 6) * (kRowH + kRowGap);

        KeyRow kr;
        kr.key       = defs[i].key;
        kr.label     = defs[i].label;
        kr.rowBounds = { cx, ry, halfW, kRowH };
        kr.keyBox    = { cx + halfW - kKeyBoxW, ry + (kRowH - kKeyBoxH) * 0.5f, kKeyBoxW, kKeyBoxH };
        keyRows.push_back(kr);
    }

    // mouse section sits below the two key columns
    float sepY   = startY + 6 * (kRowH + kRowGap) + 8.f;
    float trackX = panel.x + 340.f, trackW = 330.f;

    sensitivitySlider = {
        &config->mouseSensitivity, 0.01f, 1.0f, 1.f, "%.2f",
        { trackX, sepY + 28.f, trackW, 6.f },
        "MOUSE SENSITIVITY"
    };

    invertYToggle = {
        &config->invertY,
        { panel.x + 340.f, sepY + 72.f, 44.f, 24.f },
        "INVERT Y",
        0.f,
        config->invertY ? 1.f : 0.f
    };
}

void SettingsScreen::BuildAudioSliders() {
    struct Def { const char* label; float* val; };
    const Def defs[3] = {
        { "MASTER VOLUME", &config->masterVolume },
        { "MUSIC VOLUME",  &config->musicVolume  },
        { "SFX VOLUME",    &config->sfxVolume    },
    };
    float trackX = panel.x + 340.f, trackW = 330.f;
    float startY = contentY + 58.f;
    for (int i = 0; i < 3; i++)
        audioSliders.push_back({ defs[i].val, 0.f, 1.f, 100.f, "%.0f%%",
                                  { trackX, startY + i * 86.f, trackW, 6.f }, defs[i].label });
}

void SettingsScreen::BuildVideoSliders() {
    struct Def { const char* label; float* val; float mn, mx, ds; const char* fmt; };
    const Def defs[2] = {
        { "FILM GRAIN",  &config->grainIntensity, 0.f,  0.1f, 1000.f, "%.0f"   },
        { "BRIGHTNESS",  &config->brightness,     0.5f, 1.5f,  100.f, "%.0f%%" },
    };
    float trackX = panel.x + 340.f, trackW = 330.f;
    float startY = contentY + 70.f;
    for (int i = 0; i < 2; i++)
        videoSliders.push_back({ defs[i].val, defs[i].mn, defs[i].mx, defs[i].ds, defs[i].fmt,
                                  { trackX, startY + i * 100.f, trackW, 6.f }, defs[i].label });
}

// ── update ───────────────────────────────────────────────────────────────────

void SettingsScreen::UpdateSlider(Slider& s, Vector2 mouse, float dt) {
    Rectangle hit = { s.track.x - 4.f, s.track.y - 12.f,
                      s.track.width + 8.f, s.track.height + 24.f };
    bool hov = CheckCollisionPointRec(mouse, hit);
    s.hoverAlpha = Lerp(s.hoverAlpha, hov ? 1.f : 0.f, dt * 12.f);
    if (hov && IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) s.dragging = true;
    if (IsMouseButtonReleased(MOUSE_LEFT_BUTTON))        s.dragging = false;
    if (s.dragging) {
        float t  = (mouse.x - s.track.x) / s.track.width;
        *s.value = s.minV + Clamp(t, 0.f, 1.f) * (s.maxV - s.minV);
    }
}

void SettingsScreen::UpdateControlsTab(Vector2 mouse, float dt) {
    for (int i = 0; i < (int)keyRows.size(); i++) {
        auto& kr = keyRows[i];
        bool hov = CheckCollisionPointRec(mouse, kr.rowBounds);
        kr.hoverAlpha = Lerp(kr.hoverAlpha, hov ? 1.f : 0.f, dt * 12.f);
        if (CheckCollisionPointRec(mouse, kr.keyBox) && IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
            rebindIdx   = i;
            rebindBlink = 0.f;
        }
    }
    UpdateSlider(sensitivitySlider, mouse, dt);

    auto& tog = invertYToggle;
    bool hovTog = CheckCollisionPointRec(mouse, tog.bounds);
    tog.hoverAlpha = Lerp(tog.hoverAlpha, hovTog ? 1.f : 0.f, dt * 12.f);
    tog.knobT      = Lerp(tog.knobT, *tog.value ? 1.f : 0.f, dt * 10.f);
    if (hovTog && IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
        *tog.value = !*tog.value;
}

void SettingsScreen::UpdateAudioTab(Vector2 mouse, float dt) {
    for (auto& s : audioSliders) UpdateSlider(s, mouse, dt);
}

void SettingsScreen::UpdateVideoTab(Vector2 mouse, float dt) {
    for (auto& s : videoSliders) UpdateSlider(s, mouse, dt);
}

void SettingsScreen::Update(float dt) {
    elapsed   += dt;
    fadeAlpha  = Clamp(fadeAlpha + dt * 6.f, 0.f, 1.f);

    // While waiting for a rebind key — consume all input
    if (rebindIdx >= 0) {
        rebindBlink += dt * 4.f;
        int key = GetKeyPressed();
        if (key == KEY_ESCAPE) {
            rebindIdx = -1;
        } else if (key != 0) {
            *keyRows[rebindIdx].key = (KeyboardKey)key;
            rebindIdx = -1;
        }
        return;
    }

    Vector2 mouse = GetMousePosition();

    // Tab bar
    for (int i = 0; i < (int)tabs.size(); i++) {
        bool hov = CheckCollisionPointRec(mouse, tabs[i].bounds);
        tabs[i].hoverAlpha = Lerp(tabs[i].hoverAlpha, hov ? 1.f : 0.f, dt * 12.f);
        if (hov && IsMouseButtonPressed(MOUSE_LEFT_BUTTON))
            activeTab = (SettingsTab)i;
    }

    // Back button
    bool backHov  = CheckCollisionPointRec(mouse, backBtn);
    backHoverAlpha = Lerp(backHoverAlpha, backHov ? 1.f : 0.f, dt * 12.f);
    if ((backHov && IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) || IsKeyPressed(KEY_ESCAPE))
        shouldClose = true;

    switch (activeTab) {
        case SettingsTab::CONTROLS: UpdateControlsTab(mouse, dt); break;
        case SettingsTab::AUDIO:    UpdateAudioTab(mouse, dt);    break;
        case SettingsTab::VIDEO:    UpdateVideoTab(mouse, dt);    break;
    }
}

// ── draw helpers ─────────────────────────────────────────────────────────────

void SettingsScreen::DrawSlider(const Slider& s, float alpha) const {
    char buf[32];
    snprintf(buf, sizeof(buf), s.fmt, (*s.value) * s.dispScale);

    float t  = (*s.value - s.minV) / (s.maxV - s.minV);
    float hx = s.track.x + t * s.track.width;
    float hy = s.track.y + s.track.height * 0.5f;

    // label (left column)
    int lfs = 13;
    DrawText(s.label,
             (int)(panel.x + 30.f),
             (int)(hy - lfs * 0.5f),
             lfs, Wa(Lc(P_TEXT, P_TEXT_H, s.hoverAlpha), alpha));

    // track
    DrawRectangleRec(s.track, Wa(P_TRACK, alpha));
    DrawRectangle((int)s.track.x, (int)s.track.y,
                  (int)(t * s.track.width), (int)s.track.height,
                  { P_RED.r, P_RED.g, P_RED.b, (unsigned char)(200 * alpha) });
    DrawRectangleLinesEx(s.track, 1.f, Wa(P_BORDER, alpha * 0.5f));

    // handle knob
    float knobR = (s.hoverAlpha > 0.02f || s.dragging) ? 7.f : 5.5f;
    DrawCircle((int)hx, (int)hy, knobR, Wa(P_TEXT_H, alpha));
    DrawCircleLines((int)hx, (int)hy, knobR,
                    { P_RED.r, P_RED.g, P_RED.b, (unsigned char)(200 * alpha) });

    // value label (right of track)
    int vfs = 12;
    DrawText(buf,
             (int)(s.track.x + s.track.width + 14.f),
             (int)(hy - vfs * 0.5f),
             vfs, Wa(P_TEXT_H, alpha));
}

void SettingsScreen::DrawToggle(const Toggle& t, float alpha) const {
    // label
    int lfs = 13;
    DrawText(t.label,
             (int)(panel.x + 30.f),
             (int)(t.bounds.y + (t.bounds.height - lfs) * 0.5f),
             lfs, Wa(Lc(P_TEXT, P_TEXT_H, t.hoverAlpha), alpha));

    // pill background: dark when OFF, red-tinted when ON
    Color pillCol = Lc(Wa(P_TRACK, alpha),
                       { P_RED.r, P_RED.g, P_RED.b, (unsigned char)(220 * alpha) },
                       t.knobT);
    DrawRectangleRounded(t.bounds, 0.99f, 8, pillCol);
    DrawRectangleRoundedLines(t.bounds, 0.99f, 8, Wa(P_BORDER, alpha));

    // animated knob
    float margin = 3.f;
    float knobR  = t.bounds.height * 0.5f - margin;
    float minCX  = t.bounds.x + margin + knobR;
    float maxCX  = t.bounds.x + t.bounds.width - margin - knobR;
    float cx     = minCX + t.knobT * (maxCX - minCX);
    float cy     = t.bounds.y + t.bounds.height * 0.5f;
    DrawCircle((int)cx, (int)cy, knobR, Wa(P_TEXT_H, alpha));

    // ON / OFF text to the right
    const char* valStr = *t.value ? "ON" : "OFF";
    int vfs = 11;
    DrawText(valStr,
             (int)(t.bounds.x + t.bounds.width + 10.f),
             (int)(t.bounds.y + (t.bounds.height - vfs) * 0.5f),
             vfs, Wa(*t.value ? P_TEXT_H : P_TEXT, alpha * 0.8f));
}

void SettingsScreen::DrawKeyRow(const KeyRow& row, bool rebinding,
                                bool blinkOn, float alpha) const {
    float ha = row.hoverAlpha;

    // row hover tint
    if (ha > 0.01f)
        DrawRectangleRec(row.rowBounds,
                         { P_RED.r, P_RED.g, P_RED.b, (unsigned char)(10 * ha * alpha) });

    // action label
    int lfs = 13;
    DrawText(row.label,
             (int)(row.rowBounds.x + 8.f),
             (int)(row.rowBounds.y + (row.rowBounds.height - lfs) * 0.5f),
             lfs, Wa(Lc(P_TEXT, P_TEXT_H, ha), alpha));

    // dotted connector
    int dotL = (int)(row.rowBounds.x + 8 + MeasureText(row.label, lfs) + 6);
    int dotR = (int)(row.keyBox.x - 8);
    int dotY = (int)(row.rowBounds.y + row.rowBounds.height * 0.5f);
    for (int x = dotL; x < dotR; x += 5)
        DrawPixel(x, dotY, Wa(P_BORDER, alpha * 0.45f));

    // key box
    Color boxBorder = rebinding
        ? Wa(P_RED, blinkOn ? alpha : alpha * 0.25f)
        : Lc(Wa(P_BORDER, alpha), Wa(P_RED, alpha), ha * 0.5f);
    Color boxBg = rebinding
        ? Color{ P_RED.r, P_RED.g, P_RED.b, (unsigned char)(18 * alpha) }
        : Wa(P_BTN_BG, alpha);
    DrawRectangleRec(row.keyBox, boxBg);
    DrawRectangleLinesEx(row.keyBox, 1.f, boxBorder);

    // key name inside box
    int kfs = 12;
    std::string keyStr = rebinding ? "PRESS KEY" : ConfigIO::KeyName(*row.key);
    const char* keyLabel = keyStr.c_str();
    Color keyCol = rebinding
        ? Wa(blinkOn ? P_TEXT_H : P_TEXT, alpha)
        : Wa(Lc(P_TEXT, P_TEXT_H, ha), alpha);
    DrawText(keyLabel,
             (int)(row.keyBox.x + (row.keyBox.width - MeasureText(keyLabel, kfs)) * 0.5f),
             (int)(row.keyBox.y + (row.keyBox.height - kfs) * 0.5f),
             kfs, keyCol);
}

// ── draw ─────────────────────────────────────────────────────────────────────

void SettingsScreen::DrawControlsTab(float fa) {
    bool blink = ((int)rebindBlink % 2 == 0);

    // column headers
    float halfW = (panel.width - 40.f) * 0.5f;
    float col1X = panel.x + 18.f;
    float col2X = col1X + halfW + 4.f;
    int   hfs   = 11;
    Color hcol  = Wa(P_HINT, fa);

    DrawText("ACTION", (int)(col1X + 8), (int)(contentY + 7), hfs, hcol);
    DrawText("KEY",
             (int)(col1X + halfW - 108 + (108 - MeasureText("KEY", hfs)) * 0.5f),
             (int)(contentY + 7), hfs, hcol);
    DrawText("ACTION", (int)(col2X + 8), (int)(contentY + 7), hfs, hcol);
    DrawText("KEY",
             (int)(col2X + halfW - 108 + (108 - MeasureText("KEY", hfs)) * 0.5f),
             (int)(contentY + 7), hfs, hcol);

    // key rows
    for (int i = 0; i < (int)keyRows.size(); i++)
        DrawKeyRow(keyRows[i], rebindIdx == i, blink, fa);

    // separator above mouse section
    float sepY = keyRows[5].rowBounds.y + keyRows[5].rowBounds.height + 12.f;
    DrawLine((int)(panel.x + 18), (int)sepY,
             (int)(panel.x + panel.width - 18), (int)sepY,
             Wa(P_BORDER, fa * 0.35f));

    DrawSlider(sensitivitySlider, fa);
    DrawToggle(invertYToggle, fa);
}

void SettingsScreen::DrawAudioTab(float fa) const {
    DrawText("AUDIO LEVELS",
             (int)(panel.x + 30), (int)(contentY + 30), 11, Wa(P_HINT, fa));
    for (const auto& s : audioSliders) DrawSlider(s, fa);
}

void SettingsScreen::DrawVideoTab(float fa) const {
    DrawText("DISPLAY SETTINGS",
             (int)(panel.x + 30), (int)(contentY + 30), 11, Wa(P_HINT, fa));
    for (const auto& s : videoSliders) DrawSlider(s, fa);
}

void SettingsScreen::Draw() {
    float fa = fadeAlpha;

    BeginDrawing();
    ClearBackground({ 5, 5, 8, 255 });

    // dim overlay
    DrawRectangle(0, 0, W, H, { 0, 0, 0, (unsigned char)(195 * fa) });

    // panel
    DrawRectangleRec(panel, Wa(P_PANEL, fa));
    DrawRectangle((int)panel.x, (int)panel.y, (int)panel.width, 3, Wa(P_RED, fa));
    DrawRectangleLinesEx(panel, 1.f, Wa(P_BORDER, fa));

    // ── tab bar ──
    float tw = panel.width / 3.f;
    for (int i = 0; i < (int)tabs.size(); i++) {
        const auto& t  = tabs[i];
        bool        active = (activeTab == (SettingsTab)i);

        if (active) {
            DrawRectangleRec(t.bounds, Wa({ 22, 24, 19, 255 }, fa));
            DrawRectangle((int)t.bounds.x, (int)(t.bounds.y + t.bounds.height - 2),
                          (int)t.bounds.width, 2, Wa(P_RED, fa));
        } else if (t.hoverAlpha > 0.01f) {
            DrawRectangleRec(t.bounds,
                             { P_RED.r, P_RED.g, P_RED.b, (unsigned char)(12 * t.hoverAlpha * fa) });
        }

        if (i < 2)
            DrawLine((int)(t.bounds.x + tw), (int)t.bounds.y,
                     (int)(t.bounds.x + tw), (int)(t.bounds.y + t.bounds.height),
                     Wa(P_BORDER, fa * 0.5f));

        int tfs = 14;
        Color tc = active ? Wa(P_TEXT_H, fa)
                          : Lc(Wa(P_TEXT, fa * 0.65f), Wa(P_TEXT_H, fa), t.hoverAlpha);
        DrawText(t.label,
                 (int)(t.bounds.x + (tw - MeasureText(t.label, tfs)) * 0.5f),
                 (int)(t.bounds.y + (t.bounds.height - tfs) * 0.5f),
                 tfs, tc);
    }

    // tab / content separator
    DrawLine((int)panel.x, (int)contentY,
             (int)(panel.x + panel.width), (int)contentY,
             Wa(P_BORDER, fa));

    // ── content ──
    switch (activeTab) {
        case SettingsTab::CONTROLS: DrawControlsTab(fa); break;
        case SettingsTab::AUDIO:    DrawAudioTab(fa);    break;
        case SettingsTab::VIDEO:    DrawVideoTab(fa);    break;
    }

    // ── footer separator ──
    float footerY = panel.y + panel.height - 54.f;
    DrawLine((int)panel.x, (int)footerY,
             (int)(panel.x + panel.width), (int)footerY,
             Wa(P_BORDER, fa * 0.4f));

    // ── back button ──
    DrawRectangleRec(backBtn, Wa(P_BTN_BG, fa));
    if (backHoverAlpha > 0.01f)
        DrawRectangleRec(backBtn,
                         { P_RED.r, P_RED.g, P_RED.b, (unsigned char)(22 * backHoverAlpha * fa) });
    DrawRectangleLinesEx(backBtn, 1.f,
                         Lc(Wa(P_BORDER, fa), Wa(P_RED, fa), backHoverAlpha * 0.5f));

    const char* backLbl = "< BACK";
    int bfs = 14;
    DrawText(backLbl,
             (int)(backBtn.x + (backBtn.width - MeasureText(backLbl, bfs)) * 0.5f),
             (int)(backBtn.y + (backBtn.height - bfs) * 0.5f),
             bfs, Wa(Lc(P_TEXT, P_TEXT_H, backHoverAlpha), fa));

    // rebind hint (shown when rebind mode is active)
    if (rebindIdx >= 0) {
        const char* hint = "Press any key to bind  |  ESC to cancel";
        int hfs = 11;
        DrawText(hint,
                 (int)(panel.x + panel.width - MeasureText(hint, hfs) - 18),
                 (int)(backBtn.y + (backBtn.height - hfs) * 0.5f),
                 hfs, Wa(P_HINT, fa));
    }

    EndDrawing();
}
