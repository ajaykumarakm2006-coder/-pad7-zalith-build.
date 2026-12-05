add_rules("mode.debug", "mode.release")

add_repositories("levimc-repo https://github.com/LiteLDev/xmake-repo.git")

option("target_type")
    set_default("server")
    set_showmenu(true)
    set_values("server", "client")
option_end()

-- Exercises the in-memory bounded packet mailbox.
option("packet_pipe_smoke_test")
    set_default(false)
    set_showmenu(true)
option_end()

-- Test-only BDS incoming peer registration, enabled only in isolated CI.
option("network_registration_smoke_test")
    set_default(false)
    set_showmenu(true)
option_end()

-- Pin to the same LeviLamina release installed in the isolated test runtime.
add_requires("levilamina 26.60.13", {configs = {target_type = get_config("target_type")}})
add_requires("levibuildscript")

if not has_config("vs_runtime") then
    set_runtimes("MD")
end

target("native-java-gateway")
    add_rules("@levibuildscript/linkrule")
    add_rules("@levibuildscript/modpacker")
    if is_plat("windows") then
        add_defines("NOMINMAX", "UNICODE", "_HAS_CXX23=1")
        set_exceptions("none")
        add_cxflags("/EHa", "/utf-8", "/W4", "/w44265", "/w44289", "/w44296", "/w45263", "/w44738", "/w45204")
        add_cxflags(
            "/EHs",
            "-Wno-microsoft-cast",
            "-Wno-invalid-offsetof",
            "-Wno-c++2b-extensions",
            "-Wno-microsoft-include",
            "-Wno-overloaded-virtual",
            "-Wno-ignored-qualifiers",
            "-Wno-missing-field-initializers",
            "-Wno-potentially-evaluated-expression",
            "-Wno-pragma-system-header-outside-header",
            {tools = {"clang_cl"}}
        )
        set_toolchains("clang-cl")
    end
    if has_config("packet_pipe_smoke_test") then
        add_defines("NATIVE_GATEWAY_PACKET_PIPE_SMOKE_TEST=1")
    end
    if has_config("network_registration_smoke_test") then
        add_defines("NATIVE_GATEWAY_NETWORK_REGISTRATION_SMOKE_TEST=1")
    end
    add_packages("levilamina")
    add_syslinks("ws2_32")
    set_kind("shared")
    set_languages("c++20")
    set_symbols("debug")
    add_headerfiles("src/**.h")
    add_files("src/**.cpp")
    add_includedirs("src")
