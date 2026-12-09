# Warnings as errors for *our* code only.
#
# JUCE compiles its module sources (juce_core.cpp, ...) inside every target that links a JUCE
# module, so target-wide -Werror would also apply to JUCE's own .cpp files. Instead the flags are
# attached to the source files that a target lists itself. Third-party headers come in through
# SYSTEM include directories (FetchContent ... SYSTEM), so their warnings do not count either.

set(TEMPLATE_WARNING_FLAGS
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /WX /permissive- /w44265>
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:
        -Wall -Wextra -Wpedantic -Werror
        -Wshadow -Wconversion -Wsign-conversion -Wcast-align
        -Wnon-virtual-dtor -Woverloaded-virtual -Wunused -Wformat=2
        -Wimplicit-fallthrough>
    $<$<CXX_COMPILER_ID:Clang,AppleClang>:-Wshadow-all -Wextra-semi -Wunreachable-code>
    $<$<CXX_COMPILER_ID:GNU>:-Wduplicated-cond -Wlogical-op -Wuseless-cast>)

# template_enable_warnings(<target>)
# Call after all of the target's own sources have been added.
function(template_enable_warnings target)
    get_target_property(sources ${target} SOURCES)
    get_target_property(source_dir ${target} SOURCE_DIR)

    set(own_sources)
    foreach(source IN LISTS sources)
        if(source MATCHES "^\\$<") # generator expression, not a plain file
            continue()
        endif()
        cmake_path(ABSOLUTE_PATH source BASE_DIRECTORY "${source_dir}" NORMALIZE OUTPUT_VARIABLE abs)
        cmake_path(IS_PREFIX PROJECT_SOURCE_DIR "${abs}" NORMALIZE in_project)
        cmake_path(IS_PREFIX TEMPLATE_DEPS_CACHE_DIR "${abs}" NORMALIZE in_deps)
        if(in_project AND NOT in_deps)
            list(APPEND own_sources "${abs}")
        endif()
    endforeach()

    if(own_sources)
        set_source_files_properties(${own_sources} TARGET_DIRECTORY ${target}
            PROPERTIES COMPILE_OPTIONS "${TEMPLATE_WARNING_FLAGS}")
    endif()
endfunction()
