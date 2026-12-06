#pragma once
#include <string>

// Narrative checkpoint save — this is a linear, single-playthrough story FPS
// (see Game::NarrativeStage), so "save" means "which act-boundary checkpoint
// to resume at", not a free-form world snapshot. One slot, one file — same
// scope as ConfigIO's settings file, same plain key=value format.
namespace SaveSystem {

struct SaveData {
    int stage = 0;   // mirrors Game::NarrativeStage's underlying int value
};

bool Exists(const std::string& path);
bool Load(const std::string& path, SaveData& out);   // false = no/unreadable file, out untouched
void Save(const std::string& path, const SaveData& data);
void Delete(const std::string& path);

void DisableWrites();   // dev runs (core/DevArgs): Save/Delete become no-ops

} // namespace SaveSystem
