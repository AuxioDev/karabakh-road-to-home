#include "game/Enemy.h"
#include "game/Level.h"
#include "raymath.h"
#include <cmath>

// Scale factor for UniSexGuyScaled.fbx / Soldier.glb.
// Set to 0.01f if the model was exported in centimetres.
static constexpr float kSoldierScale = 1.f;

static float Rand(float lo, float hi) {
    return lo + (hi - lo) * (float)GetRandomValue(0, 10000) / 10000.f;
}

void Enemy::Init(Vector3 pos, float startYaw, std::vector<Vector3> wps) {
    *this      = Enemy{};
    position   = pos;
    yaw        = startYaw;
    waypoints  = wps;
    senseTimer = Rand(0.f, kSenseInterval);   // spread the sight rays over frames
}

HitZone Enemy::HitTest(Ray ray, float& distance) const {
    // Into body space: x = the body's side, z = its facing.
    float yr = DEG2RAD * yaw, c = cosf(yr), s = sinf(yr);
    auto  turn = [&](Vector3 v) { return Vector3{ v.x * c - v.z * s, v.y, v.x * s + v.z * c }; };
    Ray   local = { turn(Vector3Subtract(ray.position, position)), turn(ray.direction) };

    struct Part { HitZone zone; BoundingBox box; };
    static const Part kParts[] = {
        { HitZone::HEAD,  { { -0.13f, 1.56f, -0.15f }, {  0.13f, 1.86f, 0.17f } } },
        { HitZone::TORSO, { { -0.23f, 0.85f, -0.17f }, {  0.23f, 1.56f, 0.20f } } },
        { HitZone::LIMB,  { { -0.40f, 0.85f, -0.20f }, { -0.23f, 1.50f, 0.35f } } },   // arms
        { HitZone::LIMB,  { {  0.23f, 0.85f, -0.20f }, {  0.40f, 1.50f, 0.35f } } },
        { HitZone::LIMB,  { { -0.24f, 0.00f, -0.25f }, {  0.24f, 0.85f, 0.25f } } },   // legs
    };
    HitZone best = HitZone::NONE;
    distance = 1e9f;
    for (const auto& p : kParts) {
        RayCollision hit = GetRayCollisionBox(local, p.box);
        if (!hit.hit) continue;
        distance = fminf(distance, hit.distance);
        // A bullet through an arm into the chest is a chest hit: the list is
        // ordered by how much the part matters.
        if (best == HitZone::NONE) best = p.zone;
    }
    return best;
}

Vector3 Enemy::Muzzle() const {
    float yr = DEG2RAD * yaw;
    return { position.x + sinf(yr) * 0.7f, position.y + 1.35f, position.z + cosf(yr) * 0.7f };
}

// Cheapest test first: distance, view cone, then rays to the head and chest.
bool Enemy::Perceive(const EnemyTarget& target, const Level& level) const {
    bool    aware = state != EnemyState::PATROL;
    Vector3 to    = Vector3Subtract(target.chest, Eye());
    float   dist  = Vector3Length(to);
    if (dist > (aware ? attackRange : sightRange)) return false;

    if (dist > kNoticeRange) {
        float diff = RAD2DEG * atan2f(to.x, to.z) - yaw;
        while (diff >  180.f) diff -= 360.f;
        while (diff < -180.f) diff += 360.f;
        if (fabsf(diff) > (aware ? kAlertHalfAngle : kViewHalfAngle)) return false;
    }
    return level.LineClear(Eye(), target.eye) || level.LineClear(Eye(), target.chest);
}

void Enemy::EnterState(EnemyState next) {
    state      = next;
    stateTime  = 0.f;
    bestDist   = 1e9f;
    stuckTimer = 0.f;
    switch (next) {
        case EnemyState::ALERT:
            reactTimer = kReactionTime;
            break;
        case EnemyState::ATTACK:
            unseenTime = 0.f;
            burstLeft  = kBurstShots;
            shotTimer  = 0.f;
            break;
        case EnemyState::SEARCH:
            burstLeft   = 0;
            searchTimer = kSearchTimeout;
            lookTimer   = kLookAroundTime;
            break;
        case EnemyState::PATROL:
            warningBurst = true;
            break;
        case EnemyState::DEAD:
            break;
    }
}

