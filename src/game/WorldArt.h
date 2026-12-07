#pragma once
#include "raylib.h"
#include <functional>

// Shaders, textures and static models of the world. Everything degrades to the
// plain procedural look when a file is missing or there is no window.
namespace WorldArt {
    void Load();
    void Unload();

    Shader SkinShader();
    Shader ViewModelShader();
    Model  LoadLit(const char* path);       // static model with the lit shader; the caller unloads it

    // Multiplies everything drawn with these shaders: night and indoor scenes.
    void SetLight(Vector3 tint);

    void DrawSky(Camera3D cam);             // first thing inside BeginMode3D
    void SetupTerrain(Model& terrain);      // detail textures over its colour map

    // Around immediate-mode geometry: light and fog.
    void BeginProps();
    void EndProps();

    enum class Tex { PLASTER, ROCK, COUNT };
    // Like DrawCube, with a texture repeating every tileMeters.
    void DrawBox(Vector3 center, Vector3 size, Tex tex, float tileMeters, Color tint = WHITE);

    enum class Prop { TRUCK, AMMO_BOX, CRATES, TV, TABLE, SOFA, COUNT };
    bool HasProp(Prop p);
    void DrawProp(Prop p, Vector3 floorPos, float yawDeg, float scale = 1.f, float rollDeg = 0.f);

    // Soft dark spot on the ground; groundAt gives the height, or pos.y if empty.
    void DrawShadow(Vector3 pos, float radiusX, float radiusZ,
                    const std::function<float(float, float)>& groundAt = nullptr);

    // Soft round glow facing the camera: muzzle flashes.
    void DrawGlow(Camera3D cam, Vector3 pos, float size, Color color);
}
