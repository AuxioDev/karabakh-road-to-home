#include "core/SaveSystem.h"
#include <fstream>
#include <cstdio>

namespace SaveSystem {

static bool writesDisabled = false;

void DisableWrites() { writesDisabled = true; }

bool Exists(const std::string& path) {
    std::ifstream f(path);
    return f.is_open();
}

bool Load(const std::string& path, SaveData& out) {
    std::ifstream f(path);
    if (!f.is_open()) return false;

    SaveData result;
    bool     sawStage = false;

    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq);
        std::string v = line.substr(eq + 1);
        if (k == "stage") {
            try { result.stage = std::stoi(v); sawStage = true; }
            catch (...) { return false; }
        }
    }

    if (!sawStage) return false;
    out = result;
    return true;
}

void Save(const std::string& path, const SaveData& data) {
    if (writesDisabled) return;
    std::ofstream f(path);
    if (!f.is_open()) return;
    f << "# Karabakh: The Road Home - checkpoint save\n"
      << "stage=" << data.stage << "\n";
}

void Delete(const std::string& path) {
    if (writesDisabled) return;
    std::remove(path.c_str());
}

} // namespace SaveSystem
