# W50_AGGREGATE — frozen aggregate report (w50-aggregate, 2026-10-08)

Sole new aggregate lane for wave 50. Bounded frozen-tree aggregate of committed
HEAD plus the explicitly listed uncommitted candidate inputs, per
FLEET_WAVE50 ("w50-aggregate") and docs/FLEET.md. All commands ran from a
private snapshot under `build/w50-aggregate/` — the live shared tree was never
used as a run input, and no git writes, boots, relifts or archive builds were
performed.

## 1. Frozen closure (hashes taken BEFORE any run)

- Base: committed HEAD `e8efe4616f5ef7f64f4f063b7c79f688257ef1bf`
  ("Register portable audio and Excel verification targets"), exported with
  `git archive` (tracked files only — no `build/`, no `priv/game` copies).
- Explicitly listed uncommitted candidate inputs overlaid (working-tree bytes
  at freeze time 2026-10-08T09:54:14+02:00):
  - `docs/fleet/DCC_REMAINDER.md`
  - `docs/fleet/TBL_REAL_VERIFY.md`
  - `docs/fleet/VERIFIED_MILESTONES.md`
  - `docs/fleet/WAVE44_MANIFEST.md`
  - `runtime/include/d2r/kernel32_rsrc_adapters.h`
  - `runtime/src/kernel32_rsrc_adapters.c`
- Manifests (in `build/w50-aggregate/manifests/`):
  - `HEAD.txt` — HEAD, subject, freeze timestamp, candidate list
  - `candidate-inputs-LIVE.sha256` / `candidate-inputs-FROZEN.sha256` — both
    sides hashed and equal at freeze
  - `frozen-tree.sha256` — 1884 files, all hashed before the first run
  - `Makefile-LIVE-at-freeze.sha256` — `257b5488…` (== HEAD Makefile)
- Post-run verification: all six candidate inputs re-hashed OK; the frozen
  source tree is byte-identical to the pre-run manifest (`post-run-drift.txt`:
  "NONE"). No green claim rests on mutable inputs.

## 2. Environment

- aarch64 Linux, 10 CPUs, gcc 16.1.1, clang 22.1.8, Python 3.14.7,
  SDL3 3.4.16 + FFmpeg via pkg-config present.
- Compiler budget: all direct builds used **gcc only** (nice -n 10, -j3 max);
  clang/g++/clang++ appear only inside the committed registration/header
  gates' own published dual-toolchain design. Toolchain count for the lane:
  gcc + clang = 2 (within the bounded-aggregate allowance).
- Command budget: every command `timeout 300s`; measured total **133 s**
  (budget 600 s) — `build/w50-aggregate/logs/budget.txt`.
- Storage: `build/w50-aggregate/` totals **53 MB** (cap 1 GiB); nothing
  pruned, logs and manifests kept.

## 3. Command ledger (frozen tree only)

| # | Command (cwd = frozen snapshot) | rc | secs |
|---|---------------------------------|----|------|
| 1 | `python3 tools/repo_guard.py tree` | 0 | 0 |
| 2 | `make CC=gcc BUILD_DIR=…/out/poc poc` | 0 | 0 |
| 3 | `make CC=gcc BUILD_DIR=…/out/test test` | 0 | 84 |
| 4 | `make -j3 CC=gcc BUILD_DIR=…/out/runtime runtime` | 0 | 13 |
| 5 | `make CC=gcc BUILD_DIR=…/out/excel test-excel-compile` | 0 | 1 |
| 6 | `python3 tests/glm_wave46/excel_registration_test.py` | **1** | 0 |
| 7 | `python3 tests/glm_wave47/public_header_test.py` | 0 | 3 |
| 8 | `make CC=gcc test-audio-cleanup-retry` | 0 | 6 |
| 9 | `make CC=gcc test-audio-runtime-integration` | 0 | 5 |
| 10 | `python3 tests/glm_wave47/audio_registration_test.py` | 0 | 21 |

Logs: `build/w50-aggregate/logs/*.log`. The audio/excel recipes froze their
own per-run inputs into unique run dirs under the snapshot's `build/`
(`run-1791446344023151116`, `run-1791446349208029286`, …) with
`LIVE_DRIFT=[]` in both audio lanes.

## 4. Results — actual passed / failed / skipped

**PASSED (9/10 commands):**
- `repo_guard tree`: "clean — no Blizzard binaries/assets tracked (0 violations)".
- `make poc`: `fib(10) = 55`, `PASS: recompiled x86 matched expectation`,
  2 functions lifted.
- `make test`: rc=0. 135 unittest cases across 7 suites all ok
  (33+17+13+12+21+15+24), `test_pe: PASS`, MPQ/intake/third-party ok,
  `test-boot-tools` ok (boot_runner 24 cases, 58 s — authored fixtures only).
- `make runtime`: rc=0. **31/31 module rows PASS** (all 30 `runtime/src/*_test.c`
  modules incl. `kernel32_rsrc_adapters` — i.e. the frozen uncommitted
  adapter candidate compiles and passes its committed test — plus
  address_space self-test) and 22 extra-target assertion rows PASS
  (threads, asset-io, winshim layout/semantics, virtualalloc-reserve, advapi,
  kernel32 text/boot/sync/files, file-access, gdi32, sockets, winsock, fp80,
  audio-stubs, dispatch-contracts, memory lifecycle/access, seh-contract,
  storm-harness). 0 FAIL rows.
