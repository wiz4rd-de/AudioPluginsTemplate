# Third-party dependencies via FetchContent.
#
# Sources are cloned into TEMPLATE_DEPS_CACHE_DIR (default: <repo>/.cache/deps, outside build/),
# keyed by name and tag. A fresh build directory or a Docker run reuses an existing checkout
# instead of cloning again. Build trees for the dependencies still live inside build/.

include(FetchContent)

set(_template_default_deps_cache "$ENV{TEMPLATE_DEPS_CACHE_DIR}")
if(NOT _template_default_deps_cache)
    set(_template_default_deps_cache "${PROJECT_SOURCE_DIR}/.cache/deps")
endif()
set(TEMPLATE_DEPS_CACHE_DIR "${_template_default_deps_cache}" CACHE PATH
    "Download cache for third-party sources, shared between build directories")

set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL "Do not re-check pinned tags on every configure")

# template_fetch_git(<name> <git-repository> <tag-or-commit> [PATCHES <file>...])
#
# Makes a dependency available as SYSTEM, so its headers do not trigger our warnings.
# PATCHES are applied once after cloning (see cmake/patches/README.md); the cache directory name
# contains a hash of them, so changing a patch gives a fresh, correctly patched checkout.
# A macro (not a function) so <name>_SOURCE_DIR etc. are visible to the caller.
macro(template_fetch_git _tf_name _tf_repo _tf_tag)
    cmake_parse_arguments(_tf "" "" "PATCHES" ${ARGN})
    string(TOUPPER "${_tf_name}" _tf_upper)

    set(_tf_suffix "")
    set(_tf_patch_command "")
    if(_tf_PATCHES)
        set(_tf_patch_text "")
        foreach(_tf_patch IN LISTS _tf_PATCHES)
            file(READ "${_tf_patch}" _tf_content)
            string(APPEND _tf_patch_text "${_tf_content}")
        endforeach()
        string(SHA256 _tf_hash "${_tf_patch_text}")
        string(SUBSTRING "${_tf_hash}" 0 8 _tf_hash)
        set(_tf_suffix "-patched-${_tf_hash}")
        string(REPLACE ";" "|" _tf_patch_list "${_tf_PATCHES}")
        set(_tf_patch_command PATCH_COMMAND "${CMAKE_COMMAND}" "-DPATCHES=${_tf_patch_list}"
                              -P "${PROJECT_SOURCE_DIR}/cmake/ApplyPatches.cmake")
    endif()

    # A commit hash cannot be cloned shallowly; keep its directory name short.
    set(_tf_shallow TRUE)
    set(_tf_label "${_tf_tag}")
    if("${_tf_tag}" MATCHES "^[0-9a-f]+$")
        set(_tf_shallow FALSE)
        string(SUBSTRING "${_tf_tag}" 0 12 _tf_label)
    endif()

    set(_tf_src "${TEMPLATE_DEPS_CACHE_DIR}/${_tf_name}-${_tf_label}${_tf_suffix}")

    if(EXISTS "${_tf_src}/.template-fetch-complete" AND NOT FETCHCONTENT_SOURCE_DIR_${_tf_upper})
        message(STATUS "Using cached ${_tf_name} ${_tf_tag}: ${_tf_src}")
        set(FETCHCONTENT_SOURCE_DIR_${_tf_upper} "${_tf_src}")
    else()
        message(STATUS "Fetching ${_tf_name} ${_tf_tag} into ${_tf_src}")
    endif()

    FetchContent_Declare(${_tf_name}
        GIT_REPOSITORY "${_tf_repo}"
        GIT_TAG        "${_tf_tag}"
        GIT_SHALLOW    ${_tf_shallow}
        SOURCE_DIR     "${_tf_src}"
        ${_tf_patch_command}
        SYSTEM)
    FetchContent_MakeAvailable(${_tf_name})

    if(NOT EXISTS "${_tf_src}/.template-fetch-complete")
        file(TOUCH "${_tf_src}/.template-fetch-complete")
    endif()
endmacro()
