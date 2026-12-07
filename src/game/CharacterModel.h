#pragma once
#include "raylib.h"
#include "game/CharacterAnim.h"
#include <vector>

struct CutsceneActor;
struct Enemy;

// A skinned model with its clips. One model serves any number of characters:
// each has its own CharacterAnim, and the pose is set right before it is drawn.
// Files come from tools/assets/bake_gltf.py: metres, feet at y=0, facing +Z
// (yaw 0), unit joint scale. Other GLBs may not animate correctly here.
class CharacterModel {
public:
    bool Load(const char* path, Shader shader);
    void Unload();
    bool Ready() const { return loaded; }

    // -1 / false if the model has no such clip.
    int   FindClip(const char* name) const;
    float ClipLength(int clip) const;

    // Starts a clip with a cross-fade; does nothing if it is already playing.
    void  Play(CharacterAnim& a, const char* clip, bool loop = true, float fade = 0.15f) const;
    void  Restart(CharacterAnim& a, const char* clip, float fade = 0.05f) const;   // from the first frame, once
    void  Advance(CharacterAnim& a, float dt, float rate = 1.f) const;
    bool  Finished(const CharacterAnim& a) const;   // a non-looping clip at its end

    int       FindBone(const char* name) const;
    Transform BonePose(const CharacterAnim& a, int bone) const;       // model space
    // Follows a bone: takes a bind-pose point to where it is now (model space).
    Vector3   SkinPoint(const CharacterAnim& a, int bone, Vector3 bindPoint) const;

    // texture: replaces every material's base texture (uniform variants).
    void  Draw(const CharacterAnim& a, Matrix transform, const Texture2D* texture = nullptr) const;

private:
    Model             model  = {};
    ModelAnimation*   anims  = nullptr;
    int               animCount = 0;
    bool              loaded = false;
    std::vector<Matrix> invBind;

    Transform Sample(int clip, float time, bool loop, int bone) const;
};

// The cast, shared by the battle and the cutscenes.
namespace Characters {
    enum class Look { ALLY, ENEMY };

    void Load();
    void Unload();

    const CharacterModel& Soldier();   // Idle Aim Shoot Walk WalkAim Run RunAim Sprint StrafeLeft StrafeRight RunBack
                                       // CrouchIdle CrouchWalk Hit Death Death2; without a rifle: Talk IdleNoGun
                                       // WalkNoGun Kneel Sit
    Matrix  Place(Vector3 pos, float yawDeg);
    void    DrawSoldier(const CharacterAnim& a, Vector3 pos, float yawDeg, Look look, bool rifle = true);
    Vector3 SoldierMuzzle(const CharacterAnim& a, Vector3 pos, float yawDeg);   // rifle tip, world

    // A walk or run clip to match a soldier's ground speed, or standing.
    void    MoveSoldier(CharacterAnim& a, float speed, bool aiming, float dt);

    // Picks and advances the clip from the AI state; moves the hit zones with the body.
    void UpdateEnemy(Enemy& e, float dt);
    void DrawEnemy(const Enemy& e);

    void DrawActor(const char* sceneId, int index, const CutsceneActor& actor, float time);
}
