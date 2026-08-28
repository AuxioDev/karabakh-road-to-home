#include "story/Story.h"
#include "raymath.h"
#include <sstream>

// ── palette ──────────────────────────────────────────────────────────────────
static const Color ST_GOLD   = { 210, 185, 118, 255 };
static const Color ST_TEXT   = { 225, 220, 205, 255 };
static const Color ST_HINT   = { 150, 150, 150, 200 };
static const Color ST_DIM    = { 165, 160, 148, 220 };

// Scene mood tints (dark washes behind the text — no interior/location models
// exist for these Act I/II/IV/V beats, so a colour wash stands in for them).
static const Color T_KITCHEN   = {  36,  28,  20, 255 };   // warm dawn kitchen
static const Color T_ENLIST    = {  22,  22,  24, 255 };   // grey military office
static const Color T_LIVING    = {  30,  24,  18, 255 };   // dim evening lamp
static const Color T_BOULEVARD = {  10,  14,  22, 255 };   // cold rainy night
static const Color T_TRUCK     = {  14,  12,  10, 255 };   // pitch dark truck bed
static const Color T_HOSPITAL  = {  30,  10,  10, 255 };   // blood-lit bunker
static const Color T_MONTAGE   = {  16,  18,  20, 255 };   // foggy grey battle
static const Color T_REUNION   = {  30,  26,  14, 255 };   // warm sunny courtyard
static const Color T_BLACK     = {   0,   0,   0, 255 };

static Color Wa(Color c, float a) {
    c.a = (unsigned char)(c.a * Clamp(a, 0.f, 1.f));
    return c;
}

Story::Story(int screenW, int screenH) : W(screenW), H(screenH) {
    if (FileExists("data/fonts/BebasNeue-Regular.ttf")) {
        warFont       = LoadFontEx("data/fonts/BebasNeue-Regular.ttf", 128, nullptr, 0);
        warFontLoaded = IsFontValid(warFont);
        if (warFontLoaded) SetTextureFilter(warFont.texture, TEXTURE_FILTER_BILINEAR);
    }

    // Same Azerbaijani-codepoint system font approach as Game.cpp's azFont —
    // duplicated here rather than shared because Story and Game are never
    // alive on screen at the same time (never both need it loaded at once).
    static int cps[512];
    int count = 0;
    for (int i = 32; i < 127; i++) cps[count++] = i;
    int az[] = {
        0x00C7, 0x00E7, 0x00D6, 0x00F6, 0x00DC, 0x00FC, 0x011E, 0x011F,
        0x0130, 0x0131, 0x015E, 0x015F, 0x018F, 0x0259,
        0x2014, 0x2013,   // em dash, en dash — used in narration lines
    };
    for (int c : az) cps[count++] = c;

    const char* sysFonts[] = {
        "C:/Windows/Fonts/arial.ttf",
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/calibri.ttf",
    };
    for (const char* path : sysFonts) {
        if (FileExists(path)) {
            azFont = LoadFontEx(path, 128, cps, count);
            if (IsFontValid(azFont)) {
                azFontLoaded = true;
                SetTextureFilter(azFont.texture, TEXTURE_FILTER_BILINEAR);
                break;
            }
        }
    }

    float bw = 260.f, bh = 56.f;
    signButton = { W * 0.5f - bw * 0.5f, H * 0.72f, bw, bh };
}

Story::~Story() {
    if (warFontLoaded) UnloadFont(warFont);
    if (azFontLoaded)  UnloadFont(azFont);
}

// ─────────────────────────────────────────────────────────────────────────────
// Beat content — condensed/translated from karabakh_the_road_home_cinematic_
// script.pdf. Dialogue is rendered in Azerbaijani rather than the script's
// Russian: this project's font (azFont) only carries Latin + Azerbaijani
// diacritics, no Cyrillic, and every other spoken/UI line in the game (menu,
// death screen, the AK-scene subtitles) is already Azerbaijani — Farid and
// everyone around him would be speaking it, not Russian, so this keeps voice
// and localisation consistent rather than just working around a font gap.
// ─────────────────────────────────────────────────────────────────────────────

