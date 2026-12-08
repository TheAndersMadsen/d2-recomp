#!/usr/bin/env python3
"""Bounded source-only recipe for the wave41 runtime/session review test.

Runs the existing, completed `tests/astra_wave41/runtime_session_review_test.c`
against the CURRENT frozen source using the exact verifier closure that
w41-session-independent-review froze in
`build/w41-session-independent-review/run-9wdwsxwi/` (GCC argv, flags,
wrappers, sanitizer environment, required PASS lines). It re-proves the real
partial media cleanup retry proof — binding close, then FAILED/PENDING/READY
hook outcomes, retry without repeating the producer fence or output close, and
wrong-thread isolation — on today's tree.

Distinct from w41-composition-portable (which owns the original wave40
`game_runtime_session_test.c` fixture recipe) and from the frozen w41 review
itself: a PASS here is a current-source bounded check with explicit drift
accounting, not a re-certification of the reviewed snapshot and not an
acceptance of the concurrent winshim / dispatch worker-binding upgrades.

Source-only and self-contained: the reviewed snapshot hashes are embedded
below, so nothing under gitignored `build/` is required. When the frozen w41
run directory exists it is cross-checked read-only. No priv/ or game assets,
no production edits, no test rewrites, one `nice -n 10` GCC at a time, every
subprocess timeout-bounded, and all writes confined to a unique frozen run
directory under `build/w42-media-teardown-check/` (kept as evidence, never
overwritten). Stdlib only.
"""
from pathlib import Path
import hashlib
import json
import shlex
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
RUN_BASE = ROOT / "build/w42-media-teardown-check"
REVIEW_TEST = "tests/astra_wave41/runtime_session_review_test.c"
REVIEW_TEST_SHA256 = "2350ec1a658d21c3dcc9f118c83fa4f91b1082c9a7086c127cab0990437798e3"
FROZEN_CLOSURE = ROOT / ("build/w41-session-independent-review"
                         "/run-9wdwsxwi/review-inputs.json")

# Drift recorded by the reviewed frozen run (run-9wdwsxwi/drift.json).
REVIEW_DRIFT = ("runtime/include/d2r/winshim.h", "runtime/src/winshim.c")
# Complete drift list at the review's final handoff (handoff-drift.json).
HANDOFF_DRIFT = REVIEW_DRIFT + ("runtime/include/d2r/video_driver.h",)

# Exact frozen GCC closure of the review test (gcc-command.json), link order
# preserved. The only wrappers are pthread_create and calloc.
SOURCES = (
    [REVIEW_TEST]
    + ["platform/apple/%s.c" % n for n in (
        "apple_session", "apple_audio", "apple_lifecycle",
        "apple_user32_input", "apple_controls")]
    + ["platform/host/%s.c" % n for n in (
        "sdl_audio", "game_session", "user32_host_input", "sdl_input")]
    + ["runtime/src/%s.c" % n for n in (
        "dsound_adapters", "mixer", "winshim", "dispatch", "cpu", "pe_image",
        "address_space", "user32shim", "palette")]
    + ["platform/host/%s.c" % n for n in (
        "game_runtime", "game_runtime_session", "game_audio_binding")]
    + ["runtime/src/%s_adapters.c" % n for n in (
        "kernel32_memory", "kernel32_process", "kernel32_files",
        "kernel32_sync", "kernel32_text", "advapi", "user32", "gdi32",
        "misc", "audio_stub", "import_gap", "kernel32_boot",
        "socket_stub", "winsock")]
)
INCLUDES = ["-Iruntime/include", "-Iplatform/host", "-Iplatform/apple"]
CFLAGS = ["-std=c11", "-O1", "-g", "-Wall", "-Wextra", "-Werror",
          "-fno-strict-aliasing", "-fsanitize=address,undefined",
          "-fno-sanitize-recover=all", "-fno-omit-frame-pointer", *INCLUDES]
WRAPPERS = ["-Wl,--wrap=pthread_create", "-Wl,--wrap=calloc"]
SAN_ENV = {"ASAN_OPTIONS": "detect_leaks=1:halt_on_error=1",
           "UBSAN_OPTIONS": "halt_on_error=1"}

