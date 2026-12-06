#include "story/Story.h"
#include "core/DevArgs.h"
#include "raymath.h"
#include <sstream>

// ── palette ──────────────────────────────────────────────────────────────────
static const Color ST_GOLD   = { 210, 185, 118, 255 };
static const Color ST_TEXT   = { 225, 220, 205, 255 };
static const Color ST_HINT   = { 150, 150, 150, 200 };

// Scene mood tints
static const Color T_ENLIST = {  22,  22,  24, 255 };   // grey military office
static const Color T_BLACK  = {   0,   0,   0, 255 };

static Color Wa(Color c, float a) {
    c.a = (unsigned char)(c.a * Clamp(a, 0.f, 1.f));
    return c;
}

Story::Story(int screenW, int screenH) : W(screenW), H(screenH) {
    if (FileExists("data/fonts/BebasNeue-Regular.ttf")) {
        warFont       = LoadFontEx("data/fonts/BebasNeue-Regular.ttf", 128, nullptr, 0);
        warFontLoaded = IsFontValid(warFont);
        if (warFontLoaded) SetTextureFilter(warFont.texture, TEXTURE_FILTER_BILINEAR);
    }

    // Same Azerbaijani-codepoint system font approach as Game.cpp's azFont —
    // duplicated here rather than shared because Story and Game are never
    // alive on screen at the same time (never both need it loaded at once).
    static int cps[512];
    int count = 0;
    for (int i = 32; i < 127; i++) cps[count++] = i;
    int az[] = {
        0x00C7, 0x00E7, 0x00D6, 0x00F6, 0x00DC, 0x00FC, 0x011E, 0x011F,
        0x0130, 0x0131, 0x015E, 0x015F, 0x018F, 0x0259,
        0x2014, 0x2013,   // em dash, en dash — used in narration lines
    };
    for (int c : az) cps[count++] = c;

    const char* sysFonts[] = {
        "C:/Windows/Fonts/arial.ttf",
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/calibri.ttf",
    };
    for (const char* path : sysFonts) {
        if (FileExists(path)) {
            azFont = LoadFontEx(path, 128, cps, count);
            if (IsFontValid(azFont)) {
                azFontLoaded = true;
                SetTextureFilter(azFont.texture, TEXTURE_FILTER_BILINEAR);
                break;
            }
        }
    }

    float bw = 260.f, bh = 56.f;
    signButton = { W * 0.5f - bw * 0.5f, H * 0.72f, bw, bh };
}

Story::~Story() {
    if (warFontLoaded) UnloadFont(warFont);
    if (azFontLoaded)  UnloadFont(azFont);
}

// ─────────────────────────────────────────────────────────────────────────────
// Beat content — condensed/translated from karabakh_the_road_home_cinematic_
// script.pdf. Dialogue is rendered in Azerbaijani rather than the script's
// Russian: this project's font (azFont) only carries Latin + Azerbaijani
// diacritics, no Cyrillic, and every other spoken/UI line in the game (menu,
// death screen, the AK-scene subtitles) is already Azerbaijani — Farid and
// everyone around him would be speaking it, not Russian, so this keeps voice
// and localisation consistent rather than just working around a font gap.
// ─────────────────────────────────────────────────────────────────────────────

void Story::BuildSignatureBeats() {
    using K = StoryBeat::Kind;
    beats = {
        { K::SIGNATURE, "", "Rzayev Fərid. Doğum ili: 1999. Könüllü səfərbərlik.", T_ENLIST },
    };
}

void Story::BuildEpilogueBeats() {
    using K = StoryBeat::Kind;
    beats = {
        { K::EPILOGUE_TEXT,  "", "44 günlük Vətən Müharibəsindəki Zəfər Azərbaycan Silahlı Qüvvələrinin 2908 şəhidinin canı bahasına qazanıldı. Fərid kimi memarlar, Toğrul kimi ustalar, Emin kimi gənc şairlər, Vasif kimi veteranlar və minlərlə başqaları — tarixi ədaləti bərpa etmək üçün öz gələcəklərini qurban verdilər.", T_BLACK },
        { K::EPILOGUE_TEXT,  "", "Torpağımızın hər yarasını xatırlayırıq. Gəncə, Bərdə və Mingəçevirin dinc sakinlərinə qarşı terror heç vaxt bağışlanmayacaq və unudulmayacaq. Bu Zəfər sadəcə torpaqların qaytarılması deyil — bu, insan ruhunun ədalətsizlik üzərində zəfəridir.", T_BLACK },
        { K::EPILOGUE_TITLE, "", "QARABAĞ AZƏRBAYCANDIR!", T_BLACK },
    };
}

