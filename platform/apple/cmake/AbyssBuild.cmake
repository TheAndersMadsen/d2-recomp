# Adapted from AbyssEngine CMakeLists.txt at
# 885eea067f0d41a4fb75de2e88b3704215859a58, MIT, (c) 2024 Timothy Sarbin.
# Full license: ../licenses/AbyssEngine-MIT.txt; docs/THIRD_PARTY.md.
# Preserve its Xcode source groups and bundle/install recipe with explicit
# target-local options, SDL3 and no branded/content resource copying.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR "Use an out-of-source build under build/apple-shell/")
endif()
set_property(GLOBAL PROPERTY USE_FOLDERS ON)
function(d2r_apple_source_groups target)
    get_target_property(sources ${target} SOURCES)
    foreach(source IN LISTS sources)
        if(IS_ABSOLUTE "${source}" AND EXISTS "${source}")
            file(RELATIVE_PATH relative "${D2R_ROOT}" "${source}")
            get_filename_component(group "${relative}" DIRECTORY)
            string(REPLACE "/" "\\" group "${group}")
            source_group("${group}" FILES "${source}")
        endif()
    endforeach()
endfunction()

function(d2r_apple_package target)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Darwin")
        return()
    endif()
    install(TARGETS ${target} BUNDLE DESTINATION . COMPONENT Application)
    # Upstream's root CPack block was commented out. This independently
    # authored DragNDrop setup activates packaging without its icon/artwork
    # or the inherited OpenDiablo2 Finder script of uncertain provenance.
    set(CPACK_GENERATOR DragNDrop)
    set(CPACK_PACKAGE_NAME "D2-Recomp")
    set(CPACK_PACKAGE_VENDOR "d2-recomp contributors")
    set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
    set(CPACK_PACKAGE_FILE_NAME "D2-Recomp-${PROJECT_VERSION}-${CMAKE_OSX_ARCHITECTURES}")
    set(CPACK_DMG_VOLUME_NAME "D2 Recomp")
    set(CPACK_DMG_FORMAT UDZO)
    set(CPACK_DMG_DISABLE_APPLICATIONS_SYMLINK OFF)
    set(CPACK_PACKAGE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/packages")
    include(CPack)
endfunction()
