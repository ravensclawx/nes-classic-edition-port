// require() for bootapp scripts. Module names are resource paths:
//   "/scripts/core/core.lua"  absolute from the resources root
//   "../core/core.lua"        relative to the requiring script's folder
//   "gui.lua"                 relative to the requiring script's folder
//   "scripts/core/core.lua"   relative, falling back to the root
// Modules run once and are cached in package.loaded by normalized path.
#include "clover/require.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <vector>

namespace oc::clover {

std::string normalizePath(const std::string& base, const std::string& rel) {
    std::string joined = (!rel.empty() && rel[0] == '/') ? rel : base + "/" + rel;
    std::vector<std::string> parts;
    std::stringstream ss(joined);
    std::string p;
    while (std::getline(ss, p, '/')) {
        if (p.empty() || p == ".") continue;
        if (p == "..") {
            if (!parts.empty()) parts.pop_back();
        } else {
            parts.push_back(p);
        }
    }
    std::string out;
    for (auto& s : parts) out += "/" + s;
    return out.empty() ? "/" : out;
}

static const char* kRootKey = "oc.resourceRoot";

static std::string root(lua_State* L) {
    lua_getfield(L, LUA_REGISTRYINDEX, kRootKey);
    std::string r = lua_tostring(L, -1) ? lua_tostring(L, -1) : "";
    lua_pop(L, 1);
    return r;
}

static bool fileExists(const std::string& p) { return std::ifstream(p).good(); }

// Stripped bytecode carries no chunk name, so the folder of the requiring
// script comes from a stack of scripts currently running their top level.
static std::vector<std::string> g_running;
// basename -> resource path, for names that resolve nowhere else (if unique).
static std::unordered_map<std::string, std::string> g_byBase;

static std::string callerDir() {
    if (g_running.empty()) return "/";
    const std::string& s = g_running.back();
    return s.substr(0, s.rfind('/'));
}

bool runScript(lua_State* L, const std::string& path) {
    std::ifstream f(root(L) + path, std::ios::binary);
    if (!f) {
        lua_pushfstring(L, "script not found: %s", path.c_str());
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    std::string code = ss.str();
    // Decompiled sources start with a UTF-8 BOM; loadbuffer won't skip it.
    if (code.compare(0, 3, "\xEF\xBB\xBF") == 0) code.erase(0, 3);
    if (luaL_loadbuffer(L, code.data(), code.size(), ("@" + path).c_str()) != 0) return false;
    g_running.push_back(path);
    int rc = lua_pcall(L, 0, 1, 0);
    g_running.pop_back();
    return rc == 0;
}

static int l_require(lua_State* L) {
    std::string name = luaL_checkstring(L, 1);
    std::string path = normalizePath(callerDir(), name);
    if (name[0] != '/' && !fileExists(root(L) + path)) {
        path = normalizePath("/", name);
        if (!fileExists(root(L) + path)) {
            auto it = g_byBase.find(name.substr(name.rfind('/') + 1));
            if (it != g_byBase.end() && !it->second.empty()) path = it->second;
        }
    }

    lua_getglobal(L, "package");
    lua_getfield(L, -1, "loaded");
    lua_getfield(L, -1, path.c_str());
    if (!lua_isnil(L, -1)) return 1;
    lua_pop(L, 1);
    // ReedPlayer tolerates missing modules: release builds still require
    // dbg_menu.lua, and titles_list.lua comes from MCP's --script-file.
    if (!fileExists(root(L) + path)) {
        std::fprintf(stderr, "[require] %s: not found (ignored)\n", name.c_str());
        lua_pushboolean(L, 1);
        lua_pushvalue(L, -1);
        lua_setfield(L, -3, path.c_str());
        return 1;
    }

    // Mark as loading first so require cycles terminate (Lua 5.1 does the same).
    lua_pushboolean(L, 1);
    lua_setfield(L, -2, path.c_str());
    if (!runScript(L, path)) return lua_error(L);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_pushboolean(L, 1);
    }
    lua_pushvalue(L, -1);
    lua_setfield(L, -3, path.c_str());
    return 1;
}

void installRequire(lua_State* L, const std::string& resourcesRoot) {
    lua_pushstring(L, resourcesRoot.c_str());
    lua_setfield(L, LUA_REGISTRYINDEX, kRootKey);
    lua_pushcfunction(L, l_require);
    lua_setglobal(L, "require");
    g_byBase.clear();
    std::error_code ec;
    for (std::filesystem::recursive_directory_iterator i(resourcesRoot, ec), end; !ec && i != end; i.increment(ec)) {
        const auto& e = *i;
        if (e.path().extension() != ".lua") continue;
        std::string rel = e.path().string().substr(resourcesRoot.size());
        auto [it, fresh] = g_byBase.emplace(e.path().filename().string(), rel);
        if (!fresh) it->second.clear();  // ambiguous
    }
}

}  // namespace oc::clover
