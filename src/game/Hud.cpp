#include "game/Hud.h"
#include "raymath.h"
#include <cstdio>

static void DText(Font f, bool fl, const char* t, float x, float y,
                  float fs, float sp, Color c) {
    if (fl) DrawTextEx(f, t, {x, y}, fs, sp, c);
    else    DrawText(t, (int)x, (int)y, (int)fs, c);
}
static float MText(Font f, bool fl, const char* t, float fs, float sp) {
    return fl ? MeasureTextEx(f, t, fs, sp).x : (float)MeasureText(t, (int)fs);
}

void Hud::DrawCrosshair(int cx, int cy, unsigned char alpha) const {
    int   gap = 5, len = 10;
    Color c   = { 210, 210, 210, alpha };
    Color dot = { 255, 255, 255, (unsigned char)(alpha > 10 ? alpha : 0) };
    DrawRectangle(cx - gap - len, cy - 1, len, 2, c);
    DrawRectangle(cx + gap,       cy - 1, len, 2, c);
    DrawRectangle(cx - 1, cy - gap - len, 2, len, c);
    DrawRectangle(cx - 1, cy + gap,       2, len, c);
    DrawRectangle(cx - 1, cy - 1, 3, 3, dot);
}

void Hud::DrawHealthBar(int x, int y, int w, int h,
                         float hp, float maxHp) const {
    float t    = Clamp(hp / maxHp, 0.f, 1.f);
    Color fill = t > 0.5f ? Color{  44, 184,  54, 220 }
               : t > 0.25f ? Color{ 210, 158,  18, 220 }
               :              Color{ 188,  24,  24, 220 };
    DrawRectangle(x, y, w, h, { 10, 12, 8, 180 });
    DrawRectangle(x, y, (int)(w * t), h, fill);
    DrawRectangleLines(x, y, w, h, { 70, 76, 58, 150 });
}

void Hud::Draw(int W, int H,
               float hp, float maxHp,
               int ammo, int ammoReserve,
               bool reloading, float reloadProgress,
               const std::string& objective,
               Font warFont, bool fontLoaded,
               float adsAmount) const {
    // Crosshair fades out as ADS comes in (iron sights replace it)
    unsigned char crosshairAlpha = (unsigned char)(190.f * (1.f - adsAmount));
    DrawCrosshair(W / 2, H / 2, crosshairAlpha);

    // Health (bottom-left)
    int barX = 28, barY = H - 54, barW = 220, barH = 12;
    DrawHealthBar(barX, barY, barW, barH, hp, maxHp);

    char hpBuf[16];
    snprintf(hpBuf, sizeof(hpBuf), "%.0f", hp);
    DText(warFont, fontLoaded, hpBuf,
          barX, barY - 24.f, 20.f, 1, { 175, 188, 155, 230 });

    // Ammo (bottom-right)
    char ammoBuf[40];
    if (reloading) {
        snprintf(ammoBuf, sizeof(ammoBuf), "RELOADING %d%%",
                 (int)(reloadProgress * 100.f));
    } else {
        snprintf(ammoBuf, sizeof(ammoBuf), "%d / %d", ammo, ammoReserve);
    }
    float afs = 24.f;
    float aw  = MText(warFont, fontLoaded, ammoBuf, afs, 1);
    DText(warFont, fontLoaded, ammoBuf,
          W - aw - 28.f, H - 52.f, afs, 1,
          reloading ? Color{ 210, 158, 28, 230 } : Color{ 198, 192, 170, 230 });

    // Weapon label
    DText(warFont, fontLoaded, "AK-74",
          W - MText(warFont, fontLoaded, "AK-74", 14.f, 1) - 28.f,
          H - 74.f, 14.f, 1, { 110, 114, 92, 180 });

    // Objective (top-center)
    if (!objective.empty()) {
        float ofs = 17.f;
        float ow  = MText(warFont, fontLoaded, objective.c_str(), ofs, 1);
        DText(warFont, fontLoaded, objective.c_str(),
              W * 0.5f - ow * 0.5f, 28.f, ofs, 1, { 208, 182, 106, 210 });
    }

}