void Story::BuildIntroBeats() {
    using K = StoryBeat::Kind;
    beats = {
        // ACT I — Bakı, 27 sentyabr, səhər 06:15
        { K::LINE, "",        "27 sentyabr 2020. Bakı. Səhər 06:15.\nFəridin mətbəxi. Pəncərədən xəzri əsir, çay stəkanından buğ qalxır.", T_KITCHEN },
        { K::LINE, "TV DİKTOR", "Diqqət! Diqqət! Azərbaycan Respublikası Müdafiə Nazirliyinin təcili bəyanatı! Bu gün səhər, təxminən saat 06:00-da, Ermənistan silahlı qüvvələri bütün cəbhə xətti boyunca ordumuzun mövqelərini və dinc əhalinin yaşayış məntəqələrini intensiv atəşə tutdu... Ordumuz bütün cəbhə xətti boyunca əks-hücum əməliyyatına başladı!", T_KITCHEN },
        { K::LINE, "ANA",      "Fərid... Eşidirsən? Yenə Tərtəri, yenə Ağdamı atəşə tuturlar... Zəng elə əmin oğluna, bil görək nə olur! Aman Allah, yenə müharibə?..", T_KITCHEN },
        { K::LINE, "FƏRİD",    "Ana, mən həyətə. Oğlanlar qrupda yazır, hamısı bağçada yığışır. Tez xəbər bilib qayıdaram. Telefon yanımdadır, narahat olma!", T_KITCHEN },
        { K::LINE, "",        "Qapının gurultusu. Pilləkənlərlə aşağı qaçan addımlar. Ekran qaralır.", T_KITCHEN },

        { K::SIGNATURE, "", "Rzayev Fərid. Doğum ili: 1999. Könüllü səfərbərlik.", T_ENLIST },

        // ACT II — axşam, ev + bulvar
        { K::LINE, "",        "Elə həmin günün axşamı, saat 19:30. Fəridin qonaq otağı — masanın üstündə təzə çağırış vərəqəsi.", T_LIVING },
        { K::LINE, "ANA",      "Səhər mənə yalan dedin... Dedin ki, oğlanların yanına gedirsən. Sən isə o növbədə dayanmışdın. Fərid, sən iyirmi bir yaşındasan! Avtomatı ancaq şəkillərdə görmüsən. Mənim atam, sənin baban qaçqın düşərgəsində, Şuşadakı evini bir daha görmədən dünyasını dəyişdi. İndi sən də orada qalmaq istəyirsən?", T_LIVING },
        { K::LINE, "FƏRİD",    "Ana, mənə bax. Otuz ildir bizə \"qaçqın\" deyirlər. Atam bu yara ilə dünyasını dəyişdi. Mən getməsəm, həyət yoldaşlarım getməsə — bəs kim? Evimizi bizə kim qaytaracaq? Mən atam üçün gedirəm. Sənin üçün. Xeyir-dua ver mənə. Oğlun öz torpağına qayıdır.", T_LIVING },
        { K::LINE, "",        "Ana susur. Yaylığını endirir, oğlunun alnından öpür və köhnə bir dua pıçıldayır. Ekran qaralır.", T_LIVING },

        { K::LINE, "",        "Gecə saat 23:45. Bakı bulvarı. Xəzər sahili yağışdan bulanıq işıqlarla parlayır.", T_BOULEVARD },
        { K::LINE, "LEYLA",   "Ağlamayacam, qalmağını da xahiş etməyəcəm. Bilirəm ki, vətənin döyüşərkən sən kafelərdə otura bilməzsən. Amma mənə bir şey söz ver...", T_BOULEVARD },
        { K::LINE, "LEYLA",   "Bronjiletin altında gəzdir. Ürəyinin üstündə. O orda olduqca — sən sağsan, mən də səni burda gözləyəcəm. Onu mənə özün qaytaracaqsan. Eşidirsən? Özün!", T_BOULEVARD },
        { K::LINE, "",        "Fərid üzüyü ovcunda sıxır. Bulvarın səsi qulaqda ürək döyüntüsünə qarışıb kəsilir. Zülmət.", T_BOULEVARD },

        // ACT III — konvoy, KAMAZ
        { K::LINE, "",        "Gecə saat 03:30. Füzuli istiqamətinə gedən KAMAZ-ın kuzovu. Qaranlıq, tozlu yol, silah dəstələrinin cingiltisi.", T_TRUCK },
        { K::LINE, "TOĞRUL",  "Ey, bakılı! Niyə susmusan? Barmaqların incədir — dərhal bəllidir, kompüter arxasında oturmusan! Eybi yox, mənim Gəncədəki avtoservisim də gözləyər. Bu əclafları öz yüksəkliklərimizdən qovan kimi, mənə gələrsən — maşınını elə qururam ki, uçacaq! Əsas odur ki, döyüşdə məndən geri qalma, Vasif Dayının əmri olmadan başını qaldırma.", T_TRUCK },
        { K::LINE, "VASİF DAYI", "Danışdınız bəsdir... Silahınızı yoxlayın. Sığortalar. Əmr olmayana kimi patron lüləyə verilmir. Zabtora torpaq düşsə — tutulacaq, heç bir avtoservis səni xilas etməyəcək, Toğrul. Müharibə zarafat sevmir. Bu torpaq mənim nəslimin qanı ilə islanıb. İndi sizin növbənizdir dayanmaq.", T_TRUCK },
        { K::LINE, "",        "Qulaqbatırıcı fit. Göy ağappaq işıqlanır. Raket zərbəsi maşını havaya qaldırır. Qışqırıqlar. Brezent küləyə uçur.", T_TRUCK },
        { K::LINE, "",        "Fərid yanan kuzovdan lığa düşür. Qulaqlarında zəng (kontuziya). Vasif Dayı onu səngər bruşturunun arxasına dartır. Fəridin əlində ilk dəfə soyuq, əsl AK-74 var.", T_TRUCK },
    };
}

