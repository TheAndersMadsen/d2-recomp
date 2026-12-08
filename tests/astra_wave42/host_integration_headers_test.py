#!/usr/bin/env python3
"""w42-new-host-headers: bounded standalone compile/link smoke for the three
newly completed host integration headers (cine_graphics_lock.h,
cine_packed_present.h, game_runtime_session.h).

Scope is exactly the three headers named in the wave-42 brief -- NOT the
published public surface at large (that stays with w39-provider-headers, whose
finished runner tests/astra_wave21/public_header_verify.py this follows as a
read-only pattern; nothing there is imported, edited or re-run). No
source/header behaviour edits are made or needed here: issues, if any, are
reported, never patched.

Per module (all REQUIRED, no optional modules, fail closed):
  1. standalone include probe in C11 (gcc AND clang, -std=c11 -Wall -Wextra
     -Werror): the authored TU includes ONLY the target header, references
     every published function declaration by address and the published
     types/macros, so a missing/renamed declaration fails the compile.
  2. the same probe in C++17 (g++ AND clang++, -std=c++17 -Wall -Wextra
     -Werror). All three headers state the extern "C" contract themselves;
     the header text is checked for the stated guard (a guard added or
     removed by surprise is a contract mismatch -> FAIL).
  3. REAL C-OBJECT LINK: the module's actual implementation closure (derived
     this wave from nm on the compiled objects, exact lists in
     docs/fleet/HOST_INTEGRATION_HEADERS.md) is compiled to objects with gcc
     and linked into a C++17 caller main (g++ AND clang++) which is EXECUTED.
     The address-of references prove every published symbol resolves
     unmangled through the extern "C" contract; the executed paths are the
     documented no-input/NULL-rejection contracts only. No arena is created,
     no guest byte is touched, no session is started, nothing is booted, no
     real game media is read.

Explicit dependencies (logged per run, fail closed):
  - pkg-config sdl3 for the game_runtime_session closure (inherited from the
    apple_session/game_session implementation set; absence fails the link
    stage truthfully, never a silent skip).
  - -pthread for the cine_graphics_lock and game_runtime_session closures;
    -lm for game_runtime_session. cine_packed_present needs no extra libs.
  - per-module implementation source lists with sha256 prefixes are written
    to results.json and the run log.

Run mechanics: every compiler/link/run invocation goes through
nice -n 10 and is strictly SERIAL (one compiler at a time, no -j, no
aggregate build, no global matrix). Each run authors its TUs into a unique
build/w42-new-host-headers/run-<time>-<pid>-<rand>/ directory (probes,
impl objects, link mains, binaries, verify.log, results.json). Headers and
implementation sources are hashed before the run and re-hashed after; any
change is reported as drift and fails the run.

Exit 0 iff every module passes C11 (both compilers), the contract-stated
C++17 probes (both compilers), the C++->C link and execution (both
compilers), and the frozen drift set is empty. A missing compiler or
unresolvable sdl3 makes the affected stage/module FAIL or SKIP-with-exit-1
truthfully; nothing degrades to a silent pass.

Python stdlib only. No installs, no git writes, no Blizzard bytes, no
shared outputs, no boot.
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
OUTBASE = os.path.join(REPO, "build", "w42-new-host-headers")

CFLAGS = ["-std=c11", "-Wall", "-Wextra", "-Werror"]
CXXFLAGS = ["-std=c++17", "-Wall", "-Wextra", "-Werror"]
NICE = ["nice", "-n", "10"]

INC_RUNTIME = os.path.join(REPO, "runtime", "include")
INC_HOST = os.path.join(REPO, "platform", "host")
INC_APPLE = os.path.join(REPO, "platform", "apple")

# Explicit external dependency of the game_runtime_session closure (its
# apple_session/game_session/sdl_input implementation set). Resolved via
# pkg-config and logged; absence fails the affected stage truthfully.
PKG_SDL3 = "sdl3"


def inc_flags(includes):
    out = []
    for d in includes:
        out += ["-I" + d]
    return out


# name, header (repo-relative), probe include line (as an includer resolves
# it through the module's -I dirs), probe include dirs, extern "C" expected,
# implementation closure (actual undefined-symbol providers, derived from nm
# on the compiled objects this wave), impl include dirs, impl cflags,
# link libs.
MODULES = [
    {
        # graphics-lock wrapper over the w38 surface owner + w39 provider
        # bridge. nm: d2r_cine_surface_owner_* (cine_surface_owner.c),
        # d2r_cine_surface_provider_bridge_services
        # (cine_surface_provider_bridge.c), d2r_mem_can_access /
        # d2r_mem_host_ptr (address_space.c). The w39-proven
        # cine_surface_owner closure (owner + address_space) plus the bridge.
        "name": "cine_graphics_lock",
        "header": "platform/host/cine_graphics_lock.h",
        "probe_include": '#include "cine_graphics_lock.h"\n',
        "includes": [INC_RUNTIME, INC_HOST],
        "expect_externc": True,
        "impl": ["platform/host/cine_graphics_lock.c",
                 "platform/host/cine_surface_owner.c",
                 "platform/host/cine_surface_provider_bridge.c",
                 "runtime/src/address_space.c"],
        "impl_includes": [INC_RUNTIME, INC_HOST],
        "impl_cflags": ["-pthread"],
        "link_libs": ["-pthread"],
    },
    {
        # packed-present host adapter over the video backend table. nm: only
        # d2r_mem_can_access / d2r_mem_host_ptr beyond libc (d2r_rgba_pack is
        # a static inline in d2r/video_driver.h). d2r_video_backend is
        # completed inside video_driver.h, so no backend object is needed:
        # the adapter stores a copy of the caller's table.
        "name": "cine_packed_present",
        "header": "platform/host/cine_packed_present.h",
        "probe_include": '#include "cine_packed_present.h"\n',
        "includes": [INC_RUNTIME, INC_HOST],
        "expect_externc": True,
        "impl": ["platform/host/cine_packed_present.c",
                 "runtime/src/address_space.c"],
        "impl_includes": [INC_RUNTIME, INC_HOST],
        "impl_cflags": [],
        "link_libs": [],
    },
    {
        # teardown composition over the w39 game_runtime + apple_session
        # APIs. nm on game_runtime_session.o: d2r_game_runtime_{quiesce,
        # inspect, retire, destroy} (game_runtime.c) and
        # d2r_apple_session_{set_completion_fence, poll_completion,
        # try_join, destroy} (apple_session.c). game_runtime.c closure =
        # the exact GAME_RUNTIME_CORE_SRC + GAME_RUNTIME_ADAPTERS_SRC set
        # the Makefile proves (dispatch/cpu/address_space/pe_image/winshim/
        # user32shim + all fourteen registrar adapters; d2r_register_shim
        # lives in dispatch.c, d2r_trap in cpu.c). apple_session.c closure
        # = the w39-provider-headers-proven 15-source set (sdl3 via
        # pkg-config, logged). Linker wraps are NOT needed: no registration
        # fixture is linked, only real implementations.
        "name": "game_runtime_session",
        "header": "platform/host/game_runtime_session.h",
        "probe_include": '#include "game_runtime_session.h"\n',
        "includes": [INC_RUNTIME, INC_HOST, INC_APPLE],
        "expect_externc": True,
        "impl": ["platform/host/game_runtime_session.c",
                 "platform/host/game_runtime.c",
                 "platform/apple/apple_session.c",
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
                 "runtime/src/pe_image.c",
                 "runtime/src/kernel32_memory_adapters.c",
                 "runtime/src/kernel32_process_adapters.c",
                 "runtime/src/kernel32_files_adapters.c",
                 "runtime/src/kernel32_sync_adapters.c",
                 "runtime/src/kernel32_text_adapters.c",
                 "runtime/src/kernel32_rsrc_adapters.c",
                 "runtime/src/advapi_adapters.c",
                 "runtime/src/user32_adapters.c",
                 "runtime/src/gdi32_adapters.c",
                 "runtime/src/misc_adapters.c",
                 "runtime/src/audio_stub_adapters.c",
                 "runtime/src/import_gap_adapters.c",
                 "runtime/src/kernel32_boot_adapters.c",
                 "runtime/src/socket_stub_adapters.c",
                 "runtime/src/winsock_adapters.c"],
        "impl_includes": [INC_RUNTIME, INC_HOST, INC_APPLE],
        "impl_cflags": ["pkg:sdl3"],
        "link_libs": ["pkg:sdl3", "-pthread", "-lm"],
    },
]

# Authored probe bodies (after the opening brace): every published function
# declaration is referenced by address; published types/macros are used.
# The TU includes ONLY the target header -- that is the standalone claim.
PROBES = {
    "cine_graphics_lock": r"""
    d2r_cine_graphics *g = (d2r_cine_graphics *)0;
    d2r_memory *mem = (d2r_memory *)0;
    pthread_mutex_t *gate = (pthread_mutex_t *)0;
    d2r_cine_surface_spec spec;
    spec.base = 0; spec.capacity = 0; spec.width = 0; spec.height = 0;
    spec.pitch = 0; spec.format = 0; spec.orientation = 0;
    spec.dimension_mode = 0;
    void *ctx = (void *)0;
    int (*clock_fn)(void *, uint64_t *) = (int (*)(void *, uint64_t *))0;
    d2r_cine_playback_services sv = d2r_cine_graphics_services(g);
    PROBE(&d2r_cine_graphics_create);
    PROBE(&d2r_cine_graphics_lock_publish);
    PROBE(&d2r_cine_graphics_unlock);
    PROBE(&d2r_cine_graphics_release);
    PROBE(&d2r_cine_graphics_resize);
    PROBE(&d2r_cine_graphics_services);
    PROBE(&d2r_cine_graphics_close);
    PROBE(&d2r_cine_graphics_destroy);
    (void)mem; (void)gate; (void)spec; (void)ctx; (void)clock_fn;
    return (int)(sizeof(d2r_cine_surface_spec)
               + sizeof(d2r_cine_playback_services)
               + sizeof(sv.context) + sizeof(sv.monotonic_ns)
               + sizeof(sv.with_surface));
