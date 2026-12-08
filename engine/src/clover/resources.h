#pragma once
// The bootapp resource database (dependencies.json in the NES Classic's
// clover-ui): every asset has an id, a type and a path or inline content.
// Assets load lazily on first use.
//
// Types: TextureResource (png), SpriteResource (content: textureId,
// textureFrame, pivot), SpriteSheet, SpriteAnimationResource (.spriteanim),
// Scene (.scn), FontResource (.fnt), SoundResource (.wav), RawResource.
// Runtime resources (createImageFromPath...) are added with a host path.
#include "gfx/renderer.h"

#include <nlohmann/json.hpp>

#include <string>
#include <unordered_map>
#include <vector>

namespace oc::clover {

using json = nlohmann::json;

struct SpriteFrame {
    std::string texId;
    TextureId tex = 0;
    uint32_t texW = 1, texH = 1;
    float x = 0, y = 0, w = 0, h = 0;  // frame in texture pixels
    float pivotX = 0, pivotY = 0;      // pixels from the frame's top-left
};

struct SpriteAnimation {
    struct Frame {
        float durationMs;
        std::string spriteId;
    };
    std::vector<Frame> frames;
    float totalMs = 0;
};

constexpr TextureId kSkipTexture = 0xffffffffu;

class Resources {
public:
    // bootappDir holds dependencies.json and the resources/ folder.
    bool open(const std::string& bootappDir, Renderer* gfx);

    const json* find(const std::string& id) const;
    std::string type(const std::string& id) const;
    // Host path of a resource's file ("" if none).
    std::string pathOf(const std::string& id) const;
    // Absolute file path of a resource-relative path ("/scripts/x.lua").
    std::string filePath(const std::string& resPath) const { return root_ + resPath; }
    bool readFile(const std::string& resPath, std::string& out) const;
    const std::string& root() const { return root_; }

    TextureId texture(const std::string& imageId, bool nearest = false);
    // Runtime resources get a synthetic id and a host path.
    void registerHost(const std::string& id, const std::string& type, const std::string& hostPath);
    bool textureFailed(const std::string& id) const { return failed_.count(id) != 0; }
    void textureSize(TextureId t, uint32_t& w, uint32_t& h) const { gfx_->textureSize(t, w, h); }
    const SpriteFrame* sprite(const std::string& spriteId);
    // A runtime sprite covering a whole image (sprites made from images).
    std::string spriteForImage(const std::string& imageId);
    const SpriteAnimation* animation(const std::string& animId);
    const json* scene(const std::string& sceneId);  // parsed .scn

    Renderer& gfx() { return *gfx_; }

private:
    const json* sceneByPath(const std::string& hostPath);

    std::string root_;
    Renderer* gfx_ = nullptr;
    std::unordered_map<std::string, json> db_;
    std::unordered_map<std::string, TextureId> textures_;
    std::unordered_map<std::string, bool> failed_;
    std::unordered_map<std::string, SpriteFrame> sprites_;
    std::unordered_map<std::string, SpriteAnimation> anims_;
    std::unordered_map<std::string, json> scenes_;  // keyed by host path
};

}  // namespace oc::clover
