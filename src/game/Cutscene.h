#pragma once
#include "raylib.h"
#include <string>
#include <vector>

struct CutsceneCamKey {
    float   time;     // seconds from cutscene start
    Vector3 pos;
    Vector3 target;
};

struct CutsceneLine {
    float       time;        // seconds from cutscene start when the line appears
    float       duration;    // how long it stays on screen
    std::string speaker;
    std::string text;
    std::string voicePath;   // data/audio/voice/*.wav; empty = subtitle only, no clip yet
};

// A scripted actor visible during the cutscene. Cutscene only tracks where it
// should stand and face — Game draws it with the already-loaded/textured
// Soldier model (see Game::soldierModel), same as it draws enemies.
struct CutsceneActor {
    Vector3 position;
    float   yawDeg;
    bool    dead = false;   // true = draw already fallen/settled (see Game::DrawCutscene)
};

// Owns a scripted camera path + dialogue timeline + actor placement for one
// scene. Load() builds the timeline; each sceneId is its own hardcoded block
// (see Load()'s comment) — currently "togrul_death" (Act III, the script's
// karabakh_the_road_home_cinematic_script.pdf).
class Cutscene {
public:
    // origin/originYawDeg anchor the scene in world space (camera keys and
    // actor positions are authored relative to them) so the same timeline can
    // be dropped at different trigger volumes without rewriting coordinates.
    void Load(const std::string& sceneId, Vector3 origin, float originYawDeg);
    void Start();
    void Skip();
    void Update(float dt);

    bool     IsActive() const { return active; }
    Camera3D GetCamera() const;

    // Currently visible subtitle line, or nullptr if none right now.
    const CutsceneLine* CurrentLine() const;
    const std::vector<CutsceneActor>& Actors() const { return actors; }

private:
    bool  active   = false;
    float t        = 0.f;
    float duration = 0.f;

    std::vector<CutsceneCamKey>  camKeys;
    std::vector<CutsceneLine>    lines;
    std::vector<CutsceneActor>   actors;

    int playingLineIdx = -1;   // index of the line whose voice clip was already started
};
