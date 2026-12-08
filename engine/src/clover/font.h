#pragma once
// Bitmap fonts for LabelComponent.
//  * static .fnt: [u8 type=1][u32 bmfLen][u32 pngLen] + AngelCode BMFont v3
//    binary + one PNG page
//  * dynamic .fnt: JSON {size, originalFontRawResource (TTF), initialUnicodeGlyphs}
//    rasterized into an atlas with stb_truetype
#include "gfx/renderer.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace oc::clover {

struct Glyph {
    float x, y, w, h;      // atlas pixels
    float xoff, yoff;      // from pen position, y down from line top
    float xadvance;
};

struct Font {
    float size = 32;       // nominal pixel size
    float lineHeight = 32;
    float base = 26;       // baseline distance from line top
    TextureId page = 0;
    uint32_t pageW = 1, pageH = 1;
    std::unordered_map<uint32_t, Glyph> glyphs;
    std::unordered_map<uint64_t, float> kerning;

    const Glyph* glyph(uint32_t cp) const;
    float kern(uint32_t a, uint32_t b) const;
};

// Parse the static BMFont container. `bytes` is the whole .fnt file.
bool loadStaticFont(Renderer& gfx, const std::string& bytes, Font& out, std::string& err);
// Rasterize a TTF at `pixelSize` for the given code points (plus ASCII).
bool bakeTrueTypeFont(Renderer& gfx, const std::string& ttf, float pixelSize,
                      const std::vector<uint32_t>& codepoints, Font& out, std::string& err);

// UTF-8 decode helper for layout.
std::vector<uint32_t> utf8Decode(const std::string& s);

}  // namespace oc::clover
