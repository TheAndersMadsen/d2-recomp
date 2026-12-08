#!/usr/bin/env python3
"""w39-provider-headers: standalone compile/link verification of published
public headers (authored by w21-header-check; fail-closed semantics by
w25-cpp-fail-closed; wave-31 public modules added by w31-headers-next;
wave-36 stable cine public modules added by w36-headers-cine; the completed
cine_binding / cine_playback_provider / cine_surface_owner public APIs added
by successor w39-provider-headers).

Checks that the public headers (d2s_itemdb, seh_activation, apple_session,
apple_resources if published, the wave-31 modules d2s_initial,
cine_frame_copy and game_audio_binding, the wave-36 modules cine,
cine_frame_session and cine_decoder_bridge, plus the completed modules
cine_binding in both lifecycle-only and opt-in-playback forms,
cine_playback_provider and cine_surface_owner) compile standalone as C11
translation units with both GCC and Clang, and as C++ where an extern "C"
contract is stated by the header itself. Where the contract is stated, a C++
caller is linked against the real C implementation objects to prove the
linkage end to end.

Classification:
  PASS   standalone C11 compile passes (and contract-stated C++/link passes)
  INFO   C++ compile attempted where no extern "C" contract is stated; the
         result is recorded (with exact diagnostics) but is not a contract
         failure
  FAIL   header exists but fails standalone C11, or fails contract-stated
         C++ compile / extern "C" linkage, or the header's stated extern
         "C" contract contradicts the module's expected contract (a
         guard added or removed by surprise is a contract mismatch, not
         an informational note), or -- for a REQUIRED contract-stated
         module -- the implementation closure is absent or does not
         compile: the C++->C link proof is then impossible, and degrading
         the link stage to a silent SKIP that lets the module PASS is
         fail-open and not allowed (w25-cpp-fail-closed semantics,
         preserved unchanged)
  SKIP   optional module whose header is not currently published, or an
         explicitly optional module's implementation prerequisite that is
         absent/uncompilable (an unavailable optional module is not a
         compile failure); unavailable compiler tooling

All authored translation units are frozen under a unique per-run directory of
build/w39-provider-headers/ (private build namespace of the current owner;
earlier run history remains under build/w36-headers-cine/,
build/w31-headers-next/, build/w25-cpp-fail-closed/ and
build/w21-header-check/, no longer written).
Published headers and implementation sources are read-only and re-hashed
after the run to prove no drift.

Wave-39 scoping: the new modules are the three now-completed cine public
APIs -- cine_binding.h (checked twice: once as the documented lifecycle-only
build with no opt-in flag and no new dependencies, once as the opt-in
playback build with the exact flag -DD2R_CINE_BINDING_PLAYBACK over the real
decoder closure), cine_playback_provider.h (same exact opt-in flag, which
its implementation #errors without) and cine_surface_owner.h (no flags, the
documented owner + arena + -pthread closure). All three headers state the
extern "C" contract themselves; no header edits were needed or made. The
NEWLY ACTIVE w39 surfaces -- cine_surface_provider_bridge (w39-surface-
compose), the w39 apple-session/runtime APIs -- are deliberately NOT modules
here: they are actively owned and would invite churn. FFmpeg remains an
EXPLICIT external dependency of every decoder-touching closure
(cine_ffmpeg.c), resolved via pkg-config and logged; a missing FFmpeg fails
the link stage truthfully (fail-closed) and is never a SKIP. C++ link mains
exercise documented no-input paths only; no cine real media is decoded (the
only decoder open in each decoder-touching main uses authored non-video
bytes and asserts the documented failure path), the surface owner's real
allocation lifetime stays with the owner's focused fixture, and no playback
table is installed or activated anywhere.

Python stdlib only. No installs, no git writes, no shared outputs.
"""

import hashlib
import json
import os
import random
import string
import subprocess
import sys
import time


def find_repo(start):
    """Walk up to the repo root (marker: docs/FLEET.md)."""
    d = os.path.abspath(start)
    while True:
        if os.path.isfile(os.path.join(d, "docs", "FLEET.md")):
            return d
        parent = os.path.dirname(d)
        if parent == d:
            raise SystemExit("repo root not found from %s" % start)
        d = parent


REPO = find_repo(os.path.dirname(os.path.abspath(__file__)))
OUTBASE = os.path.join(REPO, "build", "w39-provider-headers")

CFLAGS = ["-std=c11", "-Wall", "-Wextra", "-Werror"]
CXXFLAGS = ["-std=c++11", "-Wall", "-Wextra", "-Werror"]
NICE = ["nice", "-n", "10"]

INC_RUNTIME = os.path.join(REPO, "runtime", "include")
INC_APPLE = os.path.join(REPO, "platform", "apple")
INC_HOST = os.path.join(REPO, "platform", "host")

# w36-headers-cine: the explicit FFmpeg dependency of the decoder-touching
# closures (cine_ffmpeg.c includes libav* headers directly and the CINE_
# DECODER_BRIDGE.md real lane names exactly these five packages plus -lm).
# Resolved via pkg-config and logged (flags may legitimately be empty when
# the headers live on the default include path); absence fails the link
# stage truthfully instead of silently skipping the module.
PKG_FFMPEG = ["pkg:libavformat", "pkg:libavcodec", "pkg:libswscale",
              "pkg:libswresample", "pkg:libavutil"]

# name, header (repo-relative), include dirs, optional module, expected
# extern "C" contract (True/False/None = whatever the header states),
# implementation sources for the extern "C" link check (contract only).
MODULES = [
    {
        "name": "d2s_itemdb",
        "header": "runtime/include/d2r/d2s_itemdb.h",
        "includes": [INC_RUNTIME],
        "optional": False,
        "expect_externc": True,
        "impl": ["runtime/src/d2s_itemdb.c", "runtime/src/d2s.c"],
        "impl_includes": [INC_RUNTIME],
        "link_libs": [],
    },
    {
        # w23-public-cpp added extern "C" guards (header 1ba92780…); the
        # contract is now intentional, so a removed guard must FAIL here.
        # Real C++->C closure: the published implementation itself.
        "name": "seh_activation",
        "header": "runtime/include/d2r/seh_activation.h",
        "includes": [INC_RUNTIME],
        "optional": False,
        "expect_externc": True,
        "impl": ["runtime/src/seh_activation.c"],
        "impl_includes": [INC_RUNTIME],
        "link_libs": [],
    },
    {
        # w23-public-cpp added extern "C" guards (header 334a3931…); the
        # contract is now intentional. Real C++->C closure = the exact
        # 15-source set w23-public-cpp proved links and runs (their
        # frozen 14-object attempt failed on dispatch.c ->
        # d2r_pe_thunk_lookup until pe_image.c was added — see
        # build/w23-public-cpp/run-1791398192-412308-3lqf8o/verify.log).
        "name": "apple_session",
        "header": "platform/apple/apple_session.h",
        "includes": [INC_RUNTIME, INC_APPLE, INC_HOST],
        "optional": False,
        "expect_externc": True,
        "impl": ["platform/apple/apple_session.c",
                 "platform/host/game_session.c",
                 "platform/apple/apple_lifecycle.c",
                 "platform/apple/apple_user32_input.c",
                 "platform/apple/apple_controls.c",
                 "platform/host/user32_host_input.c",
                 "platform/host/sdl_input.c",
                 "runtime/src/dsound_adapters.c",
                 "runtime/src/cpu.c",
                 "runtime/src/address_space.c",
                 "runtime/src/mixer.c",
                 "runtime/src/user32shim.c",
                 "runtime/src/dispatch.c",
                 "runtime/src/winshim.c",
                 "runtime/src/pe_image.c"],
        "impl_includes": [INC_RUNTIME, INC_APPLE, INC_HOST],
        "impl_cflags": ["pkg:sdl3"],
        "link_libs": ["pkg:sdl3", "-lm", "-lpthread"],
    },
    {
        "name": "apple_resources",
        "header": "platform/apple/apple_resources.h",
        "includes": [INC_RUNTIME, INC_APPLE, INC_HOST],
        "optional": True,
        "expect_externc": True,
        # Published dependency closure of apple_resources.c (apple_assets.c
        # validates via d2r_mpq_*; mpq.c uses existing system zlib/bz2).
        "impl": ["platform/apple/apple_resources.c",
                 "platform/apple/apple_assets.c",
                 "runtime/src/mpq.c",
                 "runtime/src/pe_image.c",
                 "runtime/src/address_space.c"],
        "impl_includes": [INC_RUNTIME, INC_APPLE],
        "link_libs": ["-lz", "-lbz2"],
    },
    {
        # w31-headers-next: now-stable public header. Contract stated in the
        # header itself (extern "C" guards). Closure = the published
        # implementation plus d2s.c (d2r_d2s_checksum reused for envelope
        # verification); no optional dependencies.
        "name": "d2s_initial",
        "header": "runtime/include/d2r/d2s_initial.h",
        "includes": [INC_RUNTIME],
        "optional": False,
        "expect_externc": True,
        "impl": ["runtime/src/d2s_initial.c", "runtime/src/d2s.c"],
        "impl_includes": [INC_RUNTIME],
        "link_libs": [],
    },
    {
        # w31-headers-next: now-stable public header. Contract stated in the
        # header itself. Closure = the exact standalone set the owner's
        # focused fixture proves (cine_frame_copy.c + address_space.c); no
        # optional dependencies. Active cine/session-bridge headers are NOT
        # in scope.
        "name": "cine_frame_copy",
        "header": "platform/host/cine_frame_copy.h",
        "includes": [INC_RUNTIME, INC_HOST],
        "optional": False,
        "expect_externc": True,
        "impl": ["platform/host/cine_frame_copy.c",
                 "runtime/src/address_space.c"],
        "impl_includes": [INC_RUNTIME, INC_HOST],
        "link_libs": [],
    },
    {
        # w31-headers-next: now-stable public header. Contract stated in the
        # header itself. Closure = the exact source set the wave-26 audio
        # owner proved links (GAME_AUDIO_BINDING.md recipe): the binding, its
        # SDL output adapter and the dsound/mixer/dispatch/winshim/cpu/pe/
        # address-space runtime modules. SDL3 is an EXPLICIT optional
        # dependency resolved via pkg-config (fallback -lSDL3, logged).
        "name": "game_audio_binding",
        "header": "platform/host/game_audio_binding.h",
        "includes": [INC_RUNTIME, INC_HOST],
        "optional": False,
        "expect_externc": True,
        "impl": ["platform/host/game_audio_binding.c",
                 "platform/host/sdl_audio.c",
                 "runtime/src/dsound_adapters.c",
                 "runtime/src/mixer.c",
                 "runtime/src/dispatch.c",
                 "runtime/src/winshim.c",
                 "runtime/src/cpu.c",
                 "runtime/src/pe_image.c",
                 "runtime/src/address_space.c"],
        "impl_includes": [INC_RUNTIME, INC_HOST],
        "impl_cflags": ["pkg:sdl3"],
        "link_libs": ["pkg:sdl3", "-lm", "-lpthread"],
    },
    {
        # w36-headers-cine: now-stable public header (native Bink/Smacker
        # player). Contract stated in the header itself (extern "C"
        # guards; no FFmpeg type leaks through the surface). Closure = the
        # published implementation cine_ffmpeg.c alone: its CLI half is
        # #ifdef D2R_CINE_CLI and stays out, so no SDL and no other repo
        # source is needed. FFmpeg is the explicit optional external
        # dependency (PKG_FFMPEG, logged); missing FFmpeg fails the link
        # truthfully. cine_binding.h / audio_stub_adapters.h are NOT in
        # scope (active w36 routing owners).
        "name": "cine",
        "header": "platform/host/cine.h",
        "includes": [INC_RUNTIME, INC_HOST],
        "optional": False,
        "expect_externc": True,
        "impl": ["platform/host/cine_ffmpeg.c"],
        "impl_includes": [INC_RUNTIME, INC_HOST],
        "impl_cflags": list(PKG_FFMPEG),
        "link_libs": list(PKG_FFMPEG) + ["-lm"],
    },
    {
        # w36-headers-cine: now-stable public header (backend-neutral
        # frame orchestration). Contract stated in the header itself.
        # Closure = the exact portable recipe (CINE_FRAME_SESSION.md /
        # CINE_PORTABLE_RECIPE.md): the session, the frame-copy helper it
        # delegates to, and the address space. No FFmpeg, no SDL.
        "name": "cine_frame_session",
        "header": "platform/host/cine_frame_session.h",
        "includes": [INC_RUNTIME, INC_HOST],
        "optional": False,
        "expect_externc": True,
        "impl": ["platform/host/cine_frame_session.c",
                 "platform/host/cine_frame_copy.c",
                 "runtime/src/address_space.c"],
        "impl_includes": [INC_RUNTIME, INC_HOST],
        "link_libs": [],
    },
    {
        # w36-headers-cine: now-stable public header (decoder -> session
        # adapter). Contract stated in the header itself. Closure = the
        # real decoder lane (CINE_DECODER_BRIDGE.md): the bridge, the
        # session, the copy helper, the published decoder cine_ffmpeg.c
        # and the address space, with the explicit pkg-config FFmpeg
        # libraries plus -lm. No cine_binding.c, no audio adapters, no
        # SDL, no canonical archive.
        "name": "cine_decoder_bridge",
        "header": "platform/host/cine_decoder_bridge.h",
        "includes": [INC_RUNTIME, INC_HOST],
        "optional": False,
        "expect_externc": True,
        "impl": ["platform/host/cine_decoder_bridge.c",
                 "platform/host/cine_frame_session.c",
                 "platform/host/cine_frame_copy.c",
                 "platform/host/cine_ffmpeg.c",
                 "runtime/src/address_space.c"],
        "impl_includes": [INC_RUNTIME, INC_HOST],
        "impl_cflags": list(PKG_FFMPEG),
        "link_libs": list(PKG_FFMPEG) + ["-lm"],
    },
    {
        # w39-provider-headers: the completed binding header, checked in its
        # DOCUMENTED LIFECYCLE-ONLY form first: no opt-in define, no new
        # dependencies ("Existing lifecycle-only builds need no new deps",
        # cine_binding.h). Real closure = the binding plus the audio-stub
        # adapter module it publishes through d2r_bink_lifecycle and the
        # runtime register/trap/arena modules those need to link
        # (d2r_register_shim lives in dispatch.c, d2r_trap in cpu.c; the
        # wave-23 legacy recipe could omit them only because its authored
        # test defined d2r_trap itself -- a real-sources closure may not).
        # The opt-in playback form is the separate cine_binding_playback
        # module below.
        "name": "cine_binding",
        "header": "platform/host/cine_binding.h",
        "includes": [INC_RUNTIME, INC_HOST],
        "optional": False,
        "expect_externc": True,
        "impl": ["platform/host/cine_binding.c",
                 "runtime/src/audio_stub_adapters.c",
                 "runtime/src/dispatch.c",
                 "runtime/src/cpu.c",
                 "runtime/src/pe_image.c",
                 "runtime/src/winshim.c",
                 "runtime/src/address_space.c"],
        "impl_includes": [INC_RUNTIME, INC_HOST],
        "link_libs": ["-pthread", "-lm"],
    },
    {
        # w39-provider-headers: the SAME header in its documented OPT-IN
        # PLAYBACK form. Exact opt-in flag: -DD2R_CINE_BINDING_PLAYBACK on
        # the implementation AND every authored TU (the flag gates both the
        # extra declarations and the implementation half). Real closure =
        # the exact CINE_PLAYBACK_BINDING.md link set: binding, decoder
        # bridge, frame session, frame copy, the published decoder
        # cine_ffmpeg.c and the runtime register/trap/arena/file-shim
        # modules, with the explicit pkg-config FFmpeg packages plus
        # -pthread -lm. FFmpeg absent fails the link truthfully.
        "name": "cine_binding_playback",
        "header": "platform/host/cine_binding.h",
        "includes": [INC_RUNTIME, INC_HOST],
        "optional": False,
        "expect_externc": True,
        "probe_cflags": ["-DD2R_CINE_BINDING_PLAYBACK"],
        "impl": ["platform/host/cine_binding.c",
                 "platform/host/cine_decoder_bridge.c",
                 "platform/host/cine_frame_session.c",
                 "platform/host/cine_frame_copy.c",
                 "platform/host/cine_ffmpeg.c",
                 "runtime/src/audio_stub_adapters.c",
                 "runtime/src/dispatch.c",
                 "runtime/src/cpu.c",
                 "runtime/src/pe_image.c",
                 "runtime/src/winshim.c",
                 "runtime/src/address_space.c"],
        "impl_includes": [INC_RUNTIME, INC_HOST],
        "impl_cflags": ["-DD2R_CINE_BINDING_PLAYBACK"] + list(PKG_FFMPEG),
        "link_libs": list(PKG_FFMPEG) + ["-pthread", "-lm"],
    },
    {
        # w39-provider-headers: completed provider header. Exact opt-in
        # flag on implementation AND authored TUs: -DD2R_CINE_BINDING_PLAYBACK
        # (cine_playback_provider.c #errors without it, and the header
        # documents "Requires D2R_CINE_BINDING_PLAYBACK and the real decoder
        # linkage"). Real closure = the provider on top of the exact
        # playback-binding closure above (CINE_PLAYBACK_PROVIDER.md link
        # set) with the explicit pkg-config FFmpeg packages plus
        # -pthread -lm. No playback table is installed: the setter
        # d2r_audio_set_bink_playback is never called.
        "name": "cine_playback_provider",
        "header": "platform/host/cine_playback_provider.h",
        "includes": [INC_RUNTIME, INC_HOST],
        "optional": False,
        "expect_externc": True,
        "probe_cflags": ["-DD2R_CINE_BINDING_PLAYBACK"],
        "impl": ["platform/host/cine_playback_provider.c",
                 "platform/host/cine_binding.c",
                 "platform/host/cine_decoder_bridge.c",
                 "platform/host/cine_frame_session.c",
                 "platform/host/cine_frame_copy.c",
                 "platform/host/cine_ffmpeg.c",
                 "runtime/src/audio_stub_adapters.c",
                 "runtime/src/dispatch.c",
                 "runtime/src/cpu.c",
                 "runtime/src/pe_image.c",
                 "runtime/src/winshim.c",
                 "runtime/src/address_space.c"],
        "impl_includes": [INC_RUNTIME, INC_HOST],
        "impl_cflags": ["-DD2R_CINE_BINDING_PLAYBACK"] + list(PKG_FFMPEG),
        "link_libs": list(PKG_FFMPEG) + ["-pthread", "-lm"],
    },
    {
        # w39-provider-headers: completed surface-owner header. No opt-in
        # flag; real closure = the documented CINE_SURFACE_OWNER.md set
        # (owner + arena, compiled and linked with -pthread). No arena is
        # created by the link main: only documented NULL/argument
        # rejections run; the real allocation/lock lifetime stays with the
        # w38 owner's focused fixture.
        "name": "cine_surface_owner",
        "header": "platform/host/cine_surface_owner.h",
        "includes": [INC_RUNTIME, INC_HOST],
        "optional": False,
        "expect_externc": True,
        "impl": ["platform/host/cine_surface_owner.c",
                 "runtime/src/address_space.c"],
        "impl_includes": [INC_RUNTIME, INC_HOST],
        "impl_cflags": ["-pthread"],
        "link_libs": ["-pthread"],
    },
]

