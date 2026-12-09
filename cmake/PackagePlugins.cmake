# Zips all plugin binaries of a build directory.
#
#   cmake -DBUILD_DIR=build/linux-release -DOUTPUT=dist/plugins-linux.zip [-DCONFIG=Release]
#         -P cmake/PackagePlugins.cmake
#
# Layout inside the zip: <Plugin>/<Format>/<binary>, e.g. ExampleGain/VST3/ExampleGain.vst3
# Static libraries and intermediate files are left out.

if(NOT BUILD_DIR OR NOT OUTPUT)
    message(FATAL_ERROR "usage: cmake -DBUILD_DIR=<dir> -DOUTPUT=<zip> [-DCONFIG=Release] -P PackagePlugins.cmake")
endif()

get_filename_component(BUILD_DIR "${BUILD_DIR}" ABSOLUTE)
get_filename_component(OUTPUT "${OUTPUT}" ABSOLUTE)
set(staging "${BUILD_DIR}/package-staging")
file(REMOVE_RECURSE "${staging}")

file(GLOB artefact_dirs LIST_DIRECTORIES true "${BUILD_DIR}/plugins/*/*_artefacts")
set(found FALSE)
foreach(artefacts IN LISTS artefact_dirs)
    get_filename_component(name "${artefacts}" NAME)
    string(REGEX REPLACE "_artefacts$" "" plugin "${name}")

    # Single-config generators put formats directly below *_artefacts, multi-config ones below <Config>.
    set(root "${artefacts}")
    if(CONFIG AND IS_DIRECTORY "${artefacts}/${CONFIG}")
        set(root "${artefacts}/${CONFIG}")
    endif()

    foreach(format VST3 AU LV2 CLAP Standalone)
        if(IS_DIRECTORY "${root}/${format}")
            file(COPY "${root}/${format}" DESTINATION "${staging}/${plugin}")
            set(found TRUE)
        endif()
    endforeach()
endforeach()

if(NOT found)
    message(FATAL_ERROR "No plugin binaries found below ${BUILD_DIR}/plugins")
endif()

get_filename_component(output_dir "${OUTPUT}" DIRECTORY)
file(MAKE_DIRECTORY "${output_dir}")
file(GLOB entries RELATIVE "${staging}" "${staging}/*")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E tar cf "${OUTPUT}" --format=zip ${entries}
    WORKING_DIRECTORY "${staging}"
    RESULT_VARIABLE result)
file(REMOVE_RECURSE "${staging}")
if(NOT result EQUAL 0)
    message(FATAL_ERROR "Creating ${OUTPUT} failed")
endif()
message(STATUS "Wrote ${OUTPUT}")
