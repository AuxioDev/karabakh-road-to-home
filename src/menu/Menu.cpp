#include "menu/Menu.h"
#include "raymath.h"

static const Color C_BG_TOP   = {  5,  5,  9, 255 };
static const Color C_BG_BOT   = { 18, 12,  8, 255 };
static const Color C_TITLE    = { 228, 208, 162, 255 };
static const Color C_SUBTITLE = { 138, 118,  82, 255 };
static const Color C_BTN_NORM = { 152, 142, 122, 220 };
static const Color C_BTN_HOV  = { 235, 215, 165, 255 };
static const Color C_ACCENT   = { 188, 138,  50, 255 };

static Color WithAlpha(Color c, float a) {
    c.a = (unsigned char)(c.a * Clamp(a, 0.0f, 1.0f));
    return c;
}

static Color LerpColor(Color a, Color b, float t) {
    return {
        (unsigned char)Lerp((float)a.r, (float)b.r, t),
        (unsigned char)Lerp((float)a.g, (float)b.g, t),
        (unsigned char)Lerp((float)a.b, (float)b.b, t),
        (unsigned char)Lerp((float)a.a, (float)b.a, t),
    };
}

Menu::Menu(int w, int h)
    : screenW(w), screenH(h), elapsed(0.0f),
      nextState(GameState::MAIN_MENU), shouldTransition(false),
      titleAlpha(0.0f), shaderLoaded(false),
      shaderTimeLoc(-1), shaderGrainLoc(-1)
{
    BuildButtons();
    renderTarget = LoadRenderTexture(w, h);

    if (FileExists("data/shaders/postprocess.fs")) {
        postShader = LoadShader(nullptr, "data/shaders/postprocess.fs");
        if (IsShaderValid(postShader)) {
            shaderLoaded   = true;
            shaderTimeLoc  = GetShaderLocation(postShader, "time");
            shaderGrainLoc = GetShaderLocation(postShader, "grainIntensity");
        }
    }
}

Menu::~Menu() {
    if (shaderLoaded) UnloadShader(postShader);
    UnloadRenderTexture(renderTarget);
}

void Menu::BuildButtons() {
    struct Def { const char* label; GameState state; };
    const Def defs[] = {
        { "NEW GAME", GameState::PLAYING  },
        { "SETTINGS", GameState::SETTINGS },
        { "CREDITS",  GameState::CREDITS  },
        { "EXIT",     GameState::QUIT     },
    };

    float bx        = screenW * 0.12f;
    float by        = screenH * 0.52f;
    float bw        = screenW * 0.28f;
    float bh        = 48.0f;
    float gap       = 16.0f;
    float baseDelay = 1.5f;

    for (int i = 0; i < 4; i++) {
        MenuButton b;
        b.label       = defs[i].label;
        b.targetState = defs[i].state;
        b.bounds      = { bx, by + i * (bh + gap), bw, bh };
        b.hovered     = false;
        b.hoverAlpha  = 0.0f;
        b.fadeAlpha   = 0.0f;
        b.fadeDelay   = baseDelay + i * 0.18f;
        buttons.push_back(b);
    }
}

void Menu::Update(float dt) {
    elapsed    += dt;
    titleAlpha  = Clamp(titleAlpha + dt * 0.55f, 0.0f, 1.0f);

    Vector2 mouse = GetMousePosition();

    for (auto& btn : buttons) {
        if (elapsed > btn.fadeDelay)
            btn.fadeAlpha = Clamp(btn.fadeAlpha + dt * 2.2f, 0.0f, 1.0f);

        btn.hovered    = CheckCollisionPointRec(mouse, btn.bounds);
        btn.hoverAlpha = Lerp(btn.hoverAlpha, btn.hovered ? 1.0f : 0.0f, dt * 12.0f);

        if (btn.hovered && IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
            nextState        = btn.targetState;
            shouldTransition = true;
        }
    }
}

