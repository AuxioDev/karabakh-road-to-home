#include "menu/Menu.h"
#include "core/DevArgs.h"
#include "core/SaveSystem.h"
#include "raymath.h"

static const std::string kSavePath = "data/save.dat";

static const Color C_BG_TOP    = {  5,  5,  9, 255 };
static const Color C_BG_BOT    = { 18, 12,  8, 255 };
static const Color C_TITLE     = { 228, 208, 162, 255 };
static const Color C_SUBTITLE  = { 138, 118,  82, 255 };
static const Color C_ACCENT    = { 188, 138,  50, 255 };

// Button palette — gritty military tactical
static const Color C_BTN_BG    = {  16,  18,  14, 215 };  // dark charcoal iron plate
static const Color C_BTN_BORD  = {  50,  54,  42, 190 };  // dim olive-drab edge
static const Color C_BTN_NORM  = { 132, 136, 116, 230 };  // faded military stencil
static const Color C_BTN_HOV   = { 205, 196, 178, 255 };  // worn dirty white
static const Color C_RED       = { 148,  14,  14, 255 };  // blood-red hover accent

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

Menu::Menu(int w, int h, GameConfig* cfg)
    : config(cfg), screenW(w), screenH(h), elapsed(0.0f),
      nextState(GameState::MAIN_MENU), shouldTransition(false),
      shouldQuit(false), titleAlpha(0.0f), fontLoaded(false), bgLoaded(false),
      shaderLoaded(false), shaderTimeLoc(-1), shaderGrainLoc(-1),
      wantsContinue(false), continueAvailable(false),
      quitDialogVisible(false), dialogAlpha(0.0f), escSuppressed(false)
{
    if (FileExists("data/fonts/BebasNeue-Regular.ttf")) {
        warFont    = LoadFontEx("data/fonts/BebasNeue-Regular.ttf", 128, nullptr, 0);
        fontLoaded = IsFontValid(warFont);
        if (fontLoaded) SetTextureFilter(warFont.texture, TEXTURE_FILTER_BILINEAR);
    }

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

            // postprocess.fs also carries Game.cpp's per-act grade uniforms
            // (gradeTint/gradeContrast) now — this menu never sets them, so
            // pin them to neutral once here (an unset sampler2D/float
            // uniform isn't guaranteed to read as 0 by every driver, and a
            // stray 0 tint would multiply the whole menu to black).
            Vector3 neutralTint     = { 1.f, 1.f, 1.f };
            float   neutralContrast = 1.f;
            SetShaderValue(postShader, GetShaderLocation(postShader, "gradeTint"),
                            &neutralTint, SHADER_UNIFORM_VEC3);
            SetShaderValue(postShader, GetShaderLocation(postShader, "gradeContrast"),
                            &neutralContrast, SHADER_UNIFORM_FLOAT);
        }
    }
}

Menu::~Menu() {
    if (fontLoaded)   UnloadFont(warFont);
    if (bgLoaded)     UnloadTexture(bgTexture);
    if (shaderLoaded) UnloadShader(postShader);
    UnloadRenderTexture(renderTarget);
}

