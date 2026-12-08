"""Isolated GCC/Clang normal/sanitized cine lifecycle verification (w18-cine-check).

Independently verifies the terminal w12-cine lifecycle package in the current
tree (platform/host/cine.h, cine_ffmpeg.c, cine_test.c — read-only for this
agent) without touching the shared build or any cine source:

- Unique outputs: every run builds into its own fresh directory under
  `build/w18-cine-check/<run-id>/` (run id = UTC timestamp + pid + token).
  Concurrent fleet runs cannot race on shared artifacts.
- Frozen inputs: every consumed source is sha256-hashed before the builds and
  re-hashed after the runs; the run FAILS if anything changed underneath it.
  Hashes land in manifest.json, so drift versus the w12-cine recorded state
  is visible.
- Manifest: `manifest.json` in the run dir records compiler/FFmpeg/SDL3
  versions, exact command lines, per-step results with parsed summaries,
  binary hashes, distinctness checks, and an overall verdict. `latest.json`
  in the parent dir points at the newest run.

What is run (serially, one compiler at a time, all under `nice -n 10`):

1. w12 suite `cine_test` (the terminal lifecycle package: memsrc/avio,
   fit/blit, test_lifecycle — open error paths, event walk with exact frame
   counters and strictly increasing PTS, repeatable EOF with frozen counters,
   3 close/reopen cycles, skip paths) built per compiler normal(-O2) and
   sanitized(-O1 ASan+UBSan, detect_leaks=1), pinned at the recorded
   `cine_test: 6743 checks, 0 failures`.
2. An authored bounded lifecycle probe (C source embedded below, materialized
   ONLY into the private run dir — never into tests/ or runtime/) exercising
   the public cine.h API independently: open null/error paths, info
   consistency, a capped event walk (counter exactness, strictly increasing
   video PTS, first-frame FNV-1a hash, audio totals + non-silence), skip
   semantics (before first frame and mid-walk), repeatable EOF, and two
   close/reopen cycles with byte-identical first frames and identical
   counters. The probe runs against
   a) a small synthetic NUT clip (MJPEG + PCM S16) generated once per run
      with the system ffmpeg binary (no game data), and
   b) the existing ignored private sample build/dbg_bliz.bik when present
      (BIKi magic verified), bounded to --max-events.
3. Warning gates: compile-only `-Wconversion -Wsign-conversion` passes over
   cine_ffmpeg.c and the authored probe with both compilers (in addition to
   the -Werror -pedantic every build above already enforces).
4. Real-sample CLI decode (clearly NOT game playback): builds the d2r_cine
   CLI per compiler and runs 90 frames of New_Bliz640x240.bik from the
   user's own MPQ stack at priv/game/1.14d (if present) with
   SDL_VIDEO_DRIVER=offscreen, screenshot + WAV dump into the private run
   dir; the dump is parsed here (P6 size, non-uniform pixels; PCM header,
   RMS > 0.001 non-silent). This is standalone decoder evidence only —
   nothing in the game boot path opens a d2r_cine (see
   docs/reversing/CINEMATICS.md section 6); game playback integration is
   NOT claimed by this runner or its doc.

Binary distinctness is required (gcc vs clang, normal vs sanitized for the
suite): identical sha256 between configs FAILS the run.

Usage:
    python3 tests/astra_wave18/cine_verify.py
    python3 tests/astra_wave18/cine_verify.py --no-mpq-cli
    python3 tests/astra_wave18/cine_verify.py --sample build/dbg_bliz.bik \
        --run-id myrun

Exit codes: 0 verdict PASS, 1 verdict FAIL, 2 environment/usage error.
Python stdlib only. No FFmpeg installation: the system ffmpeg/FFmpeg dev
libs are used read-only, and their versions are frozen into the manifest.
"""
import argparse
import datetime
import hashlib
import json
import os
import platform
import re
import secrets
import shutil
import subprocess
import sys
import time
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_OUT = REPO_ROOT / "build" / "w18-cine-check"
CINE_DIR = REPO_ROOT / "platform" / "host"
DEFAULT_SAMPLE = REPO_ROOT / "build" / "dbg_bliz.bik"
DEFAULT_MPQ_DIR = REPO_ROOT / "priv" / "game" / "1.14d"
MPQ_VIDEO = "data\\local\\video\\New_Bliz640x240.bik"

# Sources consumed by every build below (frozen + drift-checked).
FROZEN_INPUTS = [
    "platform/host/cine.h",
    "platform/host/cine_ffmpeg.c",
    "platform/host/cine_test.c",
    "platform/host/host.mk",
    "platform/host/sdl_video.c",
    "platform/host/sdl_input.c",
    "runtime/src/mpq.c",
    "docs/reversing/CINEMATICS.md",
]