void Story::Load(StoryPhase p) {
    phase = p;
    idx = 0;
    beatTimer = 0.f;
    complete = false;
    documentSigned = false;
    revealFull = false;
    if (phase == StoryPhase::SIGNATURE) BuildSignatureBeats();
    else                                BuildEpilogueBeats();
}

void Story::Advance() {
    idx++;
    beatTimer  = 0.f;
    revealFull = false;
    if (idx >= (int)beats.size()) complete = true;
}

// ─────────────────────────────────────────────────────────────────────────────
// Update
// ─────────────────────────────────────────────────────────────────────────────

void Story::Update(float dt) {
    if (complete || beats.empty()) return;
    beatTimer += dt;

    const StoryBeat& b = beats[idx];
    bool advancePressed = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)
                        || IsMouseButtonPressed(MOUSE_LEFT_BUTTON);

    switch (b.kind) {
        case StoryBeat::Kind::SIGNATURE: {
            if (!documentSigned) {
                Vector2 mouse = GetMousePosition();
                if (CheckCollisionPointRec(mouse, signButton) &&
                    IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
                    documentSigned = true;
                    beatTimer = 0.f;
                }
            } else if (beatTimer > 1.1f) {
                Advance();
            }
            break;
        }

        case StoryBeat::Kind::EPILOGUE_TEXT:
        case StoryBeat::Kind::EPILOGUE_TITLE: {
            float charsPerSec = 42.f;
            if ((float)b.text.size() / charsPerSec <= beatTimer) revealFull = true;
            if (advancePressed && beatTimer > 0.15f) {
                if (!revealFull) revealFull = true;   // first press: snap to full text
                else              Advance();          // second press: move on
            }
            break;
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Draw
// ─────────────────────────────────────────────────────────────────────────────

std::vector<std::string> Story::WrapText(const std::string& text, Font f, bool useFont,
                                          float fontSize, float spacing, float maxWidth) const {
    std::vector<std::string> lines;
    std::istringstream para(text);
    std::string paraLine;
    while (std::getline(para, paraLine, '\n')) {
        std::istringstream words(paraLine);
        std::string word, current;
        while (words >> word) {
            std::string trial = current.empty() ? word : current + " " + word;
            float w = useFont ? MeasureTextEx(f, trial.c_str(), fontSize, spacing).x
                               : (float)MeasureText(trial.c_str(), (int)fontSize);
            if (w > maxWidth && !current.empty()) {
                lines.push_back(current);
                current = word;
            } else {
                current = trial;
            }
        }
        lines.push_back(current);
    }
    return lines;
}

void Story::Draw() {
    BeginDrawing();

    // Advance() can flip `complete` and leave idx one past the last beat in
    // the same Update() call that main.cpp's Draw() follows immediately
    // after (before it gets a chance to check IsComplete() and switch away)
    // — beats[idx] would then read out of bounds. Guard both together.
    if (beats.empty() || complete || idx >= (int)beats.size()) {
        ClearBackground(BLACK);
        DevArgs::EndFrame();
        return;
    }
    const StoryBeat& b = beats[idx];

    ClearBackground(b.tint);
    // Soft vignette so text stays readable over any tint.
    DrawRectangleGradientV(0, 0, W, (int)(H * 0.35f), Wa(BLACK, 0.55f), Wa(BLACK, 0.f));
    DrawRectangleGradientV(0, (int)(H * 0.65f), W, (int)(H * 0.35f), Wa(BLACK, 0.f), Wa(BLACK, 0.55f));

    float fadeIn = Clamp(beatTimer / 0.4f, 0.f, 1.f);
    Font  df  = azFontLoaded ? azFont : GetFontDefault();
    bool  dfl = azFontLoaded;

    switch (b.kind) {
        case StoryBeat::Kind::SIGNATURE: {
            // Static "document" card: the office panorama the script calls
            // for needs 3D assets we don't have, so the signature act itself
            // (the actual interactive beat) carries the scene. azFont
            // throughout (not warFont) — every label here has Azerbaijani
            // diacritics that BebasNeue doesn't carry.
            const char* hdr = "SABUNÇU HƏRBİ KOMİSSARLIĞI";
            float hfs = 26.f;
            Vector2 hsz = MeasureTextEx(df, hdr, hfs, 2);
            DrawTextEx(df, hdr, { W*0.5f - hsz.x*0.5f, H*0.18f }, hfs, 2, Wa(ST_GOLD, fadeIn));

            float dw = W * 0.5f, dh = H * 0.32f;
            Rectangle doc = { W*0.5f - dw*0.5f, H*0.30f, dw, dh };
            DrawRectangleRec(doc, Wa({ 235, 230, 210, 255 }, fadeIn * 0.92f));
            DrawRectangleLinesEx(doc, 2.f, Wa({ 40, 40, 36, 255 }, fadeIn));

            auto lines = WrapText(b.text, df, dfl, 20.f, 1.f, dw - 60.f);
            float ty = doc.y + 30.f;
            for (const auto& ln : lines) {
                Vector2 sz = MeasureTextEx(df, ln.c_str(), 20.f, 1.f);
                DrawTextEx(df, ln.c_str(), { doc.x + (dw - sz.x)*0.5f, ty }, 20.f, 1.f,
                           Wa({ 20, 20, 18, 255 }, fadeIn));
                ty += 26.f;
            }
            ty += 14.f;
            DrawLine((int)(doc.x + 40), (int)ty, (int)(doc.x + dw - 40), (int)ty,
                     Wa({ 20, 20, 18, 255 }, fadeIn * 0.6f));

            Color btnCol = documentSigned ? Color{ 80, 60, 30, 255 } : Color{ 148, 14, 14, 220 };
            DrawRectangleRec(signButton, Wa(btnCol, fadeIn));
            DrawRectangleLinesEx(signButton, 1.f, Wa(ST_GOLD, fadeIn));
            const char* label = documentSigned ? "İMZALANDI" : "İMZALA";
            Vector2 lsz = MeasureTextEx(df, label, 22.f, 1.f);
            DrawTextEx(df, label,
                       { signButton.x + (signButton.width - lsz.x)*0.5f,
                         signButton.y + (signButton.height - lsz.y)*0.5f },
                       22.f, 1.f, Wa(ST_TEXT, fadeIn));

            if (!documentSigned) {
                const char* hint = "SƏNƏDƏ QOL ÇƏKMƏK ÜÇÜN DÜYMƏNİ SIX";
                Vector2 hs = MeasureTextEx(df, hint, 14.f, 1.f);
                DrawTextEx(df, hint, { W*0.5f - hs.x*0.5f, signButton.y + signButton.height + 18.f },
                           14.f, 1.f, Wa(ST_HINT, fadeIn));
            }
            break;
        }

        case StoryBeat::Kind::EPILOGUE_TEXT:
        case StoryBeat::Kind::EPILOGUE_TITLE: {
            int visibleChars = revealFull ? (int)b.text.size()
                                           : (int)(beatTimer * 42.f);
            std::string shown = b.text.substr(0, (size_t)Clamp((float)visibleChars, 0.f, (float)b.text.size()));

            bool isTitle = (b.kind == StoryBeat::Kind::EPILOGUE_TITLE);
            float fs = isTitle ? 46.f : 24.f;
            float maxW = W * (isTitle ? 0.8f : 0.62f);
            auto lines = WrapText(shown, df, dfl, fs, isTitle ? 2.f : 1.f, maxW);

            float totalH = lines.size() * (fs + 10.f);
            float ty = H*0.5f - totalH*0.5f;
            Color col = isTitle ? ST_GOLD : Color{ 225, 225, 225, 255 };
            for (const auto& ln : lines) {
                Vector2 sz = dfl ? MeasureTextEx(df, ln.c_str(), fs, isTitle ? 2.f : 1.f)
                                  : Vector2{ (float)MeasureText(ln.c_str(), (int)fs), fs };
                if (dfl) DrawTextEx(df, ln.c_str(), { W*0.5f - sz.x*0.5f, ty }, fs, isTitle ? 2.f : 1.f, col);
                else     DrawText(ln.c_str(), (int)(W*0.5f - sz.x*0.5f), (int)ty, (int)fs, col);
                ty += fs + 10.f;
            }
            break;
        }

    }

    // Progress + advance hint
    char prog[32];
    snprintf(prog, sizeof(prog), "%d / %d", idx + 1, (int)beats.size());
    DrawTextEx(warFont, prog, { 24.f, H - 34.f }, 14.f, 1.f, Wa(ST_HINT, 1.f));

    if (b.kind != StoryBeat::Kind::SIGNATURE) {
        const char* hint = "ENTER - davam et";
        Vector2 hs = MeasureTextEx(warFont, hint, 14.f, 1.f);
        DrawTextEx(warFont, hint, { W - hs.x - 24.f, H - 34.f }, 14.f, 1.f, Wa(ST_HINT, 1.f));
    }

    DevArgs::EndFrame();
}