# Authored probe bodies: everything after the probe function's opening brace.
# Each references every published function declaration and public type so a
# missing/renamed declaration fails the standalone compile. No field access
# beyond the published API surface.
PROBES = {
    "d2s_itemdb": r"""
    d2r_d2s_txt txt = { 0, 0 };
    d2r_d2s_itemdb *db = (d2r_d2s_itemdb *)0;
    d2r_d2s_item_traits tr;
    char code[5] = { 'A', 'A', 'A', 'A', '\0' };
    PROBE(&d2r_d2s_itemdb_create);
    PROBE(&d2r_d2s_itemdb_free);
    PROBE(&d2r_d2s_itemdb_count);
    PROBE(&d2r_d2s_itemdb_view);
    PROBE(&d2r_d2s_itemdb_lookup);
    (void)txt; (void)db; (void)tr; (void)code;
    return (int)(sizeof(d2r_d2s_txt) + sizeof(d2r_d2s_item_db)
               + sizeof(d2r_d2s_item_traits));
""",
    "seh_activation": r"""
    PROBE(&d2r_seh_activation_init);
    PROBE(&d2r_seh_activation_enter);
    PROBE(&d2r_seh_activation_validate);
    PROBE(&d2r_seh_activation_leave);
    PROBE(&d2r_seh_activation_invalidate);
    return (int)(sizeof(d2r_seh_activation_registry)
               + sizeof(d2r_seh_activation_token)
               + sizeof(d2r_seh_activation_entry)
               + sizeof(d2r_seh_activation_result)
               + (int)D2R_SEH_ACTIVATION_LIMIT);
""",
    "apple_session": r"""
    PROBE(&d2r_apple_session_create);
    PROBE(&d2r_apple_session_open_audio);
    PROBE(&d2r_apple_session_start);
    PROBE(&d2r_apple_session_capture_backend);
    PROBE(&d2r_apple_session_checkpoint);
    PROBE(&d2r_apple_session_stopping);
    PROBE(&d2r_apple_session_pump);
    PROBE(&d2r_apple_session_stop);
    PROBE(&d2r_apple_session_try_join);
    PROBE(&d2r_apple_session_poll_completion);
    PROBE(&d2r_apple_session_destroy);
    return (int)sizeof(d2r_apple_session_run);
""",
    "apple_resources": r"""
    d2r_apple_resources res;
    char err[128];
    err[0] = '\0';
    PROBE(&d2r_apple_resources_prepare);
    PROBE(&d2r_apple_resources_destroy);
    (void)res; (void)err;
    return (int)(sizeof(d2r_apple_resources)
               + sizeof(d2r_apple_resources_state)
               + sizeof(d2r_apple_resources_verify)
               + sizeof(D2R_APPLE_RESOURCE_PE_LIMIT));
""",
    # w31-headers-next: every published declaration and type referenced;
    # no field access beyond the published API surface.
    "d2s_initial": r"""
    d2r_d2s_initial_info info = { 0, 0, 0, { 0 }, 0, 0, 0, 0,
                                  D2R_D2S_INITIAL_NONE };
    PROBE(&d2r_d2s_initial_inspect);
    (void)info;
    return (int)(sizeof(d2r_d2s_initial_info)
               + sizeof(d2r_d2s_initial_state)
               + (int)D2R_D2S_INITIAL_SIZE
               + (int)D2R_D2S_INITIAL_TRUNCATED_HEADER);
""",
    "cine_frame_copy": r"""
    d2r_cine_copy_frame f;
    d2r_cine_copy_destination d;
    d2r_cine_copy_result r = D2R_CINE_COPY_OK;
    PROBE(&d2r_cine_frame_copy);
    (void)f; (void)d; (void)r;
    return (int)(sizeof(d2r_cine_copy_frame)
               + sizeof(d2r_cine_copy_destination)
               + sizeof(d2r_cine_copy_result)
               + (int)D2R_CINE_COPY_RGBA8
               + (int)(D2R_CINE_COPY_LIMIT / (1024u * 1024u)));
""",
    "game_audio_binding": r"""
    d2r_game_audio_binding *b = (d2r_game_audio_binding *)0;
    d2r_target base;
    d2r_target *merged = (d2r_target *)0;
    uint32_t merged_count = 0u;
    PROBE(&d2r_game_audio_merge_targets);
    PROBE(&d2r_game_audio_init);
    PROBE(&d2r_game_audio_register);
    PROBE(&d2r_game_audio_attach);
    PROBE(&d2r_game_audio_attach_sdl);
    PROBE(&d2r_game_audio_detach);
    PROBE(&d2r_game_audio_close);
    (void)b; (void)base; (void)merged; (void)merged_count;
    return (int)(sizeof(d2r_game_audio_registration)
               + (int)D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED);
""",
    # w36-headers-cine: every published declaration and type referenced;
    # no field access beyond the published API surface. The opaque handles
    # d2r_cine / d2r_cine_memsrc are intentionally never dereferenced.
    "cine": r"""
    d2r_cine *c = (d2r_cine *)0;
    d2r_cine_memsrc *ms = (d2r_cine_memsrc *)0;
    d2r_cine_info info = { 0, 0, 0, 0, 0, 0, 0, { 0 }, { 0 }, 0 };
    d2r_cine_bink_metadata bm = { 0, 0, 0, 0, 0 };
    PROBE(&d2r_cine_memsrc_create);
    PROBE(&d2r_cine_memsrc_free);
    PROBE(&d2r_cine_memsrc_size);
    PROBE(&d2r_cine_memsrc_read);
    PROBE(&d2r_cine_memsrc_seek);
    PROBE(&d2r_cine_avio_read);
    PROBE(&d2r_cine_open_memory);
    PROBE(&d2r_cine_get_info);
    PROBE(&d2r_cine_get_bink_metadata);
    PROBE(&d2r_cine_close);
    PROBE(&d2r_cine_next);
    PROBE(&d2r_cine_request_skip);
    PROBE(&d2r_cine_skip_requested);
    PROBE(&d2r_cine_frames);
    PROBE(&d2r_cine_errstr);
    PROBE(&d2r_cine_fit);
    PROBE(&d2r_cine_blit);
    (void)c; (void)ms; (void)info; (void)bm;
    return (int)(sizeof(d2r_cine_info) + sizeof(d2r_cine_bink_metadata)
               + (size_t)D2R_CINE_AUDIO_RATE + D2R_CINE_AUDIO_CH
               + (int)D2R_CINE_AVISEEK_SIZE
               + (int)D2R_CINE_BINK_EXACT_TOTAL_FRAMES
               + (int)D2R_CINE_BINK_HEADER_MODE_VERIFIED
               + (int)D2R_CINE_BINK_EXACT_RATE
               + D2R_CINE_EOF + D2R_CINE_VIDEO + D2R_CINE_AUDIO
               + (int)D2R_CINE_ERROR);
""",
    # w36-headers-cine: every published declaration and type referenced.
    # The session handle is opaque; the source callback type is named and
    # null-converted only (no body in the probe).
    "cine_frame_session": r"""
    d2r_cine_frame_session *s = (d2r_cine_frame_session *)0;
    d2r_cine_session_metadata meta = { 0, 0, 0, 0, 0, 0, 0 };
    d2r_cine_frame_source src = (d2r_cine_frame_source)0;
    d2r_cine_copy_frame f;
    d2r_cine_copy_destination d;
    d2r_cine_session_result r = D2R_CINE_SESSION_OK;
    PROBE(&d2r_cine_frame_session_create);
    PROBE(&d2r_cine_frame_session_destroy);
    PROBE(&d2r_cine_frame_session_current);
    PROBE(&d2r_cine_frame_session_do_frame);
    PROBE(&d2r_cine_frame_session_wait);
    PROBE(&d2r_cine_frame_session_next);
    PROBE(&d2r_cine_frame_session_copy);
    (void)s; (void)meta; (void)src; (void)f; (void)d; (void)r;
    return (int)(sizeof(d2r_cine_session_metadata)
               + (int)D2R_CINE_SESSION_COUNT_KNOWN
               + (int)D2R_CINE_SESSION_MODE_KNOWN
               + (int)D2R_CINE_SESSION_RATE_KNOWN
               + (int)D2R_CINE_SESSION_OK + (int)D2R_CINE_SESSION_END
               + (int)D2R_CINE_SESSION_INVALID
               + (int)D2R_CINE_SESSION_UNSUPPORTED
               + (int)D2R_CINE_SESSION_NOT_DECODED
               + (int)D2R_CINE_SESSION_SOURCE_ERROR
               + (int)D2R_CINE_SESSION_CLOCK_ERROR
               + (int)D2R_CINE_SESSION_NO_MEMORY);
""",
    # w36-headers-cine: every published declaration and type referenced.
    # The bridge handle is opaque (never dereferenced, no sizeof).
    "cine_decoder_bridge": r"""
    d2r_cine_decoder_bridge *b = (d2r_cine_decoder_bridge *)0;
    d2r_cine_bridge_result r = D2R_CINE_BRIDGE_OK;
    d2r_cine_copy_frame f;
    PROBE(&d2r_cine_decoder_bridge_open);
    PROBE(&d2r_cine_decoder_bridge_close);
    PROBE(&d2r_cine_decoder_bridge_metadata);
    PROBE(&d2r_cine_decoder_bridge_decode);
    PROBE(&d2r_cine_decoder_bridge_source);
    PROBE(&d2r_cine_decoder_bridge_terminal);
    PROBE(&d2r_cine_decoder_bridge_error);
    (void)b; (void)r; (void)f;
    return (int)((int)D2R_CINE_BRIDGE_OK + (int)D2R_CINE_BRIDGE_END
               + (int)D2R_CINE_BRIDGE_INVALID
               + (int)D2R_CINE_BRIDGE_UNSUPPORTED
               + (int)D2R_CINE_BRIDGE_NO_MEMORY
               + (int)D2R_CINE_BRIDGE_DECODE_ERROR
               + (int)D2R_CINE_BRIDGE_EARLY_EOF
               + (int)D2R_CINE_BRIDGE_EXTRA_FRAME
               + (int)D2R_CINE_BRIDGE_EVENT_LIMIT);
""",
    # w39-provider-headers: every published LIFECYCLE declaration and type
    # referenced; the backend/lifecycle tables are only member-assigned,
    # never called. The opt-in playback surface is deliberately absent
    # here (it is the cine_binding_playback module's probe).
    "cine_binding": r"""
    d2r_cine_binding *b = (d2r_cine_binding *)0;
    d2r_cine_binding_info info = { 0, 0, 0, UINT32_MAX };
    d2r_cine_binding_backend backend;
    backend.context = (void *)0;
    backend.open = (int (*)(void *, const uint8_t *, size_t, void **,
                            d2r_cine_binding_info *))0;
    backend.close = (void (*)(void *, void *))0;
    d2r_bink_lifecycle lc;
    lc.context = (void *)0;
    lc.open = (uint32_t (*)(void *, d2r_memory *, uint32_t, uint32_t))0;
    lc.close = (void (*)(void *, d2r_memory *, uint32_t))0;
    PROBE(&d2r_cine_binding_create);
    PROBE(&d2r_cine_binding_callbacks);
    PROBE(&d2r_cine_binding_reset);
    PROBE(&d2r_cine_binding_destroy);
    (void)b; (void)info; (void)backend; (void)lc;
    return (int)(sizeof(d2r_cine_binding_info)
               + sizeof(d2r_cine_binding_backend)
               + sizeof(d2r_bink_lifecycle));
""",
    # w39-provider-headers: the SAME header compiled with the exact opt-in
    # flag -DD2R_CINE_BINDING_PLAYBACK (probe_cflags): the flag-gated
    # declarations and the cine_frame_session.h include must exist, and
    # every published playback declaration is referenced.
    "cine_binding_playback": r"""
    d2r_cine_binding *b = (d2r_cine_binding *)0;
    d2r_cine_binding_info info = { 0, 0, 0, UINT32_MAX };
    d2r_cine_binding_backend backend;
    backend.context = (void *)0;
    backend.open = (int (*)(void *, const uint8_t *, size_t, void **,
                            d2r_cine_binding_info *))0;
    backend.close = (void (*)(void *, void *))0;
    d2r_bink_lifecycle lc;
    lc.context = (void *)0;
    lc.open = (uint32_t (*)(void *, d2r_memory *, uint32_t, uint32_t))0;
    lc.close = (void (*)(void *, d2r_memory *, uint32_t))0;
    d2r_cine_session_metadata meta = { 0, 0, 0, 0, 0, 0, 0 };
    d2r_cine_copy_destination dst = { 0, 0, 0, 0, 0 };
    PROBE(&d2r_cine_binding_create);
    PROBE(&d2r_cine_binding_callbacks);
    PROBE(&d2r_cine_binding_reset);
    PROBE(&d2r_cine_binding_destroy);
    PROBE(&d2r_cine_binding_create_playback);
    PROBE(&d2r_cine_binding_metadata);
    PROBE(&d2r_cine_binding_do_frame);
    PROBE(&d2r_cine_binding_wait);
    PROBE(&d2r_cine_binding_next);
    PROBE(&d2r_cine_binding_copy);
    (void)b; (void)info; (void)backend; (void)lc; (void)meta; (void)dst;
    return (int)(sizeof(d2r_cine_binding_info)
               + sizeof(d2r_cine_binding_backend)
               + sizeof(d2r_bink_lifecycle)
               + sizeof(d2r_cine_session_metadata)
               + sizeof(d2r_cine_copy_destination)
               + (int)D2R_CINE_SESSION_OK + (int)D2R_CINE_COPY_OK);
""",
    # w39-provider-headers: every published provider declaration and type
    # referenced (compiled with the exact opt-in flag via probe_cflags).
    # The services table is member-assigned only; no callback runs.
    "cine_playback_provider": r"""
    d2r_cine_playback_provider *p = (d2r_cine_playback_provider *)0;
    d2r_cine_playback_services services;
    services.context = (void *)0;
    services.monotonic_ns = (int (*)(void *, uint64_t *))0;
    services.with_surface = (int (*)(void *, d2r_memory *, uint32_t,
                                     int32_t, d2r_cine_surface_use,
                                     void *))0;
    d2r_cine_surface_use use = (d2r_cine_surface_use)0;
    d2r_bink_playback pb;
    pb.version = D2R_BINK_PLAYBACK_VERSION;
    PROBE(&d2r_cine_playback_provider_create);
    PROBE(&d2r_cine_playback_provider_callbacks);
    PROBE(&d2r_cine_playback_provider_destroy);
    (void)p; (void)services; (void)use; (void)pb;
    return (int)(sizeof(d2r_cine_playback_services)
               + sizeof(d2r_bink_playback)
               + (int)D2R_BINK_PLAYBACK_VERSION);
""",
    # w39-provider-headers: every published owner declaration and type
    # referenced; the lock token is member-assigned only. No arena is
    # created, nothing is mapped.
    "cine_surface_owner": r"""
    d2r_cine_surface_owner *o = (d2r_cine_surface_owner *)0;
    d2r_cine_surface_spec spec = { 0, 0, 0, 0, 0, 0, 0, 0 };
    d2r_cine_surface_lock lock;
    lock.owner = (const d2r_cine_surface_owner *)0;
    lock.allocation = 0;
    lock.lock = 0;
    d2r_cine_surface_use_fn use = (d2r_cine_surface_use_fn)0;
    PROBE(&d2r_cine_surface_owner_create);
    PROBE(&d2r_cine_surface_owner_allocate);
    PROBE(&d2r_cine_surface_owner_lock);
    PROBE(&d2r_cine_surface_owner_unlock);
    PROBE(&d2r_cine_surface_owner_with_locked_destination);
    PROBE(&d2r_cine_surface_owner_protect);
    PROBE(&d2r_cine_surface_owner_release);
    PROBE(&d2r_cine_surface_owner_close);
    PROBE(&d2r_cine_surface_owner_destroy);
    (void)o; (void)spec; (void)lock; (void)use;
    return (int)(sizeof(d2r_cine_surface_spec)
               + sizeof(d2r_cine_surface_lock)
               + (int)D2R_CINE_SURFACE_PACKED32
               + (int)D2R_CINE_SURFACE_TOP_DOWN);
""",
}

