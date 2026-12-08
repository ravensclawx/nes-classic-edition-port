// Resource objects (scene properties, create*FromPath, component getters).
#include "clover/bind.h"
#include "clover/runtime.h"

namespace oc::clover {

namespace {

Runtime& RT(lua_State* L) { return runtime(L); }

ResObj* res(lua_State* L) {
    ResObj* r = RT(L).toResource(1);
    if (!r) {
        lua_Debug ar;
        const char* fn = "?";
        if (lua_getstack(L, 0, &ar) && lua_getinfo(L, "n", &ar) && ar.name) fn = ar.name;
        luaL_error(L, "%s: expected a resource, got %s", fn, luaL_typename(L, 1));
    }
    return r;
}

int r_link(lua_State* L) {
    ResObj* r = res(L);
    if (!r->linked) RT(L).linkResource(*r);
    return 0;
}
int r_unlink(lua_State* L) { res(L)->linked = false; return 0; }
int r_isLinked(lua_State* L) { lua_pushboolean(L, res(L)->linked); return 1; }
int r_isLoaded(lua_State* L) {
    ResObj* r = res(L);
    lua_pushboolean(L, r->linked && !r->error);
    return 1;
}
int r_isLoading(lua_State* L) { (void)res(L); lua_pushboolean(L, 0); return 1; }
int r_hasLoadError(lua_State* L) { lua_pushboolean(L, res(L)->error); return 1; }
int r_getLoadError(lua_State* L) {
    ResObj* r = res(L);
    if (r->error) lua_pushstring(L, "load failed");
    else lua_pushnil(L);
    return 1;
}

int r_instantiate(lua_State* L) {
    ResObj* r = res(L);
    Node* n = RT(L).instantiateScene(r->id);
    pushObjectOrNil(L, n);
    return 1;
}

TextureId textureOf(Runtime& rt, ResObj* r) {
    if (r->type == "TextureResource" || r->type == "ImageResource") return rt.resources().texture(r->id);
    if (r->type == "SpriteResource")
        if (const SpriteFrame* f = rt.resources().sprite(r->id)) return f->tex;
    return kSkipTexture;
}

int r_getSize(lua_State* L) {
    ResObj* r = res(L);
    Runtime& rt = RT(L);
    double w = 0, h = 0;
    if (r->type == "SpriteResource") {
        if (const SpriteFrame* f = rt.resources().sprite(r->id)) w = f->w, h = f->h;
    } else if (r->type == "TextureResource" || r->type == "ImageResource") {
        TextureId t = rt.resources().texture(r->id);
        uint32_t tw = 0, th = 0;
        if (t != kSkipTexture) rt.resources().textureSize(t, tw, th);
        w = tw, h = th;
    }
    lua_pushnumber(L, w);
    lua_pushnumber(L, h);
    return 2;
}

// image:getPixel(u, v) with normalized coordinates -> r, g, b, a (0..1)
int r_getPixel(lua_State* L) {
    ResObj* r = res(L);
    Runtime& rt = RT(L);
    float rgba[4] = {0, 0, 0, 0};
    TextureId t = textureOf(rt, r);
    if (t != kSkipTexture) {
        uint32_t w = 0, h = 0;
        rt.resources().textureSize(t, w, h);
        double u = luaL_checknumber(L, 2), v = luaL_checknumber(L, 3);
        rt.gfx().texturePixel(t, (int)(u * w), (int)(v * h), rgba);
    }
    for (float c : rgba) lua_pushnumber(L, c);
    return 4;
}

// font:getLineHeight()
int r_getLineHeight(lua_State* L) {
    const Font* f = RT(L).font(res(L)->id);
    lua_pushnumber(L, f ? f->lineHeight : 0);
    return 1;
}
int r_getBaselineOffset(lua_State* L) {
    const Font* f = RT(L).font(res(L)->id);
    lua_pushnumber(L, f ? f->base : 0);
    return 1;
}
int r_getSpaceSize(lua_State* L) {
    const Font* f = RT(L).font(res(L)->id);
    const Glyph* g = f ? f->glyph(' ') : nullptr;
    lua_pushnumber(L, g ? g->xadvance : 0);
    return 1;
}
int r_getTexture(lua_State* L) {
    ResObj* r = res(L);
    Runtime& rt = RT(L);
    if (r->type == "SpriteResource") {
        const json* j = rt.resources().find(r->id);
        if (j && j->contains("content")) {
            json c = (*j)["content"].is_string() ? json::parse((*j)["content"].get<std::string>(), nullptr, false)
                                                 : (*j)["content"];
            if (c.is_object() && c.contains("textureId")) {
                rt.pushResource(c["textureId"].get<std::string>(), true);
                return 1;
            }
        }
    }
    lua_pushvalue(L, 1);
    return 1;
}
// sound:getDuration() in seconds (unknown here: 0)
int r_zero(lua_State* L) { lua_pushnumber(L, 0); return 1; }

// ---- create*/get*FromPath: runtime resources for host files.
int createFrom(lua_State* L, const char* type, bool linked) {
    std::string id = RT(L).hostResource(type, luaL_checkstring(L, 1));
    RT(L).pushResource(id, linked);
    return 1;
}
int g_createImageFromPath(lua_State* L) { return createFrom(L, "ImageResource", false); }
int g_getImageFromPath(lua_State* L) { return createFrom(L, "ImageResource", false); }
int g_createFontFromPath(lua_State* L) { return createFrom(L, "FontResource", false); }
int g_getFontFromPath(lua_State* L) { return createFrom(L, "FontResource", false); }
int g_createSoundFromPath(lua_State* L) { return createFrom(L, "SoundResource", false); }
int g_getSoundFromPath(lua_State* L) { return createFrom(L, "SoundResource", false); }
int g_createRawFromPath(lua_State* L) { return createFrom(L, "RawResource", false); }

const luaL_Reg kResource[] = {
    {"link", r_link}, {"unlink", r_unlink}, {"isLinked", r_isLinked}, {"isLoaded", r_isLoaded},
    {"isLoading", r_isLoading}, {"hasLoadError", r_hasLoadError}, {"getLoadError", r_getLoadError},
    {"getLastLoadResult", r_getLoadError}, {"instantiate", r_instantiate}, {"getSize", r_getSize},
    {"getPixel", r_getPixel}, {"getLineHeight", r_getLineHeight}, {"getBaselineOffset", r_getBaselineOffset},
    {"getSpaceSize", r_getSpaceSize}, {"getTexture", r_getTexture}, {"getDuration", r_zero},
    {"getLengthAsSeconds", r_zero}, {nullptr, nullptr}};

}  // namespace

void registerResourceApi(lua_State* L) {
    defineClass(L, "Resource", nullptr, kResource);
    lua_register(L, "createImageFromPath", g_createImageFromPath);
    lua_register(L, "createImageFromPathAdvanced", g_createImageFromPath);
    lua_register(L, "getImageFromPath", g_getImageFromPath);
    lua_register(L, "getImageFromPathAdvanced", g_getImageFromPath);
    lua_register(L, "createFontFromPath", g_createFontFromPath);
    lua_register(L, "getFontFromPath", g_getFontFromPath);
    lua_register(L, "createSoundFromPath", g_createSoundFromPath);
    lua_register(L, "getSoundFromPath", g_getSoundFromPath);
    lua_register(L, "createRawResourceFromPath", g_createRawFromPath);
    lua_register(L, "getRawResourceFromPath", g_createRawFromPath);
}

}  // namespace oc::clover
