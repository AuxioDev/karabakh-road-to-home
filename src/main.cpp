#include "raylib.h"
#include "core/GameState.h"
#include "core/GameConfig.h"
#include "core/ConfigIO.h"
#include "menu/Menu.h"

int main() {
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(1280, 720, "Karabakh: The Road Home");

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

        GameState state = GameState::MAIN_MENU;
        Menu menu(W, H, &config);

        while (!WindowShouldClose() && state != GameState::QUIT) {
            float dt = GetFrameTime();

            switch (state) {

                case GameState::MAIN_MENU: {
                    menu.Update(dt);
                    if (menu.ShouldTransition()) {
                        state = menu.GetNextState();
                        menu.ResetTransition();
                    }
                    menu.Draw();
                    break;
                }

                case GameState::SETTINGS: {
                    BeginDrawing();
                        ClearBackground({ 8, 8, 10, 255 });
                        const char* lbl = "SETTINGS";
                        DrawText(lbl, W/2 - MeasureText(lbl, 40)/2, H/2 - 25, 40,
                                 { 180, 165, 130, 255 });
                        DrawText("Press ESC to return",
                                 W/2 - MeasureText("Press ESC to return", 18)/2,
                                 H/2 + 35, 18, { 100, 90, 74, 200 });
                    EndDrawing();
                    if (IsKeyPressed(KEY_ESCAPE)) { state = GameState::MAIN_MENU; menu.SuppressEscOnce(); }
                    break;
                }

                case GameState::CREDITS: {
                    BeginDrawing();
                        ClearBackground({ 8, 8, 10, 255 });
                        const char* lbl2 = "CREDITS";
                        DrawText(lbl2, W/2 - MeasureText(lbl2, 40)/2, H/2 - 25, 40,
                                 { 180, 165, 130, 255 });
                        DrawText("Press ESC to return",
                                 W/2 - MeasureText("Press ESC to return", 18)/2,
                                 H/2 + 35, 18, { 100, 90, 74, 200 });
                    EndDrawing();
                    if (IsKeyPressed(KEY_ESCAPE)) { state = GameState::MAIN_MENU; menu.SuppressEscOnce(); }
                    break;
                }

                case GameState::PLAYING: {
                    BeginDrawing();
                        ClearBackground({ 5, 8, 5, 255 });
                        const char* msg = "GAMEPLAY  -  COMING SOON";
                        DrawText(msg, W/2 - MeasureText(msg, 28)/2, H/2 - 14, 28,
                                 { 155, 178, 138, 255 });
                        DrawText("Press ESC to return to menu",
                                 W/2 - MeasureText("Press ESC to return to menu", 16)/2,
                                 H/2 + 32, 16, { 88, 100, 78, 200 });
                    EndDrawing();
                    if (IsKeyPressed(KEY_ESCAPE)) { state = GameState::MAIN_MENU; menu.SuppressEscOnce(); }
                    break;
                }

                default: break;
            }
        }

        ConfigIO::Save("data/config.ini", config);
    }

    CloseWindow();
    return 0;
}
