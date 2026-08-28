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

    // Act III, MIT-POINT: Toğrul's death (karabakh_the_road_home_cinematic_
    // script.pdf, "ДИРЕКТОРСКИЙ КИНЕМАТОГРАФИЧЕСКИЙ ПРИЕМ (СМЕРТЬ ТОГРУЛА)").
    // origin is the player's position/yaw at the moment it fires (see
    // Game::UpdateEnemies), so Toğrul's body lands right where the fight was,
    // not at some fixed level coordinate — Cutscene stays level-layout-
    // agnostic, only Game decides *when* and *where* to call Load().
    if (sceneId == "togrul_death") {
        Vector3 bodyPos = at(2.5f, 0.6f, 0.f);
        actors.push_back({ bodyPos, originYawDeg + 40.f, /*dead=*/true });

        // Script direction: "Камера опускается очень низко" — starts at a
        // running Farid's-eye height, settles into a low, close angle on
        // Toğrul's face as he goes still.
        Vector3 lookHigh = Vector3Add(bodyPos, { 0.f, 0.9f, 0.f });
        Vector3 lookLow  = Vector3Add(bodyPos, { 0.f, 0.25f, 0.f });
        Vector3 camA = at(0.5f, 1.6f, 1.5f);
        Vector3 camB = at(1.0f, 1.0f, 0.5f);
        camKeys = {
            { 0.0f, camA, lookHigh },
            { 2.0f, camB, lookLow  },
            { 9.5f, camB, lookLow  },
        };

        // voicePath left empty until real recordings exist — drop a .wav at
        // the path and it plays automatically (see Update()); subtitle-only
        // until then.
        lines = {
            { 0.2f, 1.8f, "",       "Fərid dizi üstə Toğrulun yanına yıxılır.", "" },
            { 1.4f, 3.0f, "FƏRİD",  "Toğrul! Qardaş! Yox, eşidirsən, olmaz! Sanitar! Elşən!", "" },
            { 4.5f, 3.2f, "FƏRİD",  "Toğrul, mənə bax, evdə anan var, avtoservisin... Gözlərini yumma!!", "" },
            { 7.8f, 1.8f, "",       "Vasif Dayı Fəridi çiynindən tutub bədəndən aralı çəkir.", "" },
            { 9.6f, 4.0f, "",       "Müharibənin bütün romantikası yox olur. Yalnız borc qalır.", "" },
        };

        duration = 13.5f;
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