void Story::BuildOutroBeats() {
    using K = StoryBeat::Kind;
    beats = {
        // ACT IV — hospital
        { K::LINE, "",        "Qubadlı yaxınlığında yeraltı sursat bloku — səhra hospitalı. Tavandan hər partlayışdan torpaq tökülür.", T_HOSPITAL },
        { K::LINE, "ELŞƏN RZAYEV", "Təzyiq düşür! Buda jgüt, tez! Qısqac ver! Oğlum, gözlərini məndən çəkmə! Mənə bax! Mən Kapitan Elşən Rzayevəm, sən mənim stolumdasan, buradan mənim əmrim olmadan heç kim getmir! Bölüyün hələ də yüksəkliyi tutur, sən onlara sağ lazımsan! Oksigeni bura ver! Dözü, bakılı, dözü!..", T_HOSPITAL },
        { K::LINE, "",        "48 saat sonra. Fərid zirzəminin daş divarına söykənib oturub. Yanında — Qarabağ palçığına bulaşmış AK-74.", T_HOSPITAL },
        { K::LINE, "FƏRİD",    "Məni niyə tikdiniz, kapitan?.. Niyə? Toğrul mənim əllərimdə öldü. Emin Laçında dağıntıların altında qaldı. Bölüyüm yüksəkliklərdə qan tökür. Mən orda, onlarla qalmalı idim. Bu həyat mənə niyə lazımdır, burda, arxa cəbhədə? İçim boşdur. Hər şey yanıb bitdi.", T_HOSPITAL },
        { K::LINE, "ELŞƏN RZAYEV", "Sus. Məni dinlə, əsgər. Mən hər gün bu əllərimdən sənin kimi yüzlərləsini keçirirəm. Kimini tikirəm, kimini — öz əllərimlə dövlət bayrağına büküb analarına göndərirəm! Elə bilirsən bu ağrını tək sən daşıyırsan?! Sənin Toğrulun ona görə ölmədi ki, sən burda oturub burnunu çəkəsən! O öz canını verdi ki, sənin canın davam etsin! Ayağa qalxasan, bu lənətə gəlmiş avtomatı götürəsən və sentyabrda başladığınızı bitirəsən! Sənin təslim olmağa haqqın yoxdur. Arxanda Bakı var. Arxanda analar var. Qardaşının qisasını al — kor qəzəblə yox, döyüşçünün soyuq, dəmir məntiqi ilə. Onun üçün yaşa! Onun üçün döyüş! Ayağa qalx, əsgər!", T_HOSPITAL },
        { K::LINE, "ELŞƏN RZAYEV", "Get. Bölüyün əlaqədədir. Vasif Dayı səni Şuşa qayalarının ətəyində gözləyir. Sağ qayıt.", T_HOSPITAL },

        // ACT V — montage + reunion
        { K::LINE, "",        "Sıx dumanda Şuşa qayalarına hücum. Fərid Vasif Dayı ilə önd gedir. Yaxın atışma, bıçaq döyüşləri. Nəhayət — azad edilmiş şəhərin üzərində bayraq dalğalanır.", T_MONTAGE },
        { K::LINE, "",        "Bakı. 2020-ci ilin dekabrı, günəşli gün. Fəridin doğma həyəti — bütün balkonlardan Azərbaycan bayraqları asılıb, qonşular ağlayır, əl çalır.", T_REUNION },
        { K::LINE, "",        "Fərid həyətdən keçir. Sinəsində medallar: \"Şücaətə görə\", \"Füzulinin azad edilməsinə görə\", \"Şuşanın azad edilməsinə görə\". Addımları bir az axsayır — yaranın xatirəsi.", T_REUNION },
        { K::LINE, "",        "Ana qapıdan qaçıb çıxır, oğlunun sinəsinə sığınır. Arxadan Leyla yaxınlaşır — gözlərində sonsuz qürur.", T_REUNION },
        { K::LINE, "",        "Fərid boyun zəncirini çıxarır: Leylanın gümüş üzüyü və Toğrulun qanlı \"Gəncə\" şevronu. Üzüyü Leylanın ovcuna qoyur, şevronu ürəyinə sıxaraq özündə saxlayır.", T_REUNION },

        // Documentary epilogue
        { K::EPILOGUE_TEXT,  "", "44 günlük Vətən Müharibəsindəki Zəfər Azərbaycan Silahlı Qüvvələrinin 2908 şəhidinin canı bahasına qazanıldı. Fərid kimi memarlar, Toğrul kimi ustalar, Emin kimi gənc şairlər, Vasif kimi veteranlar və minlərlə başqaları — tarixi ədaləti bərpa etmək üçün öz gələcəklərini qurban verdilər.", T_BLACK },
        { K::EPILOGUE_TEXT,  "", "Torpağımızın hər yarasını xatırlayırıq. Gəncə, Bərdə və Mingəçevirin dinc sakinlərinə qarşı terror heç vaxt bağışlanmayacaq və unudulmayacaq. Bu Zəfər sadəcə torpaqların qaytarılması deyil — bu, insan ruhunun ədalətsizlik üzərində zəfəridir.", T_BLACK },
        { K::EPILOGUE_TITLE, "", "QARABAĞ AZƏRBAYCANDIR!", T_BLACK },
    };
}

