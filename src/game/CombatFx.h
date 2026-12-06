#pragma once
#include "raylib.h"
#include <vector>

// Short-lived combat visuals: enemy tracers and muzzle flashes, so the player
// can tell where fire comes from. Same primitive look as Particles.
class CombatFx {
public:
    void Reset();
    void EnemyShot(Vector3 from, Vector3 to);
    void Update(float dt);
    void Draw() const;   // inside BeginMode3D

private:
    struct Tracer { Vector3 from, dir; float length, age; };
    struct Flash  { Vector3 pos; float age; };

    std::vector<Tracer> tracers;
    std::vector<Flash>  flashes;
};
