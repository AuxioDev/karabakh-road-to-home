#include "core/Audio.h"
#include "raylib.h"
#include "raymath.h"
#include <cmath>
#include <cstdlib>
#include <unordered_map>
#include <vector>

namespace {
    bool  initialized  = false;
    Music music        = {};
    bool  musicLoaded  = false;

    Music       ambience       = {};
    bool        ambienceLoaded = false;
    std::string ambienceName;

    // One effect file and its simultaneous voices: voices[0] is the sound
    // itself, the rest are aliases sharing its samples.
    struct Sfx {
        std::vector<Sound> voices;   // empty = file missing
        size_t             next = 0;
    };
    // Per file, so 3 variants give 18. The longest burst of 1 s shots needs ~10.
    constexpr size_t kMaxVoices = 6;
    // 100% on the slider: the files are mixed to sum above 1.0 in a firefight.
    constexpr float  kHeadroom  = 0.7f;

    std::unordered_map<std::string, Sfx> sfxCache;
    std::unordered_map<std::string, int> lastVariant;

    float   sfxBus        = 1.f;
    float   musicBus      = 1.f;
    Vector3 listenerPos   = {};
    Vector3 listenerRight = { 1.f, 0.f, 0.f };

    std::unordered_map<std::string, Sound> voiceCache;
    std::string currentVoicePath;

    // Own generator: sound must not disturb the seeded gameplay rolls.
    float Rand01() { return (float)rand() / (float)RAND_MAX; }

    std::string SfxPath(const std::string& name, int variant) {
        std::string p = "data/audio/sfx/" + name;
        if (variant > 0) p += "_" + std::to_string(variant);
        return p + ".wav";
    }

    void PlayVoiceOf(const std::string& path, float volume, float pan) {
        auto it = sfxCache.find(path);
        if (it == sfxCache.end()) {
            Sfx sfx;
            if (FileExists(path.c_str())) {
                Sound s = LoadSound(path.c_str());
                if (IsSoundValid(s)) sfx.voices.push_back(s);
            }
            it = sfxCache.emplace(path, sfx).first;
        }
        Sfx& sfx = it->second;
        if (sfx.voices.empty()) return;

        size_t pick = sfx.voices.size();
        for (size_t i = 0; i < sfx.voices.size(); i++)
            if (!IsSoundPlaying(sfx.voices[i])) { pick = i; break; }
        if (pick == sfx.voices.size()) {
            if (pick < kMaxVoices) {
                sfx.voices.push_back(LoadSoundAlias(sfx.voices[0]));
            } else {
                sfx.next = (sfx.next + 1) % kMaxVoices;   // all busy: take over the oldest
                pick = sfx.next;
            }
        }
        Sound& v = sfx.voices[pick];
        SetSoundVolume(v, volume * sfxBus);
        SetSoundPitch(v, 0.96f + 0.08f * Rand01());
        SetSoundPan(v, pan);
        PlaySound(v);
    }

    int PickVariant(const std::string& name, int variants) {
        if (variants <= 1) return 0;
        int& last = lastVariant[name];
        int  v    = 1 + rand() % variants;
        if (v == last) v = v % variants + 1;
        last = v;
        return v;
    }
}

