#pragma once
#include "raylib.h"
#include "rlgl.h"
#include "core/GameConfig.h"
#include "core/SaveSystem.h"
#include "game/Player.h"
#include "game/Level.h"
#include "game/Weapon.h"
#include "game/Enemy.h"
#include "game/Combat.h"
#include "game/CombatFx.h"
#include "game/Hud.h"
#include "game/Cutscene.h"
#include "game/Particles.h"
#include "game/ViewModel.h"
#include <vector>
#include <string>

class Game {
public:
    Game(int screenW, int screenH, GameConfig* cfg);
    ~Game();

    void Open();        // call each time the PLAYING state is entered
    void OpenBattle();  // dev launch (--stage battle): straight into gameplay
    void OpenScene(const std::string& sceneId, float time);   // dev launch: one cutscene
    void Update(float dt);
    void Draw();

    bool ShouldReturnToMenu() const { return returnToMenu; }
    void ResetReturn()              { returnToMenu = false; }

    // Signals the Jebrail battle (Act III's MIT-POINT) is won — all spawned
    // enemies dead. main.cpp calls OpenOutroNarrative() in response (Acts
    // IV-V's 3D cutscenes), not a state change — Game stays GameState::
    // PLAYING throughout, it just isn't real gameplay for a while.
    bool IsVictory()   const { return victory; }
    void ResetVictory()      { victory = false; }
    void OpenOutroNarrative();

    // main.cpp polls these once per frame while in PLAYING: true means the
    // narrative chain has reached a beat this project stages as a flat 2D
    // card (see Story) rather than a 3D Cutscene — the enlistment signature
    // (the script itself calls for a static screen there) and the black &
    // white documentary epilogue (inherently a 2D archival-photo format).
    // main.cpp switches to GameState::STORY in response, then calls the
    // matching Continue*() once that Story beat completes.
    bool NeedsStorySignature() const { return needsStorySignature; }
    bool NeedsStoryEpilogue()  const { return needsStoryEpilogue; }
    void ContinueAfterSignature();   // resumes into Act II's cutscenes

    // Checkpoint save (see core/SaveSystem.h) — one autosaved slot at
    // data/save.dat, written on every act-boundary transition
    // (see SaveCheckpoint()). Menu shows CONTINUE only when HasSave() is
    // true; the death screen calls ContinueFromSave() instead of Open() so
    // dying mid-battle resumes at the last checkpoint rather than restarting
    // the whole narrative chain from Act I.
    static bool HasSave();
    void        ContinueFromSave();   // falls back to Open() if no/bad save file
    static void ClearSave();          // called once the epilogue finishes — full playthrough done

private:
    void SaveCheckpoint();   // no-op on transient hand-off stages (see .cpp)

    enum class NarrativeStage {
        KITCHEN, AWAIT_SIGNATURE, LIVINGROOM, BOULEVARD,   // Acts I-II
        TRUCK,                                              // Act III — convoy/ambush
        BATTLE,                                             // Act III — real gameplay
        HOSPITAL, REUNION, AWAIT_EPILOGUE,                  // Acts IV-V
        DONE
    };

    void UpdateFootsteps();
    void UpdateSoundState();   // ambience and the reload sound follow the game state
    void HandleShooting(bool triggerHeld);
    void UpdateEnemies(float dt);
    void OnTrigger(const std::string& id);
    void SpawnEnemies();
    void DrawPauseOverlay();
    void DrawDeathScreen();
    void DrawCutscene();
    void DrawDebugSceneMenu();
    void CaptureCursor();   // DisableCursor(), except in unattended dev runs
    void ReleaseCursor();
    void GoToMenu();    // cleanly exit play state back to the main menu

    // Called the instant a narrative-chain cutscene finishes (see Update()).
    // Loads+starts the next one in sequence, or raises a needsStory* flag for
    // the two 2D interludes, or (Boulevard -> Battle) simply hands control to
    // the player. A no-op while narrativeStage == BATTLE, so it's safe to
    // call unconditionally whenever any cutscene ends (Toğrul's included).
    void AdvanceNarrative();

    // Simple procedural set-pieces stood in for the interior locations this
    // project has no 3D models for (see Cutscene.cpp's act1_kitchen etc.) —
    // low-poly primitive blockouts, in keeping with the level's own cover-box
    // props, rather than flat cards, per the "I want 3D cutscenes" ask.
    void DrawIndoorSet(const std::string& sceneId, Vector3 origin, float originYawDeg) const;

