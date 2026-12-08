#include "clover/scene_render.h"

#include <algorithm>
#include <cmath>

namespace oc::clover {

static Color mul(const Color& a, const Color& b) { return {a.r * b.r, a.g * b.g, a.b * b.b, a.a * b.a}; }

bool layoutLabel(LabelSource& src, Resources& res, const LabelComp& l, TextLayout& out) {
    const Font* f = src.font(l.fontResource);
    if (!f) return false;
    TextParams p;
    p.alignment = l.alignment.empty() ? "Left" : l.alignment;
    p.wordWrap = l.wordWrap;
    p.wrapWidth = l.scaleX > 0 ? l.wrapWidth / l.scaleX : l.wrapWidth;
    p.lineHeightOffset = l.lineHeightOffset;
    p.charSpacing = l.charSpacing;
    p.monospaced = l.monospaced;
    out = layoutText(*f, res, src.labelItems(l), p);
    return true;
}

void SceneRenderer::render(Node* root, const Node* cameraNode, uint32_t categoryMask, uint32_t w,
                           uint32_t h, int maxZ) {
    maxZ_ = maxZ;
    tw_ = (float)w;
    th_ = (float)h;
    view_ = cameraNode ? cameraNode->world().inverse() : Affine{};
    mask_ = categoryMask;
    if (!root) return;
    // Clover draw order: zIndex accumulates down the tree (node z + component
    // z), all visuals of a camera are sorted together; ties keep tree order.
    items_.clear();
    visit(root, Affine{}, Color{}, 0);
    std::stable_sort(items_.begin(), items_.end(), [](const Item& a, const Item& b) {
        // z (accumulated down the tree) decides; layer only orders visuals
        // at the same z, e.g. components sharing a node.
        return a.z != b.z ? a.z < b.z : a.layer < b.layer;
    });
    for (Item& it : items_) {
        res_.gfx().setClip(it.clipped ? it.clip : nullptr);
        drawVisual(it.v, it.world, it.tint);
    }
    res_.gfx().setClip(nullptr);
}

bool SceneRenderer::measure(Node* n, float& minX, float& minY, float& maxX, float& maxY) {
    Affine savedView = view_;
    uint32_t savedMask = mask_;
    view_ = Affine{};
    mask_ = ~0u;
    measuring_ = true;
    bbAny_ = false;
    bb_[0] = bb_[1] = 1e30f;
    bb_[2] = bb_[3] = -1e30f;
    // Measure in n's own space: its local transform is not applied.
    Affine inv = n->local.inverse();
    items_.clear();
    visit(n, inv, Color{}, 0);
    for (Item& it : items_) drawVisual(it.v, it.world, it.tint);
    items_.clear();
    measuring_ = false;
    view_ = savedView;
    mask_ = savedMask;
    minX = bb_[0], minY = bb_[1], maxX = bb_[2], maxY = bb_[3];
    return bbAny_;
}

void SceneRenderer::visit(Node* n, const Affine& parentWorld, const Color& parentColor, int parentZ,
                          const float* clip) {
    if (!n->enabled || !n->visible) return;
    Affine world = parentWorld * n->local;
    Color tint = mul(parentColor, n->color);
    int z = parentZ + n->zIndex;
    float own[4];
    if (n->clips && !measuring_) {
        // The rect's bounds on the target, cut to any clip above it.
        Affine m = view_ * world;
        const float lx[4] = {n->clipRect[0], n->clipRect[2], n->clipRect[2], n->clipRect[0]};
        const float ly[4] = {n->clipRect[1], n->clipRect[1], n->clipRect[3], n->clipRect[3]};
        own[0] = own[1] = 1e30f;
        own[2] = own[3] = -1e30f;
        for (int i = 0; i < 4; ++i) {
            float wx, wy;
            m.apply(lx[i], ly[i], wx, wy);
            float px = tw_ * 0.5f + wx, py = th_ * 0.5f - wy;
            own[0] = std::min(own[0], px), own[1] = std::min(own[1], py);
            own[2] = std::max(own[2], px), own[3] = std::max(own[3], py);
        }
        if (clip) {
            own[0] = std::max(own[0], clip[0]), own[1] = std::max(own[1], clip[1]);
            own[2] = std::min(own[2], clip[2]), own[3] = std::min(own[3], clip[3]);
        }
        clip = own;
    }

    if (mask_ >> (n->category & 31) & 1u) {
        for (auto& c : n->components)
            if (c->enabled && (c->type == CompType::Sprite || c->type == CompType::Texture ||
                               c->type == CompType::AnimatedSprite || c->type == CompType::Label)) {
                auto* v = static_cast<VisualComp*>(c.get());
                if (v->visible && z + v->zIndex <= maxZ_)
                    items_.push_back({v, world, tint, v->layer, z + v->zIndex, clip != nullptr,
                                      {clip ? clip[0] : 0, clip ? clip[1] : 0, clip ? clip[2] : 0,
                                       clip ? clip[3] : 0}});
            }
    }
    for (auto& c : n->children) visit(c.get(), world, tint, z, clip);
}

void SceneRenderer::emit(TextureId tex, const Affine& world, float l, float t, float r, float b,
                         float u0, float v0, float u1, float v1, Color color) {
    if (measuring_) {
        const float lx[4] = {l, r, r, l}, ly[4] = {t, t, b, b};
        for (int i = 0; i < 4; ++i) {
            float wx, wy;
            world.apply(lx[i], ly[i], wx, wy);
            bb_[0] = std::min(bb_[0], wx), bb_[1] = std::min(bb_[1], wy);
            bb_[2] = std::max(bb_[2], wx), bb_[3] = std::max(bb_[3], wy);
        }
        bbAny_ = true;
        return;
    }
    if (color.a <= 0.0f || tex == kSkipTexture) return;
    Affine m = view_ * world;
    const float lx[4] = {l, r, r, l}, ly[4] = {t, t, b, b};
    float xy[8];
    for (int i = 0; i < 4; ++i) {
        float wx, wy;
        m.apply(lx[i], ly[i], wx, wy);
        xy[i * 2] = tw_ * 0.5f + wx;  // camera space is y-up, centered
        xy[i * 2 + 1] = th_ * 0.5f - wy;
    }
    const float uv[8] = {u0, v0, u1, v0, u1, v1, u0, v1};
    res_.gfx().drawCorners(tex, xy, uv, color);
}

// BLEND_MODULATE 0, PREMULTIPLY 1, ADDITIVE 2, OVERLAY 3, SUBTRACT 4, NOBLEND 5.
// Glyph pages are white with coverage in alpha, so premultiply draws like alpha.
Material SceneRenderer::materialFor(const VisualComp* v) {
    Material m;
    if (v->blendMode == 2) m.blend = Blend::Additive;
    return m;
}

void SceneRenderer::drawVisual(VisualComp* v, const Affine& world, const Color& tint) {
    if (!measuring_) {
        Material m = materialFor(v);
        res_.gfx().setMaterial(m);
        drawVisualInner(v, world, tint);
        if (m.blend != Blend::Alpha) res_.gfx().setMaterial({});
        return;
    }
    drawVisualInner(v, world, tint);
}

void SceneRenderer::drawVisualInner(VisualComp* v, const Affine& world, const Color& tint) {
    Color c = mul(tint, v->color);
    auto drawFrame = [&](const SpriteFrame& f, float w, float h) {
        float sx = w / f.w, sy = h / f.h;
        float l = -f.pivotX * sx, r = (f.w - f.pivotX) * sx;
        float t = f.pivotY * sy, b = (f.pivotY - f.h) * sy;
        float u0 = f.x / f.texW, u1 = (f.x + f.w) / f.texW;
        float v0 = f.y / f.texH, v1 = (f.y + f.h) / f.texH;
        if (v->hFlip) std::swap(u0, u1);
        if (v->vFlip) std::swap(v0, v1);
        TextureId tex = f.texId.empty() ? f.tex : res_.texture(f.texId, v->nearest);
        emit(tex, world, l, t, r, b, u0, v0, u1, v1, c);
    };

    switch (v->type) {
    case CompType::Sprite: {
        auto* s = static_cast<SpriteComp*>(v);
        if (s->spriteId.empty()) {
            // No sprite + a size: a solid panel (white, tinted by the colors).
            if (s->hasSize) emit(0, world, -s->w / 2, s->h / 2, s->w / 2, -s->h / 2, 0, 0, 1, 1, c);
            break;
        }
        const SpriteFrame* f = res_.sprite(s->spriteId);
        if (f) drawFrame(*f, s->hasSize ? s->w : f->w, s->hasSize ? s->h : f->h);
        break;
    }
    case CompType::AnimatedSprite: {
        auto* s = static_cast<AnimSpriteComp*>(v);
        const SpriteAnimation* a = res_.animation(s->animationId);
        if (!a || a->frames.empty() || a->totalMs <= 0) break;
        double ms = s->looped ? std::fmod(std::max(0.0, s->timeMs), (double)a->totalMs)
                              : std::clamp(s->timeMs, 0.0, (double)a->totalMs - 0.001);
        const SpriteAnimation::Frame* cur = &a->frames.back();
        for (auto& fr : a->frames) {
            if (ms < fr.durationMs) { cur = &fr; break; }
            ms -= fr.durationMs;
        }
        if (const SpriteFrame* f = res_.sprite(cur->spriteId))
            drawFrame(*f, s->hasSize ? s->w : f->w, s->hasSize ? s->h : f->h);
        break;
    }
    case CompType::Texture: {
        auto* s = static_cast<TextureComp*>(v);
        TextureId tex = s->textureId.empty() ? 0 : res_.texture(s->textureId, s->nearest);
        if (tex == kSkipTexture) break;
        float w = s->w, h = s->h;
        if (w <= 0 || h <= 0) {
            uint32_t tw, th;
            res_.textureSize(tex, tw, th);
            w = (float)tw;
            h = (float)th;
        }
        // pivot is normalized and top-down like sprite pivots (0 = top edge,
        // 1 = bottom): thumbnails use (0.5, 1) to stand on their anchor.
        float l = -s->pivotX * w, r = (1 - s->pivotX) * w;
        float t = s->pivotY * h, b = (s->pivotY - 1) * h;
        float u0 = s->uvOffX, u1 = s->uvOffX + s->uvRepX;
        float v0 = s->uvOffY, v1 = s->uvOffY + s->uvRepY;
        // Only tiled/offset textures need a wrapping sampler.
        if (tex != 0 && (u0 < 0 || v0 < 0 || u1 > 1 || v1 > 1))
            tex = res_.gfx().sampledVariant(tex, s->nearest, s->wrapU, s->wrapV);
        if (s->hFlip) std::swap(u0, u1);
        if (s->vFlip) std::swap(v0, v1);
        emit(tex, world, l, t, r, b, u0, v0, u1, v1, c);
        break;
    }
    case CompType::Label: {
        auto* l = static_cast<LabelComp*>(v);
        TextLayout lay;
        if (!labels_ || !layoutLabel(*labels_, res_, *l, lay) || lay.quads.empty()) break;
        float w = lay.width * l->scaleX, h = lay.height * l->scaleY;
        float left = l->hAnchor == "Center" ? -w / 2 : l->hAnchor == "Right" ? -w : 0;
        float top = l->vAnchor == "Center" ? h / 2 : l->vAnchor == "Bottom" ? h : 0;
        if (l->hAnchor.empty()) left = -w / 2;
        if (l->vAnchor.empty()) top = h / 2;
        // The text offset is in text units: it scales with the label
        // (the licence pages space lines by lineHeight / textScale).
        left += l->textOffX * l->scaleX;
        top += l->textOffY * l->scaleY;
        auto pass = [&](float dx, float dy, Color col) {
            for (const TextQuad& q : lay.quads) {
                float x0 = left + dx + q.x * l->scaleX, x1 = x0 + q.w * l->scaleX;
                float y0 = top + dy - q.y * l->scaleY, y1 = y0 - q.h * l->scaleY;
                Color qc = q.icon ? Color{1, 1, 1, col.a} : col;
                emit(q.tex, world, x0, y0, x1, y1, q.u0, q.v0, q.u1, q.v1, qc);
            }
        };
        if (l->hasShadow) {
            Color sc = l->shadowColor;
            sc.a *= c.a;
            pass(l->shadowX, l->shadowY, sc);
        }
        pass(0, 0, c);
        break;
    }
    default:
        break;
    }
}

}  // namespace oc::clover