- `test-excel-compile`: "synthetic: PASS (primitive widths, holes, defaults,
  link order, rejection, 2000 malformed inputs)".
- `public_header_test.py` (committed W47 version): **overall PASS** — d2pal,
  dt1, dsound_adapters, game_audio_binding × {C11/gcc, C11/clang, C++17/g++,
  C++17/clang++, C++ link run ×2}, "frozen source drift: none".
- `test-audio-cleanup-retry`: OK, `LIVE_DRIFT=[]` (gcc).
- `test-audio-runtime-integration`: OK, `LIVE_DRIFT=[]` (gcc).
- `audio_registration_test.py`: 10/10 tests OK (structure, provenance,
  census, focused gcc+clang runs, sanitize twin, failure propagation).

**FAILED (1/10 commands — the only red):**
- `tests/glm_wave46/excel_registration_test.py`: **6/7 pass, test_2 FAIL** —
  `Makefile:1111 mentions excel outside the registration block`. See §5.

**SKIPPED (explicit, structural):**
- Inside `make runtime`: `d2pal: classic pl2 real-file regression: SKIP (file
  absent)` and `dt1: real v4.1 tilesets not present, skipping` — private game
  assets are intentionally absent from the frozen closure (no build/game
  copies per brief). Both skip loudly; neither was converted to PASS.
- Not run (optional private-asset / out-of-scope opt-ins, reported missing
  rather than run): `tests/glm_wave47/tbl_portable_test.py --real`,
  `test-d2s-bundle` real-bundle cases, `test-cine-real-sanitize`, the excel
  5-arg TXT/reference mode, W47 recipe `--sanitize` twins outside the
  registration gate, `runtime-sanitize`, and any clang-driver direct build
  (kept gcc-only within the 2-compiler budget).
- No boot of any kind (W49 retains sole boot ownership); no relift, no
  archive build.

Note for readers of the audio logs: lines such as `PASS media FAILED: …` are
fault-injection **case labels** inside passing lanes (exit 0), not failures.

## 5. Failure diagnosis (read-only) — excel registration gate

`tests/glm_wave46/excel_registration_test.py::test_2_default_invocation_is_synthetic_and_asset_free`
requires every Makefile line containing the substring "excel" to belong to the
W46 `test-excel-compile` registration block (anti-smuggling of unregistered
excel wiring). Commit `e8efe46` added the W47 audio registration block whose
comment line 1111 reads:

```
## succeeding terminal w46-excel_register per FLEET_WAVE47): registers the
```

That comment contains "excel" outside the W46 block, so the gate fails **at
HEAD itself** — both the gate and the W47 block landed in the same commit, so
this is a committed-gate regression (a comment-wording collision), not
caused by any wave-50 edit and not adopted from any in-flight change. The
W46 registration block itself is byte-exact intact (audio gate's preservation
check confirms this independently).

## 6. Non-adopted concurrent drift (explicit)

Live shared tree changed during the lane and was **not** adopted:
- At freeze, 4 further tracked modifications appeared after the candidate
  list was hashed: `platform/apple/apple_session.{c,h}`,
  `platform/apple/checks/session_audio_test.c`,
  `tests/glm_wave47/public_header_test.py` (w50-apple-audio / w50-excel-header
  in flight) — excluded from the frozen closure.
- Mid-run, the live **Makefile** changed `257b5488…` → `6442f745…`
  (w50-media-register active) and `platform/host/boot_probe.c`,
  `tools/recomp/run_boot.py` were modified (boot-owner lanes). None of these
  entered the frozen tree; every verdict above binds to the hashes in §1.
- Evidence: `manifests/post-freeze-live-drift.txt`,
  `manifests/post-run-drift.txt`.

## 7. Exact closure

Every result in §4 is bound to: HEAD `e8efe46` + the six hashed candidate
inputs, verified byte-identical before and after all runs. This is **not** a
claim about the current mutable tree: the live Makefile has already drifted
(§6), and the excel gate red (§5) means HEAD is not fully green even before
wave-50 edits. No gameplay, boot, device, hardware or whole-project claim is
made or implied; runtime asset rows remain as published (2 structural skips).

## 8. Proposals (files not owned by this lane)

1. **Makefile owner (w50-media-register):** reword Makefile line 1111 to drop
   the literal "excel" substring outside the W46 block, e.g.
   `## succeeding terminal w46 registration lane per FLEET_WAVE47): registers the`
   — comment-only, zero semantic change, restores
   `tests/glm_wave46/excel_registration_test.py` to 7/7. (Outbox entry sent.)
2. **Root/gate owners (optional alternative):** if the W47 comment wording is
   preferred as-is, `test_2` in `tests/glm_wave46/excel_registration_test.py`
   would need to scope its mention-scan to lines outside all registration
   blocks — more invasive; option 1 is the minimal repair.

## 9. Next

After the Makefile comment repair lands, re-run only command 6 against the
then-HEAD frozen closure to flip the aggregate to fully green, then root can
commit the wave-50 aggregate evidence. Remaining uncovered surface for a
future aggregate: sanitizer twins and clang-driver direct builds (compiler
budget), and the private-asset opt-ins listed in §4 if a lane freeze ever
includes `priv/` inputs legitimately.
