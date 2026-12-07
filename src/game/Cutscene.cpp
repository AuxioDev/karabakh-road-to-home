#include "game/Cutscene.h"
#include "core/Audio.h"
#include "raymath.h"
#include <cmath>

void Cutscene::Load(const std::string& id, Vector3 origin, float originYawDeg) {
    camKeys.clear();
    lines.clear();
    actors.clear();
    shakes.clear();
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
        // Final push: the last line ("Müharibənin bütün romantikası yox
        // olur. Yalnız borc qalır.") is literally about what's left once
        // the fight's over — cut to a close-up on the "Gəncə" chevron on
        // his chest (see Game::DrawCutscene, which draws it from this same
        // t >= 11.0f window — see chevPos below).
        Vector3 chevPos  = Vector3Add(bodyPos, { 0.f, 0.40f, 0.f });
        Vector3 camChest = at(1.95f, 0.45f, 0.80f);
        camKeys = {
            { 0.0f,  camA,     lookHigh },
            { 2.0f,  camB,     lookLow  },
            { 9.5f,  camB,     lookLow  },
            { 11.5f, camChest, chevPos  },
        };

        // voicePath left empty until real recordings exist — drop a .wav at
        // the path and it plays automatically (see Update()); subtitle-only
        // until then.
        lines = {
            { 0.2f, 1.8f, "",       "Fərid dizi üstə Toğrulun yanına yıxılır.", "" },
            { 1.4f, 3.6f, "FƏRİD",  "Toğrul! Qardaş! Yox, eşidirsən, olmaz! Sanitar! Elşən! Buraya, tez, ona dəydi!", "" },
            { 5.2f, 3.4f, "FƏRİD",  "Toğrul, mənə bax, evdə anan var, avtoservisin... Gözlərini yumma!!", "" },
            { 8.8f, 2.0f, "",       "Vasif Dayı Fəridi çiynindən tutub bədəndən aralı çəkir.", "" },
            { 11.0f, 4.5f, "",      "Müharibənin bütün romantikası yox olur. Yalnız borc qalır.", "" },
        };

        duration = 15.5f;
    }

    // ── Act I: Fəridin mətbəxi, 27 sentyabr səhər 06:15 ─────────────────────
    // Only Ana (mother) appears as a 3D actor — Fərid is the (unseen, FPS-
    // convention) camera operator here, same as the player never sees their
    // own body during gameplay; the TV announcer is off-screen audio/subtitle.
    if (id == "act1_kitchen") {
        Vector3 anaPos = at(1.8f, 0.6f, 0.f);
        actors.push_back({ anaPos, originYawDeg + 180.f, false, { 235, 225, 210, 255 }, true });
        Vector3 look = Vector3Add(anaPos, { 0.f, 1.5f, 0.f });

        camKeys = {
            { 0.0f, at(-0.6f, -1.6f, 1.55f), look },
            { 9.0f, at( 0.6f, -0.4f, 1.55f), look },
            { 21.5f, at( 0.6f, -0.4f, 1.55f), look },
        };
        lines = {
            { 0.2f,  8.0f, "TV DİKTOR", "Diqqət! Diqqət! Azərbaycan Respublikası Müdafiə Nazirliyinin təcili bəyanatı! Bu gün səhər, təxminən saat 06:00-da, Ermənistan silahlı qüvvələri bütün cəbhə xətti boyunca ordumuzun mövqelərini və dinc əhalinin yaşayış məntəqələrini intensiv atəşə tutdu... Ordumuz bütün cəbhə xətti boyunca ildırım sürətli əks-hücum əməliyyatına başladı!", "" },
            { 8.4f,  5.0f, "ANA",       "Fərid... Eşidirsən? Yenə Tərtəri, yenə Ağdamı atəşə tuturlar... Zəng elə əmin oğluna, bil görək nə olur! Aman Allah, yenə müharibə?..", "" },
            { 13.6f, 5.0f, "FƏRİD",     "Ana, mən həyətə. Oğlanlar qrupda yazır, hamısı bağçada yığışır. Tez xəbər bilib qayıdaram. Telefon yanımdadır, narahat olma!", "" },
            { 18.8f, 2.5f, "",          "Qapının gurultusu. Pilləkənlərlə aşağı qaçan addımlar.", "" },
        };
        duration = 21.5f;
    }

    // ── Act II: qonaq otağı, axşam 19:30 ─────────────────────────────────────
    // anaPos on the opposite side of fRight from the table (see
    // Game::DrawIndoorSet's act2_livingroom, table at fFwd=1.8/fRight=-0.8) —
    // same fRight previously put her standing on top of it.
    if (id == "act2_livingroom") {
        Vector3 anaPos = at(2.2f, 1.0f, 0.f);
        actors.push_back({ anaPos, originYawDeg + 150.f, false, { 235, 225, 210, 255 }, true });
        Vector3 look = Vector3Add(anaPos, { 0.f, 1.45f, 0.f });

        camKeys = {
            { 0.0f, at(0.3f, 1.8f, 1.5f), look },
            { 8.5f, at(0.9f, 0.6f, 1.4f), look },
            { 18.2f, at(0.9f, 0.6f, 1.4f), look },
        };
        lines = {
            { 0.2f, 8.0f, "ANA",   "Səhər mənə yalan dedin... Dedin ki, oğlanların yanına gedirsən. Sən isə o növbədə dayanmışdın. Fərid, sən iyirmi bir yaşındasan! Avtomatı ancaq şəkillərdə görmüsən. Mənim atam, sənin baban qaçqın düşərgəsində, Şuşadakı evini bir daha görmədən dünyasını dəyişdi. İndi sən də orda qalmaq istəyirsən?", "" },
            { 8.4f, 7.0f, "FƏRİD", "Ana, mənə bax. Otuz il. Otuz ildir bizə \"qaçqın\" deyirlər. Atam bu yara ilə dünyasını dəyişdi. Əgər mən getməsəm, həyət yoldaşlarım getməsə — bəs kim? Evimizi bizə kim qaytaracaq? Mən atam üçün gedirəm. Sənin üçün. Xeyir-dua ver mənə. Oğlun öz torpağına qayıdır.", "" },
            { 15.6f, 2.4f, "",     "Ana susur. Yaylığını endirir, oğlunun alnından öpür və köhnə bir dua pıçıldayır.", "" },
        };
        duration = 18.2f;
    }

    // ── Act II: Bakı bulvarı, gecə 23:45 ─────────────────────────────────────
    if (id == "act2_boulevard") {
        Vector3 leylaPos = at(2.2f, 0.4f, 0.f);
        actors.push_back({ leylaPos, originYawDeg + 190.f, false, { 225, 220, 230, 255 }, true });
        Vector3 look = Vector3Add(leylaPos, { 0.f, 1.5f, 0.f });

        camKeys = {
            { 0.0f, at(-0.5f, -1.8f, 1.6f), look },
            { 7.0f, at( 0.4f, -0.5f, 1.55f), look },
            { 15.0f, at( 0.4f, -0.5f, 1.55f), look },
        };
        lines = {
            { 0.2f, 5.5f, "LEYLA", "Ağlamayacam, qalmağını da xahiş etməyəcəm. Bilirəm ki, vətənin döyüşərkən sən kafelərdə otura bilməzsən. Amma mənə bir şey söz ver...", "" },
            { 6.0f, 6.5f, "LEYLA", "Bronjiletin altında gəzdir. Ürəyinin üstündə. O orda olduqca — sən sağsan, mən də səni burda gözləyəcəm. Onu mənə özün qaytaracaqsan. Eşidirsən? Özün!", "" },
            { 12.8f, 2.2f, "",     "Fərid üzüyü ovcunda sıxır. Bulvarın səsi qulaqda ürək döyüntüsünə qarışıb kəsilir. Zülmət.", "" },
        };
        duration = 15.0f;
    }

    // ── Act III: KAMAZ-ın kuzovu, gecə 03:30 ─────────────────────────────────
    if (id == "act3_truck") {
        Vector3 togrulPos = at(1.5f, -0.9f, 0.f);
        Vector3 vasifPos  = at(2.4f,  0.9f, 0.f);
        actors.push_back({ togrulPos, originYawDeg + 120.f, false, { 210, 190, 160, 255 } });
        actors.push_back({ vasifPos,  originYawDeg + 240.f, false, { 150, 145, 130, 255 } });
        Vector3 look = at(2.0f, 0.f, 0.95f);   // both of them, seated

        // Exterior establishing shot (t=0-3s) — the real M939 model (see
        // Game::DrawCutscene) is drawn at `origin` with identity rotation,
        // so this shot is framed in plain world-space offsets rather than
        // the yaw-relative at() helper the rest of this scene uses, keeping
        // camera and truck consistent regardless of the trigger's yaw.
        Vector3 truckWide  = Vector3Add(origin, {  7.5f, 3.0f, 6.0f });
        Vector3 truckClose = Vector3Add(origin, {  5.0f, 2.4f, 4.2f });
        Vector3 truckLook  = Vector3Add(origin, {  0.3f, 1.3f, 0.0f });

        camKeys = {
            { 0.0f,  truckWide,  truckLook },
            { 2.8f,  truckClose, truckLook },
            { 3.0f,  at(-1.3f, -0.5f, 1.45f), look },
            { 14.0f, at(-0.8f,  0.2f, 1.3f),  look },
            { 23.0f, at(-0.8f,  0.2f, 1.3f),  at(1.0f, 0.f, 1.2f) },
            { 30.0f, at(-0.8f,  0.2f, 1.3f),  at(1.0f, 0.f, 1.2f) },
        };
        lines = {
            { 0.2f,  2.2f, "",              "Gecə saat 03:30. Füzuli istiqamətinə gedən KAMAZ-ın kuzovu. Qaranlıq, tozlu yol, silah dəstələrinin cingiltisi.", "" },
            { 5.6f,  9.0f, "TOĞRUL",        "Ey, bakılı! Niyə susmusan? Barmaqların incədir — dərhal bəllidir, kompüter arxasında oturmusan! Eybi yox, mənim Gəncədəki avtoservisim də gözləyər. Bu əclafları öz yüksəkliklərimizdən qovan kimi, mənə gələrsən — maşınını elə qururam ki, uçacaq! Əsas odur ki, döyüşdə məndən geri qalma, Vasif Dayının əmri olmadan başını qaldırma.", "" },
            { 14.8f, 8.0f, "VASİF DAYI",    "Danışdınız bəsdir... Silahınızı yoxlayın. Sığortalar. Əmr olmayana kimi patron lüləyə verilmir. Zabtora torpaq düşsə — tutulacaq, heç bir avtoservis səni xilas etməyəcək, Toğrul. Müharibə zarafat sevmir. Bu torpaq mənim nəslimin qanı ilə islanıb. İndi sizin növbənizdir dayanmaq.", "" },
            { 23.0f, 3.2f, "",              "Qulaqbatırıcı fit. Göy ağappaq işıqlanır. Raket zərbəsi maşını havaya qaldırır. Qışqırıqlar. Brezent küləyə uçur.", "" },
            { 26.4f, 3.4f, "",              "Fərid yanan kuzovdan lığa düşür. Qulaqlarında zəng. Vasif Dayı onu səngər bruşturunun arxasına dartır. Fəridin əlində ilk dəfə soyuq, əsl AK-74 var.", "" },
        };
        // Script: "Ракетный удар артиллерии. Машину подбрасывает в воздух" —
        // violent shake for the strike, tapering off as Fərid hits the ground.
        shakes = {
            { 23.0f, 29.5f, 0.22f, 14.f },
        };
        duration = 30.0f;
    }

    // ── Act IV: Qubadlı yaxınlığında yeraltı hospital ────────────────────────
    if (id == "act4_hospital") {
        Vector3 elshanPos = at(1.6f, 0.5f, 0.f);
        actors.push_back({ elshanPos, originYawDeg + 200.f, false, { 205, 90, 80, 255 } });
        Vector3 look     = Vector3Add(elshanPos, { 0.f, 1.5f, 0.f });
        // Script: "РЕЗКО хватает Фарида за грудки, притягивая его лицо
        // вплотную к своему" — a hard snap into a tight, close-in shot (two
        // keys 0.15s apart, not a lerp) rather than another smooth pan, held
        // through the whole speech, then eased back out for the send-off.
        Vector3 grabLook = Vector3Add(elshanPos, { 0.f, 1.6f, 0.f });
        Vector3 grabCam  = at(1.25f, 0.55f, 1.6f);

        camKeys = {
            { 0.0f,   at(-0.4f, -1.4f, 1.5f), look },
            { 9.0f,   at( 0.5f, -0.3f, 1.4f), look },
            { 19.6f,  at( 0.5f, -0.3f, 1.4f), look },       // held through Fərid's line
            { 19.75f, grabCam,                grabLook },   // SNAP — the grab
            { 32.0f,  grabCam,                grabLook },   // held through the whole speech
            { 34.0f,  at( 0.6f, -0.2f, 1.5f), look },        // release, ease out for send-off
            { 37.0f,  at( 0.6f, -0.2f, 1.5f), look },
        };
        lines = {
            { 0.2f,  9.0f,  "ELŞƏN RZAYEV", "Təzyiq düşür! Buda jgüt, tez! Qısqac ver! Oğlum, gözlərini məndən çəkmə! Mənə bax! Mən Kapitan Elşən Rzayevəm, sən mənim stolumdasan, buradan mənim əmrim olmadan heç kim getmir! Bölüyün hələ də yüksəkliyi tutur, sən onlara sağ lazımsan! Oksigeni bura ver! Dözü, bakılı, dözü!..", "" },
            { 9.4f,  2.0f,  "",             "48 saat sonra. Fərid zirzəminin daş divarına söykənib oturub. Yanında — Qarabağ palçığına bulaşmış AK-74.", "" },
            { 11.6f, 8.0f,  "FƏRİD",        "Məni niyə tikdiniz, kapitan?.. Niyə? Toğrul mənim əllərimdə öldü. Emin Laçında dağıntıların altında qaldı. Bölüyüm yüksəkliklərdə qan tökür. Mən orda, onlarla qalmalı idim. Bu həyat mənə niyə lazımdır, burda, arxa cəbhədə? İçim boşdur. Hər şey yanıb bitdi.", "" },
            { 19.8f, 12.0f, "ELŞƏN RZAYEV", "Sus. Məni dinlə, əsgər. Mən hər gün bu əllərimdən sənin kimi yüzlərləsini keçirirəm. Kimini tikirəm, kimini — öz əllərimlə dövlət bayrağına büküb analarına göndərirəm! Elə bilirsən bu ağrını tək sən daşıyırsan?! Sənin Toğrulun ona görə ölmədi ki, sən burda oturub burnunu çəkəsən! O öz canını verdi ki, sənin canın davam etsin! Ayağa qalxasan, bu lənətə gəlmiş avtomatı götürəsən və sentyabrda başladığınızı bitirəsən! Sənin təslim olmağa haqqın yoxdur. Arxanda Bakı var. Arxanda analar var. Qardaşının qisasını al — kor qəzəblə yox, döyüşçünün soyuq, dəmir məntiqi ilə. Onun üçün yaşa! Onun üçün döyüş! Ayağa qalx, əsgər!", "" },
            { 32.0f, 5.0f,  "ELŞƏN RZAYEV", "Get. Bölüyün əlaqədədir. Vasif Dayı səni Şuşa qayalarının ətəyində gözləyir. Sağ qayıt.", "" },
        };
        // Subtle high-frequency handheld wobble for the whole grab — "не
        // свободная камера, а fixed shot с лёгкой procedural handheld-
        // тряской" per the script's own camera direction.
        shakes = {
            { 19.75f, 32.0f, 0.025f, 7.f },
        };
        duration = 37.0f;
    }

    // ── Act V: Bakı, doğma həyət, dekabr 2020 ────────────────────────────────
    if (id == "act5_reunion") {
        Vector3 anaPos   = at(2.6f,  0.9f, 0.f);
        Vector3 leylaPos = at(2.6f, -0.9f, 0.f);
        actors.push_back({ anaPos,   originYawDeg + 200.f, false, { 235, 225, 210, 255 }, true });
        actors.push_back({ leylaPos, originYawDeg + 160.f, false, { 225, 220, 230, 255 }, true });
        Vector3 look = Vector3Add(anaPos, { 0.f, 1.3f, 0.f });

        // Final push: the closing line ("Fərid boyun zəncirini çıxarır...")
        // is the ring/chevron hand-off — the script's own "culminating
        // montage gesture" (see the analysis doc's section 1.2). Push in
        // on Fərid's hands between him and Leyla; Game::DrawCutscene draws
        // the ring + chevron at this same handPos from t >= 15.3f.
        Vector3 handPos  = at(1.8f, -0.9f, 1.05f);
        Vector3 camHands = at(0.7f, -0.6f, 1.3f);
        camKeys = {
            { 0.0f,  at(-0.5f, -2.2f, 1.6f), look },
            { 9.0f,  at( 1.5f, -0.2f, 1.5f), look },
            { 15.3f, at( 1.5f, -0.2f, 1.5f), look },
            { 15.6f, camHands,               handPos },
            { 19.0f, camHands,               handPos },
        };
        lines = {
            { 0.2f,  4.5f, "", "Sıx, keçilməz dumanda Şuşa qayalarına hücum. Fərid Vasif Dayı ilə önd gedir. Bıçaqla döyüşlər, əl-ələ atışma. Nəhayət — azad edilmiş şəhərin üzərində bayraq qaldırılır.", "" },
            { 4.9f,  3.0f, "", "Bakı. 2020-ci ilin dekabrı, günəşli gün. Bütün balkonlardan Azərbaycan bayraqları asılıb, qonşular ağlayır, əl çalır, yerə qərənfillər səpilib.", "" },
            { 8.1f,  3.6f, "", "Sinəsi medallarla — \"Şücaətə görə\", \"Füzulinin azad edilməsinə görə\", \"Şuşanın azad edilməsinə görə\" — dolu Fərid həyətdən keçir. Addımları bir az axsayır.", "" },
            { 11.9f, 3.4f, "", "Ana qapıdan qaçıb çıxır, oğlunun sinəsinə sığınır, sevinc göz yaşları içində. Arxadan Leyla yaxınlaşır — gözlərində sonsuz qürur.", "" },
            { 15.5f, 3.5f, "", "Fərid boyun zəncirini çıxarır: Leylanın gümüş üzüyü və Toğrulun qanlı, palçıqlı \"Gəncə\" şevronu. Üzüyü Leylanın ovcuna qoyur, şevronu isə ürəyinə sıxaraq özündə saxlayır.", "" },
        };
        duration = 19.0f;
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
    if (!active) return;
    // Ease into the scene's own fade-out window (see FadeAlpha()) instead of
    // an abrupt cut straight to whatever's next — camera holds its last key
    // (GetCamera() falls through to camKeys.back() once t exceeds every key)
    // while the last ~0.5s plays out normally through Update()/Draw().
    const float kFadeTime = 0.5f;
    if (t < duration - kFadeTime) t = duration - kFadeTime;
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

// Cheap 1D pseudo-noise (sum of a few incommensurate sine waves) — avoids
// pulling in stb_perlin for what only needs to look organic, not be true
// Perlin noise, at the couple of shake windows this project has.
static float PseudoNoise(float t, float freq, float seed) {
    return sinf(t * freq * 1.00f + seed)        * 0.55f
         + sinf(t * freq * 2.13f + seed * 1.7f) * 0.30f
         + sinf(t * freq * 4.70f + seed * 3.1f) * 0.15f;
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
    } else {
        bool found = false;
        for (size_t i = 0; i + 1 < camKeys.size(); i++) {
            const CutsceneCamKey& a = camKeys[i];
            const CutsceneCamKey& b = camKeys[i + 1];
            if (t <= b.time) {
                float span = b.time - a.time;
                float f    = (span > 0.001f) ? Clamp((t - a.time) / span, 0.f, 1.f) : 1.f;
                cam.position = Vector3Lerp(a.pos, b.pos, f);
                cam.target   = Vector3Lerp(a.target, b.target, f);
                found = true;
                break;
            }
        }
        if (!found) {
            cam.position = camKeys.back().pos;
            cam.target   = camKeys.back().target;
        }
    }

    for (const CutsceneShake& s : shakes) {
        if (t < s.startTime || t > s.endTime) continue;
        // Ease in/out over the first & last 15% of the window so the shake
        // doesn't start/stop on a visible jump.
        float span   = fmaxf(0.001f, s.endTime - s.startTime);
        float u      = (t - s.startTime) / span;
        float envelope = fminf(u, 1.f - u) / 0.15f;
        envelope = Clamp(envelope, 0.f, 1.f);
        float amp = s.amplitude * envelope;

        Vector3 jitter = {
            PseudoNoise(t, s.frequency, 0.0f) * amp,
            PseudoNoise(t, s.frequency, 11.3f) * amp,
            PseudoNoise(t, s.frequency, 27.9f) * amp,
        };
        cam.position = Vector3Add(cam.position, jitter);
        cam.target   = Vector3Add(cam.target, Vector3Scale(jitter, 0.5f));
    }

    return cam;
}

float Cutscene::FadeAlpha() const {
    const float kFadeTime = 0.5f;
    float fadeIn  = 1.f - Clamp(t / kFadeTime, 0.f, 1.f);
    float fadeOut = 1.f - Clamp((duration - t) / kFadeTime, 0.f, 1.f);
    return fmaxf(fadeIn, fadeOut);
}

const CutsceneLine* Cutscene::CurrentLine() const {
    for (const auto& l : lines)
        if (t >= l.time && t < l.time + l.duration) return &l;
    return nullptr;
}
