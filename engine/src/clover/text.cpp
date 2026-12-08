#include "clover/text.h"

#include <algorithm>
#include <cmath>

namespace oc::clover {

namespace {

struct Placed {
    const TextItem* item;
    float x, adv;
    float center = 0;  // monospaced: offset that centres the glyph in its cell
};

float monoCell(const Font& f) {
    float w = 0;
    for (uint32_t c = 33; c < 127; ++c)
        if (const Glyph* g = f.glyph(c)) w = std::max(w, g->xadvance);
    return w;
}

// Button icons (sprite text variables) keep their own size, centred on the
// line; the stock 42px icons stand a little taller than the 32px text.
float advanceOf(const Font& f, Resources& res, const TextItem& it, uint32_t prev, float spacing) {
    if (it.cp == 0) {
        const SpriteFrame* sf = res.sprite(it.spriteId);
        if (!sf || sf->h <= 0) return 0;
        return sf->w + spacing;
    }
    const Glyph* g = f.glyph(it.cp);
    return (g ? g->xadvance : 0) + f.kern(prev, it.cp) + spacing;
}

}  // namespace

TextLayout layoutText(const Font& font, Resources& res, const std::vector<TextItem>& items,
                      const TextParams& p) {
    // 1. Break into lines (explicit \n, plus word wrap at spaces).
    std::vector<std::vector<Placed>> lines(1);
    float x = 0;
    uint32_t prev = 0;
    size_t lastSpace = SIZE_MAX;  // index into current line
    const float cell = p.monospaced ? monoCell(font) : 0;
    for (const TextItem& it : items) {
        if (it.cp == '\n') {
            lines.emplace_back();
            x = 0;
            prev = 0;
            lastSpace = SIZE_MAX;
            continue;
        }
        if (it.cp == '\r') continue;
        float adv = advanceOf(font, res, it, prev, p.charSpacing);
        float center = 0;
        if (p.monospaced && it.cp != 0) {
            const Glyph* g = font.glyph(it.cp);
            center = std::round((cell - (g ? g->xadvance : 0)) / 2);
            adv = cell + p.charSpacing;
        }
        auto& line = lines.back();
        if (p.wordWrap && p.wrapWidth > 0 && x + adv > p.wrapWidth && !line.empty() &&
            it.cp != ' ') {
            if (lastSpace != SIZE_MAX) {
                // Move the word after the last space to a new line.
                std::vector<Placed> tail(line.begin() + lastSpace + 1, line.end());
                line.resize(lastSpace);
                lines.emplace_back();
                float nx = 0;
                for (auto& t : tail) {
                    t.x = nx;
                    nx += t.adv;
                    lines.back().push_back(t);
                }
                x = nx;
            } else {
                lines.emplace_back();
                x = 0;
            }
            lastSpace = SIZE_MAX;
        }
        auto& cur = lines.back();
        if (it.cp == ' ') lastSpace = cur.size();
        cur.push_back({&it, x, adv, center});
        x += adv;
        prev = it.cp;
    }

    // 2. Measure and emit.
    TextLayout out;
    const float lineH = font.lineHeight + p.lineHeightOffset;
    std::vector<float> widths;
    for (auto& line : lines) {
        float w = 0;
        for (auto& pl : line)
            if (pl.item->cp != ' ') w = std::max(w, pl.x + pl.adv);
        widths.push_back(w);
        out.width = std::max(out.width, w);
    }
    out.height = lineH * lines.size() - (lines.size() ? p.lineHeightOffset : 0);

    for (size_t li = 0; li < lines.size(); ++li) {
        float off = 0;
        if (p.alignment == "Center") off = std::floor((out.width - widths[li]) / 2);
        else if (p.alignment == "Right") off = out.width - widths[li];
        float top = li * lineH;
        for (auto& pl : lines[li]) {
            const TextItem& it = *pl.item;
            if (it.cp == 0) {
                const SpriteFrame* sf = res.sprite(it.spriteId);
                if (!sf) continue;
                float w = sf->w, h = sf->h;
                float y = top + std::round((font.lineHeight - h) / 2);
                out.quads.push_back({sf->tex, off + pl.x, y, w, h, sf->x / sf->texW,
                                     sf->y / sf->texH, (sf->x + sf->w) / sf->texW,
                                     (sf->y + sf->h) / sf->texH, true});
                continue;
            }
            const Glyph* g = font.glyph(it.cp);
            if (!g || g->w <= 0 || g->h <= 0) continue;
            out.quads.push_back({font.page, off + pl.x + pl.center + g->xoff, top + g->yoff, g->w, g->h,
                                 g->x / font.pageW, g->y / font.pageH, (g->x + g->w) / font.pageW,
                                 (g->y + g->h) / font.pageH, false});
        }
    }
    return out;
}

}  // namespace oc::clover
