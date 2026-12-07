#include "game/CombatFx.h"
#include "game/WorldArt.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>

// Slower than a real round (~900 m/s) so that it is on screen for a few frames.
static constexpr float kTracerSpeed  = 260.f;
static constexpr float kTracerLength = 7.f;
static constexpr float kFlashTime    = 0.07f;

void CombatFx::Reset() {
    tracers.clear();
    flashes.clear();
    puffs.clear();
}

void CombatFx::EnemyShot(Vector3 from, Vector3 to) {
    Vector3 d   = Vector3Subtract(to, from);
    float   len = Vector3Length(d);
    if (len < 0.01f) return;
    tracers.push_back({ from, Vector3Scale(d, 1.f / len), len, 0.f });
    flashes.push_back({ from, 0.f });
}

static float Rand(float lo, float hi) {
    return lo + (hi - lo) * (float)GetRandomValue(0, 10000) / 10000.f;
}

void CombatFx::Impact(Vector3 point, Vector3 normal) {
    for (int i = 0; i < 6; i++) {
        Puff p;
        p.pos  = Vector3Add(point, Vector3Scale(normal, 0.05f));
        p.vel  = Vector3Add(Vector3Scale(normal, Rand(0.6f, 2.2f)),
                            { Rand(-0.5f, 0.5f), Rand(0.f, 0.6f), Rand(-0.5f, 0.5f) });
        p.age  = 0.f;
        p.life = Rand(0.35f, 0.7f);
        p.size = Rand(0.03f, 0.07f);
        puffs.push_back(p);
    }
}

void CombatFx::Update(float dt) {
    for (auto& p : puffs) {
        p.age += dt;
        p.pos  = Vector3Add(p.pos, Vector3Scale(p.vel, dt));
        p.vel  = Vector3Scale(p.vel, expf(-4.f * dt));   // air drag
    }
    puffs.erase(std::remove_if(puffs.begin(), puffs.end(), [](const Puff& p) {
        return p.age > p.life; }), puffs.end());
    for (auto& t : tracers) t.age += dt;
    for (auto& f : flashes) f.age += dt;
    tracers.erase(std::remove_if(tracers.begin(), tracers.end(), [](const Tracer& t) {
        return t.age * kTracerSpeed > t.length + kTracerLength; }), tracers.end());
    flashes.erase(std::remove_if(flashes.begin(), flashes.end(), [](const Flash& f) {
        return f.age > kFlashTime; }), flashes.end());
}

void CombatFx::Draw(const Camera3D& cam) const {
    for (const auto& p : puffs) {
        float t = p.age / p.life;
        DrawSphereEx(p.pos, p.size * (1.f + 1.5f * t), 4, 6,
                     { 158, 140, 110, (unsigned char)(150.f * (1.f - t)) });
    }
    for (const auto& t : tracers) {
        float head = fminf(t.age * kTracerSpeed, t.length);
        float tail = fmaxf(t.age * kTracerSpeed - kTracerLength, 0.f);
        if (tail >= head) continue;
        Vector3 a = Vector3Add(t.from, Vector3Scale(t.dir, tail));
        Vector3 b = Vector3Add(t.from, Vector3Scale(t.dir, head));
        DrawCylinderEx(a, b, 0.004f, 0.012f, 5, { 255, 216, 130, 230 });
        DrawLine3D(a, b, { 255, 216, 130, 230 });   // keeps it visible far away
    }
    for (const auto& f : flashes) {
        float k = 1.f - f.age / kFlashTime;
        WorldArt::DrawGlow(cam, f.pos, 0.5f * (0.5f + k), { 255, 140, 50, 170 });
        WorldArt::DrawGlow(cam, f.pos, 0.22f * (0.5f + k), { 255, 240, 200, 255 });
    }
}
