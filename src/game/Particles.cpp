#include "game/Particles.h"
#include "raymath.h"

static float RandRange(float lo, float hi) {
    return lo + (hi - lo) * (float)GetRandomValue(0, 10000) / 10000.f;
}

void ParticleEmitter::Reset(ParticleKind newKind, Vector3 newOrigin, int count) {
    kind   = newKind;
    origin = newOrigin;
    active = true;
    particles.assign(count, Particle{});
    for (auto& p : particles) {
        Respawn(p);
        // Stagger initial lifetimes so the whole pool doesn't spawn/reset in
        // lockstep — without this every steam wisp/rain streak would be
        // visibly synchronized on its first loop.
        p.life = RandRange(0.f, p.maxLife);
    }
}

void ParticleEmitter::Respawn(Particle& p) {
    switch (kind) {
        case ParticleKind::STEAM: {
            p.pos    = Vector3Add(origin, { RandRange(-0.03f, 0.03f), 0.f, RandRange(-0.03f, 0.03f) });
            p.vel    = { RandRange(-0.05f, 0.05f), RandRange(0.18f, 0.30f), RandRange(-0.05f, 0.05f) };
            p.maxLife = RandRange(1.4f, 2.4f);
            p.life    = p.maxLife;
            break;
        }
        case ParticleKind::RAIN: {
            p.pos     = Vector3Add(origin, { RandRange(-4.f, 4.f), RandRange(2.5f, 4.f), RandRange(-3.f, 3.f) });
            p.vel     = { 0.f, RandRange(-8.5f, -6.5f), RandRange(-0.3f, 0.3f) };
            p.maxLife = RandRange(0.5f, 0.9f);
            p.life    = p.maxLife;
            break;
        }
    }
}

void ParticleEmitter::Update(float dt) {
    if (!active) return;
    for (auto& p : particles) {
        p.pos  = Vector3Add(p.pos, Vector3Scale(p.vel, dt));
        p.life -= dt;
        if (p.life <= 0.f) Respawn(p);
    }
}

void ParticleEmitter::Draw() const {
    if (!active) return;
    for (const auto& p : particles) {
        float frac = 1.f - Clamp(p.life / p.maxLife, 0.f, 1.f);   // 0 = just spawned, 1 = about to die
        switch (kind) {
            case ParticleKind::STEAM: {
                float size  = 0.03f + frac * 0.05f;
                unsigned char a = (unsigned char)(70.f * (1.f - frac));
                DrawSphere(p.pos, size, { 225, 225, 222, a });
                break;
            }
            case ParticleKind::RAIN: {
                Vector3 tail = Vector3Add(p.pos, Vector3Scale(p.vel, 0.045f));
                DrawLine3D(p.pos, tail, { 170, 185, 205, 140 });
                break;
            }
        }
    }
}
