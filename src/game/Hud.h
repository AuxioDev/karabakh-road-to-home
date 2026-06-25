#pragma once
#include "raylib.h"
#include <string>

class Hud {
public:
    void Draw(int W, int H,
              float hp, float maxHp,
              int ammo, int ammoReserve,
              bool reloading, float reloadProgress,
              const std::string& objective,
              Font warFont, bool fontLoaded) const;

private:
    void DrawCrosshair(int cx, int cy) const;
    void DrawHealthBar(int x, int y, int w, int h,
                       float hp, float maxHp) const;
};