void Enemy::Alert(Vector3 source) {
    switch (state) {
        case EnemyState::PATROL:
            lastKnown = source;
            EnterState(EnemyState::ALERT);
            break;
        case EnemyState::ALERT:
            lastKnown = source;
            break;
        case EnemyState::SEARCH:
            lastKnown   = source;
            searchTimer = kSearchTimeout;
            lookTimer   = kLookAroundTime;
            bestDist    = 1e9f;
            break;
        case EnemyState::ATTACK:   // already knows better
        case EnemyState::DEAD:
            break;
    }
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

static bool InsideBox(const BoundingBox& b, float x, float z, float r) {
    return x > b.min.x - r && x < b.max.x + r && z > b.min.z - r && z < b.max.z + r;
}

bool Enemy::MoveToward(Vector3 goal, float speed, float dt, const Level& level) {
    float dx = goal.x - position.x, dz = goal.z - position.z;
    float dist = sqrtf(dx * dx + dz * dz);
    if (dist < fmaxf(0.4f, speed * dt)) return true;

    if (dist < bestDist - 0.3f) { bestDist = dist; stuckTimer = 0.f; }
    else                        stuckTimer += dt;
    // Going around the widest cover takes ~3 s without getting closer.
    if (stuckTimer > 5.f) return true;

    // Straight ahead if clear, otherwise the smallest clear turn to the side
    // used last time; the other side only if that one is shut (no dithering).
    auto blocked = [&](float angle) {
        for (float ahead : { 0.3f, 0.6f, 0.9f }) {
            float reach = fminf(ahead, dist);
            float x = position.x + sinf(angle) * reach;
            float z = position.z + cosf(angle) * reach;
            for (const auto& box : level.Colliders())
                if (InsideBox(box, x, z, kRadius + 0.05f)) return true;
        }
        return false;
    };
    float base = atan2f(dx, dz);
    float pick = base;
    if (blocked(base)) {
        bool found = false;
        for (float side : { avoidSide, -avoidSide }) {
            for (float turn : { 30.f, 60.f, 90.f, 120.f, 150.f }) {
                float a = base + side * turn * DEG2RAD;
                if (blocked(a)) continue;
                pick      = a;
                avoidSide = side;
                found     = true;
                break;
            }
            if (found) break;
        }
    }
    position.x += sinf(pick) * speed * dt;
    position.z += cosf(pick) * speed * dt;

    // Hard guarantee: never inside a collider, never off the playfield.
    for (const auto& box : level.Colliders()) {
        if (!InsideBox(box, position.x, position.z, kRadius)) continue;
        float cx = (box.min.x + box.max.x) * 0.5f, cz = (box.min.z + box.max.z) * 0.5f;
        float ox = (box.max.x - box.min.x) * 0.5f + kRadius - fabsf(position.x - cx);
        float oz = (box.max.z - box.min.z) * 0.5f + kRadius - fabsf(position.z - cz);
        if (ox < oz) position.x += (position.x < cx ? -ox : ox);
        else         position.z += (position.z < cz ? -oz : oz);
    }
    float lim  = level.Extent() - 1.f;
    position.x = Clamp(position.x, -lim, lim);
    position.z = Clamp(position.z, -lim, lim);

    FaceToward({ position.x + sinf(pick), position.y, position.z + cosf(pick) }, dt);
    return false;
}

void Enemy::UpdateFire(float dt) {
    if (burstLeft <= 0) {
        pauseTimer -= dt;
        if (pauseTimer > 0.f) return;
        burstLeft = kBurstShots;
        shotTimer = 0.f;
    }
    shotTimer -= dt;
    while (burstLeft > 0 && shotTimer <= 0.f) {
        shotsFired++;
        burstLeft--;
        shotTimer += 1.f / kBurstRate;
    }
    // Covering fire (no token) is sparser than aimed fire.
    if (burstLeft <= 0) pauseTimer = Rand(kPauseMin, kPauseMax) * (hasToken ? 1.f : 2.f);
}

void Enemy::Update(float dt, const EnemyTarget& target, const Level& level) {
    shotsFired = 0;
    if (state == EnemyState::DEAD) {
        deathTimer += dt;   // drives the fall animation in DrawWithModel
        return;
    }

    stateTime  += dt;
    senseTimer -= dt;
    if (senseTimer <= 0.f) {
        senseTimer += kSenseInterval;
        canSee = Perceive(target, level);
    }
    if (canSee) lastKnown = target.chest;

    switch (state) {
        case EnemyState::PATROL: {
            if (canSee) { EnterState(EnemyState::ALERT); break; }
            if (waypoints.empty()) break;
            if (MoveToward(waypoints[wpIdx], moveSpeed, dt, level)) {
                wpIdx      = (wpIdx + 1) % (int)waypoints.size();
                bestDist   = 1e9f;
                stuckTimer = 0.f;
            }
            break;
        }

        case EnemyState::ALERT: {
            FaceToward(lastKnown, dt);
            reactTimer -= dt;
            if (reactTimer <= 0.f)
                EnterState(canSee ? EnemyState::ATTACK : EnemyState::SEARCH);
            break;
        }

        case EnemyState::ATTACK: {
            FaceToward(lastKnown, dt);
            unseenTime = canSee ? 0.f : unseenTime + dt;
            if (unseenTime > kLoseSightTime) { EnterState(EnemyState::SEARCH); break; }
            UpdateFire(dt);
            break;
        }

        case EnemyState::SEARCH: {
            if (canSee && stateTime >= kMinSearchTime) { EnterState(EnemyState::ALERT); break; }
            searchTimer -= dt;
            if (lookTimer < kLookAroundTime || MoveToward(lastKnown, searchSpeed, dt, level)) {
                lookTimer -= dt;          // arrived: sweep the area, then give up
                yaw       += 70.f * dt;
            }
            if (lookTimer <= 0.f || searchTimer <= 0.f) EnterState(EnemyState::PATROL);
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
        shotsFired    = 0;
        hasToken      = false;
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
        // Fall in the body's own frame first, then turn it to its yaw.
        matRot  = MatrixMultiply(MatrixRotate({ deathFallSign, 0.f, 0.f }, eased * 90.f * DEG2RAD),
                                 MatrixRotate({ 0.f, 1.f, 0.f }, yaw * DEG2RAD));
        tint    = ColorLerp({ 220, 210, 185, 255 }, { 60, 60, 60, 180 }, eased);
    } else {
        // The model faces +Z, which is yaw 0 here: rotate by yaw as is.
        drawPos = position;
        matRot  = MatrixRotate({ 0.f, 1.f, 0.f }, yaw * DEG2RAD);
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
