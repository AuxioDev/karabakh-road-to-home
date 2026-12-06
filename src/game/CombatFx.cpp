#include "game/CombatFx.h"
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
}

void CombatFx::EnemyShot(Vector3 from, Vector3 to) {
    Vector3 d   = Vector3Subtract(to, from);
    float   len = Vector3Length(d);
    if (len < 0.01f) return;
    tracers.push_back({ from, Vector3Scale(d, 1.f / len), len, 0.f });
    flashes.push_back({ from, 0.f });
}

void CombatFx::Update(float dt) {
    for (auto& t : tracers) t.age += dt;
    for (auto& f : flashes) f.age += dt;
    tracers.erase(std::remove_if(tracers.begin(), tracers.end(), [](const Tracer& t) {
        return t.age * kTracerSpeed > t.length + kTracerLength; }), tracers.end());
    flashes.erase(std::remove_if(flashes.begin(), flashes.end(), [](const Flash& f) {
        return f.age > kFlashTime; }), flashes.end());
}

void CombatFx::Draw() const {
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
        DrawSphereEx(f.pos, 0.10f * (0.5f + k), 6, 8, { 255, 244, 190, 255 });
        DrawSphereEx(f.pos, 0.20f * (0.5f + k), 6, 8, { 255, 190, 80, 90 });
    }
}
