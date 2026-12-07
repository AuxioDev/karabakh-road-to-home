#include "game/CharacterModel.h"
#include "game/Cutscene.h"
#include "game/Enemy.h"
#include "game/WorldArt.h"
#include "raymath.h"
#include <cmath>
#include <cstring>

static constexpr float kFrameTime = 0.017f;   // raylib resamples glTF clips at this step

static Matrix ToMatrix(const Transform& t) {
    return MatrixMultiply(QuaternionToMatrix(t.rotation),
                          MatrixTranslate(t.translation.x, t.translation.y, t.translation.z));
}

bool CharacterModel::Load(const char* path, Shader shader) {
    if (!FileExists(path)) { TraceLog(LOG_WARNING, "CHARACTER: %s missing", path); return false; }
    model = LoadModel(path);
    anims = LoadModelAnimations(path, &animCount);
    loaded = model.meshCount > 0 && model.boneCount > 0 && animCount > 0
          && IsModelAnimationValid(model, anims[0]);
    if (!loaded) { TraceLog(LOG_WARNING, "CHARACTER: %s is not usable", path); return false; }
    for (int i = 0; i < model.materialCount; i++) model.materials[i].shader = shader;
    invBind.clear();
    for (int b = 0; b < model.boneCount; b++) invBind.push_back(MatrixInvert(ToMatrix(model.bindPose[b])));
    return true;
}

void CharacterModel::Unload() {
    if (anims)                UnloadModelAnimations(anims, animCount);
    if (model.meshCount > 0)  UnloadModel(model);
    *this = CharacterModel{};
}

int CharacterModel::FindClip(const char* name) const {
    for (int i = 0; i < animCount; i++)
        if (!strcmp(anims[i].name, name)) return i;
    return -1;
}

float CharacterModel::ClipLength(int clip) const {
    return clip < 0 || clip >= animCount ? 0.f : (anims[clip].frameCount - 1) * kFrameTime;
}

void CharacterModel::Play(CharacterAnim& a, const char* clip, bool loop, float fade) const {
    int c = FindClip(clip);
    if (c < 0 || c == a.clip) return;
    a.prevClip = a.clip;
    a.prevTime = a.time;
    a.fade     = a.clip < 0 || fade <= 0.f ? 1.f : 0.f;
    a.fadeTime = fade;
    a.clip     = c;
    a.time     = 0.f;
    a.loop     = loop;
}

void CharacterModel::Restart(CharacterAnim& a, const char* clip, float fade) const {
    int c = FindClip(clip);
    if (c < 0) return;
    if (a.clip == c) { a.time = 0.f; return; }
    Play(a, clip, false, fade);
}

void CharacterModel::Advance(CharacterAnim& a, float dt, float rate) const {
    a.time += dt * rate;
    float len = ClipLength(a.clip);
    if (a.loop && len > 0.f) a.time = fmodf(a.time, len);
    if (a.fade < 1.f) {
        a.prevTime += dt;
        a.fade      = fminf(1.f, a.fade + dt / fmaxf(a.fadeTime, 0.001f));
    }
}

bool CharacterModel::Finished(const CharacterAnim& a) const {
    return !a.loop && a.time >= ClipLength(a.clip);
}

int CharacterModel::FindBone(const char* name) const {
    for (int i = 0; i < model.boneCount; i++)
        if (!strcmp(model.bones[i].name, name)) return i;
    return -1;
}

Transform CharacterModel::Sample(int clip, float time, bool loop, int bone) const {
    if (clip < 0 || clip >= animCount) return model.bindPose[bone];
    const ModelAnimation& an = anims[clip];
    float f    = fmaxf(0.f, time) / kFrameTime;
    int   last = an.frameCount - 1;
    if (loop && last > 0) f = fmodf(f, (float)last);
    f = fminf(f, (float)last);
    int   i = (int)f, j = i < last ? i + 1 : last;
    const Transform& p = an.framePoses[i][bone];
    const Transform& q = an.framePoses[j][bone];
    Transform t = p;
    t.translation = Vector3Lerp(p.translation, q.translation, f - i);
    t.rotation    = QuaternionNlerp(p.rotation, Vector4DotProduct(p.rotation, q.rotation) < 0.f
                                    ? QuaternionScale(q.rotation, -1.f) : q.rotation, f - i);
    return t;
}

