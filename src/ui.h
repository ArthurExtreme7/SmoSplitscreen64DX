// What the mod's menus and messages are drawn with: boxes, letters (a font of its own, tools/mkfont.py), buttons, switches.
// Positions are those of a 1280x720 screen.
#pragma once

#include "hk/gfx/DebugRenderer.h"

namespace ui {
    using Renderer = hk::gfx::DebugRenderer;

    // a color as in a picture (0xRRGGBB); the renderer's are the other way round
    constexpr u32 rgb(u32 color, float alpha = 1) {
        return u32(alpha * 255) << 24 | (color & 0xff) << 16 | (color & 0xff00) | color >> 16;
    }
    constexpr u32 cWhite = rgb(0xffffff), cSoft = rgb(0xb4bcd2), cPanel = rgb(0x1c2238, 0.93f), cInset = rgb(0x2c3454), cAccent = rgb(0xffc83c);
    constexpr u32 cPlayers[2] = { rgb(0xd8343c), rgb(0x2f9e4f) };

    enum Align { Left, Center, Right };

    void setAlpha(float alpha);             // of all that follows
    void box(Renderer* r, float x, float y, float w, float h, u32 color, float round = 0);
    void panel(Renderer* r, float x, float y, float w, float h);                        // with a shadow
    void header(Renderer* r, float x, float y, float w, float h, u32 color);            // at the top of a panel
    void disk(Renderer* r, float x, float y, float radius, u32 color);
    void arrow(Renderer* r, float x, float y, float size, u32 color);                   // size below 0: to the left
    float width(const char* text, float size);
    void text(Renderer* r, float x, float middle, float size, const char* text, u32 color, Align align = Left);
    void toggle(Renderer* r, float right, float middle, bool isOn);
    float hint(Renderer* r, float x, float middle, const char* button, const char* text);     // "(A) Change"; where it ends
}
