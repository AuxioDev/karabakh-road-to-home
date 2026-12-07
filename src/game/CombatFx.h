#pragma once
#include "raylib.h"
#include <vector>

// Short-lived combat visuals: enemy tracers and muzzle flashes, so the player
// can tell where fire comes from, and dust where bullets land.
// Same primitive look as Particles.
class CombatFx {
public:
    void Reset();
    void EnemyShot(Vector3 from, Vector3 to);
    void Impact(Vector3 point, Vector3 normal);
    void Update(float dt);
    void Draw(const Camera3D& cam) const;   // inside BeginMode3D

private:
    struct Tracer { Vector3 from, dir; float length, age; };
    struct Flash  { Vector3 pos; float age; };
    struct Puff   { Vector3 pos, vel; float age, life, size; };

    std::vector<Tracer> tracers;
    std::vector<Flash>  flashes;
    std::vector<Puff>   puffs;
};