HEADER_INCLUDE = {
    "d2s_itemdb": '#include "d2r/d2s_itemdb.h"\n',
    "seh_activation": '#include "d2r/seh_activation.h"\n',
    "apple_session": '#include "apple_session.h"\n',
    "apple_resources": '#include "apple_resources.h"\n',
    "d2s_initial": '#include "d2r/d2s_initial.h"\n',
    "cine_frame_copy": '#include "cine_frame_copy.h"\n',
    "game_audio_binding": '#include "game_audio_binding.h"\n',
    "cine": '#include "cine.h"\n',
    "cine_frame_session": '#include "cine_frame_session.h"\n',
    "cine_decoder_bridge": '#include "cine_decoder_bridge.h"\n',
    "cine_binding": '#include "cine_binding.h"\n',
    "cine_binding_playback": '#include "cine_binding.h"\n',
    "cine_playback_provider": '#include "cine_playback_provider.h"\n',
    "cine_surface_owner": '#include "cine_surface_owner.h"\n',
}

# extern "C" link-check mains. Only safe no-input calls plus address-of
# references; the address-of forces resolution of every published symbol.
LINK_MAINS = {
    "d2s_itemdb": r"""
#include "d2r/d2s_itemdb.h"
int main(void) {
    (void)&d2r_d2s_itemdb_create;
    (void)&d2r_d2s_itemdb_count;
    (void)&d2r_d2s_itemdb_view;
    (void)&d2r_d2s_itemdb_lookup;
    d2r_d2s_itemdb_free((d2r_d2s_itemdb *)0); /* free(NULL) is a no-op */
    return 0;
}
""",
    "seh_activation": r"""
/* C++ caller exercises only the documented deterministic bookkeeping path:
 * init NULL -> INVALID; a real zeroed registry init -> OK; enter with NULL
 * parent on the empty registry -> OK; validate inside the owner range -> OK;
 * normal leave (top only) -> OK. Recovery API referenced by address only
 * (symbol resolution proof). No setjmp/longjmp, no guest state, no threads.
 * Mirrors w23-public-cpp's proven link main (their frozen run). */
#include "d2r/seh_activation.h"
#include <stdio.h>

static int cpu_object; /* stable address = CPU identity */

int main(void) {
    (void)&d2r_seh_activation_invalidate;
    (void)&d2r_seh_recovery_mark_current;
    (void)&d2r_seh_recovery_close;
    (void)&d2r_seh_recovery_retire;

    d2r_seh_activation_result r;
    r = d2r_seh_activation_init((d2r_seh_activation_registry *)0,
                                (const void *)0, 0, 0);
    printf("init(NULL)=%d\n", (int)r);
    if (r != D2R_SEH_ACTIVATION_INVALID) return 2;

    d2r_seh_activation_registry reg;
    r = d2r_seh_activation_init(&reg, &cpu_object, 0x1000u, 0x100000ull);
    printf("init(&reg)=%d\n", (int)r);
    if (r != D2R_SEH_ACTIVATION_OK) return 2;

    d2r_seh_activation_token tok;
    r = d2r_seh_activation_enter(&reg, &cpu_object,
                                 (const d2r_seh_activation_token *)0,
                                 0x2000u, 0x8000ull, &tok);
    printf("enter=%d gen=%llu\n", (int)r,
           (unsigned long long)tok.generation);
    if (r != D2R_SEH_ACTIVATION_OK || tok.generation == 0) return 2;

    r = d2r_seh_activation_validate(&reg, &cpu_object, tok, 0x4000u);
    printf("validate=%d\n", (int)r);
    if (r != D2R_SEH_ACTIVATION_OK) return 2;

    r = d2r_seh_activation_leave(&reg, &cpu_object, tok);
    printf("leave=%d\n", (int)r);
    if (r != D2R_SEH_ACTIVATION_OK) return 2;

    return 0;
}
""",
    "apple_session": r"""
/* C++ caller references every published session symbol by address
 * (mangling proof) and runs the single documented no-input path:
 * d2r_apple_session_destroy(NULL) returns documented success 1.
 * Mirrors w23-public-cpp's proven link main (their frozen run). */
#include "apple_session.h"
#include <stdio.h>

int main(void) {
    (void)&d2r_apple_session_create;
    (void)&d2r_apple_session_open_audio;
    (void)&d2r_apple_session_start;
    (void)&d2r_apple_session_capture_backend;
    (void)&d2r_apple_session_checkpoint;
    (void)&d2r_apple_session_stopping;
    (void)&d2r_apple_session_pump;
    (void)&d2r_apple_session_stop;
    (void)&d2r_apple_session_try_join;
    (void)&d2r_apple_session_poll_completion;
    int rc = d2r_apple_session_destroy((d2r_apple_session *)0);
    fprintf(stderr, "destroy(NULL)=%d\n", rc);
    return rc == 1 ? 0 : 2;
}
""",
    "apple_resources": r"""
#include "apple_resources.h"
#include <stdio.h>
int main(void) {
    char err[64] = { 0 };
    /* destroy(NULL) is documented successful (returns 1). */
    int rc = d2r_apple_resources_destroy((d2r_apple_resources *)0,
                                         err, sizeof(err));
    fprintf(stderr, "destroy(NULL)=%d err='%s'\n", rc, err);
    (void)&d2r_apple_resources_prepare;
    return rc == 1 ? 0 : 2;
}
""",
    # w31-headers-next: documented no-input paths of the published pure
    # function only (no file IO, no allocation, no full-save acceptance).
    "d2s_initial": r"""
/* C++ caller exercises the documented no-input contract of the pure
 * inspect function: NULL out / NULL buf -> ERR_ARG with *out zeroed;
 * len < 335 -> ERR_TRUNCATED; an authored 335-byte envelope checksummed
 * through the PUBLIC d2r_d2s_checksum inspects as INITIAL_INCOMPLETE;
 * a D2R_D2S_HEADER_SIZE buffer inspects as BODY_UNCHECKED, truncated=0;
 * input bytes asserted unchanged. Authored bytes only: no save file,
 * no provenance claim -- INITIAL_INCOMPLETE denotes length, per header. */
#include "d2r/d2s_initial.h"
#include <cstdio>
#include <cstring>

namespace {

void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
    p[2] = (uint8_t)((v >> 16) & 0xffu);
    p[3] = (uint8_t)((v >> 24) & 0xffu);
}

int all_zero(const d2r_d2s_initial_info &info) {
    const uint8_t *raw = reinterpret_cast<const uint8_t *>(&info);
    for (size_t i = 0; i < sizeof(info); ++i)
        if (raw[i] != 0) return 0;
    return 1;
}

} // namespace

int main() {
    d2r_d2s_initial_info info;
    std::memset(&info, 0xA5, sizeof(info));

    int rc = d2r_d2s_initial_inspect(
        (const uint8_t *)0, 0u, (d2r_d2s_initial_info *)0);
    std::printf("inspect(NULL,0,NULL)=%d\n", rc);
    if (rc != D2R_D2S_ERR_ARG) return 2;

    rc = d2r_d2s_initial_inspect((const uint8_t *)0, 0u, &info);
    std::printf("inspect(NULL,0,&info)=%d zeroed=%d\n", rc, all_zero(info));
    if (rc != D2R_D2S_ERR_ARG || !all_zero(info)) return 2;

    uint8_t small[16];
    std::memset(small, 0, sizeof(small));
    rc = d2r_d2s_initial_inspect(small, sizeof(small), &info);
    std::printf("inspect(16)=%d zeroed=%d\n", rc, all_zero(info));
    if (rc != D2R_D2S_ERR_TRUNCATED || !all_zero(info)) return 2;

    /* Authored envelope, exactly D2R_D2S_INITIAL_SIZE bytes. */
    uint8_t buf[D2R_D2S_INITIAL_SIZE];
    std::memset(buf, 0, sizeof(buf));
    put32(buf, 0xAA55AA55u);
    put32(buf + D2R_D2S_OFF_VERSION, D2R_D2S_VERSION);
    put32(buf + D2R_D2S_OFF_SIZE, (uint32_t)sizeof(buf));
    std::memcpy(buf + 0x14, "w31-headers-next", D2R_D2S_NAME_LEN);
    buf[0x24] = 0x2Cu; /* raw status byte, no flag semantics inferred */
    buf[0x28] = 0x00u; /* raw class */
    buf[0x2Bu] = 0x01u; /* raw level */
    put32(buf + D2R_D2S_OFF_CHECKSUM,
          d2r_d2s_checksum(buf, sizeof(buf)));
    uint8_t before[D2R_D2S_INITIAL_SIZE];
    std::memcpy(before, buf, sizeof(buf));

    rc = d2r_d2s_initial_inspect(buf, sizeof(buf), &info);
    std::printf("inspect(335)=%d state=%d truncated=%u name='%s'\n", rc,
                (int)info.state, (unsigned)info.truncated, info.name);
    if (rc != D2R_D2S_OK) return 2;
    if (info.state != D2R_D2S_INITIAL_INCOMPLETE || !info.truncated) return 2;
    if (info.version != D2R_D2S_VERSION) return 2;
    if (info.file_size != (uint32_t)D2R_D2S_INITIAL_SIZE) return 2;
    if (std::strcmp(info.name, "w31-headers-next") != 0) return 2;
    if (std::memcmp(before, buf, sizeof(buf)) != 0) return 2; /* unchanged */

    /* Full header length: body unchecked, not flagged truncated. */
    uint8_t full[D2R_D2S_HEADER_SIZE];
    std::memset(full, 0, sizeof(full));
    put32(full, 0xAA55AA55u);
    put32(full + D2R_D2S_OFF_VERSION, D2R_D2S_VERSION);
    put32(full + D2R_D2S_OFF_SIZE, (uint32_t)sizeof(full));
    put32(full + D2R_D2S_OFF_CHECKSUM,
          d2r_d2s_checksum(full, sizeof(full)));
    rc = d2r_d2s_initial_inspect(full, sizeof(full), &info);
    std::printf("inspect(765)=%d state=%d truncated=%u\n", rc,
                (int)info.state, (unsigned)info.truncated);
    if (rc != D2R_D2S_OK) return 2;
    if (info.state != D2R_D2S_INITIAL_BODY_UNCHECKED) return 2;
    if (info.truncated) return 2;
    return 0;
}
""",
    # w31-headers-next: documented rejection paths only; the OK path needs a
    # real arena and stays with the owner's focused fixture.
    "cine_frame_copy": r"""
/* C++ caller exercises documented NULL rejection paths only. Every call
 * below returns before any guest byte is touched (the implementation
 * validates arguments before the arena access; see cine_frame_copy.c).
 * No arena is created, nothing is written, no OK-path claim. */
#include "cine_frame_copy.h"
#include <cstdio>

int main() {
    (void)&d2r_cine_frame_copy;

    d2r_cine_copy_result r = d2r_cine_frame_copy(
        (d2r_memory *)0, (const d2r_cine_copy_frame *)0,
        (const d2r_cine_copy_destination *)0, 0u, 0u, 0u, 0u, 0u);
    std::printf("copy(all-NULL)=%d\n", (int)r);
    if (r != D2R_CINE_COPY_INVALID) return 2;

    d2r_cine_copy_frame f = {};
    d2r_cine_copy_destination d = {};
    r = d2r_cine_frame_copy((d2r_memory *)0, &f, &d, 0u, 0u, 0u, 0u, 0u);
    std::printf("copy(NULL mem, zeroed descriptors)=%d\n", (int)r);
    if (r != D2R_CINE_COPY_INVALID) return 2;

    static const uint8_t pixels[16] = { 0 };
    f.pixels = pixels;
    r = d2r_cine_frame_copy((d2r_memory *)0, &f, &d, 0u, 0u, 0u, 0u, 0u);
    std::printf("copy(NULL mem, NULL-capable pixels)=%d\n", (int)r);
    if (r != D2R_CINE_COPY_INVALID) return 2;
    return 0;
}
""",
    # w31-headers-next: pure merge/rejection contract and documented
    # NULL-binding paths only; the lifecycle is never activated.
    "game_audio_binding": r"""
/* C++ caller exercises documented no-input paths only: the pure
 * merge_targets union/rejection contract (static audio table, no adapter,
 * no arena, no registry mutation) and the documented NULL-binding
 * rejections of register/attach/attach_sdl plus detach/close no-ops.
 * d2r_game_audio_init is NEVER called: no adapter ownership, no output,
 * no registration is claimed (lifecycle behaviour stays with the
 * wave-26 owner's focused fixture). */
#include "game_audio_binding.h"
#include <cstdio>
#include <cstdlib>

namespace {

void w31_probe_fn(d2r_cpu *) {}

} // namespace

int main() {
    (void)&d2r_game_audio_init;
    (void)&d2r_game_audio_register;
    (void)&d2r_game_audio_attach;
    (void)&d2r_game_audio_attach_sdl;
    (void)&d2r_game_audio_detach;
    (void)&d2r_game_audio_close;

    /* Union over an empty base = the real published audio table alone,
     * sorted, caller-owned, nothing installed. */
    d2r_target *merged = (d2r_target *)0;
    uint32_t merged_count = 0u;
    int rc = d2r_game_audio_merge_targets((const d2r_target *)0, 0u,
                                          &merged, &merged_count);
    std::printf("merge(empty base)=%d count=%u\n", rc,
               (unsigned)merged_count);
    if (rc != 0 || merged == (d2r_target *)0 || merged_count == 0u) return 2;
    for (uint32_t i = 1u; i < merged_count; ++i)
        if (merged[i - 1u].addr >= merged[i].addr) return 2;
    std::free(merged);

    /* Real base entries (far from the dsound region): union keeps them. */
    d2r_target base[2] = { { 0x1000u, w31_probe_fn },
                           { 0x2000u, w31_probe_fn } };
    merged = (d2r_target *)0;
    merged_count = 0u;
    rc = d2r_game_audio_merge_targets(base, 2u, &merged, &merged_count);
    std::printf("merge(2 base)=%d count=%u\n", rc, (unsigned)merged_count);
    if (rc != 0 || merged_count < 3u) return 2;
    for (uint32_t i = 1u; i < merged_count; ++i)
        if (merged[i - 1u].addr >= merged[i].addr) return 2;
    if (merged[0].addr != 0x1000u || merged[1].addr != 0x2000u) return 2;
    std::free(merged);

    /* Documented rejections: null-function entry, unsorted base,
     * address collision with a published audio target, NULL out. */
    d2r_target null_fn[1] = { { 0x3000u, (d2r_fn)0 } };
    merged = (d2r_target *)0;
    merged_count = 0u;
    rc = d2r_game_audio_merge_targets(null_fn, 1u, &merged, &merged_count);
    std::printf("merge(null fn)=%d\n", rc);
    if (rc != -1 || merged != (d2r_target *)0) return 2;

    d2r_target unsorted[2] = { { 0x5000u, w31_probe_fn },
                               { 0x4000u, w31_probe_fn } };
    rc = d2r_game_audio_merge_targets(unsorted, 2u, &merged, &merged_count);
    std::printf("merge(unsorted)=%d\n", rc);
    if (rc != -1) return 2;

    d2r_target collide[1] = { { D2R_DSOUND_CREATE_VA, w31_probe_fn } };
    rc = d2r_game_audio_merge_targets(collide, 1u, &merged, &merged_count);
    std::printf("merge(collision)=%d\n", rc);
    if (rc != -1) return 2;

    rc = d2r_game_audio_merge_targets(base, 1u, (d2r_target **)0,
                                      &merged_count);
    std::printf("merge(NULL out)=%d\n", rc);
    if (rc != -1) return 2;

    /* Documented NULL-binding paths: undecided registration does nothing,
     * attach paths reject without a binding, detach/close are no-ops. */
    rc = d2r_game_audio_register((d2r_game_audio_binding *)0,
                                 D2R_GAME_AUDIO_REGISTRATION_UNDECIDED);
    std::printf("register(NULL,UNDECIDED)=%d\n", rc);
    if (rc != -1) return 2;
    rc = d2r_game_audio_register((d2r_game_audio_binding *)0,
                                 D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED);
    std::printf("register(NULL,APPROVED)=%d\n", rc);
    if (rc != -1) return 2;
    rc = d2r_game_audio_attach((d2r_game_audio_binding *)0,
                               (const d2r_dsound_output_hooks *)0,
                               (void *)0);
    std::printf("attach(NULL)=%d\n", rc);
    if (rc != -1) return 2;
    rc = d2r_game_audio_attach_sdl((d2r_game_audio_binding *)0);
    std::printf("attach_sdl(NULL)=%d\n", rc);
    if (rc != -1) return 2;
    d2r_game_audio_detach((d2r_game_audio_binding *)0);
    d2r_game_audio_close((d2r_game_audio_binding **)0);
    std::printf("detach(NULL)/close(NULL)=ok\n");
    return 0;
}
""",
    # w36-headers-cine: documented no-input paths of the published player
    # API plus the pure letterbox helpers. The only decoder invocation is
    # the documented open-failure path on authored non-video bytes: no
    # cine real media is read, decoded or skipped.
    "cine": r"""
/* C++ caller exercises the documented no-input contract: bad-argument
 * open paths (-1, message in err), the real decoder's open-failure path
 * on authored non-video bytes (output cleared, ownership released),
 * NULL-player queries (get_info/get_bink_metadata/frames/skip/errstr,
 * next argument rejection), the documented metadata reset (valid/count/
 * rate zero, mode UINT32_MAX), the memsrc read/seek/AVSEEK_SIZE contract
 * including 0-at-EOF vs negative avio EOF, and the pure fit/blit rules.
 * close(NULL)/request_skip(NULL)/memsrc_free(NULL) are no-ops. */
#include "cine.h"
#include <cstdio>
#include <cstring>

int main() {
    (void)&d2r_cine_memsrc_create;
    (void)&d2r_cine_memsrc_free;
    (void)&d2r_cine_memsrc_size;
    (void)&d2r_cine_memsrc_read;
    (void)&d2r_cine_memsrc_seek;
    (void)&d2r_cine_avio_read;
    (void)&d2r_cine_get_info;
    (void)&d2r_cine_get_bink_metadata;
    (void)&d2r_cine_next;
    (void)&d2r_cine_request_skip;
    (void)&d2r_cine_skip_requested;
    (void)&d2r_cine_frames;
    (void)&d2r_cine_errstr;
    (void)&d2r_cine_fit;
    (void)&d2r_cine_blit;

    char err[256];
    d2r_cine *c = (d2r_cine *)0;
    int rc = d2r_cine_open_memory(&c, (const uint8_t *)0, 4u,
                                  err, sizeof(err));
    std::printf("open(NULL bytes)=%d err='%s'\n", rc, err);
    if (rc != -1 || err[0] == '\0') return 2;
    rc = d2r_cine_open_memory((d2r_cine **)0, (const uint8_t *)0, 0u,
                              err, sizeof(err));
    std::printf("open(NULL out)=%d\n", rc);
    if (rc != -1) return 2;

    /* Authored bytes only: 64 zero bytes are not a demuxable stream; the
     * documented open failure clears *out and reports through err. */
    uint8_t garbage[64];
    std::memset(garbage, 0, sizeof(garbage));
    c = (d2r_cine *)0;
    err[0] = '\0';
    rc = d2r_cine_open_memory(&c, garbage, sizeof(garbage), err, sizeof(err));
    std::printf("open(garbage)=%d out-cleared=%d err-set=%d\n", rc,
                c == (d2r_cine *)0, err[0] != '\0');
    if (rc != -1 || c != (d2r_cine *)0 || err[0] == '\0') return 2;

    d2r_cine_info info;
    std::memset(&info, 0, sizeof(info));
    if (d2r_cine_get_info((const d2r_cine *)0, &info) != -1) return 2;
    if (d2r_cine_get_info((const d2r_cine *)0, (d2r_cine_info *)0) != -1)
        return 2;

    /* Documented reset: every non-NULL out zeroes count/rate/valid and
     * sets mode to UINT32_MAX. */
    d2r_cine_bink_metadata bm;
    std::memset(&bm, 0xA5, sizeof(bm));
    rc = d2r_cine_get_bink_metadata((const d2r_cine *)0, &bm);
    std::printf("bink_metadata(NULL)=%d valid=%u mode=%u\n", rc,
                (unsigned)bm.valid, (unsigned)bm.header_dimension_mode);
    if (rc != -1 || bm.valid != 0u || bm.total_frames != 0u
        || bm.rate_num != 0u || bm.rate_den != 0u
        || bm.header_dimension_mode != UINT32_MAX) return 2;
    if (d2r_cine_get_bink_metadata((const d2r_cine *)0,
                                   (d2r_cine_bink_metadata *)0) != -1)
        return 2;

    d2r_cine_close((d2r_cine *)0);
    d2r_cine_request_skip((d2r_cine *)0);
    if (d2r_cine_skip_requested((const d2r_cine *)0) != 0) return 2;
    if (d2r_cine_frames((const d2r_cine *)0) != 0) return 2;
    const char *es = d2r_cine_errstr((const d2r_cine *)0);
    std::printf("errstr(NULL)='%s'\n", es);
    if (es == (const char *)0 || es[0] == '\0') return 2;

    int kind = -7;
    const uint8_t *rgba = (const uint8_t *)0;
    double pts = 0.0;
    const int16_t *samples = (const int16_t *)0;
    int n = -7;
    if (d2r_cine_next((d2r_cine *)0, &kind, &rgba, &pts, &samples, &n)
        != D2R_CINE_ERROR) return 2;

    /* Documented memsrc contract over an authored 8-byte source. */
    if (d2r_cine_memsrc_create((const uint8_t *)0, 4u)
        != (d2r_cine_memsrc *)0) return 2;
    static const uint8_t bytes[8] = { 0, 1, 2, 3, 4, 5, 6, 7 };
    d2r_cine_memsrc *ms = d2r_cine_memsrc_create(bytes, sizeof(bytes));
    if (ms == (d2r_cine_memsrc *)0) return 2;
    if (d2r_cine_memsrc_size(ms) != (int64_t)sizeof(bytes)) return 2;
    if (d2r_cine_memsrc_size((d2r_cine_memsrc *)0) != (int64_t)-1) return 2;
    uint8_t buf[16];
    int nr = d2r_cine_memsrc_read(ms, buf, (int)sizeof(buf));
    std::printf("memsrc read=%d\n", nr);
    if (nr != 8) return 2;
    if (d2r_cine_memsrc_read(ms, buf, (int)sizeof(buf)) != 0) return 2;
    if (d2r_cine_memsrc_read(ms, (uint8_t *)0, 4) != -1) return 2;
    if (d2r_cine_memsrc_seek(ms, 3, SEEK_SET) != 3) return 2;
    if (d2r_cine_memsrc_seek(ms, 2, SEEK_CUR) != 5) return 2;
    if (d2r_cine_memsrc_seek(ms, -2, SEEK_END) != 6) return 2;
    if (d2r_cine_memsrc_seek(ms, 1, SEEK_END) != -1) return 2;
    if (d2r_cine_memsrc_seek(ms, -1, SEEK_SET) != -1) return 2;
    if (d2r_cine_memsrc_seek(ms, 0, (int)D2R_CINE_AVISEEK_SIZE)
        != (int64_t)sizeof(bytes)) return 2;
    if (d2r_cine_memsrc_seek(ms, 0, SEEK_END) != (int64_t)sizeof(bytes))
        return 2;
    if (d2r_cine_memsrc_read(ms, buf, (int)sizeof(buf)) != 0) return 2;
    int ar = d2r_cine_avio_read(ms, buf, (int)sizeof(buf));
    std::printf("avio_read at EOF=%d (negative expected)\n", ar);
    if (ar >= 0) return 2;
    d2r_cine_memsrc_free(ms);
    d2r_cine_memsrc_free((d2r_cine_memsrc *)0);

    /* Pure letterbox fit: min scale floored to integer at >= 1x,
     * centered, never exceeding the destination. */
    int x = -1, y = -1, w = -1, h = -1;
    d2r_cine_fit(200, 100, 50, 50, &x, &y, &w, &h);
    std::printf("fit(200x100 <- 50x50) = %d,%d %dx%d\n", x, y, w, h);
    if (x != 50 || y != 0 || w != 100 || h != 100) return 2;
    d2r_cine_fit(320, 240, 640, 240, &x, &y, &w, &h);
    std::printf("fit(320x240 <- 640x240) = %d,%d %dx%d\n", x, y, w, h);
    if (x != 0 || y != 60 || w != 320 || h != 120) return 2;
    d2r_cine_fit(100, 100, 0, 0, &x, &y, &w, &h);
    if (x != 0 || y != 0 || w != 0 || h != 0) return 2;

    /* Pure nearest-neighbour blit: exactly the fitted rectangle receives
     * pixels, the rest of dst is untouched. */
    uint32_t dst[16];
    for (int i = 0; i < 16; ++i) dst[i] = 0xFF00FF00u;
    uint8_t px[2 * 2 * 4];
    std::memset(px, 0, sizeof(px));
    for (int i = 0; i < 8; ++i) px[i * 4] = (uint8_t)(i + 1);
    d2r_cine_blit(dst, 4, 4, px, 2, 2); /* 2x fill, rect 4x4 at 0,0 */
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 4; ++i)
            if (dst[j * 4 + i]
                != (uint32_t)px[((j / 2) * 2 + (i / 2)) * 4]) return 2;
    uint32_t dst2[16];
    for (int i = 0; i < 16; ++i) dst2[i] = 0x11223344u;
    uint8_t wide[4 * 2 * 4];
    std::memset(wide, 0, sizeof(wide));
    d2r_cine_blit(dst2, 4, 4, wide, 4, 2); /* 1x letterbox, rows 1..2 */
    for (int i = 0; i < 4; ++i)
        if (dst2[i] != 0x11223344u || dst2[12 + i] != 0x11223344u) return 2;
    for (int j = 1; j < 3; ++j)
        for (int i = 0; i < 4; ++i)
            if (dst2[j * 4 + i] != 0u) return 2;
    std::printf("cine no-input contract paths ok\n");
    return 0;
}
""",
    # w36-headers-cine: documented creation/NULL rejections, sticky source
    # failure, and a minimal truthful happy path over an authored 1x1 RGBA
    # source. No arena, no copy OK path (owner fixture), no decoder, no
    # threads, no clock reads.
    "cine_frame_session": r"""
/* C++ caller exercises the documented session contract on authored
 * inputs only: metadata/argument rejections at create (with the output
 * cleared), NULL rejections everywhere, copy-before-decode, sticky
 * source-error poisoning (no retries), and a one-frame happy path
 * proving create-selects-frame-1-without-decode, DoFrame idempotence,
 * Wait purity against the injected clock, and final-frame END
 * retention. The copy OK path (real guest arena) stays with the
 * owner's focused fixture. */
#include "cine_frame_session.h"
#include <cstdio>

namespace {

const uint8_t w36_pixels[4] = { 0x10, 0x20, 0x30, 0x00 };

int w36_src_ok(void *context, uint32_t frame_number,
               d2r_cine_copy_frame *out) {
    (void)context;
    if (frame_number != 1u) return -1;
    out->pixels = w36_pixels;
    out->capacity = sizeof(w36_pixels);
    out->width = 1u;
    out->height = 1u;
    out->pitch = 4;
    out->format = D2R_CINE_COPY_RGBA8;
    out->dimension_mode = 0u;
    return 0;
}

int w36_src_fail(void *context, uint32_t frame_number,
                 d2r_cine_copy_frame *out) {
    (void)context; (void)frame_number; (void)out;
    return -1;
}

d2r_cine_session_metadata w36_meta(uint32_t total) {
    d2r_cine_session_metadata m;
    m.known = D2R_CINE_SESSION_COUNT_KNOWN | D2R_CINE_SESSION_MODE_KNOWN
            | D2R_CINE_SESSION_RATE_KNOWN;
    m.total_frames = total;
    m.width = 1u;
    m.height = 1u;
    m.dimension_mode = 0u;
    m.rate_num = 2u;
    m.rate_den = 1u;
    return m;
}

} // namespace

int main() {
    (void)&d2r_cine_frame_session_create;
    (void)&d2r_cine_frame_session_destroy;
    (void)&d2r_cine_frame_session_current;
    (void)&d2r_cine_frame_session_do_frame;
    (void)&d2r_cine_frame_session_wait;
    (void)&d2r_cine_frame_session_next;
    (void)&d2r_cine_frame_session_copy;

    d2r_cine_frame_session *s = (d2r_cine_frame_session *)0;
    d2r_cine_session_metadata good = w36_meta(1u);

    /* Documented creation rejections; *out stays cleared throughout. */
    if (d2r_cine_frame_session_create(
            (d2r_cine_frame_session **)0,
            (const d2r_cine_session_metadata *)0,
            (d2r_cine_frame_source)0, (void *)0)
        != D2R_CINE_SESSION_INVALID) return 2;
    if (d2r_cine_frame_session_create(
            &s, (const d2r_cine_session_metadata *)0, w36_src_ok,
            (void *)0) != D2R_CINE_SESSION_INVALID
        || s != (d2r_cine_frame_session *)0) return 2;
    if (d2r_cine_frame_session_create(&s, &good, (d2r_cine_frame_source)0,
                                      (void *)0)
        != D2R_CINE_SESSION_INVALID
        || s != (d2r_cine_frame_session *)0) return 2;
    d2r_cine_session_metadata bad = good;
    bad.known = D2R_CINE_SESSION_COUNT_KNOWN;
    if (d2r_cine_frame_session_create(&s, &bad, w36_src_ok, (void *)0)
        != D2R_CINE_SESSION_UNSUPPORTED) return 2;
    bad = good;
    bad.dimension_mode = 7u;
    if (d2r_cine_frame_session_create(&s, &bad, w36_src_ok, (void *)0)
        != D2R_CINE_SESSION_UNSUPPORTED) return 2;
    bad = good;
    bad.total_frames = 0u;
    if (d2r_cine_frame_session_create(&s, &bad, w36_src_ok, (void *)0)
        != D2R_CINE_SESSION_INVALID) return 2;
    bad = good;
    bad.width = 0x10000000u;
    bad.height = 0x100u; /* > the 64 MiB pixel policy */
    if (d2r_cine_frame_session_create(&s, &bad, w36_src_ok, (void *)0)
        != D2R_CINE_SESSION_UNSUPPORTED) return 2;

    /* Documented NULL rejections. */
    d2r_cine_frame_session_destroy((d2r_cine_frame_session *)0);
    if (d2r_cine_frame_session_current((const d2r_cine_frame_session *)0)
        != 0u) return 2;
    if (d2r_cine_frame_session_do_frame((d2r_cine_frame_session *)0, 0u)
        != D2R_CINE_SESSION_INVALID) return 2;
    if (d2r_cine_frame_session_wait((const d2r_cine_frame_session *)0, 0u)
        != -1) return 2;
    if (d2r_cine_frame_session_next((d2r_cine_frame_session *)0)
        != D2R_CINE_SESSION_INVALID) return 2;
    if (d2r_cine_frame_session_copy((const d2r_cine_frame_session *)0,
                                    (d2r_memory *)0,
                                    (const d2r_cine_copy_destination *)0,
                                    0u, 0u, 0u, 0u, 0u)
        != D2R_CINE_COPY_INVALID) return 2;

    /* Minimal truthful happy path (authored 1x1 source, total=1). */
    s = (d2r_cine_frame_session *)0;
    if (d2r_cine_frame_session_create(&s, &good, w36_src_ok, (void *)0)
        != D2R_CINE_SESSION_OK
        || s == (d2r_cine_frame_session *)0) return 2;
    if (d2r_cine_frame_session_current(s) != 1u) return 2;
    if (d2r_cine_frame_session_next(s) != D2R_CINE_SESSION_NOT_DECODED)
        return 2;
    if (d2r_cine_frame_session_do_frame(s, 1000u) != D2R_CINE_SESSION_OK)
        return 2;
    if (d2r_cine_frame_session_do_frame(s, 2000u) != D2R_CINE_SESSION_OK)
        return 2; /* idempotent: decoded frame retained, source not re-called */
    if (d2r_cine_frame_session_wait(s, 1000u) != 0) return 2;
    if (d2r_cine_frame_session_wait(s, 999u) != -1) return 2; /* < origin */
    if (d2r_cine_frame_session_next(s) != D2R_CINE_SESSION_END) return 2;
    if (d2r_cine_frame_session_current(s) != 1u) return 2; /* retained */
    if (d2r_cine_frame_session_wait(s, 999999u) != 0) return 2;
    d2r_cine_frame_session_destroy(s);

    /* Sticky source failure: decode, wait, advance and copy all fail
     * without any retry of the consumed backend event. */
    s = (d2r_cine_frame_session *)0;
    if (d2r_cine_frame_session_create(&s, &good, w36_src_fail, (void *)0)
        != D2R_CINE_SESSION_OK) return 2;
    if (d2r_cine_frame_session_do_frame(s, 0u)
        != D2R_CINE_SESSION_SOURCE_ERROR) return 2;
    if (d2r_cine_frame_session_do_frame(s, 0u)
        != D2R_CINE_SESSION_SOURCE_ERROR) return 2;
    if (d2r_cine_frame_session_wait(s, 0u) != -1) return 2;
    if (d2r_cine_frame_session_next(s) != D2R_CINE_SESSION_SOURCE_ERROR)
        return 2;
    if (d2r_cine_frame_session_copy(s, (d2r_memory *)0,
                                    (const d2r_cine_copy_destination *)0,
                                    0u, 0u, 0u, 0u, 0u)
        != D2R_CINE_COPY_INVALID) return 2;
    d2r_cine_frame_session_destroy(s);

    /* Copy before the first decode is rejected unchanged. */
    s = (d2r_cine_frame_session *)0;
    if (d2r_cine_frame_session_create(&s, &good, w36_src_ok, (void *)0)
        != D2R_CINE_SESSION_OK) return 2;
    if (d2r_cine_frame_session_copy(s, (d2r_memory *)0,
                                    (const d2r_cine_copy_destination *)0,
                                    0u, 0u, 0u, 0u, 0u)
        != D2R_CINE_COPY_INVALID) return 2;
    d2r_cine_frame_session_destroy(s);
    std::printf("session no-input contract paths ok\n");
    return 0;
}
""",
    # w36-headers-cine: documented argument/NULL rejections plus the real
    # decoder's open-failure path on authored non-video bytes. No movie is
    # decoded, no frame cache is filled, no playback is claimed; real-media
    # behaviour stays with the bridge owner's fixture.
    "cine_decoder_bridge": r"""
/* C++ caller exercises documented no-input paths only: open argument
 * rejections (NULL out, NULL bytes, zero length, one zero rate term),
 * the real decoder open failing on authored non-video bytes (DECODE_
 * ERROR, output cleared, ownership released, message in err),
 * close(NULL), NULL-bridge rejections of metadata/decode/source/
 * terminal/error with out cleared, and error(NULL) reporting. */
#include "cine_decoder_bridge.h"
#include <cstdio>
#include <cstring>

int main() {
    (void)&d2r_cine_decoder_bridge_open;
    (void)&d2r_cine_decoder_bridge_close;
    (void)&d2r_cine_decoder_bridge_metadata;
    (void)&d2r_cine_decoder_bridge_decode;
    (void)&d2r_cine_decoder_bridge_source;
    (void)&d2r_cine_decoder_bridge_terminal;
    (void)&d2r_cine_decoder_bridge_error;

    d2r_cine_decoder_bridge *b = (d2r_cine_decoder_bridge *)0;
    char err[256];

    if (d2r_cine_decoder_bridge_open((d2r_cine_decoder_bridge **)0,
                                     (const uint8_t *)0, 0u, 0u, 0u,
                                     err, sizeof(err))
        != D2R_CINE_BRIDGE_INVALID) return 2;
    uint8_t bytes[64];
    std::memset(bytes, 0, sizeof(bytes));
    if (d2r_cine_decoder_bridge_open(&b, (const uint8_t *)0, 8u, 0u, 0u,
                                     err, sizeof(err))
        != D2R_CINE_BRIDGE_INVALID
        || b != (d2r_cine_decoder_bridge *)0) return 2;
    if (d2r_cine_decoder_bridge_open(&b, bytes, 0u, 0u, 0u, err, sizeof(err))
        != D2R_CINE_BRIDGE_INVALID
        || b != (d2r_cine_decoder_bridge *)0) return 2;
    if (d2r_cine_decoder_bridge_open(&b, bytes, 8u, 12u, 0u, err,
                                     sizeof(err))
        != D2R_CINE_BRIDGE_INVALID
        || b != (d2r_cine_decoder_bridge *)0) return 2;

    /* Authored bytes through the REAL decoder: open fails truthfully,
     * clears the output and reports a message. No game data involved. */
    err[0] = '\0';
    int rc = d2r_cine_decoder_bridge_open(&b, bytes, sizeof(bytes), 0u, 0u,
                                          err, sizeof(err));
    std::printf("open(garbage)=%d out-cleared=%d err='%s'\n", rc,
                b == (d2r_cine_decoder_bridge *)0, err);
    if (rc != D2R_CINE_BRIDGE_DECODE_ERROR
        || b != (d2r_cine_decoder_bridge *)0 || err[0] == '\0') return 2;

    d2r_cine_decoder_bridge_close((d2r_cine_decoder_bridge *)0);

    d2r_cine_session_metadata meta;
    std::memset(&meta, 0xA5, sizeof(meta));
    if (d2r_cine_decoder_bridge_metadata(
            (const d2r_cine_decoder_bridge *)0, &meta) != -1) return 2;
    if (meta.known != 0u || meta.total_frames != 0u || meta.width != 0u
        || meta.height != 0u || meta.dimension_mode != 0u
        || meta.rate_num != 0u || meta.rate_den != 0u) return 2;
    if (d2r_cine_decoder_bridge_metadata(
            (const d2r_cine_decoder_bridge *)0,
            (d2r_cine_session_metadata *)0) != -1) return 2;

    d2r_cine_copy_frame f;
    std::memset(&f, 0xA5, sizeof(f));
    if (d2r_cine_decoder_bridge_decode((d2r_cine_decoder_bridge *)0, 1u, &f)
        != D2R_CINE_BRIDGE_INVALID) return 2;
    if (f.pixels != (const uint8_t *)0 || f.capacity != 0u
        || f.width != 0u || f.height != 0u || f.pitch != 0
        || f.format != 0u || f.dimension_mode != 0u) return 2;
    if (d2r_cine_decoder_bridge_decode((d2r_cine_decoder_bridge *)0, 0u, &f)
        != D2R_CINE_BRIDGE_INVALID) return 2;
    if (d2r_cine_decoder_bridge_source((void *)0, 1u, &f) != -1) return 2;
    if (d2r_cine_decoder_bridge_terminal(
            (const d2r_cine_decoder_bridge *)0) != D2R_CINE_BRIDGE_INVALID)
        return 2;
    const char *es = d2r_cine_decoder_bridge_error(
        (const d2r_cine_decoder_bridge *)0);
    std::printf("error(NULL)='%s'\n", es);
    if (es == (const char *)0 || es[0] == '\0') return 2;
    std::printf("bridge no-input contract paths ok\n");
    return 0;
}
""",
    # w39-provider-headers: documented no-input paths of the LIFECYCLE
    # binding only. create rejects NULL arena / NULL backend table before
    # any callback can run; reset(NULL)/destroy(NULL) are documented
    # success-0 no-ops; callbacks is referenced by address only (the
    # header documents no NULL behaviour for it, so it is never called).
    "cine_binding": r"""
/* C++ caller exercises documented no-input paths only: create with a NULL
 * arena (rejected before any backend callback could run, well-formed
 * authored table) and with a NULL backend table, reset(NULL)=0 and
 * destroy(NULL)=0 per the published contract. d2r_cine_binding_callbacks
 * is referenced by address only (symbol resolution proof; the header
 * documents no NULL behaviour for it). No arena exists, nothing maps,
 * no backend callback is ever invoked. */
#include "cine_binding.h"
#include <cstdio>

namespace {

int w39_backend_open(void *, const uint8_t *, size_t, void **,
                     d2r_cine_binding_info *) {
    return -1; /* never called: create rejects before any callback */
}

void w39_backend_close(void *, void *) {} /* never called */

} // namespace

int main() {
    (void)&d2r_cine_binding_callbacks;

    d2r_cine_binding_backend backend;
    backend.context = (void *)0;
    backend.open = w39_backend_open;
    backend.close = w39_backend_close;

    d2r_cine_binding *b = d2r_cine_binding_create(
        (d2r_memory *)0, 0x20000000u, 4u, (size_t)(1u << 20), &backend);
    std::printf("create(NULL mem)=%d\n", b == (d2r_cine_binding *)0);
    if (b != (d2r_cine_binding *)0) return 2;
    b = d2r_cine_binding_create((d2r_memory *)0, 0x20000000u, 4u,
                                (size_t)(1u << 20),
                                (const d2r_cine_binding_backend *)0);
    std::printf("create(NULL mem, NULL backend)=%d\n",
                b == (d2r_cine_binding *)0);
    if (b != (d2r_cine_binding *)0) return 2;
    if (d2r_cine_binding_reset((d2r_cine_binding *)0) != 0) return 2;
    if (d2r_cine_binding_destroy((d2r_cine_binding *)0) != 0) return 2;
    std::printf("binding lifecycle no-input contract paths ok\n");
    return 0;
}
""",
    # w39-provider-headers: the opt-in playback surface, compiled with the
    # exact flag. Documented no-input paths only: create_playback rejects
    # a NULL arena; every playback operation rejects a NULL binding; the
    # metadata query rejects with its output CLEARED per the header. No
    # arena exists, no decoder is opened, no playback table is installed.
    "cine_binding_playback": r"""
/* C++ caller (compiled with -DD2R_CINE_BINDING_PLAYBACK, the exact opt-in
 * flag) exercises documented no-input paths only: create_playback with a
 * NULL arena -> NULL binding; NULL-binding rejections of metadata (output
 * cleared, per "clears output on rejection"), do_frame/wait/next/copy;
 * lifecycle reset(NULL)/destroy(NULL) remain success-0 no-ops. No arena,
 * no decoder, no installed playback table. */
#include "cine_binding.h"
#include <cstdio>
#include <cstring>

int main() {
    (void)&d2r_cine_binding_create;
    (void)&d2r_cine_binding_callbacks;

    d2r_cine_binding *b = d2r_cine_binding_create_playback(
        (d2r_memory *)0, 0x20000000u, 4u, (size_t)(1u << 20));
    std::printf("create_playback(NULL mem)=%d\n", b == (d2r_cine_binding *)0);
    if (b != (d2r_cine_binding *)0) return 2;

    d2r_cine_session_metadata meta;
    std::memset(&meta, 0xA5, sizeof(meta));
    if (d2r_cine_binding_metadata((d2r_cine_binding *)0, (d2r_memory *)0,
                                  0u, &meta) != -1) return 2;
    std::printf("metadata(NULL)=-1 cleared=%d\n",
                meta.known == 0u && meta.total_frames == 0u
                && meta.width == 0u && meta.height == 0u
                && meta.dimension_mode == 0u && meta.rate_num == 0u
                && meta.rate_den == 0u);
    if (meta.known != 0u || meta.total_frames != 0u || meta.width != 0u
        || meta.height != 0u || meta.dimension_mode != 0u
        || meta.rate_num != 0u || meta.rate_den != 0u) return 2;
    if (d2r_cine_binding_metadata((d2r_cine_binding *)0, (d2r_memory *)0,
                                  0u, (d2r_cine_session_metadata *)0) != -1)
        return 2;

    if (d2r_cine_binding_do_frame((d2r_cine_binding *)0, (d2r_memory *)0,
                                  0u, 0u) != D2R_CINE_SESSION_INVALID)
        return 2;
    if (d2r_cine_binding_wait((d2r_cine_binding *)0, (d2r_memory *)0,
                              0u, 0u) != -1) return 2;
    if (d2r_cine_binding_next((d2r_cine_binding *)0, (d2r_memory *)0,
                              0u) != D2R_CINE_SESSION_INVALID) return 2;
    if (d2r_cine_binding_copy((d2r_cine_binding *)0, (d2r_memory *)0, 0u,
                              (const d2r_cine_copy_destination *)0,
                              0u, 0u, 0u, 0u) != D2R_CINE_COPY_INVALID)
        return 2;
    if (d2r_cine_binding_reset((d2r_cine_binding *)0) != 0) return 2;
    if (d2r_cine_binding_destroy((d2r_cine_binding *)0) != 0) return 2;
    std::printf("binding playback no-input contract paths ok\n");
    return 0;
}
""",
    # w39-provider-headers: documented no-input paths of the provider.
    # create rejects a NULL services table, incomplete tables (each
    # callback NULL in turn) and a NULL arena (the inner binding creation
    # fails and the provider rolls back); callbacks(NULL) returns the
    # documented invalid all-zero table; destroy(NULL)=0. Authored
    # callbacks are never invoked, no playback table is installed.
    "cine_playback_provider": r"""
/* C++ caller (compiled with -DD2R_CINE_BINDING_PLAYBACK, the exact opt-in
 * flag) exercises documented no-input paths only: create with NULL
 * services / missing clock / missing surface resolver / NULL arena (the
 * inner binding creation fails and the provider is rolled back);
 * callbacks(NULL) -> the documented invalid all-zero table;
 * destroy(NULL)=0. The authored callbacks are never called and the
 * global playback setter is never touched. */
#include "cine_playback_provider.h"
#include <cstdio>

namespace {

int w39_clock(void *, uint64_t *) {
    return -1; /* never called in these paths */
}

/* Exact with_surface signature from the published services table: the
 * scoped-use callback type is only its fifth parameter. */
int w39_surface(void *, d2r_memory *, uint32_t, int32_t,
                d2r_cine_surface_use, void *) {
    return -1; /* never called in these paths */
}

} // namespace

int main() {
    d2r_cine_playback_services services;
    services.context = (void *)0;
    services.monotonic_ns = w39_clock;
    services.with_surface = w39_surface;

    d2r_cine_playback_provider *p = d2r_cine_playback_provider_create(
        (d2r_memory *)0, 0x20000000u, 4u, (size_t)(1u << 20),
        (const d2r_cine_playback_services *)0);
    std::printf("create(NULL services)=%d\n", p == (d2r_cine_playback_provider *)0);
    if (p != (d2r_cine_playback_provider *)0) return 2;

    d2r_cine_playback_services incomplete = services;
    incomplete.monotonic_ns = (int (*)(void *, uint64_t *))0;
    p = d2r_cine_playback_provider_create((d2r_memory *)0, 0x20000000u, 4u,
                                          (size_t)(1u << 20), &incomplete);
    std::printf("create(no clock)=%d\n", p == (d2r_cine_playback_provider *)0);
    if (p != (d2r_cine_playback_provider *)0) return 2;
    incomplete = services;
    incomplete.with_surface = (int (*)(void *, d2r_memory *, uint32_t,
                                       int32_t, d2r_cine_surface_use,
                                       void *))0;
    p = d2r_cine_playback_provider_create((d2r_memory *)0, 0x20000000u, 4u,
                                          (size_t)(1u << 20), &incomplete);
    std::printf("create(no surface)=%d\n", p == (d2r_cine_playback_provider *)0);
    if (p != (d2r_cine_playback_provider *)0) return 2;

    /* Complete table, NULL arena: the inner playback binding cannot be
     * created, the provider rolls back and returns NULL. */
    p = d2r_cine_playback_provider_create((d2r_memory *)0, 0x20000000u, 4u,
                                          (size_t)(1u << 20), &services);
    std::printf("create(NULL arena)=%d\n", p == (d2r_cine_playback_provider *)0);
    if (p != (d2r_cine_playback_provider *)0) return 2;

    d2r_bink_playback pb = d2r_cine_playback_provider_callbacks(
        (d2r_cine_playback_provider *)0);
    std::printf("callbacks(NULL) version=%u context=%p\n",
                (unsigned)pb.version, pb.lifecycle.context);
    if (pb.version != 0u) return 2;
    if (pb.lifecycle.context != (void *)0) return 2;
    if (pb.lifecycle.open != (uint32_t (*)(void *, d2r_memory *, uint32_t,
                                           uint32_t))0) return 2;
    if (pb.lifecycle.close != (void (*)(void *, d2r_memory *,
                                        uint32_t))0) return 2;
    if (pb.do_frame != (int (*)(void *, d2r_memory *, uint32_t))0) return 2;
    if (pb.wait != (int (*)(void *, d2r_memory *, uint32_t))0) return 2;
    if (pb.copy != (int (*)(void *, d2r_memory *, uint32_t, uint32_t,
                            int32_t, uint32_t, uint32_t, uint32_t,
                            uint32_t))0) return 2;
    if (pb.next != (int (*)(void *, d2r_memory *, uint32_t))0) return 2;

    if (d2r_cine_playback_provider_destroy(
            (d2r_cine_playback_provider *)0) != 0) return 2;
    std::printf("provider no-input contract paths ok\n");
    return 0;
}
""",
    # w39-provider-headers: documented no-input paths of the surface
    # owner. create rejects NULL arena/context/gate before touching the
    # gate; every other operation rejects a NULL owner; the failed lock
    # leaves its output token untouched per the header; the failed
    # with_locked_destination leaves *use_result untouched; close(NULL)
    # retains (returns -1) and destroy(NULL)=0. No arena, no allocation,
    # no lock is ever taken.
    "cine_surface_owner": r"""
/* C++ caller exercises documented no-input paths only: create(NULL
 * arena/context/gate) rejections (the gate is initialized but never
 * locked -- create rejects before touching it), NULL-owner rejections of
 * allocate/lock/unlock/with_locked_destination/protect/release/close,
 * output-token and *use_result untouched on rejection, close(NULL)=-1
 * (owner retained for retry) and destroy(NULL)=0. No arena exists, no
 * allocation is mapped, no real lock is taken. */
#include "cine_surface_owner.h"
#include <cstdio>
#include <cstring>

int main() {
    pthread_mutex_t gate;
    if (pthread_mutex_init(&gate, (const pthread_mutexattr_t *)0) != 0)
        return 2;
    static int w39_context;
    static int w39_sentinel;

    if (d2r_cine_surface_owner_create((d2r_memory *)0, (const void *)0,
                                      &gate) != (d2r_cine_surface_owner *)0)
        return 2;
    if (d2r_cine_surface_owner_create((d2r_memory *)0,
                                      (const void *)&w39_context,
                                      &gate)
        != (d2r_cine_surface_owner *)0) return 2;
    if (d2r_cine_surface_owner_create((d2r_memory *)0,
                                      (const void *)&w39_context,
                                      (pthread_mutex_t *)0)
        != (d2r_cine_surface_owner *)0) return 2;

    d2r_cine_surface_spec spec;
    std::memset(&spec, 0, sizeof(spec));
    if (d2r_cine_surface_owner_allocate((d2r_cine_surface_owner *)0,
                                        &spec) != -1) return 2;
    if (d2r_cine_surface_owner_allocate(
            (d2r_cine_surface_owner *)0,
            (const d2r_cine_surface_spec *)0) != -1) return 2;

    d2r_cine_surface_lock lock;
    lock.owner = (const d2r_cine_surface_owner *)&w39_sentinel;
    lock.allocation = 0xdeadbeefull;
    lock.lock = 0xdeadbeefull;
    if (d2r_cine_surface_owner_lock((d2r_cine_surface_owner *)0,
                                    (const void *)&w39_context, &lock) != -1)
        return 2;
    if (lock.owner != (const d2r_cine_surface_owner *)&w39_sentinel
        || lock.allocation != 0xdeadbeefull
        || lock.lock != 0xdeadbeefull) return 2; /* untouched on rejection */
    if (d2r_cine_surface_owner_lock((d2r_cine_surface_owner *)0,
                                    (const void *)&w39_context,
                                    (d2r_cine_surface_lock *)0) != -1)
        return 2;
    if (d2r_cine_surface_owner_unlock((d2r_cine_surface_owner *)0,
                                      (const void *)&w39_context, lock) != -1)
        return 2;

    int use_result = -7;
    if (d2r_cine_surface_owner_with_locked_destination(
            (d2r_cine_surface_owner *)0, (const void *)&w39_context, lock,
            (d2r_memory *)0, 0u, 0, (d2r_cine_surface_use_fn)0,
            (void *)0, &use_result) != -1) return 2;
    if (d2r_cine_surface_owner_with_locked_destination(
            (d2r_cine_surface_owner *)0, (const void *)&w39_context, lock,
            (d2r_memory *)0, 0u, 0, (d2r_cine_surface_use_fn)0,
            (void *)0, (int *)0) != -1) return 2;
    if (use_result != -7) return 2; /* callback never ran, result untouched */

    if (d2r_cine_surface_owner_protect((d2r_cine_surface_owner *)0, 0) != -1)
        return 2;
    if (d2r_cine_surface_owner_release((d2r_cine_surface_owner *)0) != -1)
        return 2;
    if (d2r_cine_surface_owner_close((d2r_cine_surface_owner *)0) != -1)
        return 2;
    if (d2r_cine_surface_owner_destroy((d2r_cine_surface_owner *)0) != 0)
        return 2;
    pthread_mutex_destroy(&gate);
    std::printf("surface owner no-input contract paths ok\n");
    return 0;
}
""",
}