void Menu::BuildButtons() {
    continueAvailable = SaveSystem::Exists(kSavePath);

    struct Def { const char* label; GameState state; bool isContinue; };
    std::vector<Def> defs = {
        { "NEW GAME", GameState::PLAYING, false },
    };
    if (continueAvailable)
        defs.push_back({ "CONTINUE", GameState::PLAYING, true });
    defs.push_back({ "SETTINGS", GameState::SETTINGS, false });
    defs.push_back({ "CREDITS",  GameState::CREDITS,  false });
    defs.push_back({ "EXIT",     GameState::QUIT,     false });

    float bx        = screenW * 0.12f;
    float by        = screenH * 0.52f;
    float bw        = screenW * 0.28f;
    float bh        = 48.0f;
    float gap       = 16.0f;
    float baseDelay = 1.5f;

    buttons.clear();
    for (int i = 0; i < (int)defs.size(); i++) {
        MenuButton b;
        b.label       = defs[i].label;
        b.targetState = defs[i].state;
        b.isContinue  = defs[i].isContinue;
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

    // A save can appear/disappear between visits to this screen (return from
    // a session that checkpointed, or finishing the whole playthrough) —
    // BuildButtons() re-checks continueAvailable itself, only rebuild (and
    // restart the entrance fade) when that actually changed.
    if (SaveSystem::Exists(kSavePath) != continueAvailable)
        BuildButtons();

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
                wantsContinue     = btn.isContinue;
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
        float grain = config ? config->grainIntensity : 0.032f;
        SetShaderValue(postShader, shaderGrainLoc, &grain,   SHADER_UNIFORM_FLOAT);
        BeginShaderMode(postShader);
            DrawTextureRec(renderTarget.texture, src, { 0, 0 }, WHITE);
        EndShaderMode();
    } else {
        DrawTextureRec(renderTarget.texture, src, { 0, 0 }, WHITE);
    }

    if (quitDialogVisible || dialogAlpha > 0.0f)
        DrawQuitDialog();

    DevArgs::EndFrame();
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

    float fs1 = 90.0f, fs2 = 42.0f, fs3 = 17.0f;
    float cx  = (float)(screenW / 2);
    float ty  = (float)(screenH * 0.13f);

    if (fontLoaded) {
        Vector2 sz1 = MeasureTextEx(warFont, line1, fs1, 2);
        Vector2 sz2 = MeasureTextEx(warFont, line2, fs2, 2);
        Vector2 sz3 = MeasureTextEx(warFont, line3, fs3, 1);

        // Drop shadow
        DrawTextEx(warFont, line1,
                   { cx - sz1.x / 2 + 2, ty + 3 }, fs1, 2,
                   WithAlpha({ 0, 0, 0, 255 }, a * 0.6f));
        // Main title
        DrawTextEx(warFont, line1,
                   { cx - sz1.x / 2, ty }, fs1, 2,
                   WithAlpha(C_TITLE, a));

        ty += sz1.y + 6;
        DrawTextEx(warFont, line2,
                   { cx - sz2.x / 2, ty }, fs2, 2,
                   WithAlpha(C_SUBTITLE, a));

        ty += sz2.y + 16;

        int lw = (int)(sz3.x) + 80;
        DrawLine((int)(cx - lw / 2), (int)ty, (int)(cx + lw / 2), (int)ty,
                 WithAlpha(C_ACCENT, a * 0.5f));
        ty += 9;

        DrawTextEx(warFont, line3,
                   { cx - sz3.x / 2, ty }, fs3, 1,
                   WithAlpha(C_SUBTITLE, a * 0.7f));
    } else {
        int ifs1 = (int)fs1, ifs2 = (int)fs2, ifs3 = (int)fs3;
        int ity  = (int)ty,  icx  = (int)cx;
        DrawText(line1, icx - MeasureText(line1, ifs1) / 2 + 2, ity + 3, ifs1, WithAlpha({ 0,0,0,255 }, a * 0.6f));
        DrawText(line1, icx - MeasureText(line1, ifs1) / 2,      ity,     ifs1, WithAlpha(C_TITLE, a));
        ity += ifs1 + 6;
        DrawText(line2, icx - MeasureText(line2, ifs2) / 2,      ity,     ifs2, WithAlpha(C_SUBTITLE, a));
        ity += ifs2 + 16;
        int lw = MeasureText(line3, ifs3) + 80;
        DrawLine(icx - lw / 2, ity, icx + lw / 2, ity, WithAlpha(C_ACCENT, a * 0.5f));
        ity += 9;
        DrawText(line3, icx - MeasureText(line3, ifs3) / 2,      ity,     ifs3, WithAlpha(C_SUBTITLE, a * 0.7f));
    }
}

void Menu::DrawButtons() {
    // Scratch line patterns per button slot (x1,y1,x2,y2 normalized 0..1)
    static const float kScratch[4][4][4] = {
        { {0.08f,0.25f,0.55f,0.45f},{0.30f,0.65f,0.75f,0.30f},{0.62f,0.10f,0.88f,0.78f},{0.15f,0.82f,0.48f,0.55f} },
        { {0.12f,0.40f,0.50f,0.18f},{0.48f,0.15f,0.72f,0.62f},{0.78f,0.48f,0.96f,0.12f},{0.02f,0.72f,0.38f,0.42f} },
        { {0.05f,0.30f,0.42f,0.72f},{0.55f,0.18f,0.90f,0.52f},{0.35f,0.62f,0.68f,0.88f},{0.72f,0.05f,0.92f,0.58f} },
        { {0.20f,0.55f,0.62f,0.22f},{0.42f,0.08f,0.64f,0.78f},{0.74f,0.38f,0.94f,0.48f},{0.08f,0.48f,0.30f,0.82f} },
    };

    for (int i = 0; i < (int)buttons.size(); i++) {
        const auto& btn = buttons[i];
        if (btn.fadeAlpha < 0.01f) continue;

        float fa = btn.fadeAlpha;
        float ha = btn.hoverAlpha;
        Rectangle r = btn.bounds;

        // — Dark iron background plate —
        DrawRectangleRec(r, WithAlpha(C_BTN_BG, fa));

        // — Subtle blood-red hover fill —
        if (ha > 0.01f)
            DrawRectangleRec(r, { C_RED.r, C_RED.g, C_RED.b, (unsigned char)(24 * ha * fa) });

        // — Wear / scratch marks —
        int idx = i % 4;
        Color sc = { 80, 84, 66, (unsigned char)(20 * fa) };
        for (int s = 0; s < 4; s++) {
            DrawLine(
                (int)(r.x + kScratch[idx][s][0] * r.width),
                (int)(r.y + kScratch[idx][s][1] * r.height),
                (int)(r.x + kScratch[idx][s][2] * r.width),
                (int)(r.y + kScratch[idx][s][3] * r.height),
                sc);
        }

        // — Top highlight seam (faint lighter edge) —
        DrawLine((int)r.x, (int)r.y,
                 (int)(r.x + r.width), (int)r.y,
                 { 80, 84, 70, (unsigned char)(60 * fa) });

        // — Border: olive-drab → red tint on hover —
        Color borderCol = LerpColor(WithAlpha(C_BTN_BORD, fa),
                                    { C_RED.r, C_RED.g, C_RED.b, (unsigned char)(180 * fa) },
                                    ha * 0.55f);
        DrawRectangleLinesEx(r, 1.0f, borderCol);

        // — Blood-red left accent bar (slides in on hover) —
        float barH = r.height * 0.62f;
        float barY = r.y + (r.height - barH) * 0.5f;
        DrawRectangle((int)(r.x - 4), (int)barY, 3, (int)barH,
                      { C_RED.r, C_RED.g, C_RED.b, (unsigned char)(255 * ha * fa) });

        // — Text —
        float fs = 26.0f;
        Color textCol = LerpColor(WithAlpha(C_BTN_NORM, fa),
                                  WithAlpha(C_BTN_HOV,  fa), ha);
        if (fontLoaded) {
            Vector2 sz = MeasureTextEx(warFont, btn.label.c_str(), fs, 1);
            float tx = r.x + 16;
            float ty = r.y + (r.height - sz.y) * 0.5f;
            DrawTextEx(warFont, btn.label.c_str(), { tx + 1, ty + 1 }, fs, 1,
                       { 0, 0, 0, (unsigned char)(100 * fa) });
            DrawTextEx(warFont, btn.label.c_str(), { tx, ty }, fs, 1, textCol);
        } else {
            int ifs = (int)fs;
            int tx  = (int)(r.x + 16);
            int ty  = (int)(r.y + (r.height - ifs) * 0.5f);
            DrawText(btn.label.c_str(), tx + 1, ty + 1, ifs, { 0, 0, 0, (unsigned char)(100 * fa) });
            DrawText(btn.label.c_str(), tx, ty, ifs, textCol);
        }
    }
}

