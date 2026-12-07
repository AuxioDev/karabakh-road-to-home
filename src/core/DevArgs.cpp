#include "core/DevArgs.h"
#include "raylib.h"
#include "rlgl.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
    DevArgs::Args args;
    int           frameCounter = 0;
    bool          shotWritten  = false;
}

namespace DevArgs {

bool Parse(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        const char* a    = argv[i];
        auto        need = [&](int n) { return i + n < argc; };
        bool        ok   = true;

        if (!strcmp(a, "--selftest"))      args.selftest = true;
        else if (!strcmp(a, "--autofire")) args.autofire = true;
        else if (!strcmp(a, "--windowed")) {
            ok = need(1) && sscanf(argv[++i], "%dx%d", &args.width, &args.height) == 2
                 && args.width > 0 && args.height > 0;
            args.windowed = true;
        } else if (!strcmp(a, "--stage")) {
            ok = need(1);
            if (ok) args.stage = argv[++i];
        } else if (!strcmp(a, "--ads"))   args.ads   = true;
        else if (!strcmp(a, "--bench"))   args.bench = true;
        else if (!strcmp(a, "--scene-time") || !strcmp(a, "--reload-at") || !strcmp(a, "--kill-at")) {
            float& v = a[2] == 's' ? args.sceneTime : a[2] == 'r' ? args.reloadAt : args.killAt;
            ok = need(1);
            if (ok) v = (float)atof(argv[++i]);
        } else if (!strcmp(a, "--seed")) {
            ok = need(1);
            if (ok) { args.seed = (unsigned)strtoul(argv[++i], nullptr, 10); args.hasSeed = true; }
        } else if (!strcmp(a, "--shot")) {
            ok = need(2);
            if (ok) { args.shotFrame = atoi(argv[++i]); args.shotPath = argv[++i]; }
        } else if (!strcmp(a, "--quit-after")) {
            ok = need(1);
            if (ok) args.quitAfter = (float)atof(argv[++i]);
        } else if (!strcmp(a, "--view")) {
            ok = need(1) && sscanf(argv[++i], "%f,%f,%f,%f", &args.viewX, &args.viewZ,
                                   &args.viewYaw, &args.viewPitch) == 4;
            args.hasView = true;
        } else ok = false;

        if (!ok) {
            fprintf(stderr, "Bad argument: %s\n", a);
            return false;
        }
        args.any = true;
    }
    return true;
}

const Args& Get() { return args; }

bool DebugTools() {
#ifdef NDEBUG
    return args.any;
#else
    return true;
#endif
}

void EndFrame() {
    if (args.shotFrame >= 0 && ++frameCounter == args.shotFrame + 1) {
        rlDrawRenderBatchActive();
        Image img   = LoadImageFromScreen();
        shotWritten = ExportImage(img, args.shotPath.c_str());
        UnloadImage(img);
    }
    EndDrawing();
}

bool ShotOk() { return args.shotFrame < 0 || shotWritten; }

} // namespace DevArgs
