#include "clover/font.h"

#include <stb_image.h>
#include <stb_truetype.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace oc::clover {

const Glyph* Font::glyph(uint32_t cp) const {
    auto it = glyphs.find(cp);
    if (it != glyphs.end()) return &it->second;
    it = glyphs.find('?');
    return it == glyphs.end() ? nullptr : &it->second;
}

float Font::kern(uint32_t a, uint32_t b) const {
    if (kerning.empty()) return 0;
    auto it = kerning.find((uint64_t)a << 32 | b);
    return it == kerning.end() ? 0 : it->second;
}

template <class T>
static T rd(const uint8_t* p) {
    T v;
    std::memcpy(&v, p, sizeof(T));
    return v;
}

// Glyph pages store coverage; make it white RGB with coverage in alpha.
static TextureId uploadCoverage(Renderer& gfx, const uint8_t* px, int w, int h, int n,
                                uint32_t& outW, uint32_t& outH) {
    // RGBA pages with a real alpha channel keep it; fully opaque pages (white
    // glyphs on black) and gray pages use brightness as coverage.
    bool opaque = true;
    if (n == 4)
        for (int i = 0; i < w * h && opaque; ++i) opaque = px[i * 4 + 3] == 255;
    std::vector<uint8_t> rgba((size_t)w * h * 4);
    for (int i = 0; i < w * h; ++i) {
        uint8_t a;
        if (n == 4 && !opaque) a = px[i * 4 + 3];
        else if (n == 2) a = px[i * 2 + 1];
        else a = px[i * n];
        rgba[i * 4 + 0] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = 255;
        rgba[i * 4 + 3] = a;
    }
    outW = (uint32_t)w;
    outH = (uint32_t)h;
    return gfx.createTexture((uint32_t)w, (uint32_t)h, rgba.data());
}

bool loadStaticFont(Renderer& gfx, const std::string& bytes, Font& out, std::string& err) {
    if (bytes.size() < 13) return err = "font too small", false;
    auto* d = reinterpret_cast<const uint8_t*>(bytes.data());
    uint32_t bmfLen = rd<uint32_t>(d + 1), pngLen = rd<uint32_t>(d + 5);
    if (9ull + bmfLen + pngLen > bytes.size() || std::memcmp(d + 9, "BMF\3", 4) != 0)
        return err = "not a BMFont v3 container", false;

    const uint8_t* p = d + 13;
    const uint8_t* end = d + 9 + bmfLen;
    while (p + 5 <= end) {
        uint8_t type = p[0];
        uint32_t len = rd<uint32_t>(p + 1);
        const uint8_t* b = p + 5;
        if (b + len > end) break;
        if (type == 1) {
            out.size = (float)std::abs(rd<int16_t>(b));
        } else if (type == 2) {
            out.lineHeight = rd<uint16_t>(b);
            out.base = rd<uint16_t>(b + 2);
        } else if (type == 4) {
            for (uint32_t i = 0; i + 20 <= len; i += 20) {
                const uint8_t* c = b + i;
                Glyph g{(float)rd<uint16_t>(c + 4),  (float)rd<uint16_t>(c + 6),
                        (float)rd<uint16_t>(c + 8),  (float)rd<uint16_t>(c + 10),
                        (float)rd<int16_t>(c + 12),  (float)rd<int16_t>(c + 14),
                        (float)rd<int16_t>(c + 16)};
                out.glyphs[rd<uint32_t>(c)] = g;
            }
        } else if (type == 5) {
            for (uint32_t i = 0; i + 10 <= len; i += 10) {
                const uint8_t* k = b + i;
                out.kerning[(uint64_t)rd<uint32_t>(k) << 32 | rd<uint32_t>(k + 4)] =
                    rd<int16_t>(k + 8);
            }
        }
        p = b + len;
    }

    int w, h, n;
    stbi_uc* px = stbi_load_from_memory(d + 9 + bmfLen, (int)pngLen, &w, &h, &n, 0);
    if (!px) return err = "bad font page PNG", false;
    out.page = uploadCoverage(gfx, px, w, h, n, out.pageW, out.pageH);
    stbi_image_free(px);
    return true;
}

bool bakeTrueTypeFont(Renderer& gfx, const std::string& ttf, float pixelSize,
                      const std::vector<uint32_t>& codepoints, Font& out, std::string& err) {
    auto* data = reinterpret_cast<const unsigned char*>(ttf.data());
    stbtt_fontinfo info;
    if (!stbtt_InitFont(&info, data, stbtt_GetFontOffsetForIndex(data, 0)))
        return err = "bad TrueType font", false;
    float scale = stbtt_ScaleForPixelHeight(&info, pixelSize);
    int asc, desc, gap;
    stbtt_GetFontVMetrics(&info, &asc, &desc, &gap);
    out.size = pixelSize;
    out.base = std::round(asc * scale);
    out.lineHeight = std::round((asc - desc + gap) * scale);

    std::vector<uint32_t> cps = codepoints;
    for (uint32_t c = 32; c < 127; ++c) cps.push_back(c);
    std::sort(cps.begin(), cps.end());
    cps.erase(std::unique(cps.begin(), cps.end()), cps.end());

    // Shelf-pack into a square atlas, growing until everything fits.
    for (int side = 512; side <= 8192; side *= 2) {
        std::vector<uint8_t> atlas((size_t)side * side, 0);
        int x = 1, y = 1, rowH = 0;
        bool fits = true;
        out.glyphs.clear();
        for (uint32_t cp : cps) {
            int gi = stbtt_FindGlyphIndex(&info, (int)cp);
            if (!gi && cp != ' ') continue;
            int adv, lsb, x0, y0, x1, y1;
            stbtt_GetGlyphHMetrics(&info, gi, &adv, &lsb);
            stbtt_GetGlyphBitmapBox(&info, gi, scale, scale, &x0, &y0, &x1, &y1);
            int gw = x1 - x0, gh = y1 - y0;
            if (x + gw + 1 >= side) {
                x = 1;
                y += rowH + 1;
                rowH = 0;
            }
            if (y + gh + 1 >= side) {
                fits = false;
                break;
            }
            if (gw > 0 && gh > 0)
                stbtt_MakeGlyphBitmap(&info, &atlas[(size_t)y * side + x], gw, gh, side, scale,
                                      scale, gi);
            out.glyphs[cp] = {(float)x, (float)y, (float)gw, (float)gh,
                              (float)x0, out.base + (float)y0, adv * scale};
            x += gw + 1;
            rowH = std::max(rowH, gh);
        }
        if (!fits) continue;
        out.page = uploadCoverage(gfx, atlas.data(), side, side, 1, out.pageW, out.pageH);
        return true;
    }
    return err = "glyph atlas overflow", false;
}

std::vector<uint32_t> utf8Decode(const std::string& s) {
    std::vector<uint32_t> out;
    for (size_t i = 0; i < s.size();) {
        uint8_t c = (uint8_t)s[i];
        uint32_t cp;
        int n;
        if (c < 0x80) cp = c, n = 1;
        else if ((c >> 5) == 6) cp = c & 0x1f, n = 2;
        else if ((c >> 4) == 14) cp = c & 0x0f, n = 3;
        else if ((c >> 3) == 30) cp = c & 0x07, n = 4;
        else { ++i; continue; }
        if (i + n > s.size()) break;
        for (int k = 1; k < n; ++k) cp = cp << 6 | ((uint8_t)s[i + k] & 0x3f);
        out.push_back(cp);
        i += n;
    }
    return out;
}

}  // namespace oc::clover
