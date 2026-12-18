// The mod's settings and the menu that changes them: D-pad Up opens it during play (either player), Up/Down choose,
// Left/Right or A change, B closes. Without a second player there is only the character select. The game goes on behind it, without
// the pad of whoever opened it. Everything is kept on the SD card, see config.h.
#pragma once

enum CameraMode { cCameraVertical, cCameraHorizontal, cCameraShared };

struct Settings {
    int camera = cCameraVertical;
    int carry = 1;                          // the players can pick each other up
    int bubble = 1;                         // who dies flies back in a bubble (off: is away until he presses A)
    int fast = 0;                           // splitscreen: far things fade out, shadows end at the normal distance, no sun rays or flares
    int character[2] = {};                  // of player 1 and 2, see characters.h; from the next stage on
    // Mario 64
    int cappy = 1;                          // he throws Cappy (X)
    int limitCaps = 1;                      // caps as in SM64: timed, one per moon (off: the D-pad toggles them, stacked, for good)
    int lighting = 0;                       // 0: Odyssey's, 1: no sun, 2: SM64's look
    int noCapMusic = 0;                     // special caps don't play SM64's cap music (Odyssey's level music goes on)
    int noSandStuck = 1;                    // big falls into sand or snow: fall damage, not stuck in the ground
    int snapshot = 0;                       // D-pad Down opens Snapshot Mode (instead of the vanish cap)
};
extern Settings gSettings;
extern const char* const cCameraNames[3];
extern const char* const cOnOffNames[2];
extern const char* const cLightingNames[3];

namespace hk::gfx { class DebugRenderer; }

namespace menu {
    constexpr int cNoPlayer = -2, cAway = -3;    // single player; player 2 is out, or has no controller
    // once a frame of play, before the players read their pads. ports: of player 1 and 2 (cNoPlayer, cAway: not there now)
    void update(const int (&ports)[2], bool canOpen);
    void close();
    bool isOpen();
    bool hasPad(int player);                // the menu has this player's pad, this frame
    bool takeReload();                      // once, after the players chose other characters: start the stage again
    void draw(hk::gfx::DebugRenderer* renderer);
    void installHooks();
}
