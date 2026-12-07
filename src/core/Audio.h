#pragma once
#include "raylib.h"
#include "core/GameConfig.h"
#include <string>

// Thin wrapper around raylib's audio module. Sounds are cached by path so
// repeated calls (menu re-entry, a line replayed) don't reload from disk.
// A missing file is silence, never an error.
//
// Asset convention: data/audio/music/*.ogg, data/audio/sfx/*.wav,
// data/audio/voice/*.wav.
namespace Audio {
    void Init();       // call once, after InitWindow
    void Shutdown();    // call once, before CloseWindow

    // Call every frame regardless of game state: pumps the music and ambience
    // streams and applies the volume sliders, so they work while dragged.
    void Update(const GameConfig& cfg);

    void PlayMusic(const std::string& path, bool loop = true);
    void StopMusic();

    // Looping background bed on the effects bus. Calling it again with the
    // same name is a no-op, so it can be called every frame.
    void PlayAmbience(const std::string& name);
    void StopAmbience();

    // Effects are named by their file in data/audio/sfx. With variants > 1 the
    // files are name_1.wav .. name_N.wav and the same one never plays twice
    // running. Each play overlaps the previous ones, at a slightly random pitch.
    void PlaySfx(const std::string& name, int variants = 1, float volume = 1.f);

    // Same, placed in the world: full volume up to refDist metres, then
    // falling off; panned by direction relative to the listener.
    void PlaySfxAt(const std::string& name, int variants, Vector3 pos,
                   float refDist, float volume = 1.f);
    void SetListener(Vector3 pos, Vector3 right);

    void StopSfx(const std::string& name);
    void PauseSfx(const std::string& name, bool pause);
    int  PlayingVoices(const std::string& name, int variants = 1);

    // Voice lines: only one plays at a time (dialogue), kept separate from
    // PlaySfx so a gunshot or footstep never cuts off a line mid-sentence.
    bool PlayVoice(const std::string& path);   // false if the file is missing/invalid
    bool IsVoicePlaying();
    void StopVoice();
}
