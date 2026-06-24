#include "core/ConfigIO.h"
#include <fstream>
#include <algorithm>
#include <stdexcept>

// ---------------------------------------------------------------------------
// Key name table
// ---------------------------------------------------------------------------
namespace {

struct KeyEntry { KeyboardKey key; const char* name; };

static const KeyEntry kKeyTable[] = {
    // Letters
    { KEY_A,"A" },{ KEY_B,"B" },{ KEY_C,"C" },{ KEY_D,"D" },{ KEY_E,"E" },
    { KEY_F,"F" },{ KEY_G,"G" },{ KEY_H,"H" },{ KEY_I,"I" },{ KEY_J,"J" },
    { KEY_K,"K" },{ KEY_L,"L" },{ KEY_M,"M" },{ KEY_N,"N" },{ KEY_O,"O" },
    { KEY_P,"P" },{ KEY_Q,"Q" },{ KEY_R,"R" },{ KEY_S,"S" },{ KEY_T,"T" },
    { KEY_U,"U" },{ KEY_V,"V" },{ KEY_W,"W" },{ KEY_X,"X" },{ KEY_Y,"Y" },
    { KEY_Z,"Z" },
    // Number row
    { KEY_ZERO,"0" },{ KEY_ONE,"1" },{ KEY_TWO,"2" },{ KEY_THREE,"3" },
    { KEY_FOUR,"4" },{ KEY_FIVE,"5" },{ KEY_SIX,"6" },{ KEY_SEVEN,"7" },
    { KEY_EIGHT,"8" },{ KEY_NINE,"9" },
    // Common
    { KEY_SPACE,       "SPACE"       },
    { KEY_ENTER,       "ENTER"       },
    { KEY_ESCAPE,      "ESCAPE"      },
    { KEY_TAB,         "TAB"         },
    { KEY_BACKSPACE,   "BACKSPACE"   },
    { KEY_DELETE,      "DELETE"      },
    { KEY_INSERT,      "INSERT"      },
    { KEY_HOME,        "HOME"        },
    { KEY_END,         "END"         },
    { KEY_PAGE_UP,     "PAGE_UP"     },
    { KEY_PAGE_DOWN,   "PAGE_DOWN"   },
    // Arrows
    { KEY_UP,    "UP"    },
    { KEY_DOWN,  "DOWN"  },
    { KEY_LEFT,  "LEFT"  },
    { KEY_RIGHT, "RIGHT" },
    // Modifiers
    { KEY_LEFT_SHIFT,   "LEFT_SHIFT"  },
    { KEY_RIGHT_SHIFT,  "RIGHT_SHIFT" },
    { KEY_LEFT_CONTROL, "LEFT_CTRL"   },
    { KEY_RIGHT_CONTROL,"RIGHT_CTRL"  },
    { KEY_LEFT_ALT,     "LEFT_ALT"    },
    { KEY_RIGHT_ALT,    "RIGHT_ALT"   },
    // Function keys
    { KEY_F1,"F1" },{ KEY_F2,"F2" },{ KEY_F3,"F3"  },{ KEY_F4,"F4"  },
    { KEY_F5,"F5" },{ KEY_F6,"F6" },{ KEY_F7,"F7"  },{ KEY_F8,"F8"  },
    { KEY_F9,"F9" },{ KEY_F10,"F10" },{ KEY_F11,"F11" },{ KEY_F12,"F12" },
    // Numpad
    { KEY_KP_0,"KP_0" },{ KEY_KP_1,"KP_1" },{ KEY_KP_2,"KP_2" },
    { KEY_KP_3,"KP_3" },{ KEY_KP_4,"KP_4" },{ KEY_KP_5,"KP_5" },
    { KEY_KP_6,"KP_6" },{ KEY_KP_7,"KP_7" },{ KEY_KP_8,"KP_8" },
    { KEY_KP_9,"KP_9" },
    { KEY_KP_ENTER,    "KP_ENTER"    },
    { KEY_KP_ADD,      "KP_ADD"      },
    { KEY_KP_SUBTRACT, "KP_SUBTRACT" },
    { KEY_KP_MULTIPLY, "KP_MULTIPLY" },
    { KEY_KP_DIVIDE,   "KP_DIVIDE"   },
    // Sentinel
    { KEY_NULL, "NONE" },
};

static constexpr int kKeyTableSize = sizeof(kKeyTable) / sizeof(kKeyTable[0]);

static std::string Trim(const std::string& s) {
    const char* ws = " \t\r\n";
    size_t a = s.find_first_not_of(ws);
    if (a == std::string::npos) return {};
    size_t b = s.find_last_not_of(ws);
    return s.substr(a, b - a + 1);
}

static std::string ToUpper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), ::toupper);
    return s;
}

} // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
namespace ConfigIO {

std::string KeyName(KeyboardKey key) {
    for (int i = 0; i < kKeyTableSize; i++)
        if (kKeyTable[i].key == key) return kKeyTable[i].name;
    return "NONE";
}

KeyboardKey KeyFromName(const std::string& name) {
    std::string upper = ToUpper(name);
    for (int i = 0; i < kKeyTableSize; i++)
        if (ToUpper(kKeyTable[i].name) == upper) return kKeyTable[i].key;
    return KEY_NULL;
}

void Load(const std::string& path, GameConfig& cfg) {
    std::ifstream f(path);
    if (!f.is_open()) return;   // no file yet — keep struct defaults

    std::string line;
    while (std::getline(f, line)) {
        line = Trim(line);
        if (line.empty() || line[0] == '#' || line[0] == '[') continue;

        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;

        std::string k = Trim(line.substr(0, eq));
        std::string v = Trim(line.substr(eq + 1));
        if (k.empty() || v.empty()) continue;

        try {
            // Controls
            if      (k == "key_forward")         cfg.keyForward       = KeyFromName(v);
            else if (k == "key_backward")        cfg.keyBackward      = KeyFromName(v);
            else if (k == "key_left")            cfg.keyLeft          = KeyFromName(v);
            else if (k == "key_right")           cfg.keyRight         = KeyFromName(v);
            else if (k == "key_sprint")          cfg.keySprint        = KeyFromName(v);
            else if (k == "key_crouch")          cfg.keyCrouch        = KeyFromName(v);
            else if (k == "key_jump")            cfg.keyJump          = KeyFromName(v);
            else if (k == "key_reload")          cfg.keyReload        = KeyFromName(v);
            else if (k == "key_interact")        cfg.keyInteract      = KeyFromName(v);
            else if (k == "key_inventory")       cfg.keyInventory     = KeyFromName(v);
            else if (k == "key_map")             cfg.keyMap           = KeyFromName(v);
            else if (k == "key_pause")           cfg.keyPause         = KeyFromName(v);
            // Mouse
            else if (k == "mouse_sensitivity")   cfg.mouseSensitivity = std::stof(v);
            else if (k == "invert_y")            cfg.invertY          = (v == "1" || v == "true");
            // Audio
            else if (k == "master_volume")       cfg.masterVolume     = std::stof(v);
            else if (k == "music_volume")        cfg.musicVolume      = std::stof(v);
            else if (k == "sfx_volume")          cfg.sfxVolume        = std::stof(v);
            // Video
            else if (k == "grain_intensity")     cfg.grainIntensity   = std::stof(v);
            else if (k == "brightness")          cfg.brightness       = std::stof(v);
        } catch (...) {
            // bad value in file — leave field at its current default
        }
    }
}

void Save(const std::string& path, const GameConfig& cfg) {
    std::ofstream f(path);
    if (!f.is_open()) return;

    f << "# Karabakh: The Road Home - configuration\n"
      << "# Edit manually or use the in-game Settings menu.\n\n";

    f << "[controls]\n"
      << "key_forward="   << KeyName(cfg.keyForward)   << "\n"
      << "key_backward="  << KeyName(cfg.keyBackward)  << "\n"
      << "key_left="      << KeyName(cfg.keyLeft)       << "\n"
      << "key_right="     << KeyName(cfg.keyRight)      << "\n"
      << "key_sprint="    << KeyName(cfg.keySprint)     << "\n"
      << "key_crouch="    << KeyName(cfg.keyCrouch)     << "\n"
      << "key_jump="      << KeyName(cfg.keyJump)       << "\n"
      << "key_reload="    << KeyName(cfg.keyReload)     << "\n"
      << "key_interact="  << KeyName(cfg.keyInteract)   << "\n"
      << "key_inventory=" << KeyName(cfg.keyInventory)  << "\n"
      << "key_map="       << KeyName(cfg.keyMap)        << "\n"
      << "key_pause="     << KeyName(cfg.keyPause)      << "\n\n";

    f << "[mouse]\n"
      << "mouse_sensitivity=" << cfg.mouseSensitivity           << "\n"
      << "invert_y="          << (cfg.invertY ? "1" : "0")      << "\n\n";

    f << "[audio]\n"
      << "master_volume=" << cfg.masterVolume << "\n"
      << "music_volume="  << cfg.musicVolume  << "\n"
      << "sfx_volume="    << cfg.sfxVolume    << "\n\n";

    f << "[video]\n"
      << "grain_intensity=" << cfg.grainIntensity << "\n"
      << "brightness="      << cfg.brightness     << "\n";
}

} // namespace ConfigIO