C_COMPILERS = [("gcc", "gcc"), ("clang", "clang")]
CXX_COMPILERS = [("g++", "g++"), ("clang++", "clang++")]


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def run(cmd, log):
    log.write("$ " + " ".join(cmd) + "\n")
    log.flush()
    p = subprocess.run(cmd, cwd=REPO, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, text=True)
    log.write(p.stdout)
    if not p.stdout.endswith("\n"):
        log.write("\n")
    log.flush()
    return p.returncode, p.stdout


def detect_externc(header_path):
    with open(header_path, "r", encoding="utf-8", errors="replace") as f:
        return 'extern "C"' in f.read()


def pkg_config(kind, name, log):
    """Resolve 'pkg:<name>' entries via pkg-config ('--libs' or '--cflags').

    Falls back to '-l<NAME-upper>' when pkg-config cannot resolve the
    package; the fallback is logged so the evidence stays exact.
    """
    try:
        p = subprocess.run(["pkg-config", kind, name], cwd=REPO,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                           text=True)
    except OSError:
        p = None
    if p is not None and p.returncode == 0:
        flags = p.stdout.split()
        log.write("pkg-config %s %s -> %s\n"
                  % (kind, name, " ".join(flags) if flags else "(empty)"))
        return flags
    fallback = ["-l" + name.upper()]
    log.write("pkg-config %s %s unavailable -> fallback %s\n"
              % (kind, name, " ".join(fallback)))
    return fallback