""",
    "cine_packed_present": r"""
    d2r_cine_packed_present *p = (d2r_cine_packed_present *)0;
    d2r_video_backend backend;
    backend.name = "w42-probe";
    backend.ctx = (void *)0;
    backend.create_surface = (int (*)(void *, uint32_t, uint32_t))0;
    backend.destroy_surface = (void (*)(void *, int))0;
    backend.set_palette = (void (*)(void *, const d2r_palette *))0;
    backend.upload_indices = (void (*)(void *, int, const uint32_t *,
                                       uint32_t, const d2r_rect *))0;
    backend.present = (void (*)(void *, int))0;
    d2r_cine_playback_services sv;
    sv.context = (void *)0;
    sv.monotonic_ns = (int (*)(void *, uint64_t *))0;
    sv.with_surface = (int (*)(void *, d2r_memory *, uint32_t, int32_t,
                               d2r_cine_surface_use, void *))0;
    PROBE(&d2r_cine_packed_present_create);
    PROBE(&d2r_cine_packed_present_resize);
    PROBE(&d2r_cine_packed_present_draw);
    PROBE(&d2r_cine_packed_present_destroy);
    (void)p; (void)backend; (void)sv;
    return (int)(sizeof(d2r_video_backend)
               + sizeof(d2r_cine_playback_services)
               + (int)D2R_CINE_PRESENT_MODE_A
               + (int)D2R_CINE_PRESENT_BGR0
               + (int)D2R_CINE_PRESENT_RGB0);
