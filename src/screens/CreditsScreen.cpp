#include "screens/CreditsScreen.h"
#include "raymath.h"

// ── palette ──────────────────────────────────────────────────────────────────
static const Color CR_BG     = {   5,   5,   8, 255 };
static const Color CR_RED    = { 148,  14,  14, 255 };
static const Color CR_GOLD   = { 210, 185, 118, 255 };
static const Color CR_TEXT   = { 132, 136, 116, 255 };
static const Color CR_TEXT_H = { 205, 196, 178, 255 };
static const Color CR_BORDER = {  50,  54,  42, 180 };
static const Color CR_HINT   = {  78,  82,  66, 160 };

static Color Wa(Color c, float a) {
    c.a = (unsigned char)(c.a * Clamp(a, 0.f, 1.f));
    return c;
}

// ── entry heights ─────────────────────────────────────────────────────────────
static constexpr float kH_GameTitle = 110.f;  // large title + subtitle
static constexpr float kH_Section   =  30.f;
static constexpr float kH_Role      =  20.f;
static constexpr float kH_Name      =  28.f;
static constexpr float kH_Note      =  18.f;
static constexpr float kH_Spacer    =  24.f;
static constexpr float kH_Divider   =  26.f;

// ── ctor ─────────────────────────────────────────────────────────────────────

CreditsScreen::CreditsScreen(int screenW, int screenH)
    : W(screenW), H(screenH)
{
    contentArea = { 0.f, kHeaderH, (float)W, (float)H - kHeaderH - kFooterH };
    BuildEntries();
    totalH = 0.f;
    for (const auto& e : entries) totalH += EntryHeight(e);
    totalH += contentArea.height;   // extra room so last entry fully scrolls out
}

void CreditsScreen::Open() {
    fadeAlpha   = 0.f;
    shouldClose = false;
    scrollY     = -(contentArea.height * 0.6f);   // content starts below the viewport
}

// ── entries ──────────────────────────────────────────────────────────────────

void CreditsScreen::BuildEntries() {
    using K = Entry::Kind;
    entries = {
        { K::SPACER,      nullptr,                             nullptr            },
        { K::GAME_TITLE,  "KARABAKH",                         "The Road Home"    },
        { K::NOTE,        "v0.1.0  —  Alpha",            nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },

        { K::DIVIDER,     nullptr,                             nullptr            },
        { K::SECTION,     "DEVELOPED BY",                      nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },
        { K::NAME,        "AuxioDev Solutions",                nullptr            },
        { K::NOTE,        "auxiodev.com",                      nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },
        { K::ROLE,        "Lead Developer & Designer",         nullptr            },
        { K::NAME,        "Asif Rzayev",                       nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },

        { K::DIVIDER,     nullptr,                             nullptr            },
        { K::SECTION,     "TECHNOLOGY",                        nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },
        { K::ROLE,        "Game Framework",                    nullptr            },
        { K::NAME,        "Raylib 5.5",                        nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },
        { K::ROLE,        "Build System",                      nullptr            },
        { K::NAME,        "CMake 3.16+",                       nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },
        { K::ROLE,        "Language",                          nullptr            },
        { K::NAME,        "C++17",                             nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },

        { K::DIVIDER,     nullptr,                             nullptr            },
        { K::SECTION,     "MUSIC & AUDIO",                     nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },
        { K::ROLE,        "Original Score",                    nullptr            },
        { K::NAME,        "To Be Announced",                   nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },

        { K::DIVIDER,     nullptr,                             nullptr            },
        { K::SECTION,     "SPECIAL THANKS",                    nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },
        { K::NAME,        "The Azerbaijani People",            nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },
        { K::NAME,        "All who kept the memory alive",     nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },

        { K::DIVIDER,     nullptr,                             nullptr            },
        { K::SECTION,     "DEDICATED TO",                      nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },
        { K::ROLE,        "Every martyr who gave their life",  nullptr            },
        { K::ROLE,        "in the 2020 Patriotic War of Azerbaijan.", nullptr     },
        { K::SPACER,      nullptr,                             nullptr            },
        { K::NAME,        "KARABAKH IS AZERBAIJAN.",           nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },

        { K::DIVIDER,     nullptr,                             nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },
        { K::NOTE,        "2024  —  2026",                nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },
        { K::SPACER,      nullptr,                             nullptr            },
    };
}

float CreditsScreen::EntryHeight(const Entry& e) const {
    switch (e.kind) {
        using K = Entry::Kind;
        case K::GAME_TITLE: return kH_GameTitle;
        case K::SECTION:    return kH_Section;
        case K::ROLE:       return kH_Role;
        case K::NAME:       return kH_Name;
        case K::NOTE:       return kH_Note;
        case K::SPACER:     return kH_Spacer;
        case K::DIVIDER:    return kH_Divider;
        default:            return 0.f;
    }
}

// ── draw helpers ─────────────────────────────────────────────────────────────