# The w12-cine recorded terminal suite size (status/w12-cine.md). Pinned, not
# configurable — a count change must be a conscious doc+code change.
EXPECTED_SUITE_CHECKS = 6743

AV_MODULES = ["libavformat", "libavcodec", "libavutil", "libswscale",
              "libswresample"]

BASE_WARN = "-std=c11 -Wall -Wextra -Werror -pedantic"
EXTRA_WARN_GATE = "-Wconversion -Wsign-conversion"
SAN_FLAGS = ("-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined "
             "-fno-sanitize-recover=all")
NORM_FLAGS = "-O2 -g"
SAN_RUN_ENV = {
    "ASAN_OPTIONS": "detect_leaks=1:halt_on_error=1",
    "UBSAN_OPTIONS": "halt_on_error=1",
}
STEP_TIMEOUT = 600

SUITE_SUMMARY_RE = re.compile(
    r"^cine_test: (\d+) checks, (\d+) failures\s*$", re.M)
PROBE_SUMMARY_RE = re.compile(
    r"^w18_cine_lifecycle: (\d+) checks, (\d+) failures(.*)$", re.M)
CLI_FRAMES_RE = re.compile(
    r"^d2r_cine: done — (\d+) frame\(s\) decoded, last video pts ([0-9.]+) s",
    re.M)


