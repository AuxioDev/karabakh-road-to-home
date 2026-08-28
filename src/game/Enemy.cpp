#include "game/Enemy.h"
#include "raymath.h"
#include <cmath>

// Scale factor for UniSexGuyScaled.fbx / Soldier.glb.
// Set to 0.01f if the model was exported in centimetres.
static constexpr float kSoldierScale = 1.f;

void Enemy::Init(Vector3 pos, float startYaw, std::vector<Vector3> wps) {
    position         = pos;
    yaw              = startYaw;
    hp               = 100.f;
    state            = EnemyState::PATROL;
    alertTimer       = 0.f;
    attackCooldown   = 0.f;
    firedThisFrame   = false;
    waypoints        = wps;
    wpIdx            = 0;
}

BoundingBox Enemy::GetBounds() const {
    return {
        { position.x - 0.4f, position.y,        position.z - 0.4f },
        { position.x + 0.4f, position.y + 1.85f, position.z + 0.4f }
    };
}

bool Enemy::HasLOS(Vector3 playerPos,
                   const std::vector<BoundingBox>& colliders) const {
    Vector3 eye = { position.x, position.y + 1.5f, position.z };
    Vector3 dir = Vector3Subtract(playerPos, eye);
    float   d   = Vector3Length(dir);
    if (d < 0.001f) return true;
    dir = Vector3Scale(dir, 1.f / d);

    Ray ray = { eye, dir };
    for (const auto& box : colliders) {
        auto hit = GetRayCollisionBox(ray, box);
        if (hit.hit && hit.distance < d - 0.3f)
            return false;
    }
    return true;
}

void Enemy::FaceToward(Vector3 target, float dt) {
    float dx = target.x - position.x;
    float dz = target.z - position.z;
    float targetYaw = RAD2DEG * atan2f(dx, dz);
    float diff = targetYaw - yaw;
    while (diff >  180.f) diff -= 360.f;
    while (diff < -180.f) diff += 360.f;
    yaw += diff * Clamp(dt * 6.f, 0.f, 1.f);
}

void Enemy::Update(float dt, Vector3 playerPos,
                   const std::vector<BoundingBox>& levelColliders) {
    if (state == EnemyState::DEAD) {
        deathTimer += dt;   // drives the fall animation in DrawWithModel
        return;
    }
    firedThisFrame  = false;
    attackCooldown  = fmaxf(0.f, attackCooldown - dt);

    float dist   = Vector3Distance(position, playerPos);
    bool  canSee = (dist < detectionRange) && HasLOS(playerPos, levelColliders);

    switch (state) {
        case EnemyState::PATROL: {
            if (canSee) { state = EnemyState::ALERT; alertTimer = 0.4f; break; }
            if (waypoints.empty()) break;

            Vector3 wp  = waypoints[wpIdx];
            wp.y        = position.y;
            Vector3 dir = Vector3Subtract(wp, position);
            float   len = Vector3Length(dir);
            if (len < 0.4f) {
                wpIdx = (wpIdx + 1) % (int)waypoints.size();
            } else {
                position = Vector3Add(position,
                                      Vector3Scale(Vector3Scale(dir, 1.f/len),
                                                   moveSpeed * dt));
                FaceToward(wp, dt);
            }
            break;
        }

        case EnemyState::ALERT: {
            FaceToward(playerPos, dt);
            alertTimer -= dt;
            if (!canSee)          { state = EnemyState::PATROL; break; }
            if (alertTimer <= 0.f) state = EnemyState::ATTACK;
            break;
        }

        case EnemyState::ATTACK: {
            FaceToward(playerPos, dt);
            if (!canSee || dist > attackRange) {
                state      = EnemyState::ALERT;
                alertTimer = 1.5f;
                break;
            }
            if (attackCooldown <= 0.f) {
                attackCooldown = 1.4f;
                firedThisFrame = true;
            }
            break;
        }

        case EnemyState::DEAD: break;
    }
}

