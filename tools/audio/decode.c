/* OGG -> 16-bit WAV for gen_sfx.py: decode in.ogg out.wav
   Links raylib; opens no window or audio device. Not part of the game build. */
#include "raylib.h"

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    Wave w = LoadWave(argv[1]);
    if (!w.frameCount) return 1;
    WaveFormat(&w, w.sampleRate, 16, w.channels);
    return ExportWave(w, argv[2]) ? 0 : 1;
}
