# Native Apple host. Private generated game C is opt-in; no bundled game data.
# Linux checks and future Xcode commands: docs/platform/apple.md.
cmake_minimum_required(VERSION 3.24)

# Apple defaults precede standalone project(); a parent/toolchain owns them
# when this directory is included with add_subdirectory().
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
        if(NOT DEFINED CMAKE_OSX_ARCHITECTURES)
            set(CMAKE_OSX_ARCHITECTURES arm64 CACHE STRING "Apple architectures")
        endif()
        if(NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET)
            if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
                set(CMAKE_OSX_DEPLOYMENT_TARGET 16.0 CACHE STRING "Minimum OS")
            else()
                set(CMAKE_OSX_DEPLOYMENT_TARGET 13.0 CACHE STRING "Minimum OS")
            endif()
        endif()
    endif()
    project(d2r_apple VERSION 0.1.0 LANGUAGES C)
endif()
get_filename_component(D2R_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(D2R_APPLE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
include("${D2R_APPLE_DIR}/cmake/AbyssBuild.cmake")
if(APPLE)
    set(D2R_CORE_ONLY_DEFAULT OFF)
else()
    set(D2R_CORE_ONLY_DEFAULT ON)
endif()
option(D2R_APPLE_CORE_ONLY "Build runtime without SDL or app bundles" ${D2R_CORE_ONLY_DEFAULT})
option(D2R_APPLE_BUILD_SHELL_CHECK "Build the SDL entrypoint as a Linux check" OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(D2R_CHECKS_DEFAULT OFF)
else()
    set(D2R_CHECKS_DEFAULT ON)
endif()
option(D2R_APPLE_BUILD_CHECKS "Build synthetic core integration checks" ${D2R_CHECKS_DEFAULT})
option(D2R_APPLE_GAME "Link the private translated game and reusable host" OFF)
option(D2R_APPLE_GAME_LAUNCH "Experimental boot-integration app: compile the wired d2r_apple_session_start call site into the app target. With D2R_APPLE_GAME=ON the real boot runner (apple_game_launch.c) is linked and the game starts; without it the run callback refuses to boot" OFF)
option(D2R_APPLE_BUILD_PRIMARY_HOST "Build authored primary host libraries (requires resources and SDL3)" OFF)
set(D2R_CHECKREV_LIB "" CACHE FILEPATH "Optional locally-built libcheckrev.a (ADR-004)")
set(D2R_CHECKREV_SHA256 "" CACHE STRING "64-hex SHA-256 of the exact CheckRevision.dll translated into D2R_CHECKREV_LIB")

function(d2r_maybe_link_checkrev target)
    if(D2R_CHECKREV_LIB AND D2R_CHECKREV_SHA256)
        if(NOT EXISTS "${D2R_CHECKREV_LIB}")
            message(FATAL_ERROR "D2R_CHECKREV_LIB does not exist: ${D2R_CHECKREV_LIB}")
        endif()
        target_compile_definitions(${target} PRIVATE
            D2R_HAVE_CHECKREV_MODULE=1
            D2R_CHECKREV_SHA256_HEX="${D2R_CHECKREV_SHA256}")
        target_link_libraries(${target} PRIVATE "${D2R_CHECKREV_LIB}")
    endif()
endfunction()

set(D2R_WARDEN_MAIEV_LIB "" CACHE FILEPATH "Optional locally-built libwarden_maiev.a (ADR-004)")
set(D2R_WARDEN_MAIEV_SHA256 "" CACHE STRING "64-hex canonical SHA-256 of embedded Maiev Warden module")
set(D2R_WARDEN_MAIEV_BASE "0x12000000u" CACHE STRING "Canonical base VA used when lifting libwarden_maiev.a")
set(D2R_WARDEN_MAIEV_SIZE "0x6000u" CACHE STRING "Canonical mapped_size of embedded Maiev Warden module")

function(d2r_maybe_link_warden_maiev target)
    if(D2R_WARDEN_MAIEV_LIB AND D2R_WARDEN_MAIEV_SHA256)
        if(NOT EXISTS "${D2R_WARDEN_MAIEV_LIB}")
            message(FATAL_ERROR "D2R_WARDEN_MAIEV_LIB does not exist: ${D2R_WARDEN_MAIEV_LIB}")
        endif()
        target_compile_definitions(${target} PRIVATE
            D2R_HAVE_WARDEN_MAIEV_MODULE=1
            D2R_WARDEN_MAIEV_SHA256_HEX="${D2R_WARDEN_MAIEV_SHA256}"
            D2R_WARDEN_MAIEV_BASE=${D2R_WARDEN_MAIEV_BASE}
            D2R_WARDEN_MAIEV_SIZE=${D2R_WARDEN_MAIEV_SIZE})
        target_link_libraries(${target} PRIVATE "${D2R_WARDEN_MAIEV_LIB}")
    endif()
endfunction()

# Explicit inventory: never glob generated C, tests, dumps, or private assets.
set(D2R_CORE_SOURCES
    "${D2R_ROOT}/runtime/src/address_space.c"
    "${D2R_ROOT}/runtime/src/cpu.c"
    "${D2R_ROOT}/runtime/src/d2pal.c"
    "${D2R_ROOT}/runtime/src/dc6.c"
    "${D2R_ROOT}/runtime/src/dcc.c"
    "${D2R_ROOT}/runtime/src/dispatch.c"
    "${D2R_ROOT}/runtime/src/palette.c"
    "${D2R_ROOT}/runtime/src/pe_image.c"
    "${D2R_ROOT}/runtime/src/raster.c"
    "${D2R_ROOT}/runtime/src/user32shim.c"
    "${D2R_ROOT}/runtime/src/winshim.c")
foreach(source IN LISTS D2R_CORE_SOURCES)
    if(NOT EXISTS "${source}")
        message(FATAL_ERROR "Missing portable core source: ${source}")
    endif()
endforeach()
find_package(Threads REQUIRED)
add_library(d2rcore STATIC ${D2R_CORE_SOURCES})
target_include_directories(d2rcore PUBLIC "${D2R_ROOT}/runtime/include")
target_link_libraries(d2rcore PUBLIC Threads::Threads)
add_library(d2rapple_lifecycle STATIC "${D2R_APPLE_DIR}/apple_lifecycle.c")
target_include_directories(d2rapple_lifecycle PUBLIC "${D2R_APPLE_DIR}")
target_link_libraries(d2rapple_lifecycle PUBLIC Threads::Threads)
# The display shell does not consume the separate native archive reader.
# Keep archive builds enabled by default; synthetic display builds may opt out.
option(D2R_APPLE_BUILD_MPQ "Build native archive reader and its linkage check" ON)
if(D2R_APPLE_BUILD_MPQ)
    find_package(ZLIB REQUIRED)
    find_package(BZip2 REQUIRED)
    add_library(d2rmpq STATIC "${D2R_ROOT}/runtime/src/mpq.c")
    target_include_directories(d2rmpq PUBLIC "${D2R_ROOT}/runtime/include")
    target_link_libraries(d2rmpq PUBLIC ZLIB::ZLIB BZip2::BZip2)
    add_library(d2rapple_assets STATIC "${D2R_APPLE_DIR}/apple_assets.c")
    target_include_directories(d2rapple_assets PUBLIC "${D2R_APPLE_DIR}")
    target_link_libraries(d2rapple_assets PUBLIC d2rmpq)
endif()
function(d2r_c11 target)
    set_target_properties(${target} PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED YES
        C_EXTENSIONS NO INTERPROCEDURAL_OPTIMIZATION FALSE)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Werror -fno-strict-aliasing)
    endif()
endfunction()
d2r_c11(d2rcore)
d2r_c11(d2rapple_lifecycle)
add_library(d2rapple_arena STATIC "${D2R_APPLE_DIR}/apple_arena.c")
d2r_c11(d2rapple_arena)
target_include_directories(d2rapple_arena PUBLIC "${D2R_APPLE_DIR}")
target_link_libraries(d2rapple_arena PUBLIC d2rcore)
# The reserve-failure capacity ladder's anonymous probes need the mmap flag
# names under strict C11 (same visibility contract as d2rcore below).
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_compile_definitions(d2rapple_arena PRIVATE _DEFAULT_SOURCE=1)
elseif(APPLE)
    target_compile_definitions(d2rapple_arena PRIVATE _DARWIN_C_SOURCE=1)
endif()
if(D2R_APPLE_BUILD_MPQ)
    d2r_c11(d2rmpq)
    d2r_c11(d2rapple_assets)
    # The importer opens with O_NOFOLLOW. Darwin's <fcntl.h> hides that flag
    # once _POSIX_C_SOURCE is defined unless _DARWIN_C_SOURCE restores the
    # full API level (first seen on Xcode 27.1; same visibility contract as
    # d2rapple_arena above).
    if(APPLE)
        target_compile_definitions(d2rapple_assets PRIVATE _DARWIN_C_SOURCE=1)
    endif()
endif()
target_compile_features(d2rcore PUBLIC c_std_11)
# Anonymous mmap additionally needs native extensions under strict C11.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_compile_definitions(d2rcore PRIVATE _DEFAULT_SOURCE=1)
elseif(APPLE)
    target_compile_definitions(d2rcore PRIVATE _DARWIN_C_SOURCE=1)
endif()
if(D2R_APPLE_BUILD_CHECKS)
    enable_testing()
    add_executable(d2r-core-check "${D2R_APPLE_DIR}/checks/core_check.c")
    d2r_c11(d2r-core-check)
    target_link_libraries(d2r-core-check PRIVATE d2rcore)
    add_executable(d2r-arena-check "${D2R_APPLE_DIR}/checks/arena_check.c")
    d2r_c11(d2r-arena-check)
    target_link_libraries(d2r-arena-check PRIVATE d2rapple_arena)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        # Gap A5: forced-reserve-failure proof of the capacity ladder and of
        # the unchanged refusal verdict (plus the unwrapped positive control).
        add_executable(d2r-arena-fallback-check "${D2R_APPLE_DIR}/checks/arena_test.c")
        d2r_c11(d2r-arena-fallback-check)
        target_compile_options(d2r-arena-fallback-check PRIVATE -UNDEBUG)
        target_compile_definitions(d2r-arena-fallback-check PRIVATE D2R_ARENA_TEST_WRAP=1)
        target_link_options(d2r-arena-fallback-check PRIVATE
            -Wl,--wrap=d2r_mem_reserve -Wl,--wrap=mmap)
        target_link_libraries(d2r-arena-fallback-check PRIVATE d2rapple_arena)
    endif()
    add_executable(d2r-lifecycle-check "${D2R_APPLE_DIR}/checks/lifecycle_test.c")
    d2r_c11(d2r-lifecycle-check)
    target_compile_options(d2r-lifecycle-check PRIVATE -UNDEBUG)
    target_link_libraries(d2r-lifecycle-check PRIVATE d2rapple_lifecycle)
    if(D2R_APPLE_BUILD_MPQ)
        add_executable(d2r-mpq-check "${D2R_APPLE_DIR}/checks/mpq_link_check.c")
        d2r_c11(d2r-mpq-check)
        target_link_libraries(d2r-mpq-check PRIVATE d2rmpq)
        add_executable(d2r-assets-check "${D2R_APPLE_DIR}/checks/assets_check.c")
        d2r_c11(d2r-assets-check)
        target_link_libraries(d2r-assets-check PRIVATE d2rapple_assets)
    endif()
    if(NOT CMAKE_CROSSCOMPILING)
        add_test(NAME apple-core-contracts COMMAND d2r-core-check)
        add_test(NAME apple-arena-reservation COMMAND d2r-arena-check)
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            add_test(NAME apple-arena-fallback COMMAND d2r-arena-fallback-check)
        endif()
        add_test(NAME apple-cooperative-lifecycle COMMAND d2r-lifecycle-check)
        if(D2R_APPLE_BUILD_MPQ)
            add_test(NAME apple-mpq-linkage COMMAND d2r-mpq-check)
            find_package(Python3 COMPONENTS Interpreter REQUIRED)
            add_test(NAME apple-asset-import COMMAND "${Python3_EXECUTABLE}"
                "${D2R_APPLE_DIR}/checks/assets_test.py" $<TARGET_FILE:d2r-assets-check>
                "${CMAKE_CURRENT_BINARY_DIR}/asset-fixtures")
        endif()
    endif()
endif()
# Optional PE resource preparation, registered separately from the display
# shell so archive-disabled synthetic builds stay unaffected. It is never
# linked into app_main and does not touch the game launch gate below.
option(D2R_APPLE_BUILD_RESOURCES "Build optional PE resource preparation" OFF)
if(D2R_APPLE_BUILD_RESOURCES)
    if(NOT D2R_APPLE_BUILD_MPQ)
        message(FATAL_ERROR "Resource preparation requires D2R_APPLE_BUILD_MPQ=ON")
    endif()
    add_library(d2rapple_resources STATIC "${D2R_APPLE_DIR}/apple_resources.c")
    d2r_c11(d2rapple_resources)
    if(APPLE)   # O_NOFOLLOW under _POSIX_C_SOURCE, as for d2rapple_assets
        target_compile_definitions(d2rapple_resources PRIVATE _DARWIN_C_SOURCE=1)
    endif()
    target_include_directories(d2rapple_resources PUBLIC "${D2R_APPLE_DIR}")
    target_link_libraries(d2rapple_resources PUBLIC d2rapple_assets d2rcore)
    if(D2R_APPLE_BUILD_CHECKS)
        add_executable(d2r-resources-check "${D2R_APPLE_DIR}/checks/resources_test.c")
        d2r_c11(d2r-resources-check)
        target_compile_options(d2r-resources-check PRIVATE -UNDEBUG)
        target_link_libraries(d2r-resources-check PRIVATE d2rapple_resources)
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            target_compile_definitions(d2r-resources-check PRIVATE D2R_RESOURCE_TEST_WRAP=1)
            target_link_options(d2r-resources-check PRIVATE
                -Wl,--wrap=d2r_mem_reserve -Wl,--wrap=d2r_mem_destroy)
        endif()
        if(NOT CMAKE_CROSSCOMPILING)
            add_test(NAME apple-resource-preparation COMMAND d2r-resources-check
                "${CMAKE_CURRENT_BINARY_DIR}")
        endif()
    endif()
endif()
include("${D2R_APPLE_DIR}/cmake/AppleMedia.cmake")
if(D2R_APPLE_BUILD_PRIMARY_HOST AND NOT D2R_APPLE_BUILD_RESOURCES)
    message(FATAL_ERROR "Primary host libraries require D2R_APPLE_BUILD_RESOURCES=ON")
endif()
include("${D2R_APPLE_DIR}/cmake/TranslatedGame.cmake")
if(D2R_APPLE_GAME)
    d2r_add_translated_game()
    if(D2R_APPLE_BUILD_CHECKS AND NOT CMAKE_CROSSCOMPILING)
        add_executable(d2r-game-link-check "${D2R_APPLE_DIR}/checks/game_link_check.c")
        d2r_c11(d2r-game-link-check)
        target_link_libraries(d2r-game-link-check PRIVATE game114b d2rcore m)
        add_test(NAME apple-translated-linkage COMMAND d2r-game-link-check)
        # MAC_FIRST_RUN gap A2: the first executable on any platform that
        # links the authored primary host AND the translated game together.
        # Needs the explicit primary-host graph (SDL + resources); native
        # linkage only, it runs no guest — boot execution is gap A1's step.
        if(D2R_APPLE_BUILD_PRIMARY_HOST)
            add_executable(d2r-combined-link-check "${D2R_APPLE_DIR}/checks/combined_link_check.c")
            d2r_c11(d2r-combined-link-check)
            target_link_libraries(d2r-combined-link-check PRIVATE
                d2rapple_primary_host game114b m)
            add_test(NAME apple-combined-linkage COMMAND d2r-combined-link-check)
        endif()
    endif()
    # Build-time identity recheck. The file(SHA256) inside
    # d2r_add_translated_game() runs at configure time only, so an image
    # swapped afterwards would otherwise build with a stale identity header.
    # This always-out-of-date target re-hashes the image with the read-only
    # validator and fails with exit 2 (missing) / 3 (mismatched) / 4 (stale
    # header) before game code is compiled or linked. It writes nothing and
    # gates nothing at launch: the fatal D2R_APPLE_GAME launch gate below
    # stays closed and unchanged. The manifest is configured from the same
    # configure-time hash as game_identity.h, so the two can never drift
    # silently; the validator cross-checks both against the actual bytes.
    file(SHA256 "${D2R_GAME_IMAGE}" D2R_GAME_PE_SHA256)
    file(SIZE "${D2R_GAME_IMAGE}" D2R_GAME_PE_SIZE)
    # game_identity.json is JSON: escape the two characters that are legal in
    # POSIX paths but illegal verbatim inside a JSON string (backslash first,
    # then the quote it would otherwise terminate). Other control characters
    # cannot be expressed with string(REPLACE); the read-only validator fails
    # closed on any manifest it cannot parse, so the gate still holds.
    set(D2R_GAME_IMAGE_JSON "${D2R_GAME_IMAGE}")
    string(REPLACE "\\" "\\\\" D2R_GAME_IMAGE_JSON "${D2R_GAME_IMAGE_JSON}")
    string(REPLACE "\"" "\\\"" D2R_GAME_IMAGE_JSON "${D2R_GAME_IMAGE_JSON}")
    configure_file("${D2R_APPLE_DIR}/game_identity.json.in"
        "${CMAKE_CURRENT_BINARY_DIR}/game_identity.json" @ONLY)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_custom_target(d2r-apple-identity-check
        COMMAND "${Python3_EXECUTABLE}"
            "${D2R_ROOT}/tools/check_apple_game_identity.py"
            --executable "${D2R_GAME_IMAGE}"
            --manifest "${CMAKE_CURRENT_BINARY_DIR}/game_identity.json"
            --identity-header "${CMAKE_CURRENT_BINARY_DIR}/game_identity.h"
        DEPENDS "${D2R_GAME_IMAGE}"
            "${CMAKE_CURRENT_BINARY_DIR}/game_identity.json"
            "${CMAKE_CURRENT_BINARY_DIR}/game_identity.h"
        COMMENT "Verifying the game image matches its configure-time identity"
        VERBATIM)
    add_dependencies(game114b d2r-apple-identity-check)
    if(TARGET d2r-game-link-check)
        add_dependencies(d2r-game-link-check d2r-apple-identity-check)
    endif()
    if(TARGET d2r-combined-link-check)
        add_dependencies(d2r-combined-link-check d2r-apple-identity-check)
    endif()
endif()
if(D2R_APPLE_CORE_ONLY AND NOT D2R_APPLE_BUILD_SHELL_CHECK AND NOT D2R_APPLE_BUILD_PRIMARY_HOST)
    message(STATUS "platform/apple: portable core only; no SDL fetch or Apple SDK required")
    return()
endif()
if(NOT APPLE AND NOT D2R_APPLE_BUILD_SHELL_CHECK AND NOT D2R_APPLE_CORE_ONLY)
    message(FATAL_ERROR "App bundles require Apple SDKs; use D2R_APPLE_CORE_ONLY=ON on Linux")
endif()
if(APPLE AND NOT CMAKE_SYSTEM_NAME MATCHES "^(Darwin|iOS)$")
    message(FATAL_ERROR "Only macOS and iOS Apple shells are supported")
endif()

if(APPLE)
    set(D2R_SDL3_PROVIDER_DEFAULT fetch)
else()
    set(D2R_SDL3_PROVIDER_DEFAULT find_package)
endif()
set(D2R_SDL3_PROVIDER "${D2R_SDL3_PROVIDER_DEFAULT}" CACHE STRING "SDL3 source: fetch | find_package | provided")
set_property(CACHE D2R_SDL3_PROVIDER PROPERTY STRINGS fetch find_package provided)
if(D2R_SDL3_PROVIDER STREQUAL "fetch")
    include(FetchContent)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_FRAMEWORK OFF CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    # 3.4 is the first SDL3 line whose UIKit backend adopts the UIScene life
    # cycle. UIKit terminates an app built with the iOS 27 SDK that has not
    # adopted it: the 3.2.14 pin died at launch in
    # _UIApplicationEvaluateRuntimeIssueForNoSceneLifecycleAdoption (Xcode 27.1
    # simulator, 2026-12-07). 3.4.20 is also what the Linux gates link against.
    FetchContent_Declare(sdl3 GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG release-3.4.20 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(sdl3)
elseif(D2R_SDL3_PROVIDER STREQUAL "find_package")
    if(APPLE)
        find_package(SDL3 3.2 REQUIRED CONFIG COMPONENTS SDL3-static)
    else()
        find_package(SDL3 3.2 REQUIRED CONFIG)
    endif()
elseif(NOT D2R_SDL3_PROVIDER STREQUAL "provided")
    message(FATAL_ERROR "Unknown D2R_SDL3_PROVIDER: ${D2R_SDL3_PROVIDER}")
endif()
# Generic SDL3::SDL3 may select a dylib; Apple requires the concrete static
# target with SDL's transitive framework links. Linux verification may use
# installed shared SDL and does not prove Apple's static linkage.
if(APPLE OR TARGET SDL3::SDL3-static)
    if(NOT TARGET SDL3::SDL3-static)
        message(FATAL_ERROR "Apple shells require SDL3::SDL3-static; configure SDL_STATIC=ON")
    endif()
    get_target_property(D2R_SDL3_TYPE SDL3::SDL3-static TYPE)
    if(NOT D2R_SDL3_TYPE STREQUAL "STATIC_LIBRARY")
        message(FATAL_ERROR "SDL3::SDL3-static must be a STATIC_LIBRARY target")
    endif()
    set(D2R_SDL3_TARGET SDL3::SDL3-static)
elseif(TARGET SDL3::SDL3)
    set(D2R_SDL3_TARGET SDL3::SDL3)
else()
    message(FATAL_ERROR "SDL provider did not supply a usable SDL3 target")
endif()
# Use implemented host functions, excluding host_main.c and the old shell sketch.
# game_control.c is how a host reads what the game shows and names the unit a
# click is meant for; the control layer below is built on it.
if(APPLE)
    enable_language(OBJC)
    set(D2R_SHELL_VIDEO_SRC "${D2R_APPLE_DIR}/metal_video.m")
    set_source_files_properties("${D2R_APPLE_DIR}/metal_video.m" PROPERTIES
        COMPILE_OPTIONS "-fobjc-arc")
else()
    set(D2R_SHELL_VIDEO_SRC "${D2R_ROOT}/platform/host/sdl_video.c")
endif()
add_library(d2rshell STATIC "${D2R_SHELL_VIDEO_SRC}"
    "${D2R_ROOT}/platform/host/sdl_input.c"
    "${D2R_ROOT}/platform/host/user32_host_input.c"
    "${D2R_ROOT}/platform/host/game_control.c")
d2r_c11(d2rshell)
target_include_directories(d2rshell PUBLIC "${D2R_ROOT}/platform/host")
target_link_libraries(d2rshell PUBLIC ${D2R_SDL3_TARGET} d2rcore)
if(APPLE)
    foreach(framework Metal QuartzCore)
        find_library(D2R_SHELL_${framework}_FRAMEWORK ${framework} REQUIRED)
        target_link_libraries(d2rshell PUBLIC "${D2R_SHELL_${framework}_FRAMEWORK}")
    endforeach()
    if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        find_library(D2R_SHELL_UIKit_FRAMEWORK UIKit REQUIRED)
        target_link_libraries(d2rshell PUBLIC "${D2R_SHELL_UIKit_FRAMEWORK}")
    else()
        find_library(D2R_SHELL_AppKit_FRAMEWORK AppKit REQUIRED)
        target_link_libraries(d2rshell PUBLIC "${D2R_SHELL_AppKit_FRAMEWORK}")
    endif()
    string(TOLOWER "${CMAKE_OSX_SYSROOT}" D2R_SHELL_SDK_LOWER)
    if(NOT D2R_SHELL_SDK_LOWER MATCHES "iphonesimulator")
        find_library(D2R_SHELL_MetalFX_FRAMEWORK MetalFX)
        if(D2R_SHELL_MetalFX_FRAMEWORK)
            target_link_libraries(d2rshell PUBLIC "${D2R_SHELL_MetalFX_FRAMEWORK}")
            target_compile_definitions(d2rshell PUBLIC D2R_HAVE_METALFX=1)
        endif()
    endif()
endif()
add_library(d2rapple_controls STATIC "${D2R_APPLE_DIR}/apple_controls.c"
    "${D2R_APPLE_DIR}/apple_input_sdl.c"
    "${D2R_APPLE_DIR}/apple_user32_input.c")
d2r_c11(d2rapple_controls)
target_include_directories(d2rapple_controls PUBLIC "${D2R_APPLE_DIR}")
target_link_libraries(d2rapple_controls PUBLIC d2rshell)
if(UNIX AND NOT APPLE)
    target_link_libraries(d2rapple_controls PUBLIC m)
endif()
# Shell UI: where the picture goes (apple_layout.c, pure geometry), what a
# touch or a controller button means and where the controls are (apple_play.c,
# pure C on game_control.h), the SDL glue that puts both on screen
# (apple_ui.c), and the scripted finger that drives it all in headless checks
# (apple_script.c). Separate from d2rapple_controls, which stays the input trio.
add_library(d2rapple_ui STATIC "${D2R_APPLE_DIR}/apple_layout.c"
    "${D2R_APPLE_DIR}/apple_play.c"
    "${D2R_APPLE_DIR}/apple_script.c"
    "${D2R_APPLE_DIR}/apple_ui.c")
d2r_c11(d2rapple_ui)
target_include_directories(d2rapple_ui PUBLIC "${D2R_APPLE_DIR}")
target_link_libraries(d2rapple_ui PUBLIC d2rapple_controls)
add_library(d2rapple_audio STATIC "${D2R_APPLE_DIR}/apple_audio.c"
    "${D2R_ROOT}/platform/host/sdl_audio.c"
    "${D2R_ROOT}/runtime/src/dsound_adapters.c"
    "${D2R_ROOT}/runtime/src/mixer.c")
d2r_c11(d2rapple_audio)
target_include_directories(d2rapple_audio PUBLIC "${D2R_APPLE_DIR}")
target_link_libraries(d2rapple_audio PUBLIC d2rshell Threads::Threads)
if(UNIX AND NOT APPLE)
    target_link_libraries(d2rapple_audio PUBLIC m)
endif()
add_library(d2rapple_session STATIC "${D2R_APPLE_DIR}/apple_session.c"
    "${D2R_ROOT}/platform/host/game_session.c")
d2r_c11(d2rapple_session)
target_link_libraries(d2rapple_session PUBLIC d2rapple_controls d2rapple_lifecycle d2rapple_audio)
if(D2R_APPLE_BUILD_PRIMARY_HOST)
    # Only the authored admission boundary is supplied here. Reuse the core,
    # session and audio targets: compiling their sources again duplicates owners.
    add_library(d2rgame_primary_host STATIC
        "${D2R_ROOT}/platform/host/game_primary_host.c"
        "${D2R_ROOT}/platform/host/game_primary.c"
        "${D2R_ROOT}/platform/host/game_runtime.c"
        "${D2R_ROOT}/platform/host/game_runtime_session.c"
        "${D2R_ROOT}/platform/host/game_audio_binding.c"
        "${D2R_ROOT}/platform/host/jpeg_writer.c"
        "${D2R_ROOT}/runtime/src/kernel32_memory_adapters.c"
        "${D2R_ROOT}/runtime/src/kernel32_process_adapters.c"
        "${D2R_ROOT}/runtime/src/kernel32_files_adapters.c"
        "${D2R_ROOT}/runtime/src/kernel32_sync_adapters.c"
        "${D2R_ROOT}/runtime/src/kernel32_text_adapters.c"
        "${D2R_ROOT}/runtime/src/advapi_adapters.c"
        "${D2R_ROOT}/runtime/src/user32_adapters.c"
        "${D2R_ROOT}/runtime/src/gdi32_adapters.c"
        "${D2R_ROOT}/runtime/src/glide3x_adapters.c"
        "${D2R_ROOT}/runtime/src/misc_adapters.c"
        "${D2R_ROOT}/runtime/src/kernel32_rsrc_adapters.c"
        "${D2R_ROOT}/runtime/src/kernel32_diag_adapters.c"
        "${D2R_ROOT}/runtime/src/kernel32_filetime_adapters.c"
        "${D2R_ROOT}/runtime/src/audio_stub_adapters.c"
        "${D2R_ROOT}/runtime/src/audio_deferred_adapters.c"
        "${D2R_ROOT}/runtime/src/ijl11_adapters.c"
        "${D2R_ROOT}/runtime/src/import_gap_adapters.c"
        "${D2R_ROOT}/runtime/src/kernel32_boot_adapters.c"
        "${D2R_ROOT}/runtime/src/kernel32_w_adapters.c"
        "${D2R_ROOT}/runtime/src/socket_stub_adapters.c"
        "${D2R_ROOT}/runtime/src/winsock_adapters.c"
        "${D2R_APPLE_DIR}/apple_network_policy.c"
        "${D2R_ROOT}/runtime/src/sha256.c"
        "${D2R_ROOT}/runtime/src/translated_module.c"
        "${D2R_ROOT}/runtime/src/dynamic_module.c"
        "${D2R_APPLE_DIR}/apple_retail_time.c"
        "${D2R_ROOT}/runtime/src/win32_114d_adapters.c")
    d2r_c11(d2rgame_primary_host)
    if(APPLE)
        target_compile_definitions(d2rgame_primary_host PRIVATE _DARWIN_C_SOURCE=1)
    endif()
    target_include_directories(d2rgame_primary_host PUBLIC "${D2R_ROOT}/platform/host")
    # Real Authenticode verification + CRYPT32/ADVAPI32/VERSION shims (ADR-004).
    if(APPLE AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS" AND NOT DEFINED OPENSSL_USE_STATIC_LIBS)
        set(OPENSSL_USE_STATIC_LIBS ON)
    endif()
    find_package(OpenSSL COMPONENTS Crypto QUIET)
    if(OpenSSL_Crypto_FOUND OR OPENSSL_FOUND)
        message(STATUS "d2r-apple: OpenSSL found -> D2R_HAVE_TRUST_ENV=1")
        target_sources(d2rgame_primary_host PRIVATE
            "${D2R_ROOT}/runtime/src/authenticode.c"
            "${D2R_ROOT}/runtime/src/trust_env_adapters.c")
        target_compile_definitions(d2rgame_primary_host PUBLIC D2R_HAVE_TRUST_ENV=1)
        target_link_libraries(d2rgame_primary_host PUBLIC OpenSSL::Crypto)
    else()
        message(WARNING "d2r-apple: OpenSSL NOT found -> D2R_HAVE_TRUST_ENV disabled!")
    endif()
    # The host's Battle.net key check (apple_network_policy.c) asks the MPQ
    # reader whether d2sfx.mpq / d2char.mpq hold the key names.
    target_link_libraries(d2rgame_primary_host PUBLIC d2rapple_session d2rmpq)
    if(UNIX AND NOT APPLE)
        target_link_libraries(d2rgame_primary_host PUBLIC m)
    endif()
    add_library(d2rapple_primary_host STATIC "${D2R_APPLE_DIR}/apple_primary_host.c")
    d2r_c11(d2rapple_primary_host)
    target_link_libraries(d2rapple_primary_host PUBLIC d2rgame_primary_host d2rapple_resources)
endif()
# The opt-in library graph needs SDL, but core-only still excludes entrypoints,
# display checks, app bundles and the app launch path below.
if(D2R_APPLE_CORE_ONLY AND NOT D2R_APPLE_BUILD_SHELL_CHECK)
    return()
endif()
if(D2R_APPLE_BUILD_CHECKS AND NOT CMAKE_CROSSCOMPILING)
    add_executable(d2r-session-audio-check "${D2R_APPLE_DIR}/checks/session_audio_test.c")
    d2r_c11(d2r-session-audio-check)
    target_compile_options(d2r-session-audio-check PRIVATE -UNDEBUG)
    target_link_libraries(d2r-session-audio-check PRIVATE d2rapple_session)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_compile_definitions(d2r-session-audio-check PRIVATE D2R_TEST_PTHREAD_WRAP=1)
        target_link_options(d2r-session-audio-check PRIVATE -Wl,--wrap=pthread_create)
    endif()
    add_test(NAME apple-session-audio COMMAND "${CMAKE_COMMAND}" -E env
        SDL_AUDIO_DRIVER=dummy $<TARGET_FILE:d2r-session-audio-check>)
    set_tests_properties(apple-session-audio PROPERTIES TIMEOUT 15)
    add_executable(d2r-session-check "${D2R_APPLE_DIR}/checks/session_test.c")
    d2r_c11(d2r-session-check)
    target_compile_options(d2r-session-check PRIVATE -UNDEBUG)
    target_link_libraries(d2r-session-check PRIVATE d2rapple_session)
    # Optional exact join counting; the test's wrappers forward unchanged.
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_compile_definitions(d2r-session-check PRIVATE D2R_TEST_JOIN_WRAP=1)
        target_link_options(d2r-session-check PRIVATE -Wl,--wrap=pthread_join)
    endif()
    add_test(NAME apple-session-coordination COMMAND d2r-session-check)
    set_tests_properties(apple-session-coordination PROPERTIES TIMEOUT 15)
    add_executable(d2r-user32-controls-check "${D2R_APPLE_DIR}/checks/user32_controls_test.c")
    d2r_c11(d2r-user32-controls-check)
    target_compile_options(d2r-user32-controls-check PRIVATE -UNDEBUG)
    target_link_libraries(d2r-user32-controls-check PRIVATE d2rapple_controls)
    add_test(NAME apple-user32-controls COMMAND d2r-user32-controls-check)
    add_executable(d2r-controls-check "${D2R_APPLE_DIR}/checks/controls_test.c")
    d2r_c11(d2r-controls-check)
    target_compile_options(d2r-controls-check PRIVATE -UNDEBUG)
    target_link_libraries(d2r-controls-check PRIVATE d2rapple_controls)
    add_test(NAME apple-touch-controls COMMAND d2r-controls-check)
    add_executable(d2r-layout-check "${D2R_APPLE_DIR}/checks/layout_test.c")
    d2r_c11(d2r-layout-check)
    target_compile_options(d2r-layout-check PRIVATE -UNDEBUG)
    target_link_libraries(d2r-layout-check PRIVATE d2rapple_ui)
    add_test(NAME apple-pad-layout COMMAND d2r-layout-check)
    # The control layer against made-up looks at the game and a recording
    # sink: what each mode does with a touch, a key of the HUD and a
    # controller, in the order and with the timing the game needs.
    add_executable(d2r-play-check "${D2R_APPLE_DIR}/checks/play_test.c")
    d2r_c11(d2r-play-check)
    target_compile_options(d2r-play-check PRIVATE -UNDEBUG)
    target_link_libraries(d2r-play-check PRIVATE d2rapple_ui)
    add_test(NAME apple-play-layer COMMAND d2r-play-check "${CMAKE_CURRENT_BINARY_DIR}")
    # scripts/touch_report.py, which reads what --trace wrote about every
    # finger, against a small made-up trace.
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(NAME apple-touch-report COMMAND "${Python3_EXECUTABLE}"
        "${D2R_APPLE_DIR}/checks/touch_report_test.py")
    add_executable(d2r-sdl-controls-check "${D2R_APPLE_DIR}/checks/sdl_controls_test.c")
    d2r_c11(d2r-sdl-controls-check)
    target_compile_options(d2r-sdl-controls-check PRIVATE -UNDEBUG)
    target_link_libraries(d2r-sdl-controls-check PRIVATE d2rapple_controls)
    add_test(NAME apple-sdl-controls COMMAND "${CMAKE_COMMAND}" -E env
        SDL_VIDEO_DRIVER=offscreen $<TARGET_FILE:d2r-sdl-controls-check>)
    add_executable(d2r-image-rect-check "${D2R_APPLE_DIR}/checks/content_rect_test.c")
    d2r_c11(d2r-image-rect-check)
    target_compile_options(d2r-image-rect-check PRIVATE -UNDEBUG)
    target_link_libraries(d2r-image-rect-check PRIVATE d2rshell)
    add_test(NAME apple-image-rect COMMAND "${CMAKE_COMMAND}" -E env
        SDL_VIDEO_DRIVER=offscreen $<TARGET_FILE:d2r-image-rect-check>
        "${CMAKE_CURRENT_BINARY_DIR}/content_rect_test.ppm")
    if(D2R_APPLE_BUILD_PRIMARY_HOST)
        add_executable(d2r-glide3x-check "${D2R_ROOT}/runtime/src/glide3x_test.c")
        d2r_c11(d2r-glide3x-check)
        target_compile_options(d2r-glide3x-check PRIVATE -UNDEBUG)
        target_link_libraries(d2r-glide3x-check PRIVATE d2rgame_primary_host m)
        add_test(NAME apple-glide3x COMMAND d2r-glide3x-check)

        add_executable(d2r-bink-features-check "${D2R_APPLE_DIR}/checks/bink_features_test.c")
        d2r_c11(d2r-bink-features-check)
        target_compile_options(d2r-bink-features-check PRIVATE -UNDEBUG)
        if(D2R_APPLE_FFMPEG AND TARGET d2rapple_bink)
            target_compile_definitions(d2r-bink-features-check PRIVATE D2R_HAVE_BINK_PLAYER=1)
            target_link_libraries(d2r-bink-features-check PRIVATE d2rapple_bink)
        endif()
        target_link_libraries(d2r-bink-features-check PRIVATE d2rgame_primary_host m)
        set(D2R_BINK_TEST_DIR "" CACHE PATH "Optional private 1.14d directory for apple-bink-features MPQ decode test")
        set(_d2r_bink_priv "${D2R_ROOT}/priv")
        if(NOT D2R_BINK_TEST_DIR AND EXISTS "${_d2r_bink_priv}/game/1.14d")
            set(_d2r_bink_dir "${_d2r_bink_priv}/game/1.14d")
        else()
            set(_d2r_bink_dir "${D2R_BINK_TEST_DIR}")
        endif()
        add_test(NAME apple-bink-features COMMAND d2r-bink-features-check "${_d2r_bink_dir}")
    endif()
endif()
if(NOT APPLE)
    add_executable(d2r-app-entry-check "${D2R_APPLE_DIR}/app_main.c"
        "${D2R_APPLE_DIR}/checks/app_entry_test.c")
    d2r_c11(d2r-app-entry-check)
    target_compile_definitions(d2r-app-entry-check PRIVATE SDL_MAIN_NOIMPL=1)
    target_compile_options(d2r-app-entry-check PRIVATE -UNDEBUG)
    target_link_libraries(d2r-app-entry-check PRIVATE d2rapple_session
        d2rapple_ui d2rapple_lifecycle d2rapple_arena)
    # Optional exact join counting; the test's wrappers forward unchanged.
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_compile_definitions(d2r-app-entry-check PRIVATE D2R_TEST_JOIN_WRAP=1)
        target_link_options(d2r-app-entry-check PRIVATE -Wl,--wrap=pthread_join)
    endif()
    add_test(NAME apple-app-entry COMMAND "${CMAKE_COMMAND}" -E env
        SDL_VIDEO_DRIVER=offscreen $<TARGET_FILE:d2r-app-entry-check>)
    add_executable(d2r-shell-check "${D2R_APPLE_DIR}/display_check.c")
    d2r_c11(d2r-shell-check)
    target_link_libraries(d2r-shell-check PRIVATE d2rshell)
    enable_testing()
    add_test(NAME apple-shell-callbacks COMMAND "${CMAKE_COMMAND}" -E env
        SDL_VIDEO_DRIVER=offscreen $<TARGET_FILE:d2r-shell-check> --frames 3 --novsync)
    add_executable(d2r-shell-lifecycle-check "${D2R_APPLE_DIR}/display_check.c"
        "${D2R_APPLE_DIR}/checks/app_lifecycle_test.c")
    d2r_c11(d2r-shell-lifecycle-check)
    target_compile_definitions(d2r-shell-lifecycle-check PRIVATE SDL_MAIN_NOIMPL=1)
    target_link_libraries(d2r-shell-lifecycle-check PRIVATE d2rshell)
    add_test(NAME apple-shell-lifecycle COMMAND "${CMAKE_COMMAND}" -E env
        SDL_VIDEO_DRIVER=offscreen $<TARGET_FILE:d2r-shell-lifecycle-check>)
    if(D2R_APPLE_BUILD_CHECKS AND NOT CMAKE_CROSSCOMPILING)
        # Host-side proof of the wired boot-integration call site (gap A1):
        # the real app_main.c callbacks with D2R_APPLE_BOOT_WIRING compiled in;
        # import completion arms the session start and the boot_run refusal
        # completes the session.
        add_executable(d2r-app-bootwiring-check "${D2R_APPLE_DIR}/app_main.c"
            "${D2R_APPLE_DIR}/checks/app_bootwiring_test.c")
        d2r_c11(d2r-app-bootwiring-check)
        target_compile_definitions(d2r-app-bootwiring-check PRIVATE
            SDL_MAIN_NOIMPL=1 D2R_APPLE_BOOT_WIRING=1)
        target_compile_options(d2r-app-bootwiring-check PRIVATE -UNDEBUG)
        target_link_libraries(d2r-app-bootwiring-check PRIVATE d2rapple_session
            d2rapple_ui d2rapple_lifecycle d2rapple_arena)
        add_test(NAME apple-app-bootwiring COMMAND "${CMAKE_COMMAND}" -E env
            SDL_VIDEO_DRIVER=offscreen $<TARGET_FILE:d2r-app-bootwiring-check>)
        # The real launch path (D2R_APPLE_GAME_LAUNCH_REAL) of app_main.c with
        # a stub runner in place of apple_game_launch.c: the launch worker must
        # read app-owned copies of the game and save roots, never the storage
        # behind the platform accessors (NSURL fileSystemRepresentation on
        # Apple hosts is autoreleased; holding it broke most simulator
        # relaunches on 2026-12-07).
        add_executable(d2r-app-launchpaths-check "${D2R_APPLE_DIR}/app_main.c"
            "${D2R_APPLE_DIR}/checks/app_launchpaths_test.c")
        d2r_c11(d2r-app-launchpaths-check)
        target_compile_definitions(d2r-app-launchpaths-check PRIVATE
            SDL_MAIN_NOIMPL=1 D2R_APPLE_BOOT_WIRING=1 D2R_APPLE_GAME_LAUNCH_REAL=1)
        target_compile_options(d2r-app-launchpaths-check PRIVATE -UNDEBUG)
        target_link_libraries(d2r-app-launchpaths-check PRIVATE d2rapple_session
            d2rapple_ui d2rapple_lifecycle d2rapple_arena)
        add_test(NAME apple-app-launchpaths COMMAND "${CMAKE_COMMAND}" -E env
            SDL_VIDEO_DRIVER=offscreen $<TARGET_FILE:d2r-app-launchpaths-check>)
    endif()
    if(D2R_APPLE_GAME AND D2R_APPLE_GAME_LAUNCH AND D2R_APPLE_BUILD_PRIMARY_HOST)
        # Playable Linux/portable SDL3 host exercising the real Gap A1 boot
        # path (app_main.c + apple_game_launch.c + d2rapple_primary_host + game114b).
        add_executable(d2r-playhost
            "${D2R_APPLE_DIR}/app_main.c"
            "${D2R_APPLE_DIR}/apple_game_launch.c"
            "${D2R_APPLE_DIR}/apple_platform_linux.c")
        d2r_c11(d2r-playhost)
        target_compile_definitions(d2r-playhost PRIVATE
            D2R_APPLE_GAME=1 D2R_APPLE_BOOT_WIRING=1 D2R_APPLE_GAME_LAUNCH_REAL=1)
        if(D2R_APPLE_FFMPEG AND TARGET d2rapple_bink)
            target_compile_definitions(d2r-playhost PRIVATE D2R_HAVE_BINK_PLAYER=1)
        endif()
        target_include_directories(d2r-playhost PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
        if(D2R_APPLE_FFMPEG AND TARGET d2rapple_bink)
            target_link_libraries(d2r-playhost PRIVATE d2rapple_bink)
        endif()
        target_link_libraries(d2r-playhost PRIVATE
            d2rapple_primary_host game114b d2rapple_ui d2rapple_arena m)
        d2r_maybe_link_checkrev(d2r-playhost)
        d2r_maybe_link_warden_maiev(d2r-playhost)
        if(TARGET d2r-apple-identity-check)
            add_dependencies(d2r-playhost d2r-apple-identity-check)
        endif()
    endif()
    return()
endif()

# Do not silently label a platform-check app as a playable game. The private
# library can be built/linked in core-only mode while win-ui supplies this seam.
# The gate stays fatal by default; D2R_APPLE_GAME_LAUNCH is the boot-integration
# lane's explicit opt-in. Together with D2R_APPLE_GAME it links the real boot
# runner (apple_game_launch.c, wave 94): that app starts the game — 1.14d
# reached the world in the iOS 27.1 simulator on 2026-12-07 — but stays
# experimental until guest-wide safe points are verified.
if(D2R_APPLE_GAME AND NOT D2R_APPLE_GAME_LAUNCH)
    message(FATAL_ERROR "Apple game launch requires boot-owned runtime startup and verified guest-wide safe points; portable frame/session wiring alone is insufficient. Library-only checks are available with D2R_APPLE_CORE_ONLY=ON; the boot-integration lane may set D2R_APPLE_GAME_LAUNCH=ON")
endif()
if(D2R_APPLE_GAME AND D2R_APPLE_GAME_LAUNCH)
    message(WARNING "Apple game launch requires boot-owned runtime startup and verified guest-wide safe points; portable frame/session wiring alone is insufficient. D2R_APPLE_GAME_LAUNCH=ON with D2R_APPLE_GAME=ON links the real boot runner (apple_game_launch.c): this experimental app starts the game, but its guest-wide safe points (backgrounding, interruption, suspension deadlines) are not verified")
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(D2R_APP_TARGET d2r-ios)
    set(D2R_MINIMUM_OS 16.0)
    set(D2R_APP_PLIST "${D2R_APPLE_DIR}/ios/Info.plist")
    string(TOLOWER "${CMAKE_OSX_SYSROOT}" D2R_SDK_LOWER)
    if(D2R_SDK_LOWER MATCHES "iphonesimulator")
        set(D2R_METAL_SDK iphonesimulator)
    else()
        set(D2R_METAL_SDK iphoneos)
    endif()
else()
    set(D2R_APP_TARGET d2r-macos)
    set(D2R_MINIMUM_OS 13.0)
    set(D2R_APP_PLIST "${D2R_APPLE_DIR}/macos/Info.plist")
    set(D2R_METAL_SDK macosx)
endif()
if(CMAKE_OSX_DEPLOYMENT_TARGET)
    if(CMAKE_OSX_DEPLOYMENT_TARGET VERSION_LESS D2R_MINIMUM_OS)
        message(FATAL_ERROR "Deployment target is below the ${D2R_MINIMUM_OS} shell floor")
    endif()
    set(D2R_MINIMUM_OS "${CMAKE_OSX_DEPLOYMENT_TARGET}")
endif()
set(D2R_APPLE_BUNDLE_ID_PREFIX "com.d2recomp" CACHE STRING "Local signing bundle ID prefix")
set(D2R_BUNDLE_IDENTIFIER "${D2R_APPLE_BUNDLE_ID_PREFIX}.${D2R_APP_TARGET}")
set(D2R_CONFIGURED_PLIST "${CMAKE_CURRENT_BINARY_DIR}/${D2R_APP_TARGET}-Info.plist")
configure_file("${D2R_APP_PLIST}" "${D2R_CONFIGURED_PLIST}" @ONLY)
add_executable(${D2R_APP_TARGET} MACOSX_BUNDLE "${D2R_APPLE_DIR}/app_main.c")
d2r_c11(${D2R_APP_TARGET})
if(D2R_APPLE_GAME_LAUNCH)
    # Gap A1: wire boot_run; when D2R_APPLE_GAME is also ON, link the real
    # primary host + translated game runner into the Apple app bundle.
    target_compile_definitions(${D2R_APP_TARGET} PRIVATE D2R_APPLE_BOOT_WIRING=1)
    if(D2R_APPLE_GAME)
        if(NOT D2R_APPLE_BUILD_PRIMARY_HOST)
            message(FATAL_ERROR "D2R_APPLE_GAME=ON with D2R_APPLE_GAME_LAUNCH=ON requires D2R_APPLE_BUILD_PRIMARY_HOST=ON and D2R_APPLE_BUILD_RESOURCES=ON")
        endif()
        target_sources(${D2R_APP_TARGET} PRIVATE "${D2R_APPLE_DIR}/apple_game_launch.c")
        target_compile_definitions(${D2R_APP_TARGET} PRIVATE
            D2R_APPLE_GAME=1 D2R_APPLE_GAME_LAUNCH_REAL=1)
        if(D2R_APPLE_FFMPEG AND TARGET d2rapple_bink)
            target_compile_definitions(${D2R_APP_TARGET} PRIVATE D2R_HAVE_BINK_PLAYER=1)
            target_link_libraries(${D2R_APP_TARGET} PRIVATE d2rapple_bink)
        endif()
        target_link_libraries(${D2R_APP_TARGET} PRIVATE d2rapple_primary_host game114b m)
        d2r_maybe_link_checkrev(${D2R_APP_TARGET})
        d2r_maybe_link_warden_maiev(${D2R_APP_TARGET})
        if(TARGET d2r-apple-identity-check)
            add_dependencies(${D2R_APP_TARGET} d2r-apple-identity-check)
        endif()
    endif()
endif()
if(NOT D2R_APPLE_BUILD_MPQ)
    message(FATAL_ERROR "Apple apps require D2R_APPLE_BUILD_MPQ=ON for file import")
endif()
enable_language(OBJC)
target_sources(${D2R_APP_TARGET} PRIVATE "${D2R_APPLE_DIR}/apple_platform.m")
set_source_files_properties("${D2R_APPLE_DIR}/apple_platform.m" PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
target_link_libraries(${D2R_APP_TARGET} PRIVATE d2rshell d2rapple_lifecycle d2rapple_assets d2rapple_session d2rapple_ui d2rapple_arena)
foreach(framework Foundation UniformTypeIdentifiers)
    find_library(D2R_${framework}_FRAMEWORK ${framework} REQUIRED)
    target_link_libraries(${D2R_APP_TARGET} PRIVATE "${D2R_${framework}_FRAMEWORK}")
endforeach()
target_include_directories(${D2R_APP_TARGET} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
set_target_properties(${D2R_APP_TARGET} PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST "${D2R_CONFIGURED_PLIST}"
    MACOSX_BUNDLE_GUI_IDENTIFIER "${D2R_BUNDLE_IDENTIFIER}"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${D2R_BUNDLE_IDENTIFIER}"
    XCODE_ATTRIBUTE_CODE_SIGN_STYLE "Automatic"
    XCODE_GENERATE_SCHEME TRUE
    XCODE_ATTRIBUTE_LD_GENERATE_MAP_FILE YES
    XCODE_ATTRIBUTE_DEAD_CODE_STRIPPING YES)
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set_target_properties(${D2R_APP_TARGET} PROPERTIES XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2")
    foreach(framework UIKit AVFAudio GameController CoreHaptics)
        find_library(D2R_${framework}_FRAMEWORK ${framework} REQUIRED)
        target_link_libraries(${D2R_APP_TARGET} PRIVATE "${D2R_${framework}_FRAMEWORK}")
    endforeach()
    option(D2R_IOS_EXTENDED_VA "Request Extended Virtual Addressing in an authorized signing profile" OFF)
    set(D2R_IOS_EXTENDED_VA_ENTRY "")
    if(D2R_IOS_EXTENDED_VA)
        set(D2R_IOS_EXTENDED_VA_ENTRY "<key>com.apple.developer.kernel.extended-virtual-addressing</key><true/>")
    endif()
    configure_file("${D2R_APPLE_DIR}/ios/entitlements.plist.in"
        "${CMAKE_CURRENT_BINARY_DIR}/d2r-ios.entitlements" @ONLY)
    set_target_properties(${D2R_APP_TARGET} PROPERTIES
        XCODE_ATTRIBUTE_CODE_SIGN_ENTITLEMENTS "${CMAKE_CURRENT_BINARY_DIR}/d2r-ios.entitlements")
else()
    find_library(D2R_APPKIT_FRAMEWORK AppKit REQUIRED)
    target_link_libraries(${D2R_APP_TARGET} PRIVATE "${D2R_APPKIT_FRAMEWORK}")
    set_target_properties(${D2R_APP_TARGET} PROPERTIES
        XCODE_ATTRIBUTE_CODE_SIGN_ENTITLEMENTS "${D2R_APPLE_DIR}/entitlements-macos.plist"
        XCODE_ATTRIBUTE_ENABLE_HARDENED_RUNTIME YES)
endif()
d2r_apple_source_groups(${D2R_APP_TARGET})
d2r_apple_package(${D2R_APP_TARGET})
set_source_files_properties("${D2R_APPLE_DIR}/licenses/AbyssEngine-MIT.txt" PROPERTIES
    HEADER_FILE_ONLY TRUE MACOSX_PACKAGE_LOCATION Resources)
target_sources(${D2R_APP_TARGET} PRIVATE "${D2R_APPLE_DIR}/licenses/AbyssEngine-MIT.txt")
if(EXISTS "/etc/ssl/cert.pem")
    set(D2R_BUNDLE_ROOTS "${CMAKE_CURRENT_BINARY_DIR}/d2r_roots.pem")
    add_custom_command(OUTPUT "${D2R_BUNDLE_ROOTS}"
        COMMAND "${CMAKE_COMMAND}" -E copy "/etc/ssl/cert.pem" "${D2R_BUNDLE_ROOTS}"
        DEPENDS "/etc/ssl/cert.pem"
        COMMENT "Copy Apple system root CAs for offline Authenticode verification" VERBATIM)
    add_custom_target(d2r-bundle-roots DEPENDS "${D2R_BUNDLE_ROOTS}")
    add_dependencies(${D2R_APP_TARGET} d2r-bundle-roots)
    set_source_files_properties("${D2R_BUNDLE_ROOTS}" PROPERTIES
        GENERATED TRUE HEADER_FILE_ONLY TRUE MACOSX_PACKAGE_LOCATION Resources)
    target_sources(${D2R_APP_TARGET} PRIVATE "${D2R_BUNDLE_ROOTS}")
endif()
# User supplies XCODE_ATTRIBUTE_DEVELOPMENT_TEAM locally; do not overwrite it.

# Explicit Metal compilation and resource copying, independent of generator
# rules for .metal files. Loaded at runtime by metal_video.m on Apple platforms.
find_program(D2R_XCRUN xcrun REQUIRED)
set(D2R_METAL_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
set(D2R_METAL_IR "${D2R_METAL_DIR}/d2r_palette.air")
set(D2R_METAL_LIBRARY "${D2R_METAL_DIR}/d2r_palette.metallib")
add_custom_command(OUTPUT "${D2R_METAL_LIBRARY}" BYPRODUCTS "${D2R_METAL_IR}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${D2R_METAL_DIR}"
    COMMAND "${D2R_XCRUN}" --sdk "${D2R_METAL_SDK}" metal
        "-m${D2R_METAL_SDK}-version-min=${D2R_MINIMUM_OS}"
        -c "${D2R_APPLE_DIR}/shaders/d2r_palette.metal" -o "${D2R_METAL_IR}"
    COMMAND "${D2R_XCRUN}" --sdk "${D2R_METAL_SDK}" metallib
        "${D2R_METAL_IR}" -o "${D2R_METAL_LIBRARY}"
    DEPENDS "${D2R_APPLE_DIR}/shaders/d2r_palette.metal"
    COMMENT "Compile palette shader for ${D2R_METAL_SDK}" VERBATIM)
add_custom_target(d2r-metal-shaders DEPENDS "${D2R_METAL_LIBRARY}")
add_dependencies(${D2R_APP_TARGET} d2r-metal-shaders)
set_source_files_properties("${D2R_METAL_LIBRARY}" PROPERTIES
    GENERATED TRUE HEADER_FILE_ONLY TRUE MACOSX_PACKAGE_LOCATION Resources)
target_sources(${D2R_APP_TARGET} PRIVATE "${D2R_METAL_LIBRARY}")

# App icon, launch-screen colour, the emblem and what the touch overlay is
# drawn from (key plates, glyphs, the wide button, the stone tile). All of it
# is original artwork generated by tools/apple_assets/make_icon.py; the catalog
# holds no game data. Xcode compiles catalogs itself; the other generators run
# actool into the bundle after linking and relink when the catalog changes.
# The catalog is a directory; name it through a file in it, so that every path
# written out in this file is a file that has to exist.
get_filename_component(D2R_ASSET_CATALOG
    "${D2R_APPLE_DIR}/Assets.xcassets/Contents.json" DIRECTORY)
# Explicit inventory, like every other input of this build.
set(D2R_ASSET_CATALOG_FILES
    "${D2R_APPLE_DIR}/Assets.xcassets/AccentColor.colorset/Contents.json"
    "${D2R_APPLE_DIR}/Assets.xcassets/AppIcon.appiconset/AppIcon-1024.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/AppIcon.appiconset/AppIcon-mac-128@1x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/AppIcon.appiconset/AppIcon-mac-128@2x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/AppIcon.appiconset/AppIcon-mac-16@1x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/AppIcon.appiconset/AppIcon-mac-16@2x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/AppIcon.appiconset/AppIcon-mac-256@1x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/AppIcon.appiconset/AppIcon-mac-256@2x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/AppIcon.appiconset/AppIcon-mac-32@1x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/AppIcon.appiconset/AppIcon-mac-32@2x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/AppIcon.appiconset/AppIcon-mac-512@1x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/AppIcon.appiconset/AppIcon-mac-512@2x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/AppIcon.appiconset/Contents.json"
    "${D2R_APPLE_DIR}/Assets.xcassets/Contents.json"
    "${D2R_APPLE_DIR}/Assets.xcassets/Emblem.imageset/Contents.json"
    "${D2R_APPLE_DIR}/Assets.xcassets/Emblem.imageset/Emblem@1x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/Emblem.imageset/Emblem@2x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/Emblem.imageset/Emblem@3x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/LaunchBackground.colorset/Contents.json"
    "${D2R_APPLE_DIR}/Assets.xcassets/PadGlyphs.imageset/Contents.json"
    "${D2R_APPLE_DIR}/Assets.xcassets/PadGlyphs.imageset/PadGlyphs@1x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/PadGlyphs.imageset/PadGlyphs@2x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/PadGlyphs.imageset/PadGlyphs@3x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/PadPlaques.imageset/Contents.json"
    "${D2R_APPLE_DIR}/Assets.xcassets/PadPlaques.imageset/PadPlaques@1x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/PadPlaques.imageset/PadPlaques@2x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/PadPlaques.imageset/PadPlaques@3x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/RoundPlaques.imageset/Contents.json"
    "${D2R_APPLE_DIR}/Assets.xcassets/RoundPlaques.imageset/RoundPlaques@1x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/RoundPlaques.imageset/RoundPlaques@2x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/RoundPlaques.imageset/RoundPlaques@3x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/Slab.imageset/Contents.json"
    "${D2R_APPLE_DIR}/Assets.xcassets/Slab.imageset/Slab@1x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/Slab.imageset/Slab@2x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/Slab.imageset/Slab@3x.png"
    "${D2R_APPLE_DIR}/Assets.xcassets/Stone.imageset/Contents.json"
    "${D2R_APPLE_DIR}/Assets.xcassets/Stone.imageset/Stone@2x.png")
if(CMAKE_GENERATOR STREQUAL "Xcode")
    target_sources(${D2R_APP_TARGET} PRIVATE "${D2R_ASSET_CATALOG}")
    set_source_files_properties("${D2R_ASSET_CATALOG}" PROPERTIES
        MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(${D2R_APP_TARGET} PROPERTIES
        XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME AppIcon
        XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_GLOBAL_ACCENT_COLOR_NAME AccentColor)
else()
    if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        set(D2R_ASSET_OUTPUT "$<TARGET_BUNDLE_DIR:${D2R_APP_TARGET}>")
        set(D2R_ASSET_DEVICES --target-device iphone --target-device ipad)
    else()
        set(D2R_ASSET_OUTPUT "$<TARGET_BUNDLE_CONTENT_DIR:${D2R_APP_TARGET}>/Resources")
        set(D2R_ASSET_DEVICES --target-device mac)
    endif()
    add_custom_command(TARGET ${D2R_APP_TARGET} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${D2R_ASSET_OUTPUT}"
        COMMAND "${D2R_XCRUN}" actool --compile "${D2R_ASSET_OUTPUT}"
            --platform "${D2R_METAL_SDK}"
            --minimum-deployment-target "${D2R_MINIMUM_OS}"
            ${D2R_ASSET_DEVICES} --app-icon AppIcon --accent-color AccentColor
            --output-partial-info-plist "${CMAKE_CURRENT_BINARY_DIR}/assets-partial-Info.plist"
            --output-format human-readable-text --warnings --errors
            "${D2R_ASSET_CATALOG}"
        COMMENT "Compile asset catalog (icon, launch screen) for ${D2R_METAL_SDK}" VERBATIM)
    set_property(TARGET ${D2R_APP_TARGET} APPEND PROPERTY LINK_DEPENDS
        ${D2R_ASSET_CATALOG_FILES})
endif()
if(D2R_APPLE_FFMPEG AND D2R_FFMPEG_ROOT)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        set(D2R_BUNDLE_RPATH "@executable_path/Frameworks")
        set(D2R_FFMPEG_NOTICE_DIR "$<TARGET_BUNDLE_CONTENT_DIR:${D2R_APP_TARGET}>/Frameworks")
    else()
        set(D2R_BUNDLE_RPATH "@executable_path/../Frameworks")
        set(D2R_FFMPEG_NOTICE_DIR "$<TARGET_BUNDLE_CONTENT_DIR:${D2R_APP_TARGET}>/Resources")
    endif()
    set_target_properties(${D2R_APP_TARGET} PROPERTIES
        BUILD_WITH_INSTALL_RPATH ON
        BUILD_RPATH "${D2R_BUNDLE_RPATH}"
        INSTALL_RPATH "${D2R_BUNDLE_RPATH}"
        XCODE_ATTRIBUTE_LD_RUNPATH_SEARCH_PATHS "${D2R_BUNDLE_RPATH}")
    if(NOT CMAKE_GENERATOR STREQUAL "Xcode")
        target_link_options(${D2R_APP_TARGET} PRIVATE "-Wl,-rpath,${D2R_BUNDLE_RPATH}")
    endif()
    add_custom_command(TARGET ${D2R_APP_TARGET} POST_BUILD
        COMMAND "${Python3_EXECUTABLE}" -c
            "import os, shutil, sys; src, dst, notice_dst, notice = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]; os.makedirs(dst, exist_ok=True); os.makedirs(notice_dst, exist_ok=True); seen = set(); [shutil.copy2(rp, os.path.join(dst, os.path.basename(rp))) for f in sorted(os.listdir(src)) if f.endswith('.dylib') and (rp := os.path.realpath(os.path.join(src, f))) not in seen and not seen.add(rp)]; (shutil.copy2(notice, os.path.join(notice_dst, 'COPYING.LGPLv2.1')) if os.path.isfile(notice) else None)"
            "${D2R_FFMPEG_ROOT}/lib"
            "$<TARGET_BUNDLE_CONTENT_DIR:${D2R_APP_TARGET}>/Frameworks"
            "${D2R_FFMPEG_NOTICE_DIR}"
            "${D2R_FFMPEG_ROOT}/share/ffmpeg/COPYING.LGPLv2.1"
        COMMENT "Embed dynamic LGPL FFmpeg libraries into bundle Frameworks" VERBATIM)
endif()
