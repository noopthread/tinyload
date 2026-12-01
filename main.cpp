#include "tinyload.h"

int stage1() {
    auto error = tinyload::generate_config_header("config.ini", "config.h", "config");
    if (error.has_value()) {
        std::cout << *error << std::endl;
        return 1;
    }

    error = tinyload::generate_handler_header(
        ".",
        "png",
        "textures.h",
        "textures",
        "Texture2D",
        "LoadTexture",
        "UnloadTexture",
        "<raylib.h>"
    );
    if (error.has_value()) {
        std::cout << *error << std::endl;
        return 1;
    }

    return 0;
}

// #include "config.h"
// #include "textures.h"
// #include <raylib.h>
// int stage2() {
//     SetTraceLogLevel(LOG_WARNING);
//     InitWindow(800, 600, "tinyload");
//     SetTargetFPS(60);
//     while (!WindowShouldClose()) {
//         BeginDrawing();
//         ClearBackground(DARKBROWN);
//         config._handler.poll();
//         if (config._loader.latest_error.has_value()) {
//             DrawText(config._loader.latest_error.value().c_str(), 100, 100, 32, RED);
//         } else {
//             textures._handler.poll();
//             DrawTexture(textures.player, config.player.x, config.player.y, WHITE);
//         }
//         EndDrawing();
//     }
//     return 0;
// }

int main() {
    return stage1();
    // return stage2();
}
