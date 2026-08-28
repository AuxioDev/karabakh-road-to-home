#pragma once

enum class GameState {
    MAIN_MENU,
    SETTINGS,
    CREDITS,
    STORY,      // pre-/post-battle narrative beats (see Story class)
    PLAYING,
    QUIT
};
