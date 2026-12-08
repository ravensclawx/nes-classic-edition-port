#pragma once
// Label text layout: glyphs plus inline sprite icons (TextVariables whose
// value is a SpriteResource, e.g. IMG_BUTTON_A), lines, wrapping, alignment.
#include "clover/font.h"
#include "clover/resources.h"

#include <string>
#include <vector>

namespace oc::clover {

struct TextItem {
    uint32_t cp = 0;          // code point, or 0 for an inline sprite
    std::string spriteId;
};

struct TextParams {
    std::string alignment = "Left";  // line alignment inside the box: Left/Center/Right
    bool wordWrap = false;
    float wrapWidth = 0;
    float lineHeightOffset = 0;
    float charSpacing = 0;
    bool monospaced = false;  // every glyph in a fixed cell (widest ASCII advance)
};

// One quad in text-box space: x right, y DOWN from the box's top-left.
struct TextQuad {
    TextureId tex;
    float x, y, w, h;
    float u0, v0, u1, v1;
    bool icon;  // inline sprites keep their own colours
};

struct TextLayout {
    std::vector<TextQuad> quads;
    float width = 0, height = 0;
};

TextLayout layoutText(const Font& font, Resources& res, const std::vector<TextItem>& items,
                      const TextParams& p);

}  // namespace oc::clover