""",
    "game_runtime_session": r"""
    d2r_game_runtime_session *o = (d2r_game_runtime_session *)0;
    d2r_game_runtime *rt = (d2r_game_runtime *)0;
    d2r_apple_session *ss = (d2r_apple_session *)0;
    d2r_game_runtime_session_hooks hooks;
    hooks.fence_producers = (d2r_game_runtime_session_step)0;
    hooks.release_media = (d2r_game_runtime_session_step)0;
    hooks.release_resources = (d2r_game_runtime_session_step)0;
    hooks.user = (void *)0;
    d2r_apple_completion_status st = D2R_APPLE_COMPLETION_PENDING;
    PROBE(&d2r_game_runtime_session_adopt);
    PROBE(&d2r_game_runtime_session_borrow);
    PROBE(&d2r_game_runtime_session_poll);
    PROBE(&d2r_game_runtime_session_abort_unstarted);
    PROBE(&d2r_game_runtime_session_destroy);
    (void)o; (void)rt; (void)ss; (void)hooks; (void)st;
    return (int)(sizeof(d2r_game_runtime_session_hooks)
               + sizeof(d2r_game_runtime_session_step));
""",
}

PROBE_HARNESS = """\
#define PROBE(p) ((void)(p))
int probe_%(tag)s(void) {
%(body)s
}
"""

# extern "C" link-check mains: address-of references prove every published
# symbol resolves unmangled; executed calls are the documented no-input /
# NULL-rejection paths only (verified against the implementations this wave:
# create rejections happen before any owner/gate/backend touch; poll/abort on
# a NULL owner report through err and return -1; destroy(NULL-ptr)=0 and
# destroy(&NULL)=1 are the documented idempotent forms).
LINK_MAINS = {
    "cine_graphics_lock": r"""
