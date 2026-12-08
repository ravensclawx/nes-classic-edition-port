#include "clover/bind.h"

#include "clover/runtime.h"

namespace oc::clover {

static const char* kRuntimeKey = "oc.runtime";
static const char* kHandleMeta = "oc.handle";

Runtime& runtime(lua_State* L) {
    lua_getfield(L, LUA_REGISTRYINDEX, kRuntimeKey);
    auto* rt = static_cast<Runtime*>(lua_touserdata(L, -1));
    lua_pop(L, 1);
    rt->setActive(L);
    return *rt;
}

void setRuntime(lua_State* L, Runtime* rt) {
    lua_pushlightuserdata(L, rt);
    lua_setfield(L, LUA_REGISTRYINDEX, kRuntimeKey);
    luaL_newmetatable(L, kHandleMeta);
    lua_pop(L, 1);
}

void defineClass(lua_State* L, const char* name, const char* parent, const luaL_Reg* methods) {
    lua_getglobal(L, name);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_pushvalue(L, -1);
        lua_setglobal(L, name);
    }
    lua_pushvalue(L, -1);
    lua_setfield(L, -2, "__index");
    lua_pushstring(L, name);
    lua_setfield(L, -2, "__name");
    if (parent) {
        lua_getglobal(L, parent);
        lua_setmetatable(L, -2);
    }
    if (methods) luaL_register(L, nullptr, methods);
    lua_pop(L, 1);
}

void addFunctions(lua_State* L, const char* table, const luaL_Reg* fns) {
    lua_getglobal(L, table);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_pushvalue(L, -1);
        lua_setglobal(L, table);
    }
    luaL_register(L, nullptr, fns);
    lua_pop(L, 1);
}

void setConstant(lua_State* L, const char* name, double v) {
    lua_pushnumber(L, v);
    lua_setglobal(L, name);
}

void pushObject(lua_State* L, Object* obj, const char* cls) {
    if (!obj) {
        lua_pushnil(L);
        return;
    }
    if (obj->luaRef != LUA_NOREF && !cls) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, obj->luaRef);
        return;
    }
    lua_newtable(L);
    auto* h = static_cast<uint32_t*>(lua_newuserdata(L, sizeof(uint32_t)));
    *h = obj->handle;
    luaL_getmetatable(L, kHandleMeta);
    lua_setmetatable(L, -2);
    lua_setfield(L, -2, "_ptr");

    // Class: the Lua script class if one exists, else the native type.
    std::string name = cls ? cls : obj->scriptType;
    const char* native = obj->isNode() ? "WorldNode" : compTypeName(static_cast<Component*>(obj)->type);
    lua_getglobal(L, name.c_str());
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_getglobal(L, native);
    } else if (!lua_getmetatable(L, -1)) {
        // A Lua class made with class() and no base (FSM, GUI, Store...): its
        // instances still need the native methods (getNode, enable...).
        lua_getglobal(L, native);
        if (!lua_rawequal(L, -1, -2)) lua_setmetatable(L, -2);
        else lua_pop(L, 1);
    } else {
        lua_pop(L, 1);
    }
    lua_setmetatable(L, -2);

    if (obj->luaRef == LUA_NOREF) {
        lua_pushvalue(L, -1);
        obj->luaRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }
}

void pushObjectOrNil(lua_State* L, Object* obj) {
    if (obj && !obj->dead) pushObject(L, obj);
    else lua_pushnil(L);
}

Object* toObject(lua_State* L, int idx) {
    idx = idx < 0 ? lua_gettop(L) + idx + 1 : idx;
    if (lua_istable(L, idx)) {
        lua_getfield(L, idx, "_ptr");
        Object* o = toObject(L, -1);
        lua_pop(L, 1);
        return o;
    }
    // Lua 5.1 has no luaL_testudata.
    if (!lua_isuserdata(L, idx) || !lua_getmetatable(L, idx)) return nullptr;
    luaL_getmetatable(L, kHandleMeta);
    bool ours = lua_rawequal(L, -1, -2);
    lua_pop(L, 2);
    if (!ours) return nullptr;
    auto* h = static_cast<uint32_t*>(lua_touserdata(L, idx));
    return runtime(L).registry().get(*h);
}

Node* toNode(lua_State* L, int idx) {
    Object* o = toObject(L, idx);
    return o && o->isNode() ? static_cast<Node*>(o) : nullptr;
}

Component* toComponent(lua_State* L, int idx) {
    Object* o = toObject(L, idx);
    return o && !o->isNode() ? static_cast<Component*>(o) : nullptr;
}

Node* checkNode(lua_State* L, int idx) {
    Object* o = toObject(L, idx);
    // WorldNode methods called on a script component act on its node.
    Node* n = o && o->isNode() ? static_cast<Node*>(o) : o ? static_cast<Component*>(o)->owner : nullptr;
    if (!n) luaL_error(L, "expected a live WorldNode at argument %d", idx);
    return n;
}

Component* checkComponent(lua_State* L, int idx) {
    Component* c = toComponent(L, idx);
    if (!c) luaL_error(L, "expected a live Component at argument %d", idx);
    return c;
}

void releaseObject(lua_State* L, Object* obj) {
    if (obj->luaRef != LUA_NOREF) {
        luaL_unref(L, LUA_REGISTRYINDEX, obj->luaRef);
        obj->luaRef = LUA_NOREF;
    }
}

}  // namespace oc::clover
