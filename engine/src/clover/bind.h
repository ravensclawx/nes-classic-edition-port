#pragma once
// Lua object model shared by all native bindings.
//
// A native object is seen from Lua as a table { _ptr = <userdata handle> }
// whose metatable is its class table. Class tables chain by metatable:
//   instance -> SysMain (Lua class, __index = itself) -> WorldNode -> Object
// so a native class table must have __index = itself, exactly like core.lua's
// class(). The userdata stores only a Registry handle, so a reference to a
// destroyed object resolves to nullptr instead of dangling.
#include "clover/scene.h"
#include "script/lua.h"

namespace oc::clover {

class Runtime;

Runtime& runtime(lua_State* L);
void setRuntime(lua_State* L, Runtime* rt);

// Create global class `name` inheriting from global `parent` (or none).
void defineClass(lua_State* L, const char* name, const char* parent, const luaL_Reg* methods);
// Add functions to an existing global table.
void addFunctions(lua_State* L, const char* table, const luaL_Reg* fns);
void setConstant(lua_State* L, const char* name, double v);

// Push the Lua table for an object (created on first use, then cached).
// `cls` overrides the class table name (defaults to obj->scriptType).
void pushObject(lua_State* L, Object* obj, const char* cls = nullptr);
void pushObjectOrNil(lua_State* L, Object* obj);
// Accepts a wrapper table or a bare _ptr userdata.
Object* toObject(lua_State* L, int idx);
Node* toNode(lua_State* L, int idx);
Component* toComponent(lua_State* L, int idx);
Node* checkNode(lua_State* L, int idx);
Component* checkComponent(lua_State* L, int idx);
template <class T>
T* checkComp(lua_State* L, int idx) {
    return static_cast<T*>(checkComponent(L, idx));
}
// Drop the cached Lua table of an object that is being destroyed.
void releaseObject(lua_State* L, Object* obj);

}  // namespace oc::clover