DEPS_TIMEOUT = 60      # s, gcc -MM over the closure
COMPILE_TIMEOUT = 240  # s, single ASan/UBSan GCC invocation
RUN_TIMEOUT = 30       # s; the test self-bounds with alarm(20)

# Required output of the review test; the two "partial media" lines are the
# real partial media cleanup retry proof.
REQUIRED_OUTPUTS = (
    "PASS adoption: missing hooks/allocation/foreign session/started/phase; "
    "handles and prior fence retained",
    "PASS partial media mode 0: binding close then FAILED/PENDING/READY; "
    "retry and wrong-thread isolation",
    "PASS partial media mode 1: binding close then FAILED/PENDING/READY; "
    "retry and wrong-thread isolation",
    "PASS independent runtime/session review (authored host lifetimes only)",
)

# Reviewed snapshot: sha256 of every shared input of the frozen verifier run
# (run-9wdwsxwi/review-inputs.json, frozen 2026-10-07, GCC 16.1.1,
# SDL 3.4.16), minus the review test itself (pinned by REVIEW_TEST_SHA256).
REVIEWED_SNAPSHOT = {
    "platform/apple/apple_audio.c": "15c6f527ec25f799d27b01865c75bad569eac59a504fae36b2cad5a56a59ab98",
    "platform/apple/apple_audio.h": "f09b4c53bce8810a8a5d873f33f87fe864cab605ffb98b7ec1cfcba35f3024cb",
    "platform/apple/apple_controls.c": "8888f76e7c76c513100e7e027c9d8a1086a93ca294990b8b6d452b28812296c6",
    "platform/apple/apple_controls.h": "73b5196e61e9d63828eb107a1e0c5c579fc4fa33db8d023a698a01aed5a2b6c4",
    "platform/apple/apple_lifecycle.c": "a7cd22e282f189cc0fed82f05f8d4967cdb4476683be3ee54257b852515a0fd7",
    "platform/apple/apple_lifecycle.h": "0ce0b3f9aa38d6786d59e2579d5700910a472f17cf3e9924a6588233cc374087",
    "platform/apple/apple_session.c": "38357f1bd0bc8e80aaca86bf295f1753a1d0c5f27c2d461fa74601809ef8f968",
    "platform/apple/apple_session.h": "e3feb62de78d54333f9a44e01dd07228ed41d5a5406ed2fbabd4bacbef0de265",
    "platform/apple/apple_user32_input.c": "6aaae23cc2ab5109c17dc21ffd67833b0ee34fa041b13a621186f227245193ad",
    "platform/apple/apple_user32_input.h": "0c9a0ef2f1192cc686d12dfa1358b5597d5aaf6f5529c7d6c926cd51a9020c79",
    "platform/host/game_audio_binding.c": "a28aee9825b2b458f3426fbc88b7370ddc59e640e91b12357547d0ac1ddc35ec",
    "platform/host/game_audio_binding.h": "605ef933844aafd21078cea9700206e8adf0587771ceca2f762f69a89b36a92c",
    "platform/host/game_runtime.c": "2906a635b486083e8ba2b2704889ec3082261a2807c009ce472f455d40cac476",
    "platform/host/game_runtime.h": "cd0130e5480c3bb3c6b574c92c328c1cc4b2ec1972bce0675377169821c779cf",
    "platform/host/game_runtime_session.c": "cbe3cbfed6802ffc967649e294aa007cb23d787e2a7b1cc1072a5c52777334db",
    "platform/host/game_runtime_session.h": "835d3e9dd6cb577607101601be972d3c38aed56feb0c03c301910687d65d8238",
    "platform/host/game_session.c": "00dc7247084266d77f67b51aa33268a1833668a3f14cbe0e0852b8e681c8959b",
    "platform/host/game_session.h": "dca5d22d631cd59b6cf4ae897c84bf04c549a0a328556301dcc25bce0277be3b",
    "platform/host/host_input.h": "5675bebcfb0c45dea55436695c8fe953681a1e96a32f7d7d28154f222c1b0875",
    "platform/host/sdl_audio.c": "d01fea355fdc52c80b76443ffff1d8e81790b685899c2c3269fee0218b688a4c",
    "platform/host/sdl_audio.h": "df3bb41d8154c69c713010f8278348784d8d923072b177c3bdad2f3190a13953",
    "platform/host/sdl_input.c": "aa4490b51c847a8520d150e8b7fda33937a03df178c51a5393876fa2614a6e87",
    "platform/host/user32_host_input.c": "e4c60dce1bba659863ea31a6b101cd15aadbb8102d75d63de91666fac3bca830",
    "platform/host/user32_host_input.h": "8621ae30f2dd1e3441b959052fb02a2a6e45149df5c7290dd392abf15bb081e3",
    "runtime/include/d2r/address_space.h": "183102d8d86cc73cc12cdb71d03bcd08e764cdfdc9b265ed7fe307400a0a0f1b",
    "runtime/include/d2r/advapi_adapters.h": "361977891f720d64365ec7b10ed21e98f6de00286303e5b97f7d086359f77cb7",
    "runtime/include/d2r/audio_stub_adapters.h": "88efbdddc74894b5b18c231cf8546b013d1418cefa6eb900f22db528203c27a2",
    "runtime/include/d2r/cpu.h": "2704f63eb0287e4fb21b02a023957568be079b67690d93f961ab081568bd8e16",
    "runtime/include/d2r/dispatch.h": "f61a879e20995f4f4fcadcd46a88791f18b792f3b7a6b48f7a5de051cf0c0ec3",
    "runtime/include/d2r/dsound_adapters.h": "dccb8de5466018403559c677e16924321052000414165e121e279702022ee021",
    "runtime/include/d2r/gdi32_adapters.h": "aae2963c4c49e6ec6e69aef1dd8c0691fa86efb5fb96e06fc091a1d5bbb1e18b",
    "runtime/include/d2r/import_gap_adapters.h": "ce93917f4c7bcd2a322be656de9c4c6aaa2c491ca9e47acab9db7e8d77b66660",
    "runtime/include/d2r/kernel32_boot_adapters.h": "12a7be8fda6222623eee640cb4596a64781fba8174ad397142d7cabb5f719af2",
    "runtime/include/d2r/kernel32_files_adapters.h": "e2a9ff2a5e2d7e789c5c0d3d7cbf1634727eb10788e895053fac284a91dbaf50",
    "runtime/include/d2r/kernel32_memory_adapters.h": "d0b483459a1a384604a4cd4e5266d3b5a86018ae61c24a54a44470a0bfa93b0b",
    "runtime/include/d2r/kernel32_process_adapters.h": "c930f155f9fd697ed9c469bb6075e2312011be1f461561421d6ca9dd7696bf21",
    "runtime/include/d2r/kernel32_sync_adapters.h": "2ace4bc1e1e4f7118813f6f53337f7e56066ab61ff0d7cc9ff20230dade00a9d",
    "runtime/include/d2r/kernel32_text_adapters.h": "5b8e63037636b207fbf39866d34195048f92367f66ebef820675beea71af526a",
    "runtime/include/d2r/misc_adapters.h": "1851e0f3d7d17a12bfc7be6272cca20fe2bfdb6300987ec2b14ea3df561cb658",
    "runtime/include/d2r/mixer.h": "f3a6c34082b0c5e246c8432c43b7daf26103ec99c53238d8924fa78a7dc2b1b9",
    "runtime/include/d2r/pe_image.h": "acc841fbe5728cb663ce7c949448d895aed5766608b9381f1f49fed26e099422",
    "runtime/include/d2r/socket_stub_adapters.h": "3e5208c43c4b505b33f27fda9b22749b447264e54dfb5c6aad0ffbe03ae97394",
    "runtime/include/d2r/teb.h": "cd00b9e2e00035404a47bccb5ff7ae6a3df43eb5f1411b879f4ff65dde2429bd",
    "runtime/include/d2r/user32_adapters.h": "c97027b66a9395d8b311bcf325c83b9ed03fde8b9d2a2a447c0b25869c7ec79f",
    "runtime/include/d2r/user32shim.h": "94c1c5f252609a73196269580bc7c7bf94052ebe6c663d0c17e65654bfc0791d",
    "runtime/include/d2r/video_driver.h": "07b435dd9a714943b5aebb6d8de872b695e9e19c218214fca579070dd50bd56b",
    "runtime/include/d2r/winshim.h": "9e45eead21e281a806b25d9a4a9b98fbc88644426f365301f3a073bf93d4ead4",
    "runtime/include/d2r/winsock_adapters.h": "f05a303c2426fb4b9965b4430b4a9a695f4eaf1c875423f54e87d73ec691237f",
    "runtime/src/address_space.c": "839d0efd7b72aa5624ae922d5733f96c8a9f8168815ac5f5689b8727b06fdfb8",
    "runtime/src/advapi_adapters.c": "a87a38d7d5b6bebae97aa568c20d097e156b655e65bf51e01fa21431aa1f0591",
    "runtime/src/audio_stub_adapters.c": "7fc91e163c156da133d50519af41b209f85b10064a5fcad949a0d82a85971791",
    "runtime/src/cpu.c": "f318e00e218ef1c7adb696e3c760d79fa9253207eb6c50d846c137c1b5493f71",
    "runtime/src/dispatch.c": "d758edd4ce7bb2048bcede7b5afa0aa3b240a98d73537b51ef7a5821145c04af",
    "runtime/src/dsound_adapters.c": "362209922f1fc759f7475a983d5757804719c92d0f7fd87becaaf00927967270",
    "runtime/src/gdi32_adapters.c": "a16c78bb5a294784131670fed92b1a28bdf811beacc3811936a22366323c87c6",
    "runtime/src/import_gap_adapters.c": "96b0181365d2d01c760c7cae687dae567173907020bd462269896ef829bcefb8",
    "runtime/src/kernel32_boot_adapters.c": "502c8302302510b253eea5a02a87705f70215105dfeff2963b051aa0a77eae7d",
    "runtime/src/kernel32_files_adapters.c": "f3d72aaa9fcec168fd7497859d7c270e251ad23d5778c40f0b152fb9f50c4203",
    "runtime/src/kernel32_memory_adapters.c": "0cd74ba8414cfe3fb2ffa7c98ed9dc86321266c9886a75f6862f6d4704793b21",
    "runtime/src/kernel32_process_adapters.c": "356896f4fea8b906a4761867d17239f492a250521cf1901c3b73a3fd4e6e64ba",
    "runtime/src/kernel32_sync_adapters.c": "0ba4fdb021e7f270029d050b333975289cede83d2979b0f804dff82d51ebd45c",
    "runtime/src/kernel32_text_adapters.c": "aba7d0c8d802106338d2e04328cda0f69d0ce25b33be5b9714a2e9e408c92e02",
    "runtime/src/misc_adapters.c": "82f1153ed028a67a007d67f811c35c8069a2a5eb6b31f1314b0a7887300978fd",
    "runtime/src/mixer.c": "9ea5967551aa8080d69a3e4a9628f196fbf546524fd743ee30d180fa474b549c",
    "runtime/src/palette.c": "2c5165549ddda72882b862dfc98ee1d17809e0d0dfd4ca5dc33758139827c7db",
    "runtime/src/pe_image.c": "87e2bcf3b7e67dfb10f64ec3e4182e6ea42b4e5e2a503edd4ce53049b9397bc0",
    "runtime/src/socket_stub_adapters.c": "a8462a1483c0404109defd0a21d4d63f18e8d754c5d26f62d72ff146248fad6c",
    "runtime/src/user32_adapters.c": "41990d174a69810105b4edf3830dca13d49cc3f14689274b75dd91412fcb3365",
    "runtime/src/user32shim.c": "9488ffa1774bdb50ae53232e7bfb09e4a35b0b7c3cdbedf1ce7a908265443849",
    "runtime/src/winshim.c": "1cfe2591710e656bc0fd900cc706dd4e7df8aee833e8ab7aab9b8278e4e3f480",
    "runtime/src/winsock_adapters.c": "8c6c033a89b73d1b7854c642b512e7cc732c2c500849ada1c5bf4078010cb034",
    "tests/astra_wave40/game_runtime_session_test.c": "7af5c33ca87f8aaedd3a680f307e6cd917f26b17baa071dce76f65dcc35b36cb",
}

