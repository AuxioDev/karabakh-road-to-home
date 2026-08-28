#include "game/Cutscene.h"
#include "core/Audio.h"
#include "raymath.h"
#include <cmath>

void Cutscene::Load(const std::string& id, Vector3 origin, float originYawDeg) {
    camKeys.clear();
    lines.clear();
    actors.clear();
    t              = 0.f;
    playingLineIdx = -1;
    sceneId        = id;
    sceneOrigin    = origin;
    sceneYawDeg    = originYawDeg;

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
    if (id == "togrul_death") {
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

    // ── Act I: Fəridin mətbəxi, 27 sentyabr səhər 06:15 ─────────────────────
    // Only Ana (mother) appears as a 3D actor — Fərid is the (unseen, FPS-
    // convention) camera operator here, same as the player never sees their
    // own body during gameplay; the TV announcer is off-screen audio/subtitle.
    if (id == "act1_kitchen") {
        Vector3 anaPos = at(1.8f, 0.6f, 0.f);
        actors.push_back({ anaPos, originYawDeg + 180.f, false, { 235, 225, 210, 255 } });
        Vector3 look = Vector3Add(anaPos, { 0.f, 1.5f, 0.f });

        camKeys = {
            { 0.0f, at(-0.6f, -1.6f, 1.55f), look },
            { 6.0f, at( 0.6f, -0.4f, 1.55f), look },
            { 11.5f, at( 0.6f, -0.4f, 1.55f), look },
        };
        lines = {
            { 0.2f, 3.4f, "TV DİKTOR", "Diqqət! Diqqət! Azərbaycan Respublikası Müdafiə Nazirliyinin təcili bəyanatı! Ermənistan silahlı qüvvələri bütün cəbhə xətti boyunca atəş açdı...", "" },
            { 3.8f, 3.5f, "ANA",       "Fərid... Eşidirsən? Yenə Tərtəri, yenə Ağdamı atəşə tuturlar... Zəng elə əmin oğluna! Aman Allah, yenə müharibə?..", "" },
            { 7.6f, 3.6f, "FƏRİD",     "Ana, mən həyətə. Oğlanlar qrupda yazır, hamısı bağçada yığışır. Tez xəbər bilib qayıdaram. Telefon yanımdadır, narahat olma!", "" },
        };
        duration = 11.5f;
    }

    // ── Act II: qonaq otağı, axşam 19:30 ─────────────────────────────────────
    // anaPos on the opposite side of fRight from the table (see
    // Game::DrawIndoorSet's act2_livingroom, table at fFwd=1.8/fRight=-0.8) —
    // same fRight previously put her standing on top of it.
    if (id == "act2_livingroom") {
        Vector3 anaPos = at(2.2f, 1.0f, 0.f);
        actors.push_back({ anaPos, originYawDeg + 150.f, false, { 235, 225, 210, 255 } });
        Vector3 look = Vector3Add(anaPos, { 0.f, 1.45f, 0.f });

        camKeys = {
            { 0.0f, at(0.3f, 1.8f, 1.5f), look },
            { 5.0f, at(0.9f, 0.6f, 1.4f), look },
            { 10.5f, at(0.9f, 0.6f, 1.4f), look },
        };
        lines = {
            { 0.2f, 4.4f, "ANA",   "Səhər mənə yalan dedin... Fərid, sən iyirmi bir yaşındasan! Avtomatı ancaq şəkillərdə görmüsən. Sənin baban Şuşadakı evini bir daha görmədən dünyasını dəyişdi. İndi sən də orda qalmaq istəyirsən?", "" },
            { 4.8f, 4.4f, "FƏRİD", "Ana, mənə bax. Otuz ildir bizə \"qaçqın\" deyirlər. Mən atam üçün gedirəm, sənin üçün. Xeyir-dua ver mənə. Oğlun öz torpağına qayıdır.", "" },
            { 9.4f, 1.0f, "",      "Ana susur, oğlunun alnından öpür.", "" },
        };
        duration = 10.4f;
    }

    // ── Act II: Bakı bulvarı, gecə 23:45 ─────────────────────────────────────
    if (id == "act2_boulevard") {
        Vector3 leylaPos = at(2.2f, 0.4f, 0.f);
        actors.push_back({ leylaPos, originYawDeg + 190.f, false, { 225, 220, 230, 255 } });
        Vector3 look = Vector3Add(leylaPos, { 0.f, 1.5f, 0.f });

        camKeys = {
            { 0.0f, at(-0.5f, -1.8f, 1.6f), look },
            { 5.5f, at( 0.4f, -0.5f, 1.55f), look },
            { 11.0f, at( 0.4f, -0.5f, 1.55f), look },
        };
        lines = {
            { 0.2f, 3.6f, "LEYLA", "Ağlamayacam, qalmağını da xahiş etməyəcəm. Bilirəm ki, vətənin döyüşərkən sən kafelərdə otura bilməzsən. Amma mənə bir şey söz ver...", "" },
            { 4.0f, 4.2f, "LEYLA", "Bronjiletin altında gəzdir. Ürəyinin üstündə. O orda olduqca — sən sağsan, mən də səni burda gözləyəcəm. Onu mənə özün qaytaracaqsan. Eşidirsən? Özün!", "" },
            { 8.4f, 2.4f, "",      "Fərid üzüyü ovcunda sıxır. Zülmət.", "" },
        };
        duration = 10.8f;
    }

    // ── Act IV: Qubadlı yaxınlığında yeraltı hospital ────────────────────────
    if (id == "act4_hospital") {
        Vector3 elshanPos = at(1.6f, 0.5f, 0.f);
        actors.push_back({ elshanPos, originYawDeg + 200.f, false, { 205, 90, 80, 255 } });
        Vector3 look = Vector3Add(elshanPos, { 0.f, 1.5f, 0.f });

        camKeys = {
            { 0.0f, at(-0.4f, -1.4f, 1.5f), look },
            { 6.0f, at( 0.5f, -0.3f, 1.4f), look },
            { 15.0f, at( 0.5f, -0.3f, 1.4f), look },
        };
        lines = {
            { 0.2f,  4.4f, "ELŞƏN RZAYEV", "Təzyiq düşür! Buda jgüt, tez! Oğlum, gözlərini məndən çəkmə! Mən Kapitan Elşən Rzayevəm, buradan mənim əmrim olmadan heç kim getmir! Dözü, bakılı, dözü!..", "" },
            { 5.0f,  1.4f, "",             "48 saat sonra. Fərid divara söykənib oturub.", "" },
            { 6.6f,  4.4f, "FƏRİD",        "Məni niyə tikdiniz, kapitan?.. Toğrul mənim əllərimdə öldü. Mən orda, onlarla qalmalı idim. İçim boşdur. Hər şey yanıb bitdi.", "" },
            { 11.2f, 6.2f, "ELŞƏN RZAYEV", "Sus, əsgər. Sənin Toğrulun ona görə ölmədi ki, sən burda oturub burnunu çəkəsən! O öz canını verdi ki, sənin canın davam etsin! Ayağa qalx, əsgər!", "" },
        };
        duration = 17.6f;
    }

    // ── Act V: Bakı, doğma həyət, dekabr 2020 ────────────────────────────────
    if (id == "act5_reunion") {
        Vector3 anaPos   = at(2.6f,  0.9f, 0.f);
        Vector3 leylaPos = at(2.6f, -0.9f, 0.f);
        actors.push_back({ anaPos,   originYawDeg + 200.f, false, { 235, 225, 210, 255 } });
        actors.push_back({ leylaPos, originYawDeg + 160.f, false, { 225, 220, 230, 255 } });
        Vector3 look = Vector3Add(anaPos, { 0.f, 1.3f, 0.f });

        camKeys = {
            { 0.0f, at(-0.5f, -2.2f, 1.6f), look },
            { 5.0f, at( 1.5f, -0.2f, 1.5f), look },
            { 9.0f, at( 1.5f, -0.2f, 1.5f), look },
        };
        lines = {
            { 0.2f, 3.2f, "",      "Sinəsi medallarla dolu Fərid həyətdən keçir. Addımları bir az axsayır.", "" },
            { 3.6f, 3.2f, "",      "Ana qapıdan qaçıb çıxır, oğlunun sinəsinə sığınır. Arxadan Leyla yaxınlaşır.", "" },
            { 7.0f, 2.0f, "",      "Fərid Leylanın ovcuna gümüş üzüyü qoyur. Toğrulun şevronunu isə ürəyinə sıxır.", "" },
        };
        duration = 9.0f;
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