/* C++ caller references every published graphics-lock symbol by address
 * (mangling proof) and runs documented no-input paths only: create rejects
 * a NULL spec / NULL clock before touching the gate or arena; every other
 * call rejects a NULL handle (-1) or is a documented success no-op
 * (destroy(NULL)=0); services(NULL) returns the all-zero table per the
 * bridge contract. No arena exists, no gate is locked, no callback runs. */
#include "cine_graphics_lock.h"
#include <cstdio>

int main() {
    (void)&d2r_cine_graphics_create;
    (void)&d2r_cine_graphics_lock_publish;
    (void)&d2r_cine_graphics_unlock;
    (void)&d2r_cine_graphics_release;
    (void)&d2r_cine_graphics_resize;
    (void)&d2r_cine_graphics_services;
    (void)&d2r_cine_graphics_close;
    (void)&d2r_cine_graphics_destroy;

    d2r_cine_surface_spec spec = {};
    d2r_cine_graphics *g = d2r_cine_graphics_create(
        (d2r_memory *)0, (const void *)0, (pthread_mutex_t *)0,
        (const d2r_cine_surface_spec *)0, (void *)0,
        (int (*)(void *, uint64_t *))0);
    std::printf("create(NULL spec)=%d\n", g != (d2r_cine_graphics *)0);
    if (g != (d2r_cine_graphics *)0) return 2;
    g = d2r_cine_graphics_create((d2r_memory *)0, (const void *)0,
        (pthread_mutex_t *)0, &spec, (void *)0,
        (int (*)(void *, uint64_t *))0);
    std::printf("create(NULL clock)=%d\n", g != (d2r_cine_graphics *)0);
    if (g != (d2r_cine_graphics *)0) return 2;

    if (d2r_cine_graphics_lock_publish((d2r_cine_graphics *)0,
        (const void *)0, 0u) != -1) return 2;
    if (d2r_cine_graphics_unlock((d2r_cine_graphics *)0,
        (const void *)0) != -1) return 2;
    if (d2r_cine_graphics_release((d2r_cine_graphics *)0) != -1) return 2;
    if (d2r_cine_graphics_resize((d2r_cine_graphics *)0, &spec) != -1)
        return 2;
    d2r_cine_playback_services sv = d2r_cine_graphics_services(
        (d2r_cine_graphics *)0);
    std::printf("services(NULL) zeroed=%d\n",
                sv.context == (void *)0
                && sv.monotonic_ns == (int (*)(void *, uint64_t *))0
                && sv.with_surface == (int (*)(void *, d2r_memory *,
                    uint32_t, int32_t, d2r_cine_surface_use, void *))0);
    if (sv.context != (void *)0) return 2;
    if (d2r_cine_graphics_close((d2r_cine_graphics *)0) != -1) return 2;
    if (d2r_cine_graphics_destroy((d2r_cine_graphics *)0) != 0) return 2;
    std::printf("graphics lock no-input contract paths ok\n");
    return 0;
}
""",
    "cine_packed_present": r"""
/* C++ caller references every published packed-present symbol by address
 * (mangling proof) and runs documented no-input paths only: create rejects
 * a non-Mode-A request, a NULL backend and a backend missing any required
 * hook (all four hooks checked by the implementation); resize/draw reject
 * a NULL handle (-1); destroy(NULL) is a no-op. No backend hook is ever
 * invoked (the authored table is never completed), no arena exists. */
