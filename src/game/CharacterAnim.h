#pragma once

// Playback state of one animated character: plain data, safe without a window.
// CharacterModel plays it and draws it.
struct CharacterAnim {
    int   clip     = -1;
    float time     = 0.f;
    bool  loop     = true;
    int   prevClip = -1;      // being faded out
    float prevTime = 0.f;
    float fade     = 1.f;     // 0 = prevClip, 1 = clip
    float fadeTime = 0.15f;
};
