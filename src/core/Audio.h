#pragma once
#include <string>

// Thin wrapper around raylib's audio module. Sounds are cached by path so
// repeated calls (menu re-entry, a line replayed) don't reload from disk.
//
// Asset convention (directories don't exist yet — create them as content
// arrives): data/audio/music/*.ogg, data/audio/sfx/*.wav, data/audio/voice/*.wav.
namespace Audio {
    void Init();       // call once, after InitWindow
    void Shutdown();    // call once, before CloseWindow

    void PlayMusic(const std::string& path, bool loop = true);
    void StopMusic();
    void UpdateMusic();   // call every frame regardless of game state

    void PlaySfx(const std::string& path);   // fire-and-forget one-shot

    // Voice lines: only one plays at a time (dialogue), kept separate from
    // PlaySfx so a gunshot or footstep never cuts off a line mid-sentence.
    bool PlayVoice(const std::string& path);   // false if the file is missing/invalid
    bool IsVoicePlaying();
    void StopVoice();
}
