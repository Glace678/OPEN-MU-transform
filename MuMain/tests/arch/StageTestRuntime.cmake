# Each test runtime is a tracked build output, not a post-link side effect. A missing
# DLL is repaired even if no executable relinks; doctest discovery waits for it too.
function(mu_stage_test_runtime target runtime)
    get_target_property(base "${target}" BINARY_DIR)
    get_target_property(out "${target}" RUNTIME_OUTPUT_DIRECTORY)
    if(NOT out)
        set(out "${base}")
    endif()
    cmake_path(ABSOLUTE_PATH out BASE_DIRECTORY "${base}" NORMALIZE)
    get_property(multi GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
    if(multi AND NOT out MATCHES "\\$<")
        string(APPEND out "/$<CONFIG>")
    endif()
    get_filename_component(name "${runtime}" NAME)
    string(SHA256 id "${out}/${name}")
    set(producer "mu_test_runtime_${id}")
    if(NOT TARGET "${producer}")
        add_custom_command(OUTPUT "${out}/${name}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${out}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${runtime}" "${out}/${name}"
            DEPENDS "${runtime}" VERBATIM)
        add_custom_target("${producer}" DEPENDS "${out}/${name}")
    endif()
    add_dependencies("${target}" "${producer}")
endfunction()
