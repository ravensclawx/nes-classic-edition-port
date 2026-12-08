#pragma once
#include <climits>
#include <vector>
#include "clover/resources.h"
#include "clover/scene.h"
#include "clover/text.h"

namespace oc::clover {

// Supplies fonts and the resolved text of labels (localization, variables).
struct LabelSource {
    virtual ~LabelSource() = default;
    virtual const Font* font(const std::string& fontResourceId) = 0;
    virtual std::vector<TextItem> labelItems(const LabelComp& l) = 0;
};

// Lay out a label (shared by rendering and LabelComponent.getSize).
bool layoutLabel(LabelSource& src, Resources& res, const LabelComp& l, TextLayout& out);

// Draws a node tree as seen by a camera node into the 1920x1080 canvas.
// Draw order: depth-first; siblings sorted by zIndex (stable); a node's own
// visuals draw between its negative-z and non-negative-z children, by layer.
class SceneRenderer {
public:
    SceneRenderer(Resources& res) : res_(res) {}
    void setLabelSource(LabelSource* s) { labels_ = s; }
    // Draw the tree as seen by `cameraNode` into a target of w x h pixels.
    // maxZ: skip visuals above this accumulated z (offscreen cameras only
    // see what lies behind them, so a blur never picks up the menu over it).
    void render(Node* root, const Node* cameraNode, uint32_t categoryMask, uint32_t w = kCanvasW,
                uint32_t h = kCanvasH, int maxZ = INT_MAX);
    // Bounds of a subtree's visuals in the node's own space (y-up). False if empty.
    bool measure(Node* n, float& minX, float& minY, float& maxX, float& maxY);

private:
    void visit(Node* n, const Affine& parentWorld, const Color& parentColor, int parentZ,
               const float* clip = nullptr);
    void drawVisual(VisualComp* v, const Affine& world, const Color& tint);
    void drawVisualInner(VisualComp* v, const Affine& world, const Color& tint);
    void emit(TextureId tex, const Affine& world, float l, float t, float r, float b, float u0,
              float v0, float u1, float v1, Color color);

    Resources& res_;
    LabelSource* labels_ = nullptr;
    Affine view_;  // world -> camera space
    uint32_t mask_ = ~0u;
    struct Item {
        VisualComp* v;
        Affine world;
        Color tint;
        int layer, z;
        bool clipped;
        float clip[4];
    };
    std::vector<Item> items_;
    bool measuring_ = false;
    int maxZ_ = INT_MAX;
    float tw_ = kCanvasW, th_ = kCanvasH;
    Material materialFor(const VisualComp* v);
    float bb_[4] = {};
    bool bbAny_ = false;
};

}  // namespace oc::clover
