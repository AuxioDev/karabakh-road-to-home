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
#include <vector>
#include <string>

class Game {
public:
    Game(int screenW, int screenH, GameConfig* cfg);
    ~Game();

    void Open();        // call each time the PLAYING state is entered
    void OpenBattle();  // dev launch (--stage battle): straight into gameplay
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

    // Shared soldier model rendered for all enemies.
    // Replace Soldier.fbx with Soldier.glb (GLTF) for Raylib to load it.
    Model soldierModel;
    bool  soldierLoaded = false;

    // Act III's real M939 cargo truck (data/models/M939Truck.glb — J-Toastie,
    // poly.pizza, CC-BY 3.0, see CreditsScreen) — drawn as an exterior
    // establishing shot before act3_truck's existing interior box-bed set
    // (see DrawCutscene's establishing-shot window on that scene).
    Model m939Truck      = {};
    bool  m939TruckLoaded = false;

    // GPU-skinned walk animation for enemies (avoids the CPU-skinning memory
    // corruption seen with these ripped GLBs). One shared model → one shared
    // pose, advanced each frame so patrolling enemies visibly walk.
    Shader          soldierSkin      = {};
    bool            soldierSkinOk    = false;
    ModelAnimation* soldierAnims     = nullptr;
    int             soldierAnimCount = 0;
    int             soldierWalkClip  = -1;
    float           soldierAnimTimer = 0.f;
    int             soldierAnimFrame = 0;

    // Real UniSexGuy diffuse textures (same offline BC7-DDS-to-PNG conversion
    // as the AK's — see Weapon.cpp — sourced from the Hell2025 rip this rig
    // came from). One texture per body-part material group; see LoadAssets-
    // style wiring in the constructor for the material-index -> slot mapping.
    Texture2D soldierTextures[5]      = {};
    bool      soldierTexturesLoaded   = false;

    // Civilian rig (data/models/downloaded/ClothedSoldier_JToastie.glb) —
    // stands in for Mother/Leyla in Act I/II/V's interior/boulevard/reunion
    // cutscenes (see CutsceneActor::civilian) so they don't read as soldiers.
    // Unlike soldierModel, its materials use flat baseColorFactor values
    // (jacket/vest/pants/skin all different colours, no textures at all), so
    // it's drawn with its own per-mesh material colour rather than the tint-
    // override scheme Enemy::DrawWithModel uses for the shared military rig.
    // Its single "mixamo.com" clip is an idle loop (~6.9s), not a walk cycle
    // — GPU-skinned via its own shader instance so actors stand in that idle
    // pose instead of the raw (T-pose) bind pose.
    Model  civilianModel     = {};
    bool   civilianLoaded    = false;
    Shader civilianSkin      = {};
    bool   civilianSkinOk    = false;
    ModelAnimation* civilianAnims     = nullptr;
    int             civilianAnimCount = 0;
    float           civilianAnimTimer = 0.f;
    int             civilianAnimFrame = 0;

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