void Menu::Draw() {
    BeginTextureMode(renderTarget);
        ClearBackground(C_BG_TOP);
        DrawScene();
    EndTextureMode();

    BeginDrawing();

    // Flip render texture (Raylib stores it upside down)
    Rectangle src = { 0, 0, (float)screenW, -(float)screenH };

    if (shaderLoaded) {
        SetShaderValue(postShader, shaderTimeLoc,  &elapsed, SHADER_UNIFORM_FLOAT);
        float grain = 0.032f;
        SetShaderValue(postShader, shaderGrainLoc, &grain,   SHADER_UNIFORM_FLOAT);
        BeginShaderMode(postShader);
            DrawTextureRec(renderTarget.texture, src, { 0, 0 }, WHITE);
        EndShaderMode();
    } else {
        DrawTextureRec(renderTarget.texture, src, { 0, 0 }, WHITE);
    }

    EndDrawing();
}

void Menu::DrawScene() {
    DrawBackground();
    DrawTitle();
    DrawButtons();
    DrawVersionTag();
}

void Menu::DrawBackground() {
    DrawRectangleGradientV(0, 0, screenW, screenH, C_BG_TOP, C_BG_BOT);

    // Subtle warm horizon glow
    int hy = (int)(screenH * 0.60f);
    for (int i = 0; i < 4; i++) {
        Color lc = { C_ACCENT.r, C_ACCENT.g, C_ACCENT.b, (unsigned char)(10 - i * 2) };
        DrawLine(0, hy + i, screenW, hy + i, lc);
    }
}

void Menu::DrawTitle() {
    float a = titleAlpha;

    const char* line1 = "KARABAKH";
    const char* line2 = "The Road Home";
    const char* line3 = "2020  -  PATRIOTIC WAR";

    int fs1 = 80, fs2 = 38, fs3 = 15;
    int cx  = screenW / 2;
    int ty  = (int)(screenH * 0.13f);

    // Drop shadow
    DrawText(line1,
             cx - MeasureText(line1, fs1) / 2 + 2, ty + 3,
             fs1, WithAlpha({ 0, 0, 0, 255 }, a * 0.6f));

    // Main title
    DrawText(line1,
             cx - MeasureText(line1, fs1) / 2, ty,
             fs1, WithAlpha(C_TITLE, a));

    ty += fs1 + 6;
    DrawText(line2,
             cx - MeasureText(line2, fs2) / 2, ty,
             fs2, WithAlpha(C_SUBTITLE, a));

    ty += fs2 + 16;

    // Accent divider
    int lw = MeasureText(line3, fs3) + 80;
    DrawLine(cx - lw / 2, ty, cx + lw / 2, ty, WithAlpha(C_ACCENT, a * 0.5f));
    ty += 9;

    DrawText(line3,
             cx - MeasureText(line3, fs3) / 2, ty,
             fs3, WithAlpha(C_SUBTITLE, a * 0.7f));
}

void Menu::DrawButtons() {
    for (const auto& btn : buttons) {
        if (btn.fadeAlpha < 0.01f) continue;

        float fa = btn.fadeAlpha;
        float ha = btn.hoverAlpha;

        // Left accent bar on hover
        if (ha > 0.01f) {
            int bx = (int)(btn.bounds.x - 12);
            int by = (int)(btn.bounds.y + btn.bounds.height * 0.18f);
            int bh = (int)(btn.bounds.height * 0.64f);
            DrawRectangle(bx, by, 2, bh, WithAlpha(C_ACCENT, ha * fa));
        }

        Color col = LerpColor(WithAlpha(C_BTN_NORM, fa),
                              WithAlpha(C_BTN_HOV,  fa), ha);

        int fs = 26;
        int tx = (int)btn.bounds.x;
        int ty = (int)(btn.bounds.y + (btn.bounds.height - fs) * 0.5f);
        DrawText(btn.label.c_str(), tx, ty, fs, col);
    }
}

void Menu::DrawVersionTag() {
    const char* tag = "v0.1.0  alpha";
    int sz = 11;
    DrawText(tag,
             screenW - MeasureText(tag, sz) - 10,
             screenH - sz - 8,
             sz, { 60, 55, 45, 160 });
}