namespace Audio {

void Init() {
    if (initialized) return;
    InitAudioDevice();
    initialized = IsAudioDeviceReady();
}

void Shutdown() {
    if (!initialized) return;
    if (musicLoaded) UnloadMusicStream(music);
    if (ambienceLoaded) UnloadMusicStream(ambience);
    musicLoaded = ambienceLoaded = false;
    ambienceName.clear();
    for (auto& kv : sfxCache) {
        auto& voices = kv.second.voices;
        for (size_t i = voices.size(); i-- > 1; ) UnloadSoundAlias(voices[i]);
        if (!voices.empty()) UnloadSound(voices[0]);
    }
    for (auto& kv : voiceCache) UnloadSound(kv.second);
    sfxCache.clear();
    voiceCache.clear();
    CloseAudioDevice();
    initialized = false;
}

void PlayMusic(const std::string& path, bool loop) {
    if (!initialized) return;
    if (musicLoaded) { StopMusicStream(music); UnloadMusicStream(music); musicLoaded = false; }
    if (!FileExists(path.c_str())) return;
    music = LoadMusicStream(path.c_str());
    musicLoaded = IsMusicValid(music);
    if (musicLoaded) {
        music.looping = loop;
        PlayMusicStream(music);
    }
}

void StopMusic() {
    if (musicLoaded) StopMusicStream(music);
}

void Update(const GameConfig& cfg) {
    if (!initialized) return;
    musicBus = cfg.musicVolume;
    sfxBus   = cfg.sfxVolume;
    SetMasterVolume(cfg.masterVolume * kHeadroom);
    if (musicLoaded) {
        SetMusicVolume(music, musicBus);
        UpdateMusicStream(music);
    }
    if (ambienceLoaded) {
        SetMusicVolume(ambience, sfxBus);
        UpdateMusicStream(ambience);
    }
}

void PlayAmbience(const std::string& name) {
    if (!initialized || name == ambienceName) return;
    StopAmbience();
    ambienceName = name;   // remembered even if missing: don't retry every frame
    std::string path = SfxPath(name, 0);
    if (!FileExists(path.c_str())) return;
    ambience       = LoadMusicStream(path.c_str());
    ambienceLoaded = IsMusicValid(ambience);
    if (ambienceLoaded) {
        ambience.looping = true;
        SetMusicVolume(ambience, sfxBus);
        PlayMusicStream(ambience);
    }
}

void StopAmbience() {
    if (ambienceLoaded) UnloadMusicStream(ambience);
    ambienceLoaded = false;
    ambienceName.clear();
}

void PlaySfx(const std::string& name, int variants, float volume) {
    if (!initialized) return;
    PlayVoiceOf(SfxPath(name, PickVariant(name, variants)), volume, 0.5f);
}

void PlaySfxAt(const std::string& name, int variants, Vector3 pos, float refDist, float volume) {
    if (!initialized) return;
    Vector3 to   = Vector3Subtract(pos, listenerPos);
    float   dist = Vector3Length(to);
    float   gain = refDist / (refDist + 0.6f * fmaxf(0.f, dist - refDist));
    if (volume * gain < 0.01f) return;

    float side = dist > 0.01f ? Vector3DotProduct(to, listenerRight) / dist : 0.f;
    // raylib: 1 = left, 0 = right. 0.4, not 0.5: the far ear still hears a bit.
    PlayVoiceOf(SfxPath(name, PickVariant(name, variants)), volume * gain, 0.5f - 0.4f * side);
}

void SetListener(Vector3 pos, Vector3 right) {
    listenerPos   = pos;
    listenerRight = right;
}

void StopSfx(const std::string& name) {
    auto it = sfxCache.find(SfxPath(name, 0));
    if (it == sfxCache.end()) return;
    for (auto& v : it->second.voices) StopSound(v);
}

void PauseSfx(const std::string& name, bool pause) {
    auto it = sfxCache.find(SfxPath(name, 0));
    if (it == sfxCache.end()) return;
    for (auto& v : it->second.voices) {
        if (pause) PauseSound(v);
        else       ResumeSound(v);
    }
}

int PlayingVoices(const std::string& name, int variants) {
    int n = 0;
    for (int i = (variants > 1 ? 1 : 0); i <= (variants > 1 ? variants : 0); i++) {
        auto it = sfxCache.find(SfxPath(name, i));
        if (it == sfxCache.end()) continue;
        for (auto& v : it->second.voices) n += IsSoundPlaying(v) ? 1 : 0;
    }
    return n;
}

bool PlayVoice(const std::string& path) {
    if (!initialized) return false;
    auto it = voiceCache.find(path);
    if (it == voiceCache.end()) {
        if (!FileExists(path.c_str())) return false;
        Sound s = LoadSound(path.c_str());
        if (!IsSoundValid(s)) return false;
        it = voiceCache.emplace(path, s).first;
    }
    // Cut whatever line is already playing before starting the new one —
    // dialogue doesn't overlap.
    if (!currentVoicePath.empty()) {
        auto cur = voiceCache.find(currentVoicePath);
        if (cur != voiceCache.end()) StopSound(cur->second);
    }
    SetSoundVolume(it->second, sfxBus);
    PlaySound(it->second);
    currentVoicePath = path;
    return true;
}

bool IsVoicePlaying() {
    if (currentVoicePath.empty()) return false;
    auto it = voiceCache.find(currentVoicePath);
    return it != voiceCache.end() && IsSoundPlaying(it->second);
}

void StopVoice() {
    if (currentVoicePath.empty()) return;
    auto it = voiceCache.find(currentVoicePath);
    if (it != voiceCache.end()) StopSound(it->second);
}

} // namespace Audio