Transform CharacterModel::BonePose(const CharacterAnim& a, int bone) const {
    Transform t = Sample(a.clip, a.time, a.loop, bone);
    if (a.fade < 1.f && a.prevClip >= 0) {
        Transform p = Sample(a.prevClip, a.prevTime, true, bone);
        float     k = a.fade * a.fade * (3.f - 2.f * a.fade);
        t.translation = Vector3Lerp(p.translation, t.translation, k);
        t.rotation    = QuaternionSlerp(p.rotation, t.rotation, k);
    }
    return t;
}

Vector3 CharacterModel::SkinPoint(const CharacterAnim& a, int bone, Vector3 p) const {
    if (bone < 0) return p;
    return Vector3Transform(Vector3Transform(p, invBind[bone]), ToMatrix(BonePose(a, bone)));
}

void CharacterModel::Draw(const CharacterAnim& a, Matrix transform, const Texture2D* texture) const {
    if (!loaded) return;
    Matrix* first = nullptr;
    for (int m = 0; m < model.meshCount; m++) {
        Matrix* out = model.meshes[m].boneMatrices;
        if (!out) continue;
        if (first) { memcpy(out, first, sizeof(Matrix) * model.boneCount); continue; }
        for (int b = 0; b < model.boneCount; b++)
            out[b] = MatrixMultiply(invBind[b], ToMatrix(BonePose(a, b)));
        first = out;
    }
    for (int m = 0; m < model.meshCount; m++) {
        Material    mat  = model.materials[model.meshMaterial[m]];   // .maps is shared: put it back
        Texture2D   keep = mat.maps[MATERIAL_MAP_DIFFUSE].texture;
        if (texture) mat.maps[MATERIAL_MAP_DIFFUSE].texture = *texture;
        DrawMesh(model.meshes[m], mat, transform);
        mat.maps[MATERIAL_MAP_DIFFUSE].texture = keep;
    }
}

namespace Characters {

namespace {
    CharacterModel soldier, mother, leyla;
    Model     rifle = {};
    Texture2D looks[2] = {};
    int       handBone = -1, headBone = -1, hipBone = -1;

    // Rifle (origin at its grip, +Z muzzle, +Y up) in the right hand's frame;
    // printed by bake_gltf.py when the clips are baked.
    Matrix RifleInHand() {
        return MatrixMultiply(QuaternionToMatrix({ -0.5147f, 0.361f, 0.5454f, 0.5544f }),
                              MatrixTranslate(0.0004f, 0.0902f, -0.0093f));
    }
    const Vector3 kRifleMuzzle = { 0.f, 0.089f, 0.63f };

