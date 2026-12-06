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
#include <cmath>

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
        StoryPhase     storyPhase = StoryPhase::SIGNATURE;
        Game           game(W, H, &config);

        while (!WindowShouldClose() && state != GameState::QUIT) {
            // raylib measures GetFrameTime() from the *previous* EndDrawing()
            // call, and CORE.Time.previous is stamped at InitWindow() — so
            // the very first frame's dt covers Game's entire (multi-second,
            // asset-heavy) constructor above, not one frame. Every fade/
            // animation keyed on dt would otherwise jump straight to its end
            // state on frame 1 (menu fade-in, cutscene FadeAlpha, ...).
            float dt = fminf(GetFrameTime(), 1.f / 20.f);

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
                        else if (state == GameState::PLAYING) {
                            if (menu.WantsContinue()) game.ContinueFromSave();
                            else                       game.Open();   // kicks off Act I's kitchen cutscene
                        }
                    }
                    menu.Draw();
                    break;
                }

                // The two beats Game hands off to Story for — see Game::
                // NeedsStorySignature/NeedsStoryEpilogue — while everything
                // else plays as a 3D Cutscene inside GameState::PLAYING.
                case GameState::STORY: {
                    story.Update(dt);
                    story.Draw();
                    if (story.IsComplete()) {
                        if (storyPhase == StoryPhase::SIGNATURE) {
                            game.ContinueAfterSignature();
                            state = GameState::PLAYING;
                        } else {
                            // Epilogue finished — the whole playthrough is
                            // done, so the checkpoint save no longer applies
                            // (leaving it would make CONTINUE just replay
                            // the reunion cutscene forever).
                            Game::ClearSave();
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
                        // Acts IV-V's 3D cutscenes (hospital, reunion) run
                        // inside Game itself — state stays PLAYING.
                        game.ResetVictory();
                        game.OpenOutroNarrative();
                    } else if (game.NeedsStorySignature()) {
                        // Game::Open()'s DisableCursor() (FPS look) is still
                        // in effect — without this the cursor stays hidden/
                        // locked and the signature button is unclickable.
                        EnableCursor();
                        storyPhase = StoryPhase::SIGNATURE;
                        story.Load(storyPhase);
                        state = GameState::STORY;
                    } else if (game.NeedsStoryEpilogue()) {
                        EnableCursor();
                        storyPhase = StoryPhase::EPILOGUE;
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
