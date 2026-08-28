#include "game/Cutscene.h"
#include "core/Audio.h"
#include "raymath.h"
#include <cmath>

void Cutscene::Load(const std::string& sceneId, Vector3 origin, float originYawDeg) {
    camKeys.clear();
    lines.clear();
    actors.clear();
    t              = 0.f;
    playingLineIdx = -1;

    // Build scene-local axes so keyframes below can be authored as "forward/
    // right/up of the trigger" instead of raw world coordinates — the same
    // timeline then works wherever the trigger volume ends up in the level.
    float   yr    = originYawDeg * DEG2RAD;
    Vector3 fwd   = { sinf(yr), 0.f, cosf(yr) };
    Vector3 right = { cosf(yr), 0.f, -sinf(yr) };
    auto at = [&](float fFwd, float fRight, float y) -> Vector3 {
        Vector3 p = origin;
        p = Vector3Add(p, Vector3Scale(fwd, fFwd));
        p = Vector3Add(p, Vector3Scale(right, fRight));
        p.y += y;
        return p;
    };

    // Only one scene exists so far ("intro") — this is the first end-to-end
    // pass through the pipeline (scripted camera + a standing actor + timed
    // subtitles + an optional voice clip per line). Additional scenes should
    // add another `if (sceneId == "...")` block with their own keys, not a
    // different mechanism.
    if (sceneId == "intro") {
        Vector3 actorPos  = at(4.f, 1.4f, 0.f);
        // Actor draws with its feet at actorPos (see Enemy::DrawWithModel) —
        // look at chest/face height instead, or a close camera pitches
        // straight down at the feet and crops the head out of frame.
        Vector3 actorLook = Vector3Add(actorPos, { 0.f, 1.55f, 0.f });
        actors.push_back({ actorPos, originYawDeg + 180.f });   // faces back toward the player

        Vector3 camA = at(-1.0f, -2.4f, 1.65f);
        Vector3 camB = at( 2.0f, -1.6f, 1.65f);
        camKeys = {
            { 0.0f, camA, actorLook },
            { 3.5f, camB, actorLook },
            { 7.0f, camB, actorLook },
        };

        // voicePath left empty until real recordings exist — drop a .wav at
        // the path and it plays automatically (see Update()); until then the
        // scene is subtitle-only, which is a fine cutscene on its own.
        lines = {
            { 0.3f, 3.0f, "Sərdar", "Fərid, sıraya gir! Füzuli irəlidə.", "data/audio/voice/intro_01.wav" },
            { 3.6f, 3.2f, "Fərid",  "Baş üstə, komandir. Hazıram.",       "data/audio/voice/intro_02.wav" },
        };

        duration = 7.0f;
    }
}

void Cutscene::Start() {
    if (camKeys.empty()) return;   // Load() wasn't called, or the sceneId is unknown
    active         = true;
    t              = 0.f;
    playingLineIdx = -1;
    Audio::StopVoice();
}

void Cutscene::Skip() {
    active = false;
    Audio::StopVoice();
}

void Cutscene::Update(float dt) {
    if (!active) return;
    t += dt;
    if (t >= duration) {
        active = false;
        Audio::StopVoice();
        return;
    }

    for (int i = 0; i < (int)lines.size(); i++) {
        const CutsceneLine& l = lines[i];
        if (t >= l.time && t < l.time + l.duration) {
            if (playingLineIdx != i) {
                playingLineIdx = i;
                if (!l.voicePath.empty()) Audio::PlayVoice(l.voicePath);
            }
            break;
        }
    }
}

Camera3D Cutscene::GetCamera() const {
    Camera3D cam   = { 0 };
    cam.up         = { 0.f, 1.f, 0.f };
    cam.fovy       = 50.f;
    cam.projection = CAMERA_PERSPECTIVE;
    if (camKeys.empty()) return cam;

    if (t <= camKeys.front().time) {
        cam.position = camKeys.front().pos;
        cam.target   = camKeys.front().target;
        return cam;
    }
    for (size_t i = 0; i + 1 < camKeys.size(); i++) {
        const CutsceneCamKey& a = camKeys[i];
        const CutsceneCamKey& b = camKeys[i + 1];
        if (t <= b.time) {
            float span = b.time - a.time;
            float f    = (span > 0.001f) ? Clamp((t - a.time) / span, 0.f, 1.f) : 1.f;
            cam.position = Vector3Lerp(a.pos, b.pos, f);
            cam.target   = Vector3Lerp(a.target, b.target, f);
            return cam;
        }
    }
    cam.position = camKeys.back().pos;
    cam.target   = camKeys.back().target;
    return cam;
}

const CutsceneLine* Cutscene::CurrentLine() const {
    for (const auto& l : lines)
        if (t >= l.time && t < l.time + l.duration) return &l;
    return nullptr;
}