void Story::Load(StoryPhase p) {
    phase = p;
    idx = 0;
    beatTimer = 0.f;
    complete = false;
    documentSigned = false;
    revealFull = false;
    if (phase == StoryPhase::INTRO) BuildIntroBeats();
    else                            BuildOutroBeats();
}

void Story::Advance() {
    idx++;
    beatTimer  = 0.f;
    revealFull = false;
    if (idx >= (int)beats.size()) complete = true;
}

// ─────────────────────────────────────────────────────────────────────────────
// Update
// ─────────────────────────────────────────────────────────────────────────────

void Story::Update(float dt) {
    if (complete || beats.empty()) return;
    beatTimer += dt;

    const StoryBeat& b = beats[idx];
    bool advancePressed = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)
                        || IsMouseButtonPressed(MOUSE_LEFT_BUTTON);

    switch (b.kind) {
        case StoryBeat::Kind::SIGNATURE: {
            if (!documentSigned) {
                Vector2 mouse = GetMousePosition();
                if (CheckCollisionPointRec(mouse, signButton) &&
                    IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
                    documentSigned = true;
                    beatTimer = 0.f;
                }
            } else if (beatTimer > 1.1f) {
                Advance();
            }
            break;
        }

        case StoryBeat::Kind::EPILOGUE_TEXT:
        case StoryBeat::Kind::EPILOGUE_TITLE: {
            float charsPerSec = 42.f;
            if ((float)b.text.size() / charsPerSec <= beatTimer) revealFull = true;
            if (advancePressed && beatTimer > 0.15f) {
                if (!revealFull) revealFull = true;   // first press: snap to full text
                else              Advance();          // second press: move on
            }
            break;
        }

        case StoryBeat::Kind::LINE:
        default: {
            if (advancePressed && beatTimer > 0.2f) Advance();
            break;
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Draw
// ─────────────────────────────────────────────────────────────────────────────

std::vector<std::string> Story::WrapText(const std::string& text, Font f, bool useFont,
                                          float fontSize, float spacing, float maxWidth) const {
    std::vector<std::string> lines;
    std::istringstream para(text);
    std::string paraLine;
    while (std::getline(para, paraLine, '\n')) {
        std::istringstream words(paraLine);
        std::string word, current;
        while (words >> word) {
            std::string trial = current.empty() ? word : current + " " + word;
            float w = useFont ? MeasureTextEx(f, trial.c_str(), fontSize, spacing).x
                               : (float)MeasureText(trial.c_str(), (int)fontSize);
            if (w > maxWidth && !current.empty()) {
                lines.push_back(current);
                current = word;
            } else {
                current = trial;
            }
        }
        lines.push_back(current);
    }
    return lines;
}

void Story::Draw() {
    BeginDrawing();

    if (beats.empty()) { ClearBackground(BLACK); EndDrawing(); return; }
    const StoryBeat& b = beats[idx];

    ClearBackground(b.tint);
    // Soft vignette so text stays readable over any tint.
    DrawRectangleGradientV(0, 0, W, (int)(H * 0.35f), Wa(BLACK, 0.55f), Wa(BLACK, 0.f));
    DrawRectangleGradientV(0, (int)(H * 0.65f), W, (int)(H * 0.35f), Wa(BLACK, 0.f), Wa(BLACK, 0.55f));

    float fadeIn = Clamp(beatTimer / 0.4f, 0.f, 1.f);
    Font  df  = azFontLoaded ? azFont : GetFontDefault();
    bool  dfl = azFontLoaded;

    switch (b.kind) {
        case StoryBeat::Kind::SIGNATURE: {
            // Static "document" card: the office panorama the script calls
            // for needs 3D assets we don't have, so the signature act itself
            // (the actual interactive beat) carries the scene. azFont
            // throughout (not warFont) — every label here has Azerbaijani
            // diacritics that BebasNeue doesn't carry.
            const char* hdr = "SABUNÇU HƏRBİ KOMİSSARLIĞI";
            float hfs = 26.f;
            Vector2 hsz = MeasureTextEx(df, hdr, hfs, 2);
            DrawTextEx(df, hdr, { W*0.5f - hsz.x*0.5f, H*0.18f }, hfs, 2, Wa(ST_GOLD, fadeIn));

            float dw = W * 0.5f, dh = H * 0.32f;
            Rectangle doc = { W*0.5f - dw*0.5f, H*0.30f, dw, dh };
            DrawRectangleRec(doc, Wa({ 235, 230, 210, 255 }, fadeIn * 0.92f));
            DrawRectangleLinesEx(doc, 2.f, Wa({ 40, 40, 36, 255 }, fadeIn));

            auto lines = WrapText(b.text, df, dfl, 20.f, 1.f, dw - 60.f);
            float ty = doc.y + 30.f;
            for (const auto& ln : lines) {
                Vector2 sz = MeasureTextEx(df, ln.c_str(), 20.f, 1.f);
                DrawTextEx(df, ln.c_str(), { doc.x + (dw - sz.x)*0.5f, ty }, 20.f, 1.f,
                           Wa({ 20, 20, 18, 255 }, fadeIn));
                ty += 26.f;
            }
            ty += 14.f;
            DrawLine((int)(doc.x + 40), (int)ty, (int)(doc.x + dw - 40), (int)ty,
                     Wa({ 20, 20, 18, 255 }, fadeIn * 0.6f));

            Color btnCol = documentSigned ? Color{ 80, 60, 30, 255 } : Color{ 148, 14, 14, 220 };
            DrawRectangleRec(signButton, Wa(btnCol, fadeIn));
            DrawRectangleLinesEx(signButton, 1.f, Wa(ST_GOLD, fadeIn));
            const char* label = documentSigned ? "İMZALANDI" : "İMZALA";
            Vector2 lsz = MeasureTextEx(df, label, 22.f, 1.f);
            DrawTextEx(df, label,
                       { signButton.x + (signButton.width - lsz.x)*0.5f,
                         signButton.y + (signButton.height - lsz.y)*0.5f },
                       22.f, 1.f, Wa(ST_TEXT, fadeIn));

            if (!documentSigned) {
                const char* hint = "SƏNƏDƏ QOL ÇƏKMƏK ÜÇÜN DÜYMƏNİ SIX";
                Vector2 hs = MeasureTextEx(df, hint, 14.f, 1.f);
                DrawTextEx(df, hint, { W*0.5f - hs.x*0.5f, signButton.y + signButton.height + 18.f },
                           14.f, 1.f, Wa(ST_HINT, fadeIn));
            }
            break;
        }

        case StoryBeat::Kind::EPILOGUE_TEXT:
        case StoryBeat::Kind::EPILOGUE_TITLE: {
            int visibleChars = revealFull ? (int)b.text.size()
                                           : (int)(beatTimer * 42.f);
            std::string shown = b.text.substr(0, (size_t)Clamp((float)visibleChars, 0.f, (float)b.text.size()));

            bool isTitle = (b.kind == StoryBeat::Kind::EPILOGUE_TITLE);
            float fs = isTitle ? 46.f : 24.f;
            float maxW = W * (isTitle ? 0.8f : 0.62f);
            auto lines = WrapText(shown, df, dfl, fs, isTitle ? 2.f : 1.f, maxW);

            float totalH = lines.size() * (fs + 10.f);
            float ty = H*0.5f - totalH*0.5f;
            Color col = isTitle ? ST_GOLD : Color{ 225, 225, 225, 255 };
            for (const auto& ln : lines) {
                Vector2 sz = dfl ? MeasureTextEx(df, ln.c_str(), fs, isTitle ? 2.f : 1.f)
                                  : Vector2{ (float)MeasureText(ln.c_str(), (int)fs), fs };
                if (dfl) DrawTextEx(df, ln.c_str(), { W*0.5f - sz.x*0.5f, ty }, fs, isTitle ? 2.f : 1.f, col);
                else     DrawText(ln.c_str(), (int)(W*0.5f - sz.x*0.5f), (int)ty, (int)fs, col);
                ty += fs + 10.f;
            }
            break;
        }

        case StoryBeat::Kind::LINE:
        default: {
            bool narration = b.speaker.empty();
            float fs = narration ? 22.f : 26.f;
            float maxW = W * 0.62f;
            auto lines = WrapText(b.text, df, dfl, fs, 1.f, maxW);

            float totalH = lines.size() * (fs + 10.f);
            float ty = H * 0.62f - totalH * 0.5f;

            if (!narration) {
                // azFont, not warFont — speaker names (Vasif Dayı, Elşən
                // Rzayev...) carry Azerbaijani diacritics BebasNeue lacks.
                Vector2 ssz = MeasureTextEx(df, b.speaker.c_str(), 20.f, 1.f);
                DrawTextEx(df, b.speaker.c_str(),
                           { W*0.5f - ssz.x*0.5f, ty - 34.f }, 20.f, 1.f, Wa(ST_GOLD, fadeIn));
            }

            for (const auto& ln : lines) {
                Vector2 sz = dfl ? MeasureTextEx(df, ln.c_str(), fs, 1.f)
                                  : Vector2{ (float)MeasureText(ln.c_str(), (int)fs), fs };
                Color c = narration ? Wa(ST_DIM, fadeIn) : Wa(ST_TEXT, fadeIn);
                if (dfl) DrawTextEx(df, ln.c_str(), { W*0.5f - sz.x*0.5f, ty }, fs, 1.f, c);
                else     DrawText(ln.c_str(), (int)(W*0.5f - sz.x*0.5f), (int)ty, (int)fs, c);
                ty += fs + 10.f;
            }
            break;
        }
    }

    // Progress + advance hint
    char prog[32];
    snprintf(prog, sizeof(prog), "%d / %d", idx + 1, (int)beats.size());
    DrawTextEx(warFont, prog, { 24.f, H - 34.f }, 14.f, 1.f, Wa(ST_HINT, 1.f));

    if (b.kind != StoryBeat::Kind::SIGNATURE) {
        const char* hint = "ENTER - davam et";
        Vector2 hs = MeasureTextEx(warFont, hint, 14.f, 1.f);
        DrawTextEx(warFont, hint, { W - hs.x - 24.f, H - 34.f }, 14.f, 1.f, Wa(ST_HINT, 1.f));
    }

    EndDrawing();
}