# -------------------------------------------------------------------------- #
# Authored bounded lifecycle probe (C11). Written only into the private run
# dir at run time; links cine_ffmpeg.c and uses only the public cine.h API.
# -------------------------------------------------------------------------- #
AUTHORED_PROBE_C = r"""
/* w18_cine_lifecycle_probe.c — authored bounded lifecycle probe
 * (w18-cine-check). Generated by tests/astra_wave18/cine_verify.py into its
 * private ignored run dir; never part of the shared build.
 *
 * Independently exercises the public d2r_cine API (cine.h only) against one
 * media file given on argv[1]:
 *   - open_memory null/zero-length/junk error paths, null-argument safety
 *   - d2r_cine_get_info consistency
 *   - bounded event walk: exact d2r_cine_frames accounting, strictly
 *     increasing video PTS, first-frame FNV-1a hash, audio event/frame
 *     totals and non-silence
 *   - repeatable EOF with frozen counters (full walk) or ESC/skip stop with
 *     frozen counters (cap hit)
 *   - 2 close/reopen cycles from the same frozen bytes with identical
 *     info, counters, audio totals and first-frame hash
 *   - skip before the first next(): immediate EOF, zero frames
 *
 * Usage: w18_cine_lifecycle_probe FILE MAX_EVENTS
 * Prints "w18_cine_lifecycle: N checks, M failures ..." plus walk stats.
 * Exit status is nonzero on any failure.
 */
#include "cine.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static int checks = 0, failures = 0;

#define CHECK(cond)                                                        \
    do {                                                                   \
        checks++;                                                          \
        if (!(cond)) {                                                     \
            failures++;                                                    \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);\
        }                                                                  \
    } while (0)

static uint64_t fnv1a(const uint8_t *p, size_t n) {
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

/* Whole-file slurp; NULL on any failure. */
static uint8_t *slurp(const char *path, size_t *out_len) {
    *out_len = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz <= 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    uint8_t *buf = malloc((size_t)sz);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *out_len = (size_t)sz;
    return buf;
}

typedef struct {
    long long nvideos, naudios;
    uint64_t aframes;          /* audio sample frames total            */
    uint64_t aabs;             /* sum of |sample| over the walk        */
    double first_pts, last_pts;
    uint64_t first_hash;       /* FNV-1a over the first RGBA frame     */
    int capped;                /* walk stopped at the event cap        */
} walkres;

/* Bounded walk. Returns 0 on a clean stop (EOF or capped+skip), -1 on
 * decode error. Video PTS checks + exact frame accounting happen here. */
static int walk(d2r_cine *c, int iw, int ih, long long max_events,
                walkres *w) {
    memset(w, 0, sizeof *w);
    int kind, n, rc;
    const uint8_t *rgba;
    const int16_t *sm;
    double pts;
    long long events = 0;

    while ((rc = d2r_cine_next(c, &kind, &rgba, &pts, &sm, &n)) !=
           D2R_CINE_EOF) {
        if (rc == D2R_CINE_ERROR) {
            fprintf(stderr, "walk: decode error: %s\n", d2r_cine_errstr(c));
            return -1;
        }
        CHECK(rc == kind);
        events++;
        if (kind == D2R_CINE_VIDEO) {
            CHECK(rgba != NULL);
            CHECK(pts >= 0.0);
            w->nvideos++;
            CHECK(d2r_cine_frames(c) == (int)w->nvideos);
            if (w->nvideos == 1) {
                w->first_pts = pts;
                w->first_hash = fnv1a(rgba, (size_t)iw * (size_t)ih * 4u);
            } else {
                CHECK(pts > w->last_pts);      /* strictly increasing */
            }
            w->last_pts = pts;
        } else if (kind == D2R_CINE_AUDIO) {
            CHECK(sm != NULL);
            CHECK(n > 0);
            w->naudios++;
            w->aframes += (uint64_t)n;
            for (int i = 0; i < n * D2R_CINE_AUDIO_CH; i++)
                w->aabs += (uint64_t)(sm[i] < 0 ? -sm[i] : sm[i]);
        } else {
            checks++;
            failures++;
            fprintf(stderr, "FAIL %s:%d: unexpected event kind %d\n",
                    __FILE__, __LINE__, kind);
        }
        if (events >= max_events) {
            w->capped = 1;
            d2r_cine_request_skip(c);          /* ESC path mid-playback */
            break;
        }
    }
    if (w->capped) {
        CHECK(d2r_cine_skip_requested(c) == 1);
        CHECK(d2r_cine_next(c, &kind, &rgba, &pts, &sm, &n) ==
              D2R_CINE_EOF);
    }
    /* EOF is repeatable and counters stay frozen */
    int frames = d2r_cine_frames(c);
    CHECK(d2r_cine_next(c, &kind, &rgba, &pts, &sm, &n) == D2R_CINE_EOF);
    CHECK(d2r_cine_next(c, &kind, &rgba, &pts, &sm, &n) == D2R_CINE_EOF);
    CHECK(d2r_cine_frames(c) == frames);
    return 0;
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: %s FILE MAX_EVENTS\n", argv[0]);
        return 2;
    }
    const char *path = argv[1];
    long long max_events = atoll(argv[2]);
    if (max_events < 4) {
        fprintf(stderr, "MAX_EVENTS must be >= 4\n");
        return 2;
    }

    size_t len = 0;
    uint8_t *bytes = slurp(path, &len);
    CHECK(bytes != NULL);
    CHECK(len > 0);
    if (!bytes) return 1;

    /* ---- open null / zero-length / junk error paths ---- */
    d2r_cine *c = NULL;
    char err[256];
    CHECK(d2r_cine_open_memory(NULL, bytes, len, err, sizeof err) == -1);
    CHECK(d2r_cine_open_memory(&c, NULL, len, err, sizeof err) == -1 &&
          c == NULL);
    CHECK(d2r_cine_open_memory(&c, bytes, 0, err, sizeof err) == -1 &&
          c == NULL);
    static const uint8_t junk[512] = "this is not a media file at all";
    CHECK(d2r_cine_open_memory(&c, junk, sizeof junk, err, sizeof err) == -1);
    CHECK(c == NULL);
    CHECK(err[0] != '\0');
    CHECK(d2r_cine_open_memory(&c, junk, sizeof junk, NULL, 0) == -1);
    CHECK(d2r_cine_frames(NULL) == 0);
    CHECK(d2r_cine_skip_requested(NULL) == 0);
    CHECK(d2r_cine_errstr(NULL)[0] != '\0');
    d2r_cine_close(NULL);                      /* no crash */
    CHECK(d2r_cine_get_info(NULL, NULL) == -1);

    /* ---- open #1: info + bounded walk ---- */
    CHECK(d2r_cine_open_memory(&c, bytes, len, err, sizeof err) == 0);
    CHECK(c != NULL);
    d2r_cine_info in;
    CHECK(d2r_cine_get_info(c, &in) == 0);
    CHECK(in.w > 0 && in.h > 0);
    CHECK(in.bytes == (uint64_t)len);
    CHECK(in.vcodec[0] != '\0');
    if (in.has_audio) {
        CHECK(in.sample_rate > 0 && in.channels > 0);
        CHECK(in.acodec[0] != '\0');
    } else {
        CHECK(in.acodec[0] == '\0');
    }
    CHECK(d2r_cine_frames(c) == 0);
    CHECK(d2r_cine_skip_requested(c) == 0);

    walkres w1;
    CHECK(walk(c, in.w, in.h, max_events, &w1) == 0);
    CHECK(w1.nvideos > 0);
    CHECK(d2r_cine_frames(c) == (int)w1.nvideos);
    if (in.has_audio) {
        CHECK(w1.naudios > 0);
        CHECK(w1.aframes > 0);
        CHECK(w1.aabs > 0);                    /* non-silent */
    } else {
        CHECK(w1.naudios == 0);
    }
    d2r_cine_close(c);

    /* ---- 2 close/reopen cycles: same frozen bytes, identical results ---- */
    for (int round = 0; round < 2; round++) {
        CHECK(d2r_cine_open_memory(&c, bytes, len, err, sizeof err) == 0);
        d2r_cine_info rin;
        CHECK(d2r_cine_get_info(c, &rin) == 0);
        CHECK(rin.w == in.w && rin.h == in.h && rin.fps == in.fps &&
              rin.duration == in.duration && rin.has_audio == in.has_audio &&
              rin.sample_rate == in.sample_rate &&
              rin.channels == in.channels && rin.bytes == in.bytes &&
              strcmp(rin.vcodec, in.vcodec) == 0 &&
              strcmp(rin.acodec, in.acodec) == 0);
        walkres w2;
        CHECK(walk(c, rin.w, rin.h, max_events, &w2) == 0);
        CHECK(w2.nvideos == w1.nvideos);
        CHECK(w2.naudios == w1.naudios);
        CHECK(w2.aframes == w1.aframes);
        CHECK(w2.aabs == w1.aabs);
        CHECK(w2.first_pts == w1.first_pts);
        CHECK(w2.last_pts == w1.last_pts);
        CHECK(w2.first_hash == w1.first_hash); /* byte-identical frame */
        CHECK(w2.capped == w1.capped);
        d2r_cine_close(c);
    }

    /* ---- skip before the first next(): immediate EOF, zero frames ---- */
    CHECK(d2r_cine_open_memory(&c, bytes, len, err, sizeof err) == 0);
    d2r_cine_request_skip(c);
    CHECK(d2r_cine_skip_requested(c) == 1);
    d2r_cine_request_skip(c);                  /* idempotent */
    int kind, n;
    const uint8_t *rgba;
    const int16_t *sm;
    double pts;
    CHECK(d2r_cine_next(c, &kind, &rgba, &pts, &sm, &n) == D2R_CINE_EOF);
    CHECK(kind == D2R_CINE_EOF && n == 0 && rgba == NULL && sm == NULL);
    CHECK(d2r_cine_frames(c) == 0);
    d2r_cine_close(c);

    printf("w18_cine_lifecycle: %d checks, %d failures "
           "(file=%s bytes=%lld vcodec=%s %dx%d nvideos=%lld naudios=%lld "
           "aframes=%llu capped=%d first_pts=%.4f last_pts=%.4f "
           "first_hash=%016llx)\n",
           checks, failures, path, (long long)len, in.vcodec, in.w, in.h,
           w1.nvideos, w1.naudios, (unsigned long long)w1.aframes,
           w1.capped, w1.first_pts, w1.last_pts,
           (unsigned long long)w1.first_hash);
    free(bytes);
    return failures != 0;
}
"""


