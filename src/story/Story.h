#pragma once
#include "raylib.h"
#include <string>
#include <vector>

// Which half of the script this playthrough of Story is presenting — see
// karabakh_the_road_home_cinematic_script.pdf. INTRO covers Acts I-III up to
// the truck ambush (ends by handing control to Game::Open() for the Jebrail
// battle); OUTRO covers Acts IV-V plus the documentary epilogue (entered once
// Game reports victory).
enum class StoryPhase { INTRO, OUTRO };

// A full-screen "visual novel" narrative beat — the acts of the script set in
// the apartment, the boulevard, the truck cab, the hospital and the reunion
// courtyard all need interiors/locations this project has no 3D models for.
// Rather than fake them in the one terrain level we do have, these beats are
// staged as tinted dialogue/narration cards (same DrawTextEx/azFont idiom the
// death screen already uses for Azerbaijani text). The battlefield-set beats
// of the script (the ambush arrival, Toğrul's death) instead use the real 3D
// Cutscene system — see Game::DrawCutscene / Cutscene.cpp's "togrul_death".
struct StoryBeat {
    enum class Kind {
        LINE,           // speaker (or empty = narration) + dialogue/narration text
        SIGNATURE,      // the military enlistment click-to-sign interlude
        EPILOGUE_TEXT,  // black & white documentary card, typewriter reveal
        EPILOGUE_TITLE  // final monumental title card
    };
    Kind        kind;
    std::string speaker;
    std::string text;
    Color       tint;   // background wash colour for this beat's location/mood
};

class Story {
public:
    Story(int screenW, int screenH);
    ~Story();

    void Load(StoryPhase phase);
    void Update(float dt);
    void Draw();

    bool IsComplete() const { return complete; }

private:
    void BuildIntroBeats();
    void BuildOutroBeats();
    void Advance();
    std::vector<std::string> WrapText(const std::string& text, Font f, bool useFont,
                                       float fontSize, float spacing, float maxWidth) const;

    int W, H;

    Font azFont;       bool azFontLoaded  = false;   // Azerbaijani-capable (dialogue)
    Font warFont;      bool warFontLoaded = false;   // display font (headers/hints)

    std::vector<StoryBeat> beats;
    int        idx        = 0;
    float      beatTimer  = 0.f;    // seconds spent on the current beat
    bool       complete   = false;
    StoryPhase phase      = StoryPhase::INTRO;

    // Enlistment signature interlude (Act I gameplay hack)
    bool      documentSigned = false;
    Rectangle signButton     = {};

    // Epilogue typewriter reveal
    bool revealFull = false;   // true once the current epilogue card is fully shown
};
