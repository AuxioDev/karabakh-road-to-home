#pragma once
#include <string>

// Developer launch flags (see docs/production/01-programming.md, PRG-01):
//   --windowed WxH        windowed instead of fullscreen
//   --stage battle        skip menu and cutscenes, start in gameplay
//   --stage <scene id>    play one cutscene (act1_kitchen, ...)
//   --scene-time <sec>    start that cutscene this far in
//   --seed N              seed for GetRandomValue
//   --shot <frame> <png>  save that frame (counted from the first drawn one)
//   --quit-after <sec>    exit by itself
//   --view x,z,yaw,pitch  player start position/look for --stage battle
//   --autofire            hold the trigger (for --shot runs)
//   --ads                 hold aim
//   --reload-at <sec>     reload / kill every enemy this long into the battle
//   --kill-at <sec>
//   --bench               no frame cap; prints the average frame time at exit
//   --selftest            headless checks, no window; exit code 1 on failure
// Any flag disables writing data/save.dat and data/config.ini.
namespace DevArgs {
    struct Args {
        bool        any       = false;   // at least one flag was given
        bool        selftest  = false;
        bool        windowed  = false;
        int         width     = 1280;
        int         height    = 720;
        std::string stage;
        bool        hasSeed   = false;
        unsigned    seed      = 0;
        int         shotFrame = -1;      // -1 = no screenshot
        std::string shotPath;
        float       quitAfter = -1.f;    // -1 = never
        bool        hasView   = false;
        float       viewX = 0.f, viewZ = 0.f, viewYaw = 180.f, viewPitch = 0.f;
        bool        autofire  = false;
        bool        ads       = false;
        bool        bench     = false;
        float       sceneTime = 0.f;
        float       reloadAt  = -1.f;    // -1 = never
        float       killAt    = -1.f;

        // Unattended screenshot run: no cursor capture, no player input.
        bool Unattended() const { return shotFrame >= 0; }
    };

    bool        Parse(int argc, char** argv);   // false = bad flags (message printed)
    const Args& Get();

    // F1 scene menu and weapon_debug.txt: always in Debug, in Release only
    // when a dev flag was given.
    bool DebugTools();

    // Use instead of EndDrawing(): captures the --shot frame before the swap.
    void EndFrame();
    bool ShotOk();   // true if no screenshot was requested or it was written
}