void Enemy::Draw() const {
    if (state == EnemyState::DEAD) {
        // Squash from standing height down to a low disc over kDeathFallTime,
        // matching the timing of the real model's fall in DrawWithModel.
        float t = Clamp(deathTimer / kDeathFallTime, 0.f, 1.f);
        float eased  = 1.f - (1.f - t) * (1.f - t);
        float height = Lerp(1.55f, 0.30f, eased);
        DrawCylinder({ position.x, position.y + height * 0.5f, position.z },
                     0.35f, 0.35f, height, 8, { 44, 50, 34, 200 });
        return;
    }

    Color bodyCol = (state == EnemyState::ATTACK) ? Color{ 148,  36,  18, 255 }
                  : (state == EnemyState::ALERT)  ? Color{ 148, 110,  18, 255 }
                  :                                  Color{  52,  66,  42, 255 };

    // Body
    DrawCylinder({ position.x, position.y, position.z },
                 0.32f, 0.28f, 1.55f, 8, bodyCol);
    // Head
    DrawSphere({ position.x, position.y + 1.75f, position.z },
               0.20f, { 160, 136, 100, 255 });
    // Facing indicator
    float   yr  = DEG2RAD * yaw;
    Vector3 fwd = { sinf(yr) * 0.9f, 0.f, cosf(yr) * 0.9f };
    DrawLine3D({ position.x, position.y + 1.5f, position.z },
               Vector3Add({ position.x, position.y + 1.5f, position.z }, fwd),
               { 220, 60, 10, 180 });
}

void Enemy::TakeDamage(float dmg) {
    if (state == EnemyState::DEAD) return;
    hp = fmaxf(0.f, hp - dmg);
    if (hp <= 0.f) {
        state         = EnemyState::DEAD;
        deathTimer    = 0.f;
        deathFallSign = (GetRandomValue(0, 1) == 0) ? -1.f : 1.f;
    }
}

void Enemy::DrawWithModel(const Model& m, const Color* tintOverride) const {
    Model& model = const_cast<Model&>(m);

    Vector3 drawPos;
    Matrix  matRot;
    Color   tint;
    if (state == EnemyState::DEAD) {
        // Procedural keel-over (see the field comment in Enemy.h for why this
        // isn't a bone animation): eases from standing into lying flat over
        // kDeathFallTime, settling slightly into the ground and fading to the
        // grey "dead" tint as it goes, rather than snapping there instantly.
        float t     = Clamp(deathTimer / kDeathFallTime, 0.f, 1.f);
        float eased = 1.f - (1.f - t) * (1.f - t);   // ease-out, like hitting the ground
        drawPos = { position.x, position.y + 0.15f * eased, position.z };
        matRot  = MatrixRotate({ deathFallSign, 0.f, 0.f }, eased * 90.f * DEG2RAD);
        tint    = ColorLerp({ 220, 210, 185, 255 }, { 60, 60, 60, 180 }, eased);
    } else {
        // Rotate model to face enemy yaw. Soldier model is exported facing +Z,
        // so we rotate around Y by (yaw + 180°) to align with our convention.
        drawPos = position;
        matRot  = MatrixRotate({ 0.f, 1.f, 0.f }, (yaw + 180.f) * DEG2RAD);
        tint    = (state == EnemyState::ATTACK) ? Color{ 200, 180, 160, 255 }
                : (state == EnemyState::ALERT)  ? Color{ 210, 195, 170, 255 }
                :                                  Color{ 220, 210, 185, 255 };
    }
    if (tintOverride) tint = *tintOverride;

    Matrix matScale = MatrixScale(kSoldierScale, kSoldierScale, kSoldierScale);
    Matrix matTrans = MatrixTranslate(drawPos.x, drawPos.y, drawPos.z);
    Matrix transform = MatrixMultiply(model.transform,
                        MatrixMultiply(MatrixMultiply(matScale, matRot), matTrans));

    // Draw mesh-by-mesh (mirrors what DrawModelEx does internally) instead of
    // one DrawModelEx call, so the weapon submeshes bundled into this rig
    // (materials 1 "default"/Glock and 2 "DefaultMaterial"/Knife+Shotgun+
    // Glock-internals — see Soldier.glb's material list) can be skipped: an
    // NPC isn't necessarily holding every weapon variant baked into the
    // shared skeleton. Indices are +1 vs. the glTF file's own material order
    // because raylib's loader prepends its own synthetic default material at
    // index 0 (confirmed via soldier_debug.txt — see Game.cpp's comment).
    for (int i = 0; i < model.meshCount; i++) {
        int mat = model.meshMaterial[i];
        if (mat == 1 || mat == 2) continue;
        Material material = model.materials[mat];
        material.maps[MATERIAL_MAP_DIFFUSE].color = tint;
        DrawMesh(model.meshes[i], material, transform);
    }
}
