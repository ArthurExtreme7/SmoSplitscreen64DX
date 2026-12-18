#include "ui.h"

#include "hk/gfx/Texture.h"
#include "hk/util/Storage.h"

#include "nvn/nvn_Cpp.h"
#include "nvn/nvn_CppMethods.h"

namespace {
#include "font.inc"

    constexpr size_t cTexBytes = size_t(cFontW) * cFontH * 4;
    u8 sMemory[hk::alignUpPage(cTexBytes * 2) + 0x10000] __attribute__((aligned(hk::cPageSize)));   // as in icons.cpp
    u32 sPixels[cFontW * cFontH];
    hk::util::Storage<hk::gfx::Texture> sTexture;
    bool sReady;
    float sAlpha = 1;

    bool getFont(void* device, hk::gfx::TextureHandle* handle) {
        if (!sReady) {
            if (!device)
                return false;
            for (int i = 0; i < cFontW * cFontH; i++)
                sPixels[i] = u32(cFontPixels[i]) << 24 | 0xffffff;
            nvn::SamplerBuilder samp;
            samp.SetDefaults()
                .SetMinMagFilter(nvn::MinFilter::LINEAR, nvn::MagFilter::LINEAR)
                .SetWrapMode(nvn::WrapMode::CLAMP, nvn::WrapMode::CLAMP, nvn::WrapMode::CLAMP);
            nvn::TextureBuilder tex;
            tex.SetDefaults().SetTarget(nvn::TextureTarget::TARGET_2D).SetFormat(nvn::Format::RGBA8).SetSize2D(cFontW, cFontH);
            tex.SetDevice(static_cast<nvn::Device*>(device));
            size_t storage = tex.GetStorageSize(), poolBytes = storage > cTexBytes ? storage : cTexBytes;
            if (hk::gfx::Texture::calcMemorySize(device, poolBytes) > sizeof(sMemory))
                return false;
            sTexture.create(device, &samp, &tex, poolBytes, sPixels, sMemory);
            sReady = true;
        }
        *handle = sTexture.get()->getTextureHandle();
        return true;
    }
    u32 faded(u32 color) { return (color & 0xffffff) | u32(float(color >> 24) * sAlpha) << 24; }
    const auto& glyph(char c) { return cGlyphs[c >= 32 && c < 127 ? c - 32 : '?' - 32]; }
}

namespace ui {
    void setAlpha(float alpha) { sAlpha = alpha; }
    void box(Renderer* r, float x, float y, float w, float h, u32 color, float round) {
        color = faded(color);
        r->drawQuad({ { x, y }, { 0, 0 }, color }, { { x + w, y }, { 1, 0 }, color }, { { x + w, y + h }, { 1, 1 }, color },
            { { x, y + h }, { 0, 1 }, color }, round, round > 0 ? 8 : 4);
    }
    void panel(Renderer* r, float x, float y, float w, float h) {
        for (int i = 3; i > 0; i--)
            box(r, x - 3.0f * i, y - 3.0f * i + 4, w + 6.0f * i, h + 6.0f * i, rgb(0, 0.12f), 18 + 3.0f * i);
        box(r, x, y, w, h, cPanel, 18);
    }
    void header(Renderer* r, float x, float y, float w, float h, u32 color) {
        box(r, x, y, w, 36, color, 18);
        box(r, x, y + 18, w, h - 18, color);
        box(r, x, y + h - 3, w, 3, rgb(0xffffff, 0.35f));
    }
    void disk(Renderer* r, float x, float y, float radius, u32 color) { r->drawDisk({ { x, y }, { 0, 0 }, faded(color) }, radius, 24); }
    void arrow(Renderer* r, float x, float y, float size, u32 color) {
        color = faded(color);
        float h = size < 0 ? -size : size;
        r->drawTri({ { x, y - h }, { 0, 0 }, color }, { { x + size, y }, { 0, 0 }, color }, { { x, y + h }, { 0, 0 }, color });
    }
    float width(const char* text, float size) {
        float w = 0;
        for (; *text; text++)
            w += float(glyph(*text).advance) / 16;
        return w * size / cFontSize;
    }
    void text(Renderer* r, float x, float middle, float size, const char* text, u32 color, Align align) {
        hk::gfx::TextureHandle font;
        if (!getFont(r->getDevice(), &font))
            return;
        if (align != Left)
            x -= width(text, size) * (align == Center ? 0.5f : 1.0f);
        color = faded(color);
        float scale = size / cFontSize, y = middle - cFontMiddle * scale, h = cFontLine * scale;
        r->bindTexture(font);
        for (; *text; text++) {
            const auto& g = glyph(*text);
            if (*text != ' ') {
                float x0 = x + g.left * scale - scale, x1 = x0 + (g.w + 2) * scale;         // and a pixel around it, for the filter
                float u0 = float(g.x - 1) / cFontW, u1 = float(g.x + g.w + 1) / cFontW, v0 = float(g.y) / cFontH, v1 = float(g.y + cFontLine) / cFontH;
                r->drawQuad({ { x0, y }, { u0, v0 }, color }, { { x1, y }, { u1, v0 }, color }, { { x1, y + h }, { u1, v1 }, color }, { { x0, y + h }, { u0, v1 }, color });
            }
            x += float(g.advance) / 16 * scale;
        }
        r->bindDefaultTexture();
    }
    void toggle(Renderer* r, float right, float middle, bool isOn) {
        constexpr float cW = 46, cH = 24;
        box(r, right - cW, middle - cH / 2, cW, cH, isOn ? rgb(0x3fbf62) : rgb(0x59617c), cH / 2 - 0.5f);
        disk(r, isOn ? right - cH / 2 : right - cW + cH / 2, middle, cH / 2 - 3, cWhite);
        text(r, right - cW - 12, middle, 20, isOn ? "On" : "Off", isOn ? cWhite : cSoft, Right);
    }
    float hint(Renderer* r, float x, float middle, const char* button, const char* label) {
        float w = width(button, 16) + 12;
        if (w < 24)
            w = 24;
        box(r, x, middle - 12, w, 24, rgb(0xe9edf8), 11.5f);
        text(r, x + w / 2, middle, 16, button, rgb(0x1c2238), Center);
        text(r, x + w + 8, middle, 18, label, cSoft);
        return x + w + 8 + width(label, 18) + 22;
    }
}
