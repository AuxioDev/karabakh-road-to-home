#pragma once
#include "raylib.h"
#include <string>
#include <vector>

// Story now only covers the two beats of karabakh_the_road_home_cinematic_
// script.pdf that are inherently 2D rather than a missing-3D-asset
// workaround: SIGNATURE (the script's own "no dynamic scene, static panorama"
// direction for the enlistment office) and EPILOGUE (the black & white
// documentary card sequence, a photography/archival format by design).
// Every other beat — kitchen, living room, boulevard, hospital, reunion —
// plays as a real 3D Cutscene owned by Game (see Cutscene.cpp / Game::
// DrawIndoorSet); Game calls into Story only for these two hand-offs.
enum class StoryPhase { SIGNATURE, EPILOGUE };

struct StoryBeat {
    enum class Kind {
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
    void BuildSignatureBeats();
    void BuildEpilogueBeats();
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
    StoryPhase phase      = StoryPhase::SIGNATURE;

    // Enlistment signature interlude (Act I gameplay hack)
    bool      documentSigned = false;
    Rectangle signButton     = {};

    // Epilogue typewriter reveal
    bool revealFull = false;   // true once the current epilogue card is fully shown
};