    Matrix RifleWorld(const CharacterAnim& a, Matrix place) {
        return MatrixMultiply(MatrixMultiply(RifleInHand(), ToMatrix(soldier.BonePose(a, handBone))), place);
    }
}

void Load() {
    Unload();
    soldier.Load("data/models/characters/soldier.glb", WorldArt::SkinShader());
    mother.Load("data/models/characters/mother.glb", WorldArt::SkinShader());
    leyla.Load("data/models/characters/leyla.glb", WorldArt::SkinShader());
    looks[(int)Look::ALLY]  = LoadTexture("data/models/characters/soldier_ally.png");
    looks[(int)Look::ENEMY] = LoadTexture("data/models/characters/soldier_enemy.png");
    rifle = WorldArt::LoadLit("data/models/weapons/akm_world.glb");
    handBone = soldier.FindBone("DEF-hand.R");
    headBone = soldier.FindBone("DEF-head");
    hipBone  = soldier.FindBone("DEF-pelvis");
}

void Unload() {
    soldier.Unload();
    mother.Unload();
    leyla.Unload();
    for (Texture2D& t : looks) { if (t.id) UnloadTexture(t); t = {}; }
    if (rifle.meshCount > 0) UnloadModel(rifle);
    rifle = {};
}

const CharacterModel& Soldier() { return soldier; }

Matrix Place(Vector3 pos, float yawDeg) {
    return MatrixMultiply(MatrixRotateY(yawDeg * DEG2RAD), MatrixTranslate(pos.x, pos.y, pos.z));
}

void DrawSoldier(const CharacterAnim& a, Vector3 pos, float yawDeg, Look look, bool withRifle) {
    if (!soldier.Ready()) return;
    Matrix           place = Place(pos, yawDeg);
    const Texture2D& tex   = looks[(int)look];
    soldier.Draw(a, place, tex.id ? &tex : nullptr);
    if (!withRifle || handBone < 0) return;
    Matrix x = RifleWorld(a, place);
    for (int m = 0; m < rifle.meshCount; m++)
        DrawMesh(rifle.meshes[m], rifle.materials[rifle.meshMaterial[m]], x);
}

Vector3 SoldierMuzzle(const CharacterAnim& a, Vector3 pos, float yawDeg) {
    if (!soldier.Ready() || handBone < 0) return { pos.x, pos.y + 1.5f, pos.z };
    return Vector3Transform(kRifleMuzzle, RifleWorld(a, Place(pos, yawDeg)));
}

void MoveSoldier(CharacterAnim& a, float speed, bool aiming, float dt) {
    float rate = 1.f;
    if (speed < 0.3f) {
        soldier.Play(a, aiming ? "Aim" : "Idle", true, 0.2f);
    } else if (speed < 2.8f) {
        soldier.Play(a, aiming ? "WalkAim" : "Walk", true, 0.2f);
        rate = Clamp(speed / 1.7f, 0.6f, 1.5f);      // the clip strides at about 1.7 m/s
    } else {
        soldier.Play(a, aiming ? "RunAim" : "Run", true, 0.2f);
        rate = Clamp(speed / 3.6f, 0.8f, 1.5f);
    }
    soldier.Advance(a, dt, rate);
}

void UpdateEnemy(Enemy& e, float dt) {
    if (!soldier.Ready()) return;
    CharacterAnim& a = e.anim;

    float dx = e.position.x - e.animPos.x, dz = e.position.z - e.animPos.z;
    float speed = dt > 0.f && a.clip >= 0 ? sqrtf(dx * dx + dz * dz) / dt : 0.f;
    e.animPos = e.position;
    e.animSpeed = Lerp(e.animSpeed, fminf(speed, 8.f), Clamp(dt * 12.f, 0.f, 1.f));

    if (!e.IsAlive()) {
        soldier.Play(a, e.deathFallSign > 0.f ? "Death" : "Death2", false, 0.1f);
        soldier.Advance(a, dt, e.deathFallSign > 0.f ? 1.4f : 1.f);
        return;
    }

    if (e.hp < e.animHp) e.flinchTimer = 0.3f;
    e.animHp = e.hp;
    if (e.shotsFired > 0) e.shootTimer = 0.25f;
    e.flinchTimer -= dt;
    e.shootTimer  -= dt;

    bool hunting = e.state != EnemyState::PATROL;
    if (e.flinchTimer > 0.f) {
        soldier.Play(a, "Hit", false, 0.06f);
        soldier.Advance(a, dt);
    } else if (e.shootTimer > 0.f && e.animSpeed < 0.5f) {
        if (e.shotsFired > 0) soldier.Restart(a, "Shoot", 0.05f);
        soldier.Advance(a, dt);
    } else {
        // Searching on the run the rifle is carried across the chest.
        bool aiming = hunting && !(e.state == EnemyState::SEARCH && e.animSpeed > 2.8f);
        MoveSoldier(a, e.animSpeed, aiming, dt);
    }

    Vector3 head = soldier.BonePose(a, headBone).translation;
    e.headCenter = { head.x, head.y + 0.10f, head.z + 0.04f };
    e.hipCenter  = soldier.BonePose(a, hipBone).translation;
}

void DrawEnemy(const Enemy& e) {
    if (soldier.Ready()) DrawSoldier(e.anim, e.position, e.yaw, Look::ENEMY);
    else                 e.Draw();
}

void DrawActor(const char* scene, int index, const CutsceneActor& actor, float time) {
    CharacterAnim a;
    if (actor.civilian) {
        bool isLeyla = !strcmp(scene, "act2_boulevard") || (!strcmp(scene, "act5_reunion") && index == 1);
        const CharacterModel& m = isLeyla ? leyla : mother;
        a.clip = m.FindClip("Idle");
        a.time = time;
        m.Draw(a, Place(actor.position, actor.yawDeg));
        return;
    }
    if (actor.dead) {
        // The clip falls backwards from where the soldier stood: put the chest
        // at the actor's position, the body lying across the scene's view.
        float   yaw  = actor.yawDeg + 50.f, yr = yaw * DEG2RAD;
        Vector3 feet = Vector3Add(actor.position, { sinf(yr), 0.f, cosf(yr) });
        a.clip = soldier.FindClip("Death");
        a.time = 100.f;
        a.loop = false;
        DrawSoldier(a, feet, yaw, Look::ALLY, false);
        return;
    }
    a.clip = soldier.FindClip(!strcmp(scene, "act3_truck") ? "Sit" : "Talk");
    a.time = time + index * 1.1f;
    DrawSoldier(a, actor.position, actor.yawDeg, Look::ALLY, false);
}

} // namespace Characters
