#pragma once
#include "raylib.h"
#include <vector>

// Minimal looping CPU particle system for the two atmospheric cues the script
// calls for that nothing in the project already provides: steam rising off
// the tea glass (Act I kitchen) and rain over the boulevard (Act II). Kept
// deliberately simple (spheres/lines, no textures) to match the primitive-
// blockout visual language already used for the indoor sets — see
// Game::DrawIndoorSet.
enum class ParticleKind { STEAM, RAIN };

struct Particle {
    Vector3 pos;
    Vector3 vel;
    float   life;      // seconds remaining
    float   maxLife;
};

class ParticleEmitter {
public:
    // (Re)seeds the whole pool at `origin` (world space) and starts it
    // looping immediately — call once when the owning cutscene scene loads.
    void Reset(ParticleKind newKind, Vector3 newOrigin, int count);
    void Update(float dt);
    void Draw() const;

private:
    void Respawn(Particle& p);

    ParticleKind kind   = ParticleKind::STEAM;
    Vector3      origin = {};
    bool         active = false;
    std::vector<Particle> particles;
};
