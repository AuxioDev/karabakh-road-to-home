#include "raylib.h"
#include "core/GameState.h"
#include "core/GameConfig.h"
#include "core/ConfigIO.h"
#include "core/Audio.h"
#include "core/DevArgs.h"
#include "core/SaveSystem.h"
#include "dev/SelfTest.h"
#include "menu/Menu.h"
#include "screens/SettingsScreen.h"
#include "screens/CreditsScreen.h"
#include "story/Story.h"
#include "game/Game.h"
#include <cmath>

int main(int argc, char** argv) {
    if (!DevArgs::Parse(argc, argv)) return 2;
    const DevArgs::Args& dev = DevArgs::Get();
    if (dev.selftest) return SelfTest::Run() == 0 ? 0 : 1;
    if (dev.any) SaveSystem::DisableWrites();   // dev runs never touch the user's save

    // Don't steal focus from whoever is at the desktop during a screenshot run.
    if (dev.Unattended()) SetConfigFlags(FLAG_WINDOW_UNFOCUSED);
    SetConfigFlags(dev.bench ? FLAG_MSAA_4X_HINT : FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(dev.windowed ? dev.width : 1920, dev.windowed ? dev.height : 1080,
               "Karabakh: The Road Home");
    if (dev.hasSeed) SetRandomSeed(dev.seed);   // after InitWindow, which reseeds from the clock
    Audio::Init();

    int W = dev.width, H = dev.height;
    if (!dev.windowed) {
        int monitor = GetCurrentMonitor();
        W = GetMonitorWidth(monitor);
        H = GetMonitorHeight(monitor);
        SetWindowSize(W, H);
        ToggleFullscreen();
    }

    SetExitKey(KEY_NULL);
    SetTargetFPS(dev.bench ? 0 : 60);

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

        if (dev.stage == "battle") {
            game.OpenBattle();
            state = GameState::PLAYING;
        } else if (!dev.stage.empty()) {
            game.OpenScene(dev.stage, dev.sceneTime);
            state = GameState::PLAYING;
        }
        const double loopStart = GetTime();
        long         frames    = 0;

        while (!WindowShouldClose() && state != GameState::QUIT) {
            if (dev.quitAfter >= 0.f && GetTime() - loopStart >= dev.quitAfter) break;

            // raylib measures GetFrameTime() from the *previous* EndDrawing()
            // call, and CORE.Time.previous is stamped at InitWindow() — so
            // the very first frame's dt covers Game's entire (multi-second,
            // asset-heavy) constructor above, not one frame. Every fade/
            // animation keyed on dt would otherwise jump straight to its end
            // state on frame 1 (menu fade-in, cutscene FadeAlpha, ...).
            float dt = fminf(GetFrameTime(), 1.f / 20.f);
            frames++;
            Audio::Update(config);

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
                        if (!dev.any) ConfigIO::Save("data/config.ini", config);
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

        if (dev.bench && frames > 0) {
            double s = GetTime() - loopStart;
            TraceLog(LOG_INFO, "DEV: %ld frames, %.2f ms average, %.0f FPS", frames, s / frames * 1000.0, frames / s);
        }
        if (!dev.any) ConfigIO::Save("data/config.ini", config);
    }

    Audio::Shutdown();
    CloseWindow();
    return DevArgs::ShotOk() ? 0 : 1;
}
