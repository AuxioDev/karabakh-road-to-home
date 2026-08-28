#include "core/Audio.h"
#include "raylib.h"
#include <unordered_map>

namespace {
    bool  initialized  = false;
    Music music        = {};
    bool  musicLoaded  = false;

    std::unordered_map<std::string, Sound> sfxCache;
    std::unordered_map<std::string, Sound> voiceCache;
    std::string currentVoicePath;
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
    for (auto& kv : sfxCache)   UnloadSound(kv.second);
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

void UpdateMusic() {
    if (musicLoaded) UpdateMusicStream(music);
}

void PlaySfx(const std::string& path) {
    if (!initialized) return;
    auto it = sfxCache.find(path);
    if (it == sfxCache.end()) {
        if (!FileExists(path.c_str())) return;
        Sound s = LoadSound(path.c_str());
        if (!IsSoundValid(s)) return;
        it = sfxCache.emplace(path, s).first;
    }
    PlaySound(it->second);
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
