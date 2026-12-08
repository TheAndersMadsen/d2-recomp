#!/usr/bin/env python3
"""Run the authored real-module composition in GCC, Clang, Clang ASan/UBSan.
Requires installed compilers, pkg-config and SDL3; missing dependencies FAIL.
No assets, hardware backend, aggregate build, install or guest execution.
Sequential nice-10 builds; freezes inputs into a unique lane-owned directory.
"""
import hashlib
import json
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
TEST = "tests/astra_wave48/game_media_session_test.c"
SOURCES = [
    'platform/apple/apple_session.c',
    'platform/apple/apple_audio.c',
    'platform/apple/apple_lifecycle.c',
    'platform/apple/apple_user32_input.c',
    'platform/apple/apple_controls.c',
    'platform/host/sdl_audio.c',
    'platform/host/game_session.c',
    'platform/host/user32_host_input.c',
    'platform/host/sdl_input.c',
    'runtime/src/dsound_adapters.c',
    'runtime/src/mixer.c',
    'runtime/src/winshim.c',
    'runtime/src/dispatch.c',
    'runtime/src/cpu.c',
    'runtime/src/pe_image.c',
    'runtime/src/address_space.c',
    'runtime/src/user32shim.c',
    'runtime/src/palette.c',
    'platform/host/game_runtime.c',
    'platform/host/game_runtime_session.c',
    'platform/host/game_audio_binding.c',
    'runtime/src/kernel32_memory_adapters.c',
    'runtime/src/kernel32_process_adapters.c',
    'runtime/src/kernel32_files_adapters.c',
    'runtime/src/kernel32_sync_adapters.c',
    'runtime/src/kernel32_text_adapters.c',
    'runtime/src/advapi_adapters.c',
    'runtime/src/user32_adapters.c',
    'runtime/src/gdi32_adapters.c',
    'runtime/src/misc_adapters.c',
    'runtime/src/kernel32_rsrc_adapters.c',
    'runtime/src/audio_stub_adapters.c',
    'runtime/src/import_gap_adapters.c',
    'runtime/src/kernel32_boot_adapters.c',
    'runtime/src/socket_stub_adapters.c',
    'runtime/src/winsock_adapters.c',
    'platform/host/game_media_session.c',
]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parent = ROOT / "build/w48-audio-compose"
    parent.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix="verify-", dir=parent))
    print("RUN=" + str(run), flush=True)
    paths = {Path(TEST), *(Path(p) for p in SOURCES),
             Path("tests/astra_wave48/game_media_session_recipe.py")}
    for directory in ("runtime/include", "platform/host", "platform/apple"):
        paths.update(p.relative_to(ROOT) for p in (ROOT / directory).rglob("*.h"))
    manifest = {}
    for path in sorted(paths):
        data = (ROOT / path).read_bytes()
        manifest[str(path)] = hashlib.sha256(data).hexdigest()
        copy = run / "source" / path
        copy.parent.mkdir(parents=True, exist_ok=True)
        copy.write_bytes(data)
    (run / "inputs.json").write_text(json.dumps(manifest, indent=2) + "\n")
    pkg = shlex.split(subprocess.check_output(
        ["pkg-config", "--cflags", "--libs", "sdl3"], text=True))
    lanes = [("gcc", "gcc", []), ("clang", "clang", []),
             ("asan-ubsan", "clang", ["-fsanitize=address,undefined",
              "-fno-sanitize-recover=all", "-fno-omit-frame-pointer"])]
    for lane, compiler, extra in lanes:
        command = ["nice", "-n", "10", compiler, "-std=c11", "-O1", "-g",
                   "-Wall", "-Wextra", "-Werror", "-fno-strict-aliasing", *extra,
                   "-Iruntime/include", "-Iplatform/host", "-Iplatform/apple",
                   TEST, *SOURCES, *pkg,
                   "-Wl,--wrap=pthread_create,--wrap=d2r_mem_unmap,"
                   "--wrap=d2r_game_audio_try_close,--wrap=d2r_register_shim_ordinal,"
                   "--wrap=d2r_register_shim_ordinal_ex,"
                   "--wrap=d2r_dispatch_add_image",
                   "-pthread", "-lm", "-o", str(run / lane)]
        (run / (lane + "-command.json")).write_text(json.dumps(command, indent=2) + "\n")
        compiled = subprocess.run(command, cwd=run / "source", timeout=180,
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        (run / (lane + "-compile.log")).write_text(compiled.stdout)
        if compiled.returncode:
            print(compiled.stdout, flush=True)
            raise SystemExit(compiled.returncode)
        env = dict(os.environ, ASAN_OPTIONS="detect_leaks=1:halt_on_error=1",
                   UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1")
        result = subprocess.run(["nice", "-n", "10", str(run / lane)],
                                cwd=run, env=env, timeout=25,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        (run / (lane + ".log")).write_text(result.stdout)
        print(lane + ":\n" + result.stdout, flush=True)
        if result.returncode:
            raise SystemExit(result.returncode)
    drift = [p for p, h in manifest.items() if digest(ROOT / p) != h]
    (run / "drift.json").write_text(json.dumps(drift) + "\n")
    print("LIVE_DRIFT=" + json.dumps(drift), flush=True)
    outputs = {p.name: digest(p) for p in run.iterdir() if p.is_file()}
    (run / "outputs.json").write_text(json.dumps(outputs, indent=2) + "\n")
    if drift:
        raise SystemExit("Inputs changed during verification; repeat on a stable snapshot")


if __name__ == "__main__":
    main()
