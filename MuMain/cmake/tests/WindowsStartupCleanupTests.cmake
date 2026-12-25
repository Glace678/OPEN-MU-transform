get_filename_component(REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
file(READ "${REPO_ROOT}/src/source/App/Platform/Windows/Winmain.cpp" main)

function(extract_block source marker length out_var)
    string(FIND "${source}" "${marker}" start)
    if(start LESS 0)
        message(FATAL_ERROR "Missing startup cleanup contract marker: ${marker}")
    endif()
    string(LENGTH "${source}" total_len)
    math(EXPR remaining "${total_len} - ${start}")
    if(remaining LESS length)
        set(length ${remaining})
    endif()
    string(SUBSTRING "${source}" ${start} ${length} block)
    set(${out_var} "${block}" PARENT_SCOPE)
endfunction()

function(require_in_block block label needle)
    string(FIND "${block}" "${needle}" found)
    if(found LESS 0)
        message(FATAL_ERROR "${label} must contain: ${needle}")
    endif()
endfunction()

function(forbid_in_block block label needle)
    string(FIND "${block}" "${needle}" found)
    if(NOT found LESS 0)
        message(FATAL_ERROR "${label} must not contain: ${needle}")
    endif()
endfunction()

function(require_ordered_sequence block label)
    set(remaining "${block}")
    set(prev_needle "")
    foreach(needle IN LISTS ARGN)
        string(FIND "${remaining}" "${needle}" pos)
        if(pos LESS 0)
            if(prev_needle STREQUAL "")
                message(FATAL_ERROR "${label} is missing required step: ${needle}")
            else()
                message(FATAL_ERROR "${label} missing or out of order: '${needle}' must follow '${prev_needle}'")
            endif()
        endif()
        string(LENGTH "${needle}" needle_len)
        math(EXPR next_start "${pos} + ${needle_len}")
        string(SUBSTRING "${remaining}" ${next_start} -1 remaining)
        set(prev_needle "${needle}")
    endforeach()
endfunction()

# 1. Verify StartupCleanupGuard stage flags, Dismiss(), and reverse-order destructor.
extract_block("${main}" "struct StartupCleanupGuard" 2200 guard_block)
foreach(flag IN ITEMS
    "multiLanguageAllocated"
    "sdlVideoInitialized"
    "gamepadInitialized"
    "windowOrGlContextReady"
    "rhiInitialized"
    "shadersAndUbosCreated"
    "immediateRendererReady"
    "win32MessageHookActive"
    "editorCoreInitialized"
    "void Dismiss()")
    require_in_block("${guard_block}" "StartupCleanupGuard" "${flag}")
endforeach()

extract_block("${guard_block}" "~StartupCleanupGuard()" 1200 dtor_block)
require_ordered_sequence(
    "${dtor_block}"
    "~StartupCleanupGuard()"
    "if (dismissed)"
    "g_MuEditorCore.Shutdown()"
    "SDL_SetWindowsMessageHook(nullptr, nullptr)"
    "IR::Destroy()"
    "TerrainShader::Instance().Destroy()"
    "BMDMeshShader::Instance().Destroy()"
    "PassthroughShader::Instance().Destroy()"
    "SceneUBO::Instance().Destroy()"
    "GlobalUBO::Instance().Destroy()"
    "CPlanarShadowShader::Instance().Shutdown()"
    "CItemSpecularShader::Instance().Shutdown()"
    "RHI::Shutdown()"
    "KillGLWindow()"
    "SDL_Quit()"
    "SafeDelete(pMultiLanguage)")
forbid_in_block("${dtor_block}" "~StartupCleanupGuard()" "DestroyWindow(")

# 2. Verify WinMain instantiates the guard, marks all stages, and dismisses before MainLoop().
extract_block("${main}" "StartupCleanupGuard startupGuard;" 25000 winmain_block)
require_ordered_sequence(
    "${winmain_block}"
    "WinMain() startup guard lifecycle"
    "startupGuard.multiLanguageAllocated = true"
    "startupGuard.sdlVideoInitialized = true"
    "startupGuard.gamepadInitialized ="
    "startupGuard.windowOrGlContextReady = true"
    "startupGuard.rhiInitialized = true"
    "startupGuard.shadersAndUbosCreated = true"
    "startupGuard.immediateRendererReady = true"
    "startupGuard.win32MessageHookActive = true"
    "startupGuard.editorCoreInitialized = true"
    "mu::pixel::InitializePack()"
    "startupGuard.Dismiss()"
    "const MSG msg = MainLoop()")

# 3. Verify EnsureNvidiaDxgiSwapchainPresent resolves and invokes NvAPI_Unload (0xD22BDD7Eu).
extract_block("${main}" "void EnsureNvidiaDxgiSwapchainPresent(" 6500 nvapi_block)
require_in_block("${nvapi_block}" "EnsureNvidiaDxgiSwapchainPresent()" "0x0150E828u")
require_in_block("${nvapi_block}" "EnsureNvidiaDxgiSwapchainPresent()" "0xD22BDD7Eu")
require_ordered_sequence(
    "${nvapi_block}"
    "EnsureNvidiaDxgiSwapchainPresent() NvAPI_Unload pairing"
    "QueryNvProc<UnloadFn>(query, 0xD22BDD7Eu)"
    "fnInit() == 0"
    "fnDestroySess(hSession)"
    "if (fnUnload)"
    "fnUnload()"
    "FreeLibrary(nvapi)")

message(STATUS "Windows startup cleanup guard and NvAPI_Unload pairing contracts verified")
