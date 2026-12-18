// The D-pad HUD's icons (menu.cpp) as an NVN texture; the pixels come from src/icons.inc (tools/mkicons.py).
// Apart from menu.cpp: Hakkun's NVN headers here, the game's there.
#include "icons.h"

#include "hk/gfx/Texture.h"
#include "hk/util/Storage.h"

#include "nvn/nvn_Cpp.h"
#include "nvn/nvn_CppMethods.h"

#include <cstring>

namespace {
#include "icons.inc"

    constexpr size_t cTexBytes = size_t(cIconAtlasW) * cIconAtlasH * 4;
    // the texture's memory: its pools (a page) and its pixels in the GPU's tiled layout (larger than the plain
    // pixels: rows and columns padded to its blocks), page aligned
    u8 sMemory[hk::alignUpPage(cTexBytes * 2) + 0x10000] __attribute__((aligned(hk::cPageSize)));
    hk::util::Storage<hk::gfx::Texture> sTexture;
    bool sReady;
} // namespace

namespace icons {
    bool get(void* device, hk::gfx::TextureHandle* handle) {
        if (!sReady) {
            if (!device)
                return false;
            nvn::SamplerBuilder samp;
            samp.SetDefaults()
                .SetMinMagFilter(nvn::MinFilter::LINEAR, nvn::MagFilter::LINEAR)
                .SetWrapMode(nvn::WrapMode::CLAMP, nvn::WrapMode::CLAMP, nvn::WrapMode::CLAMP);
            nvn::TextureBuilder tex;
            tex.SetDefaults()
                .SetTarget(nvn::TextureTarget::TARGET_2D)
                .SetFormat(nvn::Format::RGBA8_SRGB)          // the renderer works in linear colour, like its vertex colours
                .SetSize2D(cIconAtlasW, cIconAtlasH);
            tex.SetDevice(static_cast<nvn::Device*>(device));
            // the size of its memory pool: what the tiled texture takes, not the plain pixels (its bottom rows, the
            // grey icons, fell outside the pool and showed garbage)
            size_t storage = tex.GetStorageSize();
            size_t poolBytes = storage > cTexBytes ? storage : cTexBytes;
            if (hk::gfx::Texture::calcMemorySize(device, poolBytes) > sizeof(sMemory))
                return false;
            sTexture.create(device, &samp, &tex, poolBytes, const_cast<unsigned char*>(cIconAtlas), sMemory);
            sReady = true;
        }
        *handle = sTexture.get()->getTextureHandle();
        return true;
    }

    void uv(int icon, bool grey, float* u0, float* v0, float* u1, float* v1) {
        *u0 = float(icon * cIconCell) / cIconAtlasW;
        *u1 = float((icon + 1) * cIconCell) / cIconAtlasW;
        *v0 = grey ? 0.5f : 0.0f;
        *v1 = grey ? 1.0f : 0.5f;
    }
} // namespace icons