    // Per-act colour grade for the cutscene RT composite (see gradeShader
    // above) — tint multiplies colour (1,1,1 = neutral), contrast pivots
    // around mid-grey (1.0 = neutral). One fixed mapping per sceneId; falls
    // through to a neutral grade for anything not listed (e.g. togrul_death,
    // whose battlefield lighting already comes from the terrain/particles).
    struct SceneGrade { Vector3 tint; float contrast; };
    static SceneGrade GetGradeForScene(const std::string& sceneId);

    int         W, H;
    GameConfig* config;

    Font warFont;
    bool fontLoaded   = false;
    Font azFont;
    bool azFontLoaded = false;

    Player             player;
    Level              level;
    Weapon             weapon;
    ViewModel          viewModel;
    std::vector<Enemy> enemies;
    CombatFx           combatFx;
    Hud                hud;
    Cutscene           cutscene;

    NarrativeStage narrativeStage        = NarrativeStage::KITCHEN;
    bool           needsStorySignature   = false;
    bool           needsStoryEpilogue    = false;

    // Act IV's concussion post-effect (double vision/inversion — see
    // data/shaders/concussion.fs) and the render texture every cutscene now
    // routes through so that shader has a whole rendered frame to distort.
    Shader          concussionShader     = {};
    bool            concussionShaderOk   = false;
    int             concussionTimeLoc    = -1;
    int             concussionIntensLoc  = -1;
    RenderTexture2D cutsceneRT           = {};
    bool            cutsceneRTOk         = false;

    // Act I's fake depth-of-field (see data/shaders/dof.fs) — same RT-detour
    // pattern as the concussion effect above; shares cutsceneRT since the two
    // never play at once.
    Shader dofShader    = {};
    bool   dofShaderOk  = false;
    int    dofResLoc    = -1;
    int    dofIntensLoc = -1;

    // Per-act colour grade (see GetGradeForScene) — a second instance of the
    // same data/shaders/postprocess.fs the main menu uses (grain + vignette),
    // now also carrying gradeTint/gradeContrast uniforms. Runs through the
    // same cutsceneRT detour as the DOF/concussion effects above, filling in
    // whenever neither of those is active for the current scene/time, so
    // every cutscene gets *some* grade rather than only the two scripted
    // effect windows.
    Shader gradeShader     = {};
    bool   gradeShaderOk   = false;
    int    gradeTimeLoc    = -1;
    int    gradeGrainLoc   = -1;
    int    gradeTintLoc    = -1;
    int    gradeContrastLoc = -1;

    // Atmospheric particles the script calls for that nothing else in the
    // project provides — steam off the tea glass (Act I) and rain over the
    // boulevard (Act II). (Re)seeded whenever the matching cutscene scene is
    // (re)loaded — see Update()/DrawCutscene(). particleSceneId tracks which
    // scene they're currently seeded for so a scene held across many frames
    // doesn't reseed every tick.
    ParticleEmitter kitchenSteam;
    ParticleEmitter boulevardRain;
    std::string     particleSceneId;

    // Dev tool (F1): jump straight to any cutscene for iterating on staging
    // without replaying the whole game up to it — see DrawDebugSceneMenu().
    // Bypasses NarrativeStage entirely; AdvanceNarrative() is skipped for a
    // scene opened this way so it can't scramble the real chain's state.
    bool debugMenuOpen     = false;
    bool debugCutsceneMode = false;

    float       devTime = 0.f;   // seconds of gameplay, for the timed dev flags
    bool        returnToMenu = false;
    bool        paused       = false;
    bool        dead         = false;
    float       fadeAlpha    = 0.f;
    float       hitFlash     = 0.f;
    float       hurtSoundCooldown = 0.f;
    float       stepDistance = 0.f;
    Vector3     lastFoot     = {};
    bool        triggerWasHeld    = false;
    bool        reloadSoundPaused = false;
    float       deadFade     = 0.f;
    std::string objective;

    // Victory hand-off to the Act IV/V narrative chain — a short grace period
    // after the last enemy falls so "AREA CLEAR" is actually readable first.
    bool  victory      = false;
    float victoryTimer = -1.f;   // -1 = not counting down

    // Toğrul's scripted death (Act III) fires once, partway through the
    // fight — see UpdateEnemies and Cutscene.cpp's "togrul_death" scene.
    bool togrulCutsceneFired = false;
};
