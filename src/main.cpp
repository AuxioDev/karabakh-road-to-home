#include "raylib.h"
#include "core/GameState.h"
#include "core/GameConfig.h"
#include "core/ConfigIO.h"
#include "core/Audio.h"
#include "menu/Menu.h"
#include "screens/SettingsScreen.h"
#include "screens/CreditsScreen.h"
#include "story/Story.h"
#include "game/Game.h"

int main() {
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(1920, 1080, "Karabakh: The Road Home");
    Audio::Init();

    int monitor = GetCurrentMonitor();
    int W = GetMonitorWidth(monitor);
    int H = GetMonitorHeight(monitor);
    SetWindowSize(W, H);
    ToggleFullscreen();

    SetExitKey(KEY_NULL);
    SetTargetFPS(60);

    {
        // Block scope ensures destructors fire before CloseWindow()
        GameConfig config;
        ConfigIO::Load("data/config.ini", config);

        GameState      state    = GameState::MAIN_MENU;
        Menu           menu(W, H, &config);
        SettingsScreen settings(W, H, &config);
        CreditsScreen  credits(W, H);
        Story          story(W, H);
        StoryPhase     storyPhase = StoryPhase::INTRO;
        Game           game(W, H, &config);

        while (!WindowShouldClose() && state != GameState::QUIT) {
            float dt = GetFrameTime();

            switch (state) {

                case GameState::MAIN_MENU: {
                    menu.Update(dt);
                    if (menu.ShouldTransition()) {
                        GameState next = menu.GetNextState();
                        menu.ResetTransition();
                        state = next;
                        if (state == GameState::SETTINGS)
                            settings.Open();
                        else if (state == GameState::CREDITS)
                            credits.Open();
                        else if (state == GameState::STORY) {
                            storyPhase = StoryPhase::INTRO;
                            story.Load(storyPhase);
                        }
                    }
                    menu.Draw();
                    break;
                }

                case GameState::STORY: {
                    story.Update(dt);
                    story.Draw();
                    if (story.IsComplete()) {
                        if (storyPhase == StoryPhase::INTRO) {
                            state = GameState::PLAYING;
                            game.Open();
                        } else {
                            state = GameState::MAIN_MENU;
                            menu.SuppressEscOnce();
                        }
                    }
                    break;
                }

                case GameState::SETTINGS: {
                    settings.Update(dt);
                    settings.Draw();
                    if (settings.ShouldClose()) {
                        settings.ResetClose();
                        ConfigIO::Save("data/config.ini", config);
                        state = GameState::MAIN_MENU;
                        menu.SuppressEscOnce();
                    }
                    break;
                }

                case GameState::CREDITS: {
                    credits.Update(dt);
                    credits.Draw();
                    if (credits.ShouldClose()) {
                        credits.ResetClose();
                        state = GameState::MAIN_MENU;
                        menu.SuppressEscOnce();
                    }
                    break;
                }

                case GameState::PLAYING: {
                    game.Update(dt);
                    game.Draw();
                    if (game.ShouldReturnToMenu()) {
                        game.ResetReturn();
                        state = GameState::MAIN_MENU;
                        menu.SuppressEscOnce();
                    } else if (game.IsVictory()) {
                        game.ResetVictory();
                        storyPhase = StoryPhase::OUTRO;
                        story.Load(storyPhase);
                        state = GameState::STORY;
                    }
                    break;
                }

                default: break;
            }
        }

        ConfigIO::Save("data/config.ini", config);
    }

    Audio::Shutdown();
    CloseWindow();
    return 0;
}
