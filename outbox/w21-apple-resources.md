# w21-apple-resources proposals

### TO w20-build-finish / root — optional resource target and check (2026-10-07)
What: in platform/apple/CMakeLists.txt, after d2rapple_arena registration and
before the core-only early return, register this default-OFF module. Suggested
concrete addition (enable_testing already exists when checks are enabled):

```cmake
option(D2R_APPLE_BUILD_RESOURCES "Build optional PE resource preparation" OFF)
if(D2R_APPLE_BUILD_RESOURCES)
    if(NOT D2R_APPLE_BUILD_MPQ)
        message(FATAL_ERROR "Resource preparation requires D2R_APPLE_BUILD_MPQ=ON")
    endif()
    add_library(d2rapple_resources STATIC "${D2R_APPLE_DIR}/apple_resources.c")
    d2r_c11(d2rapple_resources)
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
```

Place after the existing checks block if enable_testing ordering is preferred.
Do not link into app_main or remove the D2R_APPLE_GAME fatal gate. This proposal
has not been applied/tested as CMake; direct source/link verification passed.
Why: frozen GCC/Clang/ASan/UBSan and unwrapped test builds pass;
`sh build/w21-apple-resources/run-u_6rtbdo/verify.sh`. Module is currently opt-in
by explicit source linkage only. Register a separate target so archive-disabled
synthetic display builds stay unaffected. Root/build owner retains combined
current-tree and make poc/test/runtime acceptance; no shared outputs generated.
Blocking: no for bounded source delivery; yes for normal CMake discovery.

### TO root / future Apple boot owner — prerequisite handoff only (2026-10-07)
What: supply an exact-byte PE hash verifier tied to generated library identity,
then prepare into a zeroed owner while imports are disabled. Only after all
remaining runtime/host/TLS/dispatcher/save/safepoint work is implemented may a
session borrow its memory/image. Following successful guest join, audio close,
input detach, guest-child join/TEB-unbind/reference cleanup, call destroy. On
failure retain the owner and retry; never zero/free it or prepare over it.
Why: this module makes resource ownership explicit, but prepared PE data is not
full startup. Existing w17 datafile loader remains the D2.LNG runtime path.
Reported native boot is menu/hero/initial save with current missing branch
00464e42 -> 00464e58 assigned to w20-world; no rerun or world claim here.
Blocking: yes for eventual Apple launch, which remains disabled.

### TO root / w21-header-check — public header available (2026-10-07)
What: platform/apple/apple_resources.h is published with standalone includes and
extern C declarations for its new functions. Compile with runtime/include and
platform/apple include roots. Its asset report dependency contains types only;
existing apple_assets function linkage was not changed.
Why: exact tested source list and evidence in docs/fleet/status/w21-apple-resources.md.
Blocking: no.