# -------------------------------------------------------------------------- #
# helpers
# -------------------------------------------------------------------------- #
def utcnow_iso():
    return datetime.datetime.now(datetime.timezone.utc).strftime(
        "%Y-%m-%dT%H:%M:%SZ")


def sha256_file(path: Path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def first_line(text):
    return text.strip().splitlines()[0] if text.strip() else ""


def pkgmod_version(module):
    try:
        r = subprocess.run(["pkg-config", "--modversion", module],
                           capture_output=True, text=True, timeout=30)
        return r.stdout.strip() if r.returncode == 0 else None
    except (OSError, subprocess.TimeoutExpired):
        return None


def pkgcflags(modules):
    r = subprocess.run(["pkg-config", "--cflags"] + modules,
                       capture_output=True, text=True, timeout=30)
    if r.returncode != 0:
        raise SystemExit(f"pkg-config --cflags {modules} failed: {r.stderr}")
    return r.stdout.strip()


def pkglibs(modules):
    r = subprocess.run(["pkg-config", "--libs"] + modules,
                       capture_output=True, text=True, timeout=30)
    if r.returncode != 0:
        raise SystemExit(f"pkg-config --libs {modules} failed: {r.stderr}")
    return r.stdout.strip()


def compiler_version(cc):
    try:
        r = subprocess.run([cc, "--version"], capture_output=True, text=True,
                           timeout=60)
        return first_line(r.stdout or r.stderr)
    except OSError as e:
        return f"unavailable: {e}"


def run_step(name, cmd, cwd, log_path, env=None, timeout=STEP_TIMEOUT):
    """Run one command, capture combined output into log + manifest entry."""
    t0 = time.monotonic()
    merge = dict(os.environ)
    if env:
        merge.update(env)
    try:
        r = subprocess.run(cmd, cwd=str(cwd), env=merge,
                           shell=isinstance(cmd, str), text=True,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                           timeout=timeout)
        out, rc = r.stdout, r.returncode
    except subprocess.TimeoutExpired:
        out, rc = f"TIMEOUT after {timeout}s\n", 124
    except OSError as e:
        out, rc = f"OSERROR {e}\n", 127
    dt = time.monotonic() - t0
    log_path.write_text(out, encoding="utf-8", errors="replace")
    return {
        "name": name,
        "command": cmd if isinstance(cmd, str) else " ".join(cmd),
        "returncode": rc,
        "seconds": round(dt, 2),
        "stdout_tail": "\n".join(out.splitlines()[-12:]),
        "log": str(log_path),
    }


def parse_summary(step, regex, expected_failures=0, expected_checks=None):
    m = regex.search(step["stdout_tail"]) or regex.search(
        Path(step["log"]).read_text(encoding="utf-8", errors="replace"))
    if not m:
        step["parsed"] = None
        step["ok"] = False
        return step
    checks, failures = int(m.group(1)), int(m.group(2))
    step["parsed"] = {"checks": checks, "failures": failures}
    ok = failures == expected_failures
    if expected_checks is not None:
        ok = ok and checks == expected_checks
    step["ok"] = ok
    return step


def wav_rms(path: Path):
    """RMS of a RIFF/PCM16 WAV written by the d2r_cine CLI (header-parsed).

    Layout: "RIFF"(0) u32(4) "WAVE"(8) "fmt "(12) u32 len(16) fmt...(20)
    then the "data" chunk. Standard 16-byte PCM fmt chunk assumed for
    locating "data" only; fields are read from the real header.
    """
    data = path.read_bytes()
    if len(data) < 44 or data[0:4] != b"RIFF" or data[8:12] != b"WAVE" \
            or data[12:16] != b"fmt ":
        return None
    fmt_len = int.from_bytes(data[16:20], "little")
    audio_fmt = int.from_bytes(data[20:22], "little")
    channels = int.from_bytes(data[22:24], "little")
    rate = int.from_bytes(data[24:28], "little")
    bits = int.from_bytes(data[34:36], "little")
    pos = 12 + 8 + fmt_len      # past "fmt " header + payload
    if pos + 8 > len(data) or data[pos:pos + 4] != b"data":
        return None
    dlen = int.from_bytes(data[pos + 4:pos + 8], "little")
    pcm = data[pos + 8:pos + 8 + dlen]
    if audio_fmt != 1 or bits != 16 or channels < 1:
        return None
    n = len(pcm) // 2
    if n == 0:
        return {"rate": rate, "channels": channels, "samples": 0, "rms": 0.0}
    acc = 0
    for i in range(n):
        v = int.from_bytes(pcm[2 * i:2 * i + 2], "little", signed=True)
        acc += float(v) * float(v)
    return {"rate": rate, "channels": channels, "samples": n,
            "rms": (acc / n / 32768.0 / 32768.0) ** 0.5}


def ppm_check(path: Path):
    """Parse a P6 screenshot; return dict with size and pixel stats."""
    data = path.read_bytes()
    if not data.startswith(b"P6"):
        return None
    parts = data.split(b"\n", 3)
    if len(parts) < 4:
        return None
    w, h = (int(x) for x in parts[1].split())
    pix = parts[3]
    if len(pix) < w * h * 3:
        return None
    sample = pix[: min(len(pix), 4 << 20)]
    distinct = len(set(sample[i:i + 3] for i in range(0, len(sample) - 2, 3)))
    return {"w": w, "h": h, "distinct_rgb_prefix": distinct}


# -------------------------------------------------------------------------- #
# main
# -------------------------------------------------------------------------- #
def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--run-id", default=None)
    ap.add_argument("--out", type=Path, default=DEFAULT_OUT)
    ap.add_argument("--sample", type=Path, default=DEFAULT_SAMPLE)
    ap.add_argument("--mpq-dir", type=Path, default=DEFAULT_MPQ_DIR)
    ap.add_argument("--max-events", type=int, default=4000,
                    help="bounded event cap for the authored probe walks")
    ap.add_argument("--cli-frames", type=int, default=90)
    ap.add_argument("--no-mpq-cli", action="store_true",
                    help="skip the d2r_cine MPQ sample decode run")
    ap.add_argument("--no-sample", action="store_true",
                    help="skip the authored probe's private-sample walk")
    args = ap.parse_args()

    try:
        os.nice(10)
    except OSError:
        pass

    run_id = args.run_id or (
        datetime.datetime.now(datetime.timezone.utc)
        .strftime("%Y%m%dT%H%M%SZ") + f"-{os.getpid()}-{secrets.token_hex(3)}")
    run_dir = args.out / run_id
    run_dir.mkdir(parents=True, exist_ok=True)
    (run_dir / "logs").mkdir(exist_ok=True)
    (run_dir / "bins").mkdir(exist_ok=True)

    manifest = {
        "tool": "tests/astra_wave18/cine_verify.py",
        "agent": "w18-cine-check",
        "run_id": run_id,
        "run_dir": str(run_dir),
        "started_utc": utcnow_iso(),
        "host": {"machine": platform.machine(),
                 "kernel": platform.release(),
                 "cpus": os.cpu_count()},
        "env": {},
        "frozen_inputs": {},
        "inputs_drift": None,
        "clip": None,
        "sample": None,
        "steps": [],
        "distinctness": None,
        "verdict": "FAIL",
        "failures": [],
    }

    def fail(msg):
        manifest["failures"].append(msg)
        print(f"FAIL: {msg}")

    # ---- environment inventory (frozen) ----
    for cc in ("gcc", "clang"):
        if shutil.which(cc) is None:
            print(f"environment error: {cc} not found", file=sys.stderr)
            return 2
    manifest["env"]["gcc"] = compiler_version("gcc")
    manifest["env"]["clang"] = compiler_version("clang")
    for mod in AV_MODULES + ["sdl3"]:
        manifest["env"][f"pkg:{mod}"] = pkgmod_version(mod)
    ffv = subprocess.run(["ffmpeg", "-version"], capture_output=True,
                         text=True, timeout=60)
    manifest["env"]["ffmpeg_cli"] = first_line(ffv.stdout) \
        if ffv.returncode == 0 else None
    manifest["env"]["ffmpeg_cli_path"] = shutil.which("ffmpeg")
    print(f"[env] gcc:    {manifest['env']['gcc']}")
    print(f"[env] clang:  {manifest['env']['clang']}")
    print(f"[env] ffmpeg: {manifest['env']['ffmpeg_cli']}")
    print(f"[env] sdl3:   {manifest['env']['pkg:sdl3']}")

    # ---- freeze inputs ----
    for rel in FROZEN_INPUTS:
        p = REPO_ROOT / rel
        if not p.is_file():
            fail(f"frozen input missing: {rel}")
            continue
        manifest["frozen_inputs"][rel] = sha256_file(p)
    print(f"[freeze] {len(manifest['frozen_inputs'])} inputs hashed")

    cine_cflags = pkgcflags(AV_MODULES)
    cine_libs = pkglibs(AV_MODULES)
    sdl3_cflags = pkgcflags(["sdl3"])
    sdl3_libs = pkglibs(["sdl3"])

    # ---- synthetic clip (per-run, private; no game data) ----
    clip = run_dir / "clip.nut"
    clip_cmd = [
        "ffmpeg", "-nostdin", "-hide_banner", "-loglevel", "error", "-y",
        "-f", "lavfi", "-i", "testsrc=size=64x48:rate=12",
        "-f", "lavfi", "-i", "sine=frequency=440:sample_rate=8000",
        "-t", "1", "-shortest",
        "-c:v", "mjpeg", "-pix_fmt", "yuvj420p", "-q:v", "2",
        "-c:a", "pcm_s16le", "-ac", "1",
        "-f", "nut", str(clip),
    ]
    if shutil.which("ffmpeg") is None:
        fail("ffmpeg CLI not found; synthetic clip unavailable "
             "(no installation permitted)")
    else:
        step = run_step("clip_generate", clip_cmd, REPO_ROOT,
                        run_dir / "logs" / "clip_generate.log")
        ok = step["returncode"] == 0 and clip.is_file() \
            and clip.stat().st_size > 0
        step["ok"] = ok
        manifest["steps"].append(step)
        if ok:
            manifest["clip"] = {"path": str(clip),
                                "bytes": clip.stat().st_size,
                                "sha256": sha256_file(clip)}
            print(f"[clip] {clip.stat().st_size} bytes")
        else:
            fail("synthetic clip generation failed")

    # ---- private sample discovery ----
    sample = None
    if not args.no_sample:
        sp = args.sample
        if sp.is_file() and sp.stat().st_size > 64:
            magic = sp.read_bytes()[:4]
            if magic == b"BIKi":
                sample = sp
                manifest["sample"] = {
                    "path": str(sp), "bytes": sp.stat().st_size,
                    "sha256": sha256_file(sp), "magic": "BIKi",
                    "origin_note": "existing ignored private build artifact "
                                   "(inherited dirt), used read-only",
                }
                print(f"[sample] {sp} ({sp.stat().st_size} bytes, BIKi)")
            else:
                print(f"[sample] {sp}: not a BIKi file -> skipped")
        else:
            print(f"[sample] {sp}: not present -> skipped (allowed)")

    steps = manifest["steps"]

    def add_step(step, ok=None):
        if ok is not None:
            step["ok"] = ok
        steps.append(step)
        mark = "ok" if step.get("ok") else "FAIL"
        print(f"[{step['name']}] rc={step['returncode']} {mark} "
              f"({step['seconds']}s)")
        return step

    suite_bin_hashes = {}
    probe_bin_hashes = {}
    suite_ok_counts = []

    for cc in ("gcc", "clang"):
        # ---------------- w12 cine_test suite, normal + sanitized --------
        for variant, flags, senv in (
                ("normal", NORM_FLAGS, None),
                ("sanitize", SAN_FLAGS, SAN_RUN_ENV)):
            name = f"suite_{cc}_{variant}"
            binp = run_dir / "bins" / f"cine_test_{cc}_{variant}"
            cmd = (f"{cc} {BASE_WARN} {flags} {cine_cflags} "
                   f"-o {binp} {CINE_DIR / 'cine_test.c'} "
                   f"{CINE_DIR / 'cine_ffmpeg.c'} {cine_libs}")
            step = run_step(name, cmd, REPO_ROOT,
                            run_dir / "logs" / f"{name}.log")
            add_step(step, ok=step["returncode"] == 0)
            if not step["ok"]:
                fail(f"{name}: build failed")
                continue
            suite_bin_hashes[name] = sha256_file(binp)
            rstep = run_step(f"{name}_run", str(binp), run_dir,
                             run_dir / "logs" / f"{name}_run.log", env=senv)
            parse_summary(rstep, SUITE_SUMMARY_RE, 0, EXPECTED_SUITE_CHECKS)
            add_step(rstep)
            if not rstep["ok"]:
                fail(f"{name}_run: expected "
                     f"'cine_test: {EXPECTED_SUITE_CHECKS} checks, "
                     f"0 failures', got {rstep.get('parsed')}")

        # ---------------- authored probe, normal + sanitized -------------
        probe_src = run_dir / "w18_cine_lifecycle_probe.c"
        probe_src.write_text(AUTHORED_PROBE_C, encoding="utf-8")
        targets = []
        if clip.is_file() and manifest["clip"]:
            targets.append(("clip", str(clip)))
        if sample:
            targets.append(("sample", str(sample)))
        for variant, flags, senv in (
                ("normal", NORM_FLAGS, None),
                ("sanitize", SAN_FLAGS, SAN_RUN_ENV)):
            name = f"probe_{cc}_{variant}"
            binp = run_dir / "bins" / f"probe_{cc}_{variant}"
            cmd = (f"{cc} {BASE_WARN} {flags} {cine_cflags} "
                   f"-I{CINE_DIR} -o {binp} {probe_src} "
                   f"{CINE_DIR / 'cine_ffmpeg.c'} {cine_libs}")
            step = run_step(name, cmd, REPO_ROOT,
                            run_dir / "logs" / f"{name}.log")
            add_step(step, ok=step["returncode"] == 0)
            if not step["ok"]:
                fail(f"{name}: build failed")
                continue
            probe_bin_hashes[name] = sha256_file(binp)
            if not targets:
                fail(f"{name}: no probe input (clip and sample unavailable)")
                continue
            for label, target in targets:
                rstep = run_step(
                    f"{name}_{label}", f"{binp} {target} {args.max_events}",
                    run_dir, run_dir / "logs" / f"{name}_{label}.log",
                    env=senv)
                parse_summary(rstep, PROBE_SUMMARY_RE, 0)
                add_step(rstep)
                if not rstep["ok"]:
                    fail(f"{name}_{label}: authored lifecycle probe failed")

        # ---------------- extra conversion-warning gate -------------------
        name = f"warn_{cc}"
        for label, src in (("cine_ffmpeg", CINE_DIR / "cine_ffmpeg.c"),
                           ("probe", probe_src)):
            obj = run_dir / "bins" / f"{label}_{cc}.o"
            cmd = (f"{cc} {BASE_WARN} {NORM_FLAGS} {EXTRA_WARN_GATE} "
                   f"{cine_cflags} -I{CINE_DIR} -c {src} -o {obj}")
            step = run_step(f"{name}_{label}", cmd, REPO_ROOT,
                            run_dir / "logs" / f"{name}_{label}.log")
            add_step(step, ok=step["returncode"] == 0)
            if not step["ok"]:
                fail(f"{name}_{label}: not warning-clean with "
                     f"{EXTRA_WARN_GATE}")

        suite_ok_counts.append(
            all(s.get("ok") for s in steps
                if s["name"].startswith(f"suite_{cc}_")))

        # ---------------- CLI player over the real MPQ sample ------------
        if args.no_mpq_cli:
            print("[cli] skipped by flag")
            continue
        if not (args.mpq_dir / "d2video.mpq").is_file():
            print(f"[cli] {args.mpq_dir}/d2video.mpq absent -> skipped")
            continue
        name = f"cli_{cc}"
        binp = run_dir / "bins" / f"d2r_cine_{cc}"
        cmd = (f"{cc} {BASE_WARN} {NORM_FLAGS} {sdl3_cflags} {cine_cflags} "
               f"-DD2R_CINE_CLI -I{REPO_ROOT / 'runtime' / 'include'} "
               f"-o {binp} {CINE_DIR / 'cine_ffmpeg.c'} "
               f"{CINE_DIR / 'sdl_video.c'} {CINE_DIR / 'sdl_input.c'} "
               f"{REPO_ROOT / 'runtime' / 'src' / 'mpq.c'} "
               f"{sdl3_libs} {cine_libs} -lm -lz -lbz2")
        step = run_step(name, cmd, REPO_ROOT, run_dir / "logs" / f"{name}.log")
        add_step(step, ok=step["returncode"] == 0)
        if not step["ok"]:
            fail(f"{name}: build failed")
            continue
        outdir = run_dir / f"cli_{cc}"
        outdir.mkdir(exist_ok=True)
        shot = outdir / "shot.ppm"
        wav = outdir / "audio.wav"
        runcmd = (f"{binp} --nopace --mpq-dir {args.mpq_dir} "
                  f"--window 640x480 --video '{MPQ_VIDEO}' "
                  f"--frames {args.cli_frames} "
                  f"--screenshot {shot} --audio-dump {wav}")
        rstep = run_step(f"{name}_run", runcmd, run_dir,
                         run_dir / "logs" / f"{name}_run.log",
                         env={"SDL_VIDEO_DRIVER": "offscreen",
                              "SDL_AUDIODRIVER": "dummy"})
        text = Path(rstep["log"]).read_text(encoding="utf-8",
                                            errors="replace")
        m = CLI_FRAMES_RE.search(text)
        rstep["parsed"] = {"frames": int(m.group(1)),
                           "last_pts": float(m.group(2))} if m else None
        checks_ok = rstep["returncode"] == 0 and m is not None \
            and int(m.group(1)) == args.cli_frames
        if shot.is_file():
            info = ppm_check(shot)
            rstep["screenshot"] = info
            checks_ok = checks_ok and info is not None \
                and info["distinct_rgb_prefix"] > 64
        else:
            checks_ok = False
        if wav.is_file():
            winfo = wav_rms(wav)
            rstep["wav"] = winfo
            checks_ok = checks_ok and winfo is not None \
                and winfo["samples"] > 0 and winfo["rms"] > 0.001
        else:
            checks_ok = False
        add_step(rstep, ok=checks_ok)
        if not checks_ok:
            fail(f"{name}_run: CLI sample decode or dump verification "
                 f"failed")

    # ---- distinctness: two toolchains must really be two binaries ------
    def distinct(a, b):
        return suite_bin_hashes.get(a) != suite_bin_hashes.get(b)

    manifest["distinctness"] = {
        "suite_bin_sha256": suite_bin_hashes,
        "probe_bin_sha256": probe_bin_hashes,
        "gcc_vs_clang_normal": distinct("suite_gcc_normal",
                                        "suite_clang_normal"),
        "gcc_vs_clang_sanitize": distinct("suite_gcc_sanitize",
                                          "suite_clang_sanitize"),
        "gcc_normal_vs_sanitize": distinct("suite_gcc_normal",
                                           "suite_gcc_sanitize"),
        "clang_normal_vs_sanitize": distinct("suite_clang_normal",
                                             "suite_clang_sanitize"),
    }
    if not all([manifest["distinctness"]["gcc_vs_clang_normal"],
                manifest["distinctness"]["gcc_vs_clang_sanitize"],
                manifest["distinctness"]["gcc_normal_vs_sanitize"],
                manifest["distinctness"]["clang_normal_vs_sanitize"]]):
        fail("binary distinctness violated (two configs produced identical "
             "sha256)")

    # ---- drift: frozen inputs must be unchanged after the runs ---------
    for rel, before in manifest["frozen_inputs"].items():
        p = REPO_ROOT / rel
        if not p.is_file() or sha256_file(p) != before:
            manifest["inputs_drift"] = rel
            fail(f"frozen input changed during run: {rel}")

    manifest["verdict"] = "PASS" if not manifest["failures"] else "FAIL"
    manifest["finished_utc"] = utcnow_iso()
    (run_dir / "manifest.json").write_text(
        json.dumps(manifest, indent=2), encoding="utf-8")
    (args.out / "latest.json").write_text(
        json.dumps({"run_id": run_id, "run_dir": str(run_dir),
                    "verdict": manifest["verdict"],
                    "finished_utc": manifest["finished_utc"]},
                   indent=2), encoding="utf-8")

    print(f"[verdict] {manifest['verdict']} "
          f"({len(manifest['failures'])} failure(s)) -> {run_dir}")
    return 0 if manifest["verdict"] == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