void CreditsScreen::DrawEntry(const Entry& e, float sy, float alpha) const {
    using K = Entry::Kind;
    int cx = W / 2;

    switch (e.kind) {

        case K::GAME_TITLE: {
            int fs1 = 72, fs2 = 32;
            // shadow
            DrawText(e.text,
                     cx - MeasureText(e.text, fs1) / 2 + 2, (int)sy + 3,
                     fs1, Wa({ 0, 0, 0, 255 }, alpha * 0.55f));
            // main
            DrawText(e.text,
                     cx - MeasureText(e.text, fs1) / 2, (int)sy,
                     fs1, Wa(CR_GOLD, alpha));
            if (e.sub)
                DrawText(e.sub,
                         cx - MeasureText(e.sub, fs2) / 2,
                         (int)(sy + fs1 + 4),
                         fs2, Wa(CR_TEXT, alpha * 0.65f));
            break;
        }

        case K::SECTION: {
            int  fs  = 15;
            int  tw  = MeasureText(e.text, fs);
            int  ty  = (int)(sy + (kH_Section - fs) * 0.5f);
            int  lw  = 100;
            int  gap = 14;
            DrawText(e.text, cx - tw / 2, ty, fs, Wa(CR_TEXT_H, alpha));
            DrawLine(cx - tw/2 - gap - lw, ty + fs/2,
                     cx - tw/2 - gap,       ty + fs/2,
                     Wa(CR_RED, alpha * 0.55f));
            DrawLine(cx + tw/2 + gap,       ty + fs/2,
                     cx + tw/2 + gap + lw,  ty + fs/2,
                     Wa(CR_RED, alpha * 0.55f));
            break;
        }

        case K::ROLE: {
            int fs = 13;
            DrawText(e.text,
                     cx - MeasureText(e.text, fs) / 2, (int)sy,
                     fs, Wa(CR_TEXT, alpha * 0.65f));
            break;
        }

        case K::NAME: {
            int fs = 20;
            DrawText(e.text,
                     cx - MeasureText(e.text, fs) / 2, (int)sy,
                     fs, Wa(CR_TEXT_H, alpha));
            break;
        }

        case K::NOTE: {
            int fs = 12;
            DrawText(e.text,
                     cx - MeasureText(e.text, fs) / 2, (int)sy,
                     fs, Wa(CR_HINT, alpha));
            break;
        }

        case K::DIVIDER: {
            int lw = 200;
            int ly = (int)(sy + kH_Divider * 0.5f);
            DrawLine(cx - lw, ly, cx + lw, ly, Wa(CR_BORDER, alpha * 0.45f));
            break;
        }

        case K::SPACER:
        default: break;
    }
}

// ── update / draw ─────────────────────────────────────────────────────────────

void CreditsScreen::Update(float dt) {
    fadeAlpha = Clamp(fadeAlpha + dt * 5.f, 0.f, 1.f);

    // auto-scroll
    scrollY += kScrollSpeed * dt;

    // mouse wheel override (negative wheel = scroll up = decrease scrollY)
    float wheel = GetMouseWheelMove();
    if (wheel != 0.f) scrollY -= wheel * 65.f;

    // arrow keys for fine control
    if (IsKeyDown(KEY_DOWN)) scrollY += 120.f * dt;
    if (IsKeyDown(KEY_UP))   scrollY -= 120.f * dt;

    // clamp
    float minScroll = -(contentArea.height * 0.6f);
    float maxScroll = totalH;
    if (scrollY < minScroll) scrollY = minScroll;
    if (scrollY > maxScroll) scrollY = maxScroll;

    if (IsKeyPressed(KEY_ESCAPE)) shouldClose = true;
}

void CreditsScreen::Draw() {
    float fa = fadeAlpha;

    BeginDrawing();
    ClearBackground(CR_BG);

    // subtle dark overlay
    DrawRectangle(0, 0, W, H, { 0, 0, 0, (unsigned char)(110 * fa) });

    // ── scrolling content (clipped) ──
    BeginScissorMode((int)contentArea.x, (int)contentArea.y,
                     (int)contentArea.width, (int)contentArea.height);

    float accumY = contentArea.y + contentArea.height - scrollY;
    for (const auto& e : entries) {
        float h = EntryHeight(e);
        float entryBottom = accumY + h;

        if (entryBottom > contentArea.y && accumY < contentArea.y + contentArea.height) {
            // soft fade-in/out near the header and footer edges
            float cy       = accumY + h * 0.5f;
            float fadeZone = 55.f;
            float topFade  = Clamp((cy - contentArea.y) / fadeZone, 0.f, 1.f);
            float botFade  = Clamp((contentArea.y + contentArea.height - cy) / fadeZone, 0.f, 1.f);
            DrawEntry(e, accumY, fa * topFade * botFade);
        }
        accumY += h;
    }

    EndScissorMode();

    // ── header bar ──
    DrawRectangle(0, 0, W, (int)kHeaderH, { 6, 6, 9, (unsigned char)(235 * fa) });
    DrawRectangle(0, 0, W, 3, Wa(CR_RED, fa));
    DrawLine(0, (int)kHeaderH, W, (int)kHeaderH, Wa(CR_BORDER, fa * 0.8f));

    const char* hdr = "CREDITS";
    int hfs = 20;
    DrawText(hdr,
             W / 2 - MeasureText(hdr, hfs) / 2,
             (int)((kHeaderH - hfs) * 0.5f),
             hfs, Wa(CR_TEXT_H, fa));

    // ── footer bar ──
    float footerY = (float)(H) - kFooterH;
    DrawRectangle(0, (int)footerY, W, (int)kFooterH, { 6, 6, 9, (unsigned char)(235 * fa) });
    DrawLine(0, (int)footerY, W, (int)footerY, Wa(CR_BORDER, fa * 0.8f));

    const char* hint = "ESC  —  RETURN TO MENU        SCROLL / ARROW KEYS";
    int hntfs = 11;
    DrawText(hint,
             W / 2 - MeasureText(hint, hntfs) / 2,
             (int)(footerY + (kFooterH - hntfs) * 0.5f),
             hntfs, Wa(CR_HINT, fa));

    EndDrawing();
}
