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
      shouldQuit(false), titleAlpha(0.0f), bgLoaded(false),
      shaderLoaded(false), shaderTimeLoc(-1), shaderGrainLoc(-1),
      quitDialogVisible(false), dialogAlpha(0.0f), escSuppressed(false)
{
    if (FileExists("data/textures/menu_bg.png")) {
        bgTexture = LoadTexture("data/textures/menu_bg.png");
        bgLoaded  = IsTextureValid(bgTexture);
    }

    BuildButtons();

    float dw = 440.0f, dh = 230.0f;
    float dx = (w - dw) / 2.0f;
    float dy = (h - dh) / 2.0f;
    float bw = 140.0f, bh = 46.0f, gap = 28.0f;
    float bx = dx + (dw - bw * 2 - gap) / 2.0f;
    float by = dy + dh - bh - 34.0f;
    dlgYes = { { bx,            by, bw, bh }, false, 0.0f };
    dlgNo  = { { bx + bw + gap, by, bw, bh }, false, 0.0f };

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
    if (bgLoaded)     UnloadTexture(bgTexture);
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

    if (IsKeyPressed(KEY_ESCAPE)) {
        if (escSuppressed) {
            escSuppressed = false;
        } else {
            quitDialogVisible = !quitDialogVisible;
            if (!quitDialogVisible) dialogAlpha = 0.0f;
        }
    }

    if (quitDialogVisible) {
        dialogAlpha = Clamp(dialogAlpha + dt * 9.0f, 0.0f, 1.0f);
        Vector2 mouse = GetMousePosition();

        dlgYes.hovered    = CheckCollisionPointRec(mouse, dlgYes.bounds);
        dlgNo.hovered     = CheckCollisionPointRec(mouse, dlgNo.bounds);
        dlgYes.hoverAlpha = Lerp(dlgYes.hoverAlpha, dlgYes.hovered ? 1.0f : 0.0f, dt * 12.0f);
        dlgNo.hoverAlpha  = Lerp(dlgNo.hoverAlpha,  dlgNo.hovered  ? 1.0f : 0.0f, dt * 12.0f);

        if (dlgYes.hovered && IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
            shouldQuit = true;
            nextState  = GameState::QUIT;
            shouldTransition = true;
        }
        if (dlgNo.hovered && IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
            quitDialogVisible = false;
            dialogAlpha       = 0.0f;
        }
        return;
    }

    Vector2 mouse = GetMousePosition();

    for (auto& btn : buttons) {
        if (elapsed > btn.fadeDelay)
            btn.fadeAlpha = Clamp(btn.fadeAlpha + dt * 2.2f, 0.0f, 1.0f);

        btn.hovered    = CheckCollisionPointRec(mouse, btn.bounds);
        btn.hoverAlpha = Lerp(btn.hoverAlpha, btn.hovered ? 1.0f : 0.0f, dt * 12.0f);

        if (btn.hovered && IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
            if (btn.targetState == GameState::QUIT) {
                quitDialogVisible = true;
            } else {
                nextState        = btn.targetState;
                shouldTransition = true;
            }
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

    if (quitDialogVisible || dialogAlpha > 0.0f)
        DrawQuitDialog();

    EndDrawing();
}

void Menu::DrawScene() {
    DrawBackground();
    DrawTitle();
    DrawButtons();
    DrawVersionTag();
}

void Menu::DrawBackground() {
    if (bgLoaded) {
        // Scale image to fill screen while preserving aspect ratio (cover fit)
        float scaleX = (float)screenW / bgTexture.width;
        float scaleY = (float)screenH / bgTexture.height;
        float scale  = (scaleX > scaleY) ? scaleX : scaleY;

        float dw = bgTexture.width  * scale;
        float dh = bgTexture.height * scale;
        float ox = (screenW - dw) * 0.5f;
        float oy = (screenH - dh) * 0.5f;

        DrawTexturePro(bgTexture,
                       { 0, 0, (float)bgTexture.width, (float)bgTexture.height },
                       { ox, oy, dw, dh },
                       { 0, 0 }, 0.0f, WHITE);

        // Dark overlay so title/buttons remain readable
        DrawRectangle(0, 0, screenW, screenH, { 0, 0, 0, 150 });
    } else {
        DrawRectangleGradientV(0, 0, screenW, screenH, C_BG_TOP, C_BG_BOT);
    }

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

void Menu::DrawQuitDialog() {
    float a = dialogAlpha;

    // Dim overlay
    DrawRectangle(0, 0, screenW, screenH,
                  { 0, 0, 0, (unsigned char)(175 * a) });

    float dw = 440.0f, dh = 230.0f;
    float dx = (screenW - dw) / 2.0f;
    float dy = (screenH - dh) / 2.0f;

    // Box background
    DrawRectangleRec({ dx, dy, dw, dh },
                     { 10, 8, 6, (unsigned char)(248 * a) });

    // Top gold bar
    DrawRectangle((int)dx, (int)dy, (int)dw, 3,
                  WithAlpha(C_ACCENT, a));

    // Border
    DrawRectangleLinesEx({ dx, dy, dw, dh }, 1.0f,
                         WithAlpha(C_ACCENT, a * 0.55f));

    // Title
    const char* title = "QUIT GAME?";
    int tfs = 38;
    DrawText(title,
             (int)(dx + (dw - MeasureText(title, tfs)) / 2.0f),
             (int)(dy + 30),
             tfs, WithAlpha(C_TITLE, a));

    // Subtitle
    const char* sub = "Are you sure you want to quit?";
    int sfs = 16;
    DrawText(sub,
             (int)(dx + (dw - MeasureText(sub, sfs)) / 2.0f),
             (int)(dy + 30 + tfs + 14),
             sfs, WithAlpha(C_SUBTITLE, a));

    // Dialog buttons
    auto drawBtn = [&](const DialogButton& btn, const char* label) {
        if (btn.hoverAlpha > 0.01f)
            DrawRectangleRec(btn.bounds,
                             { C_ACCENT.r, C_ACCENT.g, C_ACCENT.b,
                               (unsigned char)(38 * btn.hoverAlpha * a) });

        DrawRectangleLinesEx(btn.bounds, 1.0f,
                             WithAlpha(C_ACCENT, a * (0.45f + 0.55f * btn.hoverAlpha)));

        int fs = 22;
        Color col = LerpColor(WithAlpha(C_BTN_NORM, a),
                              WithAlpha(C_BTN_HOV,  a), btn.hoverAlpha);
        DrawText(label,
                 (int)(btn.bounds.x + (btn.bounds.width  - MeasureText(label, fs)) / 2.0f),
                 (int)(btn.bounds.y + (btn.bounds.height - fs) / 2.0f),
                 fs, col);
    };

    drawBtn(dlgYes, "YES");
    drawBtn(dlgNo,  "NO");
}
