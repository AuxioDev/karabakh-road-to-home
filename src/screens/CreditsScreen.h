#pragma once
#include "raylib.h"
#include <vector>

class CreditsScreen {
public:
    CreditsScreen(int screenW, int screenH);
    ~CreditsScreen();

    void Update(float dt);
    void Draw();

    bool ShouldClose() const { return shouldClose; }
    void ResetClose()        { shouldClose = false; }
    void Open();

private:
    struct Entry {
        enum class Kind { GAME_TITLE, SECTION, ROLE, NAME, NOTE, SPACER, DIVIDER };
        Kind        kind;
        const char* text;
        const char* sub;    // second line (used by GAME_TITLE)
    };

    void  BuildEntries();
    float EntryHeight(const Entry& e) const;
    void  DrawEntry(const Entry& e, float screenY, float alpha) const;

    Font  warFont;
    bool  fontLoaded  = false;

    int   W, H;
    bool  shouldClose = false;
    float fadeAlpha   = 0.f;
    float scrollY     = 0.f;
    float totalH      = 0.f;

    static constexpr float kScrollSpeed = 36.f;
    static constexpr float kHeaderH     = 54.f;
    static constexpr float kFooterH     = 42.f;

    Rectangle          contentArea = {};
    std::vector<Entry> entries;
};