#include "cine_packed_present.h"
#include <cstdio>

int main() {
    (void)&d2r_cine_packed_present_create;
    (void)&d2r_cine_packed_present_resize;
    (void)&d2r_cine_packed_present_draw;
    (void)&d2r_cine_packed_present_destroy;

    d2r_cine_packed_present *p = d2r_cine_packed_present_create(
        (const d2r_video_backend *)0, 0u);
    std::printf("create(mode 0)=%d\n", p != (d2r_cine_packed_present *)0);
    if (p != (d2r_cine_packed_present *)0) return 2;
    p = d2r_cine_packed_present_create((const d2r_video_backend *)0,
                                       D2R_CINE_PRESENT_MODE_A);
    std::printf("create(NULL backend)=%d\n",
                p != (d2r_cine_packed_present *)0);
    if (p != (d2r_cine_packed_present *)0) return 2;
    d2r_video_backend partial = {};
    partial.name = "w42-new-host-headers";
    p = d2r_cine_packed_present_create(&partial, D2R_CINE_PRESENT_MODE_A);
    std::printf("create(hooks missing)=%d\n",
                p != (d2r_cine_packed_present *)0);
    if (p != (d2r_cine_packed_present *)0) return 2;

    if (d2r_cine_packed_present_resize((d2r_cine_packed_present *)0,
        4u, 4u) != -1) return 2;
    if (d2r_cine_packed_present_draw((d2r_cine_packed_present *)0,
        (const d2r_cine_playback_services *)0, (d2r_memory *)0,
        0u, 0, 0u) != -1) return 2;
    d2r_cine_packed_present_destroy((d2r_cine_packed_present *)0);
    std::printf("packed present no-input contract paths ok\n");
    return 0;
}
""",
    "game_runtime_session": r"""
/* C++ caller references every published session symbol by address
 * (mangling proof) and runs documented no-input paths only: adopt rejects
 * NULL handle slots and NULL/missing REQUIRED hooks (no runtime or session
 * exists anywhere here, so no fence is installed and nothing is joined);
 * borrow(NULL) is NULL; poll/abort on a NULL owner report through err and
 * return -1; destroy(NULL-ptr)=0 and destroy(&NULL)=1 are the documented
 * idempotent forms. No session is started, no producer runs, no boot. */
#include "game_runtime_session.h"
#include <cstdio>