def expand_flags(flags, kind, log):
    out = []
    for f in flags:
        if f.startswith("pkg:"):
            out += pkg_config(kind, f[4:], log)
        else:
            out.append(f)
    return out


def compile_tu(compiler, std_flags, src, obj, includes, log, extra=()):
    cmd = NICE + [compiler] + std_flags + ["-c", src, "-o", obj]
    for inc in includes:
        cmd += ["-I" + inc]
    cmd += list(extra)
    return run(cmd, log)


def author_probe(path, name, extern_c, cxx):
    """Write a standalone translation unit for one module."""
    fn = "d2r_pubhdr_probe_%s%s" % (name, "_cpp" if cxx else "")
    with open(path, "w", encoding="utf-8") as f:
        f.write("/* Authored by w21-header-check; frozen per-run probe. */\n")
        f.write(HEADER_INCLUDE[name])
        f.write("#define PROBE(fn) ((void)(fn))\n")
        wrap = 'extern "C" ' if (cxx and extern_c) else ""
        f.write("%sint %s(void);\n" % (wrap, fn))
        f.write("%sint %s(void) {\n" % (wrap, fn))
        f.write(PROBES[name])
        f.write("}\n")


def check_module(m, rundir, tools, frozen, log):
    name = m["name"]
    hp = os.path.join(REPO, m["header"])
    mres = {"header": m["header"], "checks": []}

    if not os.path.isfile(hp):
        # Optional unpublished module: absence is not a compile failure.
        status = "SKIP" if m["optional"] else "FAIL"
        mres["status"] = status
        mres["reason"] = ("header not published (optional module)"
                          if m["optional"] else "header missing")
        log.write("== %s: %s (%s)\n" % (name, status, mres["reason"]))
        return mres

    mres["sha256"] = frozen[m["header"]]
    contract = detect_externc(hp)
    mres["extern_c_stated"] = contract
    if m["expect_externc"] is not None and contract != m["expect_externc"]:
        # A contract that appears or disappears by surprise is a hard
        # failure, not an informational note: consumers already compiled
        # against the stated contract break at link time.
        mres["contract_mismatch"] = True
        mres["checks"].append({
            "lang": "contract", "compiler": "-", "status": "FAIL",
            "reason": ('header states extern "C"=%s, expected %s'
                       % (contract, m["expect_externc"]))})

    # Standalone C11 TU, both compilers. w39-provider-headers: a module may
    # declare exact opt-in flags (probe_cflags) that gate part of the
    # published surface (e.g. -DD2R_CINE_BINDING_PLAYBACK); they are
    # resolved/logged once and applied to every authored TU of the module
    # (probes and C++ link main alike). Default is empty: the ten earlier
    # modules behave exactly as before.
    probe_extra = expand_flags(m.get("probe_cflags", []), "--cflags", log)
    csrc = os.path.join(rundir, "probe_%s.c" % name)
    author_probe(csrc, name, contract, cxx=False)
    for label, exe in C_COMPILERS:
        if not tools[exe]["available"]:
            mres["checks"].append({"lang": "C11", "compiler": label,
                                   "status": "SKIP", "reason": "no tool"})
            continue
        obj = os.path.join(rundir, "probe_%s_%s.o" % (name, label))
        rc, out = compile_tu(exe, CFLAGS, csrc, obj, m["includes"], log,
                             extra=probe_extra)
        mres["checks"].append({"lang": "C11", "compiler": label,
                               "status": "PASS" if rc == 0 else "FAIL",
                               "cmd": " ".join([exe] + CFLAGS +
                                               ["-c", csrc, "-o", obj]),
                               "output_tail": out.strip()[-2500:]})

    # C++ TU. Contract-stated: required check, extern "C" wrapped.
    # No contract stated: informational only, not wrapped, not gating.
    cxsrc = os.path.join(rundir, "probe_%s.cpp" % name)
    author_probe(cxsrc, name, contract, cxx=True)
    for label, exe in CXX_COMPILERS:
        if not tools[exe]["available"]:
            mres["checks"].append({"lang": "C++", "compiler": label,
                                   "status": "SKIP", "reason": "no tool"})
            continue
        obj = os.path.join(rundir, "probe_%s_%s.cpp.o" % (name, label))
        rc, out = compile_tu(exe, CXXFLAGS, cxsrc, obj, m["includes"], log,
                             extra=probe_extra)
        mres["checks"].append({
            "lang": "C++", "compiler": label,
            "status": ("PASS" if rc == 0 else "FAIL") if contract
                      else ("INFO" if rc == 0 else "INFO-FAIL"),
            "contract": "externc-required" if contract else "none",
            "cmd": " ".join([exe] + CXXFLAGS + ["-c", cxsrc, "-o", obj]),
            "output_tail": out.strip()[-2500:]})

    # extern "C" contract link check: compile the published implementation
    # objects, then link them with a C++ caller. A mangling mismatch fails
    # here, at link time, with the exact undefined symbol.
    #
    # Failure semantics (w25-cpp-fail-closed): for a REQUIRED contract-stated
    # module, a missing implementation source or an implementation compile
    # failure is a hard module FAIL -- the C++->C link contract cannot be
    # proven, and degrading the link stage to SKIP would let the module PASS
    # fail-open. For an explicitly OPTIONAL module the same conditions keep
    # the truthful SKIP classification with the reason recorded (an
    # unpublished optional module is not a compile failure).
    if contract:
        optional = m["optional"]
        link_ready = True
        impl_objs = []
        if not m["impl"]:
            # Contract stated but no closure declared: the link proof cannot
            # even be attempted. Required => fail closed.
            link_ready = False
            mres["checks"].append({
                "lang": "C++ link", "compiler": "-", "stage": "prereq",
                "status": "SKIP" if optional else "FAIL",
                "reason": ("contract-stated %s module declares no "
                           "implementation closure: link proof impossible"
                           % ("optional" if optional else "required"))})
        for src in m["impl"]:
            sp = os.path.join(REPO, src)
            if not os.path.isfile(sp):
                link_ready = False
                mres["checks"].append({
                    "lang": "C++ link", "compiler": "-", "stage": "prereq",
                    "status": "SKIP" if optional else "FAIL",
                    "reason": "impl %s absent (%s module)"
                              % (src, "optional" if optional else
                                 "required contract-stated")})
                break
            obj = os.path.join(rundir,
                               "impl_%d_%s.o" % (len(impl_objs),
                                                 os.path.basename(src)))
            impl_cflags = expand_flags(m.get("impl_cflags", []),
                                       "--cflags", log)
            rc, out = compile_tu("gcc", CFLAGS, sp, obj, m["impl_includes"],
                                 log, extra=impl_cflags)
            if rc != 0:
                link_ready = False
                mres["checks"].append({
                    "lang": "C++ link", "compiler": "gcc",
                    "stage": "compile impl",
                    "status": "SKIP" if optional else "FAIL",
                    "reason": "impl compile failed: %s (%s module)"
                              % (src, "optional" if optional else
                                 "required contract-stated"),
                    "output_tail": out.strip()[-1500:]})
                break
            impl_objs.append(obj)
        if link_ready:
            for label, exe in CXX_COMPILERS:
                if not tools[exe]["available"]:
                    continue
                cxxmain = os.path.join(rundir, "linkmain_%s.cpp" % label)
                with open(cxxmain, "w", encoding="utf-8") as f:
                    f.write("/* Authored by w21-header-check. */\n")
                    f.write(LINK_MAINS[name])
                mobj = os.path.join(rundir, "linkmain_%s.o" % label)
                rc, out = compile_tu(exe, CXXFLAGS, cxxmain, mobj,
                                     m["includes"], log, extra=probe_extra)
                if rc != 0:
                    mres["checks"].append({"lang": "C++ link",
                                           "compiler": label,
                                           "status": "FAIL",
                                           "stage": "compile main",
                                           "output_tail": out[-1500:]})
                    continue
                exeout = os.path.join(rundir, "linkcheck_%s" % label)
                libs = expand_flags(m.get("link_libs", []), "--libs", log)
                lcmd = (NICE + [exe, mobj] + impl_objs
                        + libs + ["-o", exeout])
                rc, out = run(lcmd, log)
                if rc != 0:
                    mres["checks"].append({"lang": "C++ link",
                                           "compiler": label,
                                           "status": "FAIL",
                                           "stage": "link",
                                           "cmd": " ".join(lcmd),
                                           "output_tail": out[-2500:]})
                    continue
                rrc, rout = run([exeout], log)
                mres["checks"].append({"lang": "C++ link", "compiler": label,
                                       "status": "PASS" if rrc == 0
                                       else "FAIL",
                                       "stage": "run",
                                       "output_tail": rout.strip()})

    checks = mres["checks"]
    hard = [c for c in checks if c["status"] == "FAIL"]
    mres["status"] = "FAIL" if hard else "PASS"
    log.write("== %s: %s (extern \"C\" stated: %s)\n"
              % (name, mres["status"], contract))
    return mres


