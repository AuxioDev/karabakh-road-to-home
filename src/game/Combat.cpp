#include "game/Combat.h"

namespace Combat {

BulletHit TraceBullet(Ray ray, float range, const Level& level,
                      const std::vector<Enemy>& enemies) {
    BulletHit    out;
    RayCollision world = level.Raycast(ray, range);
    if (world.hit) {
        out.hit      = true;
        out.distance = world.distance;
        out.point    = world.point;
        out.normal   = world.normal;
    }

    float closest = world.hit ? world.distance : range;
    for (int i = 0; i < (int)enemies.size(); i++) {
        if (!enemies[i].IsAlive()) continue;
        RayCollision hit = GetRayCollisionBox(ray, enemies[i].GetBounds());
        if (hit.hit && hit.distance < closest) {
            closest      = hit.distance;
            out.hit      = true;
            out.distance = hit.distance;
            out.point    = hit.point;
            out.normal   = hit.normal;
            out.enemy    = i;
        }
    }
    return out;
}

} // namespace Combat
