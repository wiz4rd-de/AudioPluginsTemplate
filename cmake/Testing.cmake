# Test infrastructure: Catch2 v3, CTest registration, pluginval.

set(TEMPLATE_TEST_MAIN "${PROJECT_SOURCE_DIR}/tests/harness/TestMain.cpp")
add_custom_target(template_tests COMMENT "All unit-test executables")

if(TEMPLATE_BUILD_TESTS)
    template_fetch_git(Catch2 "https://github.com/catchorg/Catch2.git" "${TEMPLATE_CATCH2_VERSION}")
    list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
    include(Catch)
endif()

# template_register_tests(<executable>): CTest discovery + membership in the template_tests target.
function(template_register_tests test_target)
    add_dependencies(template_tests ${test_target})
    catch_discover_tests(${test_target}
        TEST_PREFIX "${test_target}: "
        DISCOVERY_MODE PRE_TEST
        PROPERTIES LABELS unit)
endfunction()

# ---- pluginval --------------------------------------------------------------------------------
# Downloads the pinned prebuilt pluginval into the deps cache (hash-verified) unless
# TEMPLATE_PLUGINVAL_EXECUTABLE points to an existing binary. Linux x86_64, macOS and Windows only.
set(TEMPLATE_PLUGINVAL_EXECUTABLE "" CACHE FILEPATH "Use this pluginval binary instead of downloading one")
set(TEMPLATE_PLUGINVAL_STRICTNESS 10 CACHE STRING "pluginval --strictness-level")
set(TEMPLATE_PLUGINVAL_COMMAND "")

function(_template_provide_pluginval)
    if(TEMPLATE_PLUGINVAL_EXECUTABLE)
        set(TEMPLATE_PLUGINVAL_COMMAND "${TEMPLATE_PLUGINVAL_EXECUTABLE}" PARENT_SCOPE)
        return()
    endif()

    if(CMAKE_HOST_WIN32)
        set(platform Windows)
        set(binary pluginval.exe)
    elseif(CMAKE_HOST_APPLE)
        set(platform macOS)
        set(binary pluginval.app/Contents/MacOS/pluginval)
    elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
        set(platform Linux)
        set(binary pluginval)
    else()
        message(WARNING "pluginval: no prebuilt ${TEMPLATE_PLUGINVAL_VERSION} binary for "
                        "${CMAKE_HOST_SYSTEM_NAME}/${CMAKE_HOST_SYSTEM_PROCESSOR}. pluginval tests are "
                        "skipped (set TEMPLATE_PLUGINVAL_EXECUTABLE to use your own build).")
        return()
    endif()

    set(dir "${TEMPLATE_DEPS_CACHE_DIR}/pluginval-${TEMPLATE_PLUGINVAL_VERSION}-${platform}")
    if(NOT EXISTS "${dir}/${binary}")
        set(url "https://github.com/Tracktion/pluginval/releases/download/${TEMPLATE_PLUGINVAL_VERSION}/pluginval_${platform}.zip")
        message(STATUS "Downloading ${url}")
        file(DOWNLOAD "${url}" "${dir}.zip"
            EXPECTED_HASH SHA256=${TEMPLATE_PLUGINVAL_SHA256_${platform}}
            TLS_VERIFY ON
            STATUS status)
        list(GET status 0 code)
        if(NOT code EQUAL 0)
            file(REMOVE "${dir}.zip")
            message(WARNING "pluginval download failed (${status}); pluginval tests are skipped.")
            return()
        endif()
        file(ARCHIVE_EXTRACT INPUT "${dir}.zip" DESTINATION "${dir}")
        file(REMOVE "${dir}.zip")
        if(NOT CMAKE_HOST_WIN32)
            file(CHMOD "${dir}/${binary}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE
                 GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
        endif()
    endif()

    set(command "${dir}/${binary}")
    # pluginval also opens the plugin editors. Without a display, run it inside a virtual X server.
    if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
        find_program(XVFB_RUN xvfb-run)
        if(XVFB_RUN)
            set(command "${XVFB_RUN}" -a -s "-screen 0 1280x1024x24" "${dir}/${binary}")
        else()
            message(WARNING "xvfb-run not found: pluginval needs a running X display (DISPLAY).")
        endif()
    endif()
    set(TEMPLATE_PLUGINVAL_COMMAND "${command}" PARENT_SCOPE)
endfunction()

if(TEMPLATE_BUILD_TESTS AND TEMPLATE_ENABLE_PLUGINVAL)
    _template_provide_pluginval()
    if(TEMPLATE_PLUGINVAL_COMMAND)
        message(STATUS "pluginval: ${TEMPLATE_PLUGINVAL_COMMAND}")
    endif()
endif()

# template_add_pluginval_tests(<Name>): one CTest test per validatable format (VST3, LV2).
# AU is validated separately on macOS (auval + pluginval on the installed component), because
# Audio Units have to be registered with the system first.
function(template_add_pluginval_tests plugin)
    if(NOT TEMPLATE_PLUGINVAL_COMMAND)
        return()
    endif()
    foreach(format VST3 LV2)
        if(NOT TARGET ${plugin}_${format})
            continue()
        endif()
        get_target_property(artefact ${plugin}_${format} JUCE_PLUGIN_ARTEFACT_FILE)
        add_test(NAME "pluginval: ${plugin} ${format}"
            COMMAND ${TEMPLATE_PLUGINVAL_COMMAND}
                --strictness-level ${TEMPLATE_PLUGINVAL_STRICTNESS}
                --validate-in-process
                --output-dir "${CMAKE_BINARY_DIR}/pluginval-logs"
                --validate "${artefact}")
        set_tests_properties("pluginval: ${plugin} ${format}" PROPERTIES
            LABELS pluginval
            TIMEOUT 1800
            RUN_SERIAL TRUE)
    endforeach()
endfunction()