void Menu::DrawVersionTag() {
    const char* tag = "v0.1.0  alpha";
    float sz = 13.0f;
    if (fontLoaded) {
        Vector2 tsz = MeasureTextEx(warFont, tag, sz, 1);
        DrawTextEx(warFont, tag,
                   { (float)screenW - tsz.x - 10, (float)screenH - tsz.y - 8 },
                   sz, 1, { 60, 55, 45, 160 });
    } else {
        int isz = (int)sz;
        DrawText(tag, screenW - MeasureText(tag, isz) - 10, screenH - isz - 8,
                 isz, { 60, 55, 45, 160 });
    }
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
    float tfs = 42.0f;
    float sfs = 18.0f;
    if (fontLoaded) {
        Vector2 tsz = MeasureTextEx(warFont, title, tfs, 2);
        DrawTextEx(warFont, title,
                   { dx + (dw - tsz.x) / 2.0f, dy + 30 }, tfs, 2,
                   WithAlpha(C_TITLE, a));

        const char* sub = "Are you sure you want to quit?";
        Vector2 ssz = MeasureTextEx(warFont, sub, sfs, 1);
        DrawTextEx(warFont, sub,
                   { dx + (dw - ssz.x) / 2.0f, dy + 30 + tsz.y + 14 }, sfs, 1,
                   WithAlpha(C_SUBTITLE, a));
    } else {
        int itfs = (int)tfs, isfs = (int)sfs;
        const char* sub = "Are you sure you want to quit?";
        DrawText(title, (int)(dx + (dw - MeasureText(title, itfs)) / 2.0f), (int)(dy + 30), itfs, WithAlpha(C_TITLE, a));
        DrawText(sub,   (int)(dx + (dw - MeasureText(sub,   isfs)) / 2.0f), (int)(dy + 30 + itfs + 14), isfs, WithAlpha(C_SUBTITLE, a));
    }

    // Dialog buttons
    auto drawBtn = [&](const DialogButton& btn, const char* label) {
        if (btn.hoverAlpha > 0.01f)
            DrawRectangleRec(btn.bounds,
                             { C_ACCENT.r, C_ACCENT.g, C_ACCENT.b,
                               (unsigned char)(38 * btn.hoverAlpha * a) });

        DrawRectangleLinesEx(btn.bounds, 1.0f,
                             WithAlpha(C_ACCENT, a * (0.45f + 0.55f * btn.hoverAlpha)));

        float fs = 24.0f;
        Color col = LerpColor(WithAlpha(C_BTN_NORM, a),
                              WithAlpha(C_BTN_HOV,  a), btn.hoverAlpha);
        if (fontLoaded) {
            Vector2 sz = MeasureTextEx(warFont, label, fs, 1);
            DrawTextEx(warFont, label,
                       { btn.bounds.x + (btn.bounds.width  - sz.x) / 2.0f,
                         btn.bounds.y + (btn.bounds.height - sz.y) / 2.0f },
                       fs, 1, col);
        } else {
            int ifs = (int)fs;
            DrawText(label,
                     (int)(btn.bounds.x + (btn.bounds.width  - MeasureText(label, ifs)) / 2.0f),
                     (int)(btn.bounds.y + (btn.bounds.height - ifs) / 2.0f),
                     ifs, col);
        }
    };

    drawBtn(dlgYes, "YES");
    drawBtn(dlgNo,  "NO");
}
