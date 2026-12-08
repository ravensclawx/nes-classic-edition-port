#pragma once
#include "script/lua.h"

#include <string>

namespace oc::clover {

// Replace require() with the bootapp's resource-path resolver.
void installRequire(lua_State* L, const std::string& resourcesRoot);

// Run one script by normalized resource path ("/scripts/x.lua"). On success
// pushes its return value; on failure pushes the error message.
bool runScript(lua_State* L, const std::string& path);

std::string normalizePath(const std::string& base, const std::string& rel);

}  // namespace oc::clover
