#pragma once
// LuaJIT 2.0: the NES Classic menu ships stripped LuaJIT 2.0 bytecode
// (bytecode version 1), which LuaJIT 2.1 cannot load. The C API is Lua 5.1's.
extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <luajit.h>
}
