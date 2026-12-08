#!/usr/bin/env python3
"""Build native synthetic guest audio proof into a unique private output dir."""
from __future__ import annotations
import argparse
import hashlib
import json
import os
from pathlib import Path
import shlex
import struct
import subprocess
import tempfile
import wave

ROOT = Path(__file__).resolve().parents[2]
SOURCES = ["tests/astra_wave10/audio_adapter_test.c"] + [
    f"runtime/src/{name}.c" for name in
    ("dsound_adapters", "mixer", "winshim", "dispatch", "cpu", "pe_image", "address_space")
]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
    parser.add_argument("--sanitize", action="store_true")
    parser.add_argument("--opt", choices=("0", "1", "2"),
                        help="optimization; default O0 like Makefile, O1 with sanitizers")
    parser.add_argument("--sdl", action="store_true")
    parser.add_argument("--sdl-source", default="platform/host/sdl_audio.c")
    args = parser.parse_args()
    base = ROOT / "build/w12-audio"
    base.mkdir(parents=True, exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix="verify-", dir=base))
    binary, proof = out / "audio_test", out / "guest-pcm.wav"
    command = ["nice", "-n", "10"] + shlex.split(args.cc) + [
        "-std=c11", "-O" + (args.opt or ("1" if args.sanitize else "0")),
        "-g", "-Wall", "-Wextra", "-Werror",
        "-fno-strict-aliasing", "-Iruntime/include", "-Iplatform/host",
    ]
    if args.sanitize:
        command += ["-fno-omit-frame-pointer", "-fsanitize=address,undefined",
                    "-fno-sanitize-recover=all"]
    sources = SOURCES.copy()
    libs = ["-pthread", "-lm"]
    if args.sdl:
        if not (ROOT / args.sdl_source).is_file():
            parser.error(f"SDL backend unavailable: {args.sdl_source}")
        sources.append(args.sdl_source)
        command += ["-DD2R_AUDIO_TEST_SDL"]
        command += shlex.split(subprocess.check_output(
            ["pkg-config", "--cflags", "sdl3"], text=True))
        libs += shlex.split(subprocess.check_output(
            ["pkg-config", "--libs", "sdl3"], text=True))
    # Freeze all project compilation inputs so peer edits cannot mix revisions.
    frozen = out / "source"
    inputs = {ROOT / name for name in sources}
    inputs.update((ROOT / "runtime/include").rglob("*.h"))
    inputs.update((ROOT / "platform/host").glob("*.h"))
    hashes = {}
    for src in sorted(inputs):
        rel = src.relative_to(ROOT)
        dst = frozen / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        data = src.read_bytes()
        dst.write_bytes(data)
        hashes[str(rel)] = hashlib.sha256(data).hexdigest()
    (out / "inputs.json").write_text(json.dumps(hashes, indent=2) + "\n")
    command += ["-o", str(binary)] + sources + libs
    (out / "compile.txt").write_text(shlex.join(command) + "\n")
    print(f"OUTPUT: {out.relative_to(ROOT)}", flush=True)
    try:
        subprocess.run(command, cwd=frozen, check=True)
    finally:
        drift = [name for name, digest in hashes.items()
                 if not (ROOT / name).is_file() or
                 hashlib.sha256((ROOT / name).read_bytes()).hexdigest() != digest]
        (out / "drift.json").write_text(json.dumps(drift, indent=2) + "\n")
        print(f"Source hash drift: {len(drift)} files", flush=True)
        for name in drift:
            print(f"  DRIFT: {name}", flush=True)
    env = dict(os.environ, ASAN_OPTIONS="detect_leaks=1:halt_on_error=1",
               UBSAN_OPTIONS="halt_on_error=1", SDL_AUDIO_DRIVER="dummy")
    result = subprocess.run(["nice", "-n", "10", str(binary), str(proof)],
                            cwd=ROOT, env=env, text=True, capture_output=True, timeout=30)
    (out / "test.log").write_text(result.stdout + result.stderr)
    print(result.stdout, end="")
    print(result.stderr, end="")
    result.check_returncode()
    with wave.open(str(proof), "rb") as wav:
        assert (wav.getnchannels(), wav.getsampwidth(), wav.getframerate(),
                wav.getnframes()) == (2, 2, 48000, 4800)
        samples = struct.unpack("<9600h", wav.readframes(4800))
    expected = tuple(4096 if (i // 2) % 48 < 24 else -4096 for i in range(9600))
    assert samples == expected, "WAV PCM differs from guest-written square wave"
    print("WAV proof: PASS (4800 stereo frames; every PCM sample exact)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