def main():
    os.makedirs(OUTBASE, exist_ok=True)
    rnd = "".join(random.choice(string.ascii_lowercase + string.digits)
                  for _ in range(8))
    rundir = os.path.join(OUTBASE, "run-%d-%d-%s"
                          % (int(time.time()), os.getpid(), rnd))
    os.makedirs(rundir)
    log_path = os.path.join(rundir, "verify.log")
    results_path = os.path.join(rundir, "results.json")
    log = open(log_path, "w", encoding="utf-8")

    # Tool availability (recorded; no installs).
    tools = {}
    for _, exe in C_COMPILERS + CXX_COMPILERS:
        rc, out = run([exe, "--version"], log)
        tools[exe] = {"available": rc == 0,
                      "version": out.splitlines()[0] if rc == 0 else None}

    # Frozen-input snapshot (headers + implementation sources used).
    frozen = {}
    for m in MODULES:
        hp = os.path.join(REPO, m["header"])
        if os.path.isfile(hp):
            frozen[m["header"]] = sha256(hp)
        for src in m["impl"]:
            p = os.path.join(REPO, src)
            if os.path.isfile(p):
                frozen[src] = sha256(p)
    log.write("frozen inputs (sha256):\n")
    for k in sorted(frozen):
        log.write("  %s  %s\n" % (frozen[k], k))

    results = {"run_dir": rundir, "tools": tools, "frozen": frozen,
               "modules": {}}
    for m in MODULES:
        results["modules"][m["name"]] = check_module(m, rundir, tools,
                                                     frozen, log)

    # Drift proof: frozen inputs byte-identical after the run.
    drift = []
    for m in MODULES:
        hp = os.path.join(REPO, m["header"])
        if os.path.isfile(hp) and sha256(hp) != frozen.get(m["header"]):
            drift.append(m["header"])
        for src in m["impl"]:
            p = os.path.join(REPO, src)
            if os.path.isfile(p) and sha256(p) != frozen.get(src):
                drift.append(src)
    results["drift"] = drift
    log.write("frozen source drift: %s\n" % (drift if drift else "none"))

    fails = [n for n, r in results["modules"].items()
             if r["status"] == "FAIL"]
    results["overall"] = "FAIL" if fails or drift else "PASS"
    with open(results_path, "w", encoding="utf-8") as f:
        json.dump(results, f, indent=2, sort_keys=True)
    log.write("overall: %s\nresults: %s\n"
              % (results["overall"], results_path))
    log.close()

    # Human summary to stdout.
    print("run dir: %s" % rundir)
    for name, r in results["modules"].items():
        det = []
        for c in r["checks"]:
            det.append("%s/%s=%s%s" % (c["lang"], c["compiler"],
                                       c["status"],
                                       "(%s)" % c["stage"]
                                       if c.get("stage") else ""))
        line = "%-15s %-5s externC=%-5s %s" % (
            name, r["status"], r.get("extern_c_stated", "-"),
            " ".join(det) if det else r.get("reason", ""))
        print(line)
        for c in r["checks"]:
            if "FAIL" in c["status"]:
                print("  %s detail (%s %s%s):\n%s"
                      % (c["status"], c["lang"], c["compiler"],
                         " " + c["stage"] if c.get("stage") else "",
                         c.get("output_tail") or c.get("reason", "")))
    print("frozen source drift: %s" % (drift if drift else "none"))
    print("overall: %s" % results["overall"])
    return 0 if results["overall"] == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
