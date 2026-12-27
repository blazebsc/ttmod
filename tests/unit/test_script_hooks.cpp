// script_hooks: basename normalization + dispatch-literal validation
// (portable; the Windows bridge executes the generated chunk).
#include <cassert>
#include <cstdio>
#include <string>

#include "ttmod/script_hooks.hpp"

int main() {
    using ttmod::script_hook_dispatch_chunk;
    using ttmod::script_hook_key;

    assert(script_hook_key("h:\\games\\archives\\Menu_Main.lua") == "menu_main.lua");
    assert(script_hook_key("h:/games/archives/_engine.lua") == "_engine.lua");
    assert(script_hook_key("Menu.lua") == "menu.lua");
    assert(script_hook_key("A-B.C.lua") == "a-b.c.lua");
    assert(script_hook_key("a.lua") == "a.lua");
    assert(script_hook_key("menu.txt").empty());
    assert(script_hook_key("").empty());
    assert(script_hook_key("bad\"name.lua").empty());
    assert(script_hook_key("dir/only/").empty());
    assert(script_hook_key(std::string(200, 'a') + ".lua").empty());

    auto c = script_hook_dispatch_chunk("menu_main.lua");
    assert(c.find("TTMOD_SCRIPT_HOOKS") != std::string::npos);
    assert(c.find("local __k = \"menu_main.lua\"") != std::string::npos);
    assert(c.find("[\"*\"]") != std::string::npos); // wildcard observer list
    assert(c.find("pcall") != std::string::npos);
    assert(c.find("pcall(__f, __k)") != std::string::npos); // callbacks receive basename
    assert(script_hook_dispatch_chunk("bad\"key.lua").empty());
    assert(script_hook_dispatch_chunk("").empty());
    std::puts("script_hooks: all asserts passed");
    return 0;
}
