get_filename_component(REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
file(READ "${REPO_ROOT}/src/source/App/Platform/Windows/Winmain.cpp" main)
file(READ "${REPO_ROOT}/src/source/App/LegacyClientHost.cpp" host)

function(extract_block source marker length out_var)
    string(FIND "${source}" "${marker}" start)
    if(start LESS 0)
        message(FATAL_ERROR "Missing shutdown contract marker: ${marker}")
    endif()
    string(SUBSTRING "${source}" ${start} ${length} block)
    set(${out_var} "${block}" PARENT_SCOPE)
endfunction()

function(require_in_order block context)
    set(prev_pos -1)
    set(prev_needle "")
    foreach(needle IN LISTS ARGN)
        string(FIND "${block}" "${needle}" pos)
        if(pos LESS 0)
            message(FATAL_ERROR "${context} must contain '${needle}'")
        endif()
        if(NOT prev_pos LESS pos)
            message(FATAL_ERROR "${context} must place '${prev_needle}' before '${needle}'")
        endif()
        set(prev_pos ${pos})
        set(prev_needle "${needle}")
    endforeach()
endfunction()

extract_block("${main}" "static void ClearWindowsMessageHook()" 400 hook_block)
require_in_order("${hook_block}" "ClearWindowsMessageHook()"
    "#ifdef _WIN32"
    "SDL_SetWindowsMessageHook(nullptr, nullptr)"
    "#endif")

extract_block("${main}" "static void ReleaseRendererSingletons()" 700 singletons_block)
require_in_order("${singletons_block}" "ReleaseRendererSingletons()"
    "BoneUBO::Instance().Destroy()"
    "TerrainShader::Instance().Destroy()"
    "BMDMeshShader::Instance().Destroy()"
    "PassthroughShader::Instance().Destroy()"
    "SceneUBO::Instance().Destroy()"
    "GlobalUBO::Instance().Destroy()"
    "CPlanarShadowShader::Instance().Shutdown()"
    "CItemSpecularShader::Instance().Shutdown()")

extract_block("${main}" "void DestroyWindow()" 2200 destroy_block)
require_in_order("${destroy_block}" "DestroyWindow()"
    "if (g_pOption != nullptr)"
    "g_pOption->GetVolumeLevel()"
    "if (g_pNewUISystem != nullptr)"
    "g_pNewUISystem->Release()"
    "CUIMng::Instance().Release()"
    "Models[i].Release()"
    "Bitmaps.UnloadAllImages()"
    "App::InputDiagnostics::Unbind()"
    "SafeDelete(g_pTimer)")

extract_block("${main}" "mu::hd::StopBackgroundWarmup();" 1200 exit_block)
require_in_order("${exit_block}" "WinMain() exit sequence"
    "DestroySound()"
    "g_MuEditorCore.Shutdown()"
    "ClearWindowsMessageHook()"
    "DestroyWindow()"
    "ReleaseRendererSingletons()"
    "RHI::Shutdown()"
    "KillGLWindow()"
    "AnimationTaskPool::Instance().Shutdown()"
    "UI::Controller::ControllerKeyboard::Instance().Shutdown()"
    "SDL_Quit()")

extract_block("${host}" "void App::InputDiagnostics::Unbind()" 300 unbind_block)
require_in_order("${unbind_block}" "App::InputDiagnostics::Unbind()"
    "Core::Input::FrameKeySource() = {}"
    "Input::IME::RegisterHost({})"
    "Core::Diagnostics::CurrentHost() = {}")

message(STATUS "Client host shutdown releases UI, GPU resources, message hooks, and callbacks before RHI/GL teardown")
