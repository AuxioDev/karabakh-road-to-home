#pragma once
#include "raylib.h"

struct GameConfig {
    // --- Controls: keyboard ---
    KeyboardKey keyForward   = KEY_W;
    KeyboardKey keyBackward  = KEY_S;
    KeyboardKey keyLeft      = KEY_A;
    KeyboardKey keyRight     = KEY_D;
    KeyboardKey keySprint    = KEY_LEFT_SHIFT;
    KeyboardKey keyCrouch    = KEY_LEFT_CONTROL;
    KeyboardKey keyJump      = KEY_SPACE;
    KeyboardKey keyReload    = KEY_R;
    KeyboardKey keyInteract  = KEY_F;
    KeyboardKey keyInventory = KEY_TAB;
    KeyboardKey keyMap       = KEY_M;
    KeyboardKey keyPause     = KEY_ESCAPE;

    // --- Controls: mouse ---
    float mouseSensitivity = 0.15f;
    bool  invertY          = false;

    // --- Audio ---
    float masterVolume = 1.0f;
    float musicVolume  = 0.7f;
    float sfxVolume    = 1.0f;

    // --- Video ---
    float grainIntensity = 0.032f;
    float brightness     = 1.0f;
};