failures = []


def check(name, ok, detail=""):
    print(f"{'PASS' if ok else 'FAIL'} {name}"
          + (f": {detail}" if detail and not ok else ""))
    if not ok:
        failures.append(name)


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(cmd, timeout):
    return subprocess.run(cmd, cwd=ROOT, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, timeout=timeout)


def classify(rel):
    if rel in HANDOFF_DRIFT:
        return "recorded-by-reviewed-handoff"
    return "NEW-drift-since-reviewed-handoff"


def main():
    RUN_BASE.mkdir(parents=True, exist_ok=True)
    run_dir = Path(tempfile.mkdtemp(prefix="run-", dir=RUN_BASE))
    print(f"run dir: {run_dir.relative_to(ROOT)}")

    # 1. The oracle is the reviewed, completed test — refuse if rewritten.
    test_path = ROOT / REVIEW_TEST
    test_hash = sha256(test_path) if test_path.exists() else None
    check("review test present", test_path.exists(), REVIEW_TEST)
    check("review test unchanged from reviewed snapshot",
          test_hash == REVIEW_TEST_SHA256, f"sha256={test_hash}")

    # 2. Hash the closure inputs; missing files are dependency failures.
    current, missing, changed = {}, [], []
    for rel in sorted(REVIEWED_SNAPSHOT):
        p = ROOT / rel
        if not p.exists():
            missing.append(rel)
            continue
        h = sha256(p)
        current[rel] = h
        if h != REVIEWED_SNAPSHOT[rel]:
            changed.append(rel)
    current[REVIEW_TEST] = test_hash
    check("reviewed closure files present", not missing, f"missing={missing}")

    # 3. Cross-check the embedded snapshot against the actual frozen run.
    if FROZEN_CLOSURE.exists():
        frozen = json.loads(FROZEN_CLOSURE.read_text())
        frozen_prod = {k: v for k, v in frozen.items() if k != REVIEW_TEST}
        check("embedded snapshot matches frozen w41 closure",
              frozen_prod == REVIEWED_SNAPSHOT
              and frozen.get(REVIEW_TEST) == REVIEW_TEST_SHA256,
              "frozen review-inputs.json differs from embedded snapshot")
    else:
        print("NOTE frozen w41 closure not present on this machine; "
              "using the embedded reviewed snapshot (source-only mode)")

    # 4. Every compiled source must be inside the recorded closure.
    check("compiled sources covered by reviewed snapshot",
          set(SOURCES) <= set(REVIEWED_SNAPSHOT) | {REVIEW_TEST},
          str(sorted(set(SOURCES) - set(REVIEWED_SNAPSHOT) - {REVIEW_TEST})))

    # 5. Dependency discovery (gcc -MM): explicit dependency failures and any
    #    repo header inputs outside the recorded closure.
    sdl_full, sdl_version = [], ""
    try:
        sdl_cflags = shlex.split(subprocess.check_output(
            ["pkg-config", "--cflags", "sdl3"], text=True))
        sdl_full = shlex.split(subprocess.check_output(
            ["pkg-config", "--cflags", "--libs", "sdl3"], text=True))
        sdl_version = subprocess.check_output(
            ["pkg-config", "--modversion", "sdl3"], text=True).strip()
        (run_dir / "sdl.txt").write_text(sdl_version + "\n")
        check(f"sdl3 via pkg-config ({sdl_version})", True)
    except (subprocess.CalledProcessError, FileNotFoundError, OSError) as e:
        check("sdl3 via pkg-config", False, repr(e))
    deps_new = []
    if sdl_full and not missing:
        try:
            deps = run(["nice", "-n", "10", "gcc", "-MM", CFLAGS[0],
                        *INCLUDES, *sdl_cflags, *SOURCES], DEPS_TIMEOUT)
            (run_dir / "deps.txt").write_text(deps.stdout)
            check("dependency discovery (gcc -MM)", deps.returncode == 0,
                  deps.stdout.strip()[-600:])
            if deps.returncode == 0:
                tokens = deps.stdout.replace("\\\n", " ").split()
                for t in tokens:
                    if (t.endswith((".h", ".c")) and not t.startswith("/")
                            and t not in REVIEWED_SNAPSHOT
                            and t != REVIEW_TEST):
                        deps_new.append(t)
                deps_new = sorted(set(deps_new))
        except subprocess.TimeoutExpired:
            check("dependency discovery (gcc -MM)", False,
                  f"timed out after {DEPS_TIMEOUT}s")
    if not sdl_full or missing:
        print("NOTE skipping dependency discovery/compile/run: "
              "unresolved dependency above")

    # 6. Compile with the exact frozen argv, one nice-10 GCC, unique -o.
    compiled, proc, output = False, None, ""
    if sdl_full and not missing:
        gcc_version = run(["gcc", "--version"], 30).stdout.splitlines()[0]
        (run_dir / "gcc-version.txt").write_text(gcc_version + "\n")
        out = run_dir / "gcc"
        cmd = ["nice", "-n", "10", "gcc", *CFLAGS, *SOURCES, *sdl_full,
               *WRAPPERS, "-pthread", "-lm", "-o", str(out)]
        (run_dir / "gcc-command.json").write_text(
            json.dumps(cmd, indent=2) + "\n")
        t0 = time.time()
        try:
            comp = run(cmd, COMPILE_TIMEOUT)
        except subprocess.TimeoutExpired:
            comp = None
            check(f"gcc compile ({gcc_version})", False,
                  f"timed out after {COMPILE_TIMEOUT}s")
        if comp is not None:
            (run_dir / "compile.log").write_text(comp.stdout)
            compiled = comp.returncode == 0
            check(f"gcc compile ({gcc_version}, ASan/UBSan, "
                  f"{time.time() - t0:.1f}s)", compiled,
                  comp.stdout.strip()[-1200:])

    # 7. Run the review test under the frozen sanitizer environment.
    if compiled:
        env = dict(SAN_ENV)
        env["TMPDIR"] = str(run_dir)
        try:
            proc = subprocess.run(
                ["timeout", f"{RUN_TIMEOUT}s", str(out)], cwd=run_dir,
                env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                text=True, timeout=RUN_TIMEOUT + 15)
            output = proc.stdout
        except subprocess.TimeoutExpired as e:
            output = (e.stdout or b"").decode(errors="replace") \
                if isinstance(e.stdout, bytes) else (e.stdout or "")
            check(f"test run exit 0 (ASan/UBSan, leak detection, "
                  f"timeout {RUN_TIMEOUT}s)", False,
                  f"harness timeout; partial output:\n{output[-1200:]}")
        if proc is not None:
            (run_dir / "run.log").write_text(output)
            check(f"test run exit 0 (ASan/UBSan, leak detection, "
                  f"timeout {RUN_TIMEOUT}s)", proc.returncode == 0,
                  f"rc={proc.returncode}\n{output[-1200:]}")
    for line in REQUIRED_OUTPUTS:
        n = output.count(line + "\n")
        check(f"required output exactly once: {line[:56]}...", n == 1,
              f"count={n}")
    proof = all(output.count(l + "\n") == 1 for l in REQUIRED_OUTPUTS[1:3])
    check("partial media cleanup retry proof (binding close; FAILED/"
          "PENDING/READY; retry keeps fence/output-close once; wrong-thread "
          "isolation; final release)", proof)

    # 8. Explicit drift accounting vs the reviewed snapshot.
    print(f"drift vs reviewed snapshot: {len(changed)} file(s) changed, "
          f"{len(missing)} missing")
    for rel in changed:
        print(f"DRIFT [{classify(rel)}] {rel}")
    if not changed:
        print("DRIFT none — current tree matches the reviewed snapshot")
    for rel in deps_new:
        print(f"DRIFT [new-dependency] {rel}")
    print("NOTE a PASS proves the current tree, including current winshim/"
          "dispatch upgrades; it is not a re-certification of the frozen w41 "
          "review and does not cover the new worker stop-binding API.")

    # 9. Freeze the evidence.
    (run_dir / "inputs.json").write_text(json.dumps(current, indent=2) + "\n")
    (run_dir / "drift.json").write_text(json.dumps(
        {"changed": changed, "missing": missing, "new_dependencies": deps_new,
         "review_drift": list(REVIEW_DRIFT),
         "handoff_drift": list(HANDOFF_DRIFT)}, indent=2) + "\n")
    (run_dir / "result.json").write_text(json.dumps(
        {"verdict": "PASS" if not failures else "FAIL",
         "failed": failures, "sdl3": sdl_version,
         "review_test_sha256": test_hash,
         "run_dir": str(run_dir.relative_to(ROOT))}, indent=2) + "\n")

    print(f"RESULT {len(failures)} group(s) failed"
          + (": " + ", ".join(failures) if failures else ""))
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
