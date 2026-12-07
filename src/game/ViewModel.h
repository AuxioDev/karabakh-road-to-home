#pragma once
#include "raylib.h"
#include "game/CharacterModel.h"

struct Weapon;

// The first-person rifle with hands. Only reads the weapon's state.
class ViewModel {
public:
    void Load();
    void Unload();
    // Between BeginMode3D and EndMode3D, depth test on: the shader keeps the gun in front of the world.
    void Draw(const Weapon& w, const Camera3D& cam, float adsAmount, float playerBob) const;

    static float Fov(float adsAmount);

private:
    CharacterModel model;
    int            rootBone = -1;
};
