#pragma once
#include "core/GameConfig.h"
#include <string>

namespace ConfigIO {
    void        Load(const std::string& path, GameConfig& cfg);
    void        Save(const std::string& path, const GameConfig& cfg);

    std::string KeyName(KeyboardKey key);
    KeyboardKey KeyFromName(const std::string& name);
}
