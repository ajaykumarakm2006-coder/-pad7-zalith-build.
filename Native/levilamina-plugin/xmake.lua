add_rules("mode.debug", "mode.release")

add_repositories("levimc-repo https://github.com/LiteLDev/xmake-repo.git")

option("target_type")
    set_default("server")
    set_showmenu(true)
    set_values("server", "client")
option_end()

-- This adapter is pinned to the isolated test ABI: LeviLamina 26.60.13 / BDS 1.26.60.6.
add_requires("levilamina 26.60.13", {configs = {target_type = get_config("target_type")}})
add_requires("levibuildscript")
add_requires("openssl", {configs = {shared = false}})

if not has_config("vs_runtime") then
    set_runtimes("MD")
end

target("native-java-gateway")
    add_rules("@levibuildscript/linkrule")
    add_rules("@levibuildscript/modpacker")
    if is_plat("windows") then
        add_defines("NOMINMAX", "UNICODE", "_HAS_CXX23=1")
        add_cxflags("/EHsc", "/utf-8", "/W4")
        set_toolchains("clang-cl")
    end
    add_packages("levilamina", "openssl")
    add_syslinks("ws2_32", "winhttp")
    set_kind("shared")
    set_languages("c++20")
    set_symbols("debug")
    add_files("src/*.cpp", "../src/auth/*.cpp", "../src/json/*.cpp", "../src/protocol/*.cpp", "../src/net/*.cpp")
    add_headerfiles("src/*.h", "../include/native/**.hpp")
    add_includedirs("src", "../include")
