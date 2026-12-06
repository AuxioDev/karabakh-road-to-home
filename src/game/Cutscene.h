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

// A time-windowed camera jitter — small/high-frequency for a handheld "grab"
// moment (Elshan's monologue), large/violent for an explosion (the truck
// ambush). Applied on top of the lerped camKeys in GetCamera(), not a
// replacement for them.
struct CutsceneShake {
    float startTime, endTime;
    float amplitude;   // world units
    float frequency;   // wobble speed, roughly Hz
};

// A scripted actor visible during the cutscene. Cutscene only tracks where it
// should stand and face — Game draws it with the already-loaded/textured
// Soldier model (see Game::soldierModel), same as it draws enemies. There is
// only the one rig in this project (see Game.cpp's texture-mapping comment),
// so different characters are told apart by tint (see Game::DrawCutscene).
struct CutsceneActor {
    Vector3 position;
    float   yawDeg;
    bool    dead = false;    // true = draw already fallen/settled (Toğrul's body)
    Color   tint = WHITE;    // WHITE = Game picks its usual neutral tint
    // true = draw with Game's civilian rig (data/models/downloaded/
    // ClothedSoldier_JToastie.glb) instead of the shared military soldierModel
    // — Mother/Leyla, so they don't read as soldiers in the kitchen/living
    // room/boulevard/reunion scenes. `tint` is ignored for these; the
    // civilian model's own per-part material colours are drawn as-is.
    bool    civilian = false;
};

// Owns a scripted camera path + dialogue timeline + actor placement for one
// scene. Load() builds the timeline; each sceneId is its own hardcoded block
// (see Load()'s comment) — covers the non-gameplay beats of
// karabakh_the_road_home_cinematic_script.pdf. Cutscene itself only knows
// camera/actors/subtitles; which backdrop to draw behind them (the open
// terrain for battlefield scenes, or one of the simple indoor sets for the
// interior ones) is Game::DrawCutscene's call, keyed off SceneId().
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
    float    Time()     const { return t; }
    Camera3D GetCamera() const;

    // 0..1, 1 = fully black. Ramps in over the first/last ~0.5s of the scene
    // so cuts between narrative-chain scenes fade rather than hard-jump —
    // driven purely by `t`, so it needs no separate timer of its own.
    float FadeAlpha() const;

    const std::string& SceneId()   const { return sceneId; }
    Vector3             Origin()   const { return sceneOrigin; }
    float                OriginYaw() const { return sceneYawDeg; }

    // Currently visible subtitle line, or nullptr if none right now.
    const CutsceneLine* CurrentLine() const;
    const std::vector<CutsceneActor>& Actors() const { return actors; }

private:
    bool  active   = false;
    float t        = 0.f;
    float duration = 0.f;

    std::string sceneId;
    Vector3     sceneOrigin = {};
    float       sceneYawDeg = 0.f;

    std::vector<CutsceneCamKey>  camKeys;
    std::vector<CutsceneLine>    lines;
    std::vector<CutsceneActor>   actors;
    std::vector<CutsceneShake>   shakes;

    int playingLineIdx = -1;   // index of the line whose voice clip was already started
};