int main() {
    (void)&d2r_game_runtime_session_adopt;
    (void)&d2r_game_runtime_session_borrow;
    (void)&d2r_game_runtime_session_poll;
    (void)&d2r_game_runtime_session_abort_unstarted;
    (void)&d2r_game_runtime_session_destroy;

    d2r_game_runtime *rt = (d2r_game_runtime *)0;
    d2r_apple_session *ss = (d2r_apple_session *)0;
    d2r_game_runtime_session *o = d2r_game_runtime_session_adopt(
        (d2r_game_runtime **)0, (d2r_apple_session **)0,
        (const d2r_game_runtime_session_hooks *)0);
    std::printf("adopt(NULL, NULL, NULL)=%d\n",
                o != (d2r_game_runtime_session *)0);
    if (o != (d2r_game_runtime_session *)0) return 2;
    o = d2r_game_runtime_session_adopt(&rt, &ss,
        (const d2r_game_runtime_session_hooks *)0);
    std::printf("adopt(NULL runtime, NULL hooks)=%d\n",
                o != (d2r_game_runtime_session *)0);
    if (o != (d2r_game_runtime_session *)0) return 2;
    d2r_game_runtime_session_hooks hooks = {};
    o = d2r_game_runtime_session_adopt(&rt, &ss, &hooks);
    std::printf("adopt(NULL runtime, hooks missing)=%d\n",
                o != (d2r_game_runtime_session *)0);
    if (o != (d2r_game_runtime_session *)0) return 2;

    if (d2r_game_runtime_session_borrow(
        (d2r_game_runtime_session *)0) != (d2r_apple_session *)0) return 2;

    char err[128] = { 0 };
    int rc = d2r_game_runtime_session_poll(
        (d2r_game_runtime_session *)0, (int *)0, err, sizeof err);
    std::printf("poll(NULL)=%d err-set=%d\n", rc, err[0] != '\0');
    if (rc != -1 || err[0] == '\0') return 2;
    err[0] = '~';
    rc = d2r_game_runtime_session_abort_unstarted(
        (d2r_game_runtime_session *)0, err, sizeof err);
    std::printf("abort_unstarted(NULL)=%d err-set=%d\n", rc,
                err[0] != '\0');
    if (rc != -1 || err[0] == '\0') return 2;

    if (d2r_game_runtime_session_destroy(
        (d2r_game_runtime_session **)0) != 0) return 2;
    d2r_game_runtime_session *own = (d2r_game_runtime_session *)0;
    if (d2r_game_runtime_session_destroy(&own) != 1) return 2;
    std::printf("game runtime session no-input contract paths ok\n");
    return 0;
}
""",
}


class Run:
    """Serial, logged, nice -n 10 command runner with a unique run dir."""

    def __init__(self, log_path):
        tag = "".join(random.choice(string.ascii_lowercase) for _ in range(6))
        self.dir = os.path.join(
            OUTBASE, "run-%d-%d-%s" % (int(time.time()), os.getpid(), tag))
        os.makedirs(self.dir)
        self.log_path = log_path
        self.failures = []

    def log(self, text):
        with open(self.log_path, "a") as f:
            f.write(text.rstrip("\n") + "\n")

    def run(self, argv, cwd=None, env=None, check=True, stage="", path=""):
        """Run ONE command to completion (serial; never concurrent)."""
        argv = NICE + argv
        self.log("$ cd %s && %s" % (cwd or REPO, " ".join(argv)))
        proc = subprocess.run(argv, cwd=cwd or REPO, env=env,
                              stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, text=True)
        if proc.stdout:
            self.log(proc.stdout.rstrip("\n"))
        status = "ok" if proc.returncode == 0 else \
            "FAIL(rc=%d)" % proc.returncode
        self.log("[%s] %s -> %s\n" % (stage, path, status))
        if check and proc.returncode != 0:
            self.failures.append("%s: %s" % (stage, path))
        return proc


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 16), b""):
            h.update(chunk)
    return h.hexdigest()


def resolve_pkg(pkg, run, results):
    """Resolve an explicit pkg-config dependency; ([], []) on absence."""
    pc = os.path.join(os.path.dirname(sys.executable) or "/usr/bin",
                      "pkg-config")
    if not os.path.isfile(pc):
        pc = "pkg-config"
    cflags = libs = None
    proc = run.run([pc, "--cflags", pkg], check=False, stage="pkg-config",
                   path=pkg)
    if proc.returncode == 0:
        cflags = proc.stdout.strip()
        proc = run.run([pc, "--libs", pkg], check=False,
                       stage="pkg-config", path=pkg)
        if proc.returncode == 0:
            libs = proc.stdout.strip()
    results["pkg"][pkg] = {"cflags": cflags, "libs": libs}
    if cflags is None or libs is None:
        run.log("pkg-config: %s UNRESOLVED (explicit dependency; the stages "
                "needing it fail truthfully)" % pkg)
        return [], []
    run.log("pkg-config: %s cflags='%s' libs='%s'" % (pkg, cflags, libs))
    return cflags.split(), libs.split()


def expand_libs(libs, pkg_flags, pkg_cflags, link):
    """pkg:sdl3 -> cflags-only for -c compiles, full flags for links."""
    out = []
    for lib in libs:
        if lib == "pkg:sdl3":
            out += (pkg_flags if link else pkg_cflags)
        else:
            out.append(lib)
    return out


def detect_externc(header_path):
    with open(header_path, "r") as f:
        return 'extern "C"' in f.read()


def verify_module(mod, tools, pkg_cflags, pkg_libs, run):
    """Verify one module through all stages; returns its result dict."""
    name = mod["name"]
    res = {"module": name, "stages": {}, "impl": {}}
    header = os.path.join(REPO, mod["header"])
    incs = inc_flags(mod["includes"])

    # Stage: header presence (fail closed; no optional modules here).
    if not os.path.isfile(header):
        res["stages"]["header"] = "FAIL(header absent)"
        return res
    res["header_sha256"] = sha256(header)[:8]
    res["stages"]["header"] = "PASS"

    # Stage: stated extern "C" contract must match expectations.
    stated = detect_externc(header)
    if stated != mod["expect_externc"]:
        res["stages"]["contract"] = \
            "FAIL(extern \"C\" %s, expected %s)" % (stated, mod["expect_externc"])
        return res
    res["stages"]["contract"] = "PASS(extern \"C\" stated)"

    # Stage: C11 probes, then C++17 probes (one compiler at a time).
    for lang, flags, compilers in (("C11", CFLAGS, [("gcc", tools["gcc"]),
                                                    ("clang", tools["clang"])]),
                                   ("C++17", CXXFLAGS,
                                    [("g++", tools["g++"]),
                                     ("clang++", tools["clang++"])])):
        for cc_name, cc in compilers:
            stage = "probe %s/%s" % (lang, cc_name)
            if cc is None:
                res["stages"][stage] = "SKIP(compiler unavailable)"
                continue
            tag = "%s_%s_%s" % (name, lang.replace("+", "p"),
                                cc_name.replace("+", "p"))
            tu = os.path.join(run.dir, tag + (".c" if lang == "C11"
                                              else ".cpp"))
            with open(tu, "w") as f:
                f.write(mod["probe_include"])
                f.write(PROBE_HARNESS % {"tag": tag,
                                         "body": PROBES[name]})
            proc = run.run([cc] + flags + incs + ["-c", tu, "-o",
                                                  tu + ".o"],
                           stage=stage, path=mod["header"])
            res["stages"][stage] = "PASS" if proc.returncode == 0 else \
                "FAIL(compile)"

    # Stage: real C-object link. Implementation objects via gcc, linked into
    # C++17 caller mains (g++, clang++) which are then executed.
    objs = []
    impl_ok = True
    for src_rel in mod["impl"]:
        src = os.path.join(REPO, src_rel)
        if not os.path.isfile(src):
            res["stages"]["impl"] = "FAIL(source absent: %s)" % src_rel
            return res
        res["impl"][src_rel] = sha256(src)[:8]
        obj = os.path.join(run.dir, "%s__%s.o" % (
            name, src_rel.replace("/", "_").replace(".c", "")))
        cflags = CFLAGS + inc_flags(mod["impl_includes"]) + \
            expand_libs(mod["impl_cflags"], pkg_flags=None,
                        pkg_cflags=pkg_cflags, link=False)
        proc = run.run(["gcc"] + cflags + ["-c", src, "-o", obj],
                       stage="impl gcc", path=src_rel)
        if proc.returncode != 0:
            res["stages"]["impl"] = "FAIL(compile impl)"
            return res
        objs.append(obj)
    res["stages"]["impl"] = "PASS(%d objects)" % len(objs)

    main_src = os.path.join(run.dir, name + "_main.cpp")
    with open(main_src, "w") as f:
        f.write(LINK_MAINS[name])
    for cc_name, cc in (("g++", tools["g++"]), ("clang++", tools["clang++"])):
        stage = "C++ link %s" % cc_name
        if cc is None:
            res["stages"][stage] = "SKIP(compiler unavailable)"
            continue
        main_obj = os.path.join(run.dir, "%s_main_%s.o" % (name, cc_name))
        proc = run.run([cc] + CXXFLAGS + incs + ["-c", main_src,
                                                 "-o", main_obj],
                       stage=stage + " compile", path=name + "_main.cpp")
        if proc.returncode != 0:
            res["stages"][stage] = "FAIL(main compile)"
            continue
        exe = os.path.join(run.dir, name + "_" + cc_name)
        proc = run.run([cc, main_obj] + objs
                       + expand_libs(mod["link_libs"], pkg_flags=pkg_libs,
                                     pkg_cflags=None, link=True)
                       + ["-o", exe],
                       stage=stage + " link", path=name)
        if proc.returncode != 0:
            res["stages"][stage] = "FAIL(link)"
            continue
        proc = run.run([exe], stage=stage + " run", path=exe)
        if proc.returncode != 0:
            res["stages"][stage] = "FAIL(run rc=%d)" % proc.returncode
            impl_ok = False
        else:
            res["stages"][stage] = "PASS(executed)"
    return res


def module_verdict(res):
    vals = list(res["stages"].values())
    if any(v.startswith("FAIL") for v in vals):
        return "FAIL"
    if any(v.startswith("SKIP") for v in vals):
        return "SKIP"
    return "PASS"


def main():
    os.makedirs(OUTBASE, exist_ok=True)
    log_path = os.path.join(OUTBASE, "last-verify.log")
    if os.path.exists(log_path):
        os.remove(log_path)
    run = Run(log_path)
    results = {
        "runner": "tests/astra_wave42/host_integration_headers_test.py",
        "scope": "cine_graphics_lock.h, cine_packed_present.h, "
                 "game_runtime_session.h (wave-42 new host headers only)",
        "run_dir": run.dir,
        "flags": {"C": " ".join(CFLAGS), "C++": " ".join(CXXFLAGS),
                  "serialization": "serial (one nice -n 10 compiler at a "
                                   "time)"},
        "pkg": {},
        "modules": [],
        "drift": [],
    }

    tools = {t: subprocess.run(["which", t], stdout=subprocess.PIPE,
                               text=True).stdout.strip() or None
             for t in ("gcc", "clang", "g++", "clang++")}
    for t, path in sorted(tools.items()):
        if path:
            ver = subprocess.run(NICE + [t, "--version"],
                                 stdout=subprocess.PIPE, text=True)
            results["tools"] = results.get("tools", {})
            results["tools"][t] = ver.stdout.splitlines()[0]
            run.log("tool %s: %s" % (t, results["tools"][t]))
        else:
            run.log("tool %s: UNAVAILABLE" % t)

    # Explicit external dependency (game_runtime_session closure): sdl3.
    pkg_cflags, pkg_libs = resolve_pkg(PKG_SDL3, run, results)
    if not pkg_cflags and not pkg_libs:
        run.failures.append("pkg-config: %s unresolved" % PKG_SDL3)

    # Freeze every input hash BEFORE the run (drift check).
    frozen = {}
    for mod in MODULES:
        frozen[mod["header"]] = sha256(os.path.join(REPO, mod["header"]))
        for src in mod["impl"]:
            frozen[src] = sha256(os.path.join(REPO, src))

    for mod in MODULES:
        run.log("=== module %s ===" % mod["name"])
        res = verify_module(mod, tools, pkg_cflags, pkg_libs, run)
        res["verdict"] = module_verdict(res)
        results["modules"].append(res)
        run.log("module %s -> %s" % (mod["name"], res["verdict"]))

    # Re-hash AFTER the run; any change is drift and fails the run.
    for path, digest in frozen.items():
        now = sha256(os.path.join(REPO, path))
        if now != digest:
            results["drift"].append(path)
            run.failures.append("drift: %s changed during the run" % path)
    results["drift"] = results["drift"] or "none"

    passed = all(m["verdict"] == "PASS" for m in results["modules"])
    results["overall"] = "PASS" if passed and not run.failures else "FAIL"
    results["failures"] = run.failures

    with open(os.path.join(run.dir, "results.json"), "w") as f:
        json.dump(results, f, indent=2)

    print("\n".join(summary_lines(results)))
    with open(log_path) as f:
        tail = f.read()
    (open(os.path.join(run.dir, "verify.log"), "w")).write(tail)
    print("run dir: %s" % run.dir)
    print("overall: %s  (exit %d)" % (results["overall"],
                                      0 if results["overall"] == "PASS"
                                      else 1))
    return 0 if results["overall"] == "PASS" else 1


def summary_lines(results):
    lines = ["wave-42 new host headers — standalone C11/C++17 include + "
             "real-C-object link smoke", ""]
    for m in results["modules"]:
        head = "%-22s %s  header=%s externC=stated" % (
            m["module"], m["verdict"], m.get("header_sha256", "-"))
        lines.append(head)
        for stage, val in m["stages"].items():
            lines.append("    %-26s %s" % (stage, val))
        lines.append("    impl closure: %d sources (%s)" % (
            len(m.get("impl", {})),
            ", ".join("%s %s" % (k.split("/")[-1], v)
                      for k, v in sorted(m.get("impl", {}).items()))))
        lines.append("")
    lines.append("pkg sdl3: %s" % results["pkg"].get("sdl3"))
    lines.append("frozen source drift: %s" % results["drift"])
    return lines


if __name__ == "__main__":
    sys.exit(main())
