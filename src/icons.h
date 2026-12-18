#pragma once

#include "hk/gfx/Texture.h"

// The D-pad HUD's icons: one texture, a cell per icon, in colour and grey (tools/mkicons.py, src/icons.inc).
namespace icons {
    enum Icon { DPad, Settings, Wing, Metal, Vanish };

    // The texture (made on first use with the renderer's NVN device); false if it can't be made.
    bool get(void* device, hk::gfx::TextureHandle* handle);
    // An icon's corner texture coordinates; grey: its locked look.
    void uv(int icon, bool grey, float* u0, float* v0, float* u1, float* v1);
} // namespace icons
