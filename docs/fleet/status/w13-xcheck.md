# w13-xcheck — wave 13

State: **DONE — READY TO COMMIT** (2026-10-07).

Task: finish reproducible decoder cross-check packaging. Predecessor w12-xcheck
left no status/outbox (provider rate limit, no result); inherited package is
abyss-harvest's untracked xcheck tooling. Preserved it intact, then closed the
one real packaging gap: runner-classified unsupported cases (exit 4) were
silently merged into `_fail` buckets and `summary.json` had no unsupported
record, and no synthetic test exercised the unsupported path. No engine
rewrite; no real corpus, no downloads.

## Completed and verified

- `classify()` in `tools/xcheck/abyss_xcheck.py`: exit 0 pass, exit 4
  unsupported, everything else (2/3/255) fail. Unsupported is its own outcome
  bucket, its own `summary["unsupported"]` list, and its own `_unsupported`
  per-kind counter — never a pass.
- CLI reporting: per-archive counts now show `unsupported`; final line prints
  `failures: N unsupported: M`; sweep exits nonzero when failures OR
  unsupported exist (exit 0 only when every checked member passed).
- `members.jsonl` rows now carry an explicit `outcome` field.
- Small robustness fix: a timeout in the archive `list` stage no longer raises
  an uncaught exception mid-sweep; it is recorded as a list-stage failure.
- Output root configurable via `XCHECK_BUILD_ROOT` env (default unchanged:
  `build/abyss-harvest`), so per-agent runs stay isolated; used
  `build/w13-xcheck/**` for all my runs (3.3 MB, gitignored).
- Synthetic suite grown 12 → 15 tests, GCC + Clang, all green:
  - `test_classify_exit_codes` — 4 never maps to pass;
  - `test_non_woo_font_reports_unsupported` — binary-level exit 4,
    `UNSUPPORTED` diagnostic, empty stdout (no measurement JSON to score);
  - `test_run_counts_unsupported_separately_not_as_pass` — new
    `archive_multi()` helper builds a listfile-bearing multi-member archive,
    then the full `run()` pipeline reports `{'raw_pass': 1,
    'font_unsupported': 1}`, `failures == []`, `len(unsupported) == 1`.
- End-to-end CLI demo on one tiny synthetic archive: outcomes
  `{"font_unsupported": 1, "raw_pass": 1}`, `failures: 0 unsupported: 1`,
  **CLI exit 1** — an unsupported-only sweep is not a pass.
- Owned C compiled warning-clean under both compilers (`-Wall -Wextra
  -Werror` on owned sources during both suite runs).
- Input hashes frozen before runs, re-verified after: no drift
  (`build/w13-xcheck/logs/input-hashes.txt`).
- `python3 tools/repo_guard.py tree` clean. Stray `__pycache__` dirs removed
  from owned paths.
- Outbox: no cross-agent requests received; no requests sent (nothing
  blocking). `docs/fleet/outbox/w13-xcheck.md` records this.

## READY TO COMMIT — exact file list

1. tools/xcheck/abyss_xcheck.py
2. tools/xcheck/abyss_stages.py
3. tools/xcheck/abyss_inventory.py
4. tools/xcheck/abyss_xcheck.c
5. tools/xcheck/abyss_stages.c
6. tests/xcheck/test_abyss_xcheck.py
7. tests/xcheck/test_abyss_stages.py
8. docs/research/prior-art/abyssengine.md
9. metadata/prior-art/abyssengine.toml
10. docs/fleet/status/w13-xcheck.md
11. docs/fleet/outbox/w13-xcheck.md

Excluded: `__pycache__/**` (removed), `build/**` (ignored), reference clones
under `reference/` (ignored). Items 2–9 are unchanged from abyss-harvest's
verified state (still untracked, so they must ship in this commit); items 1
and 6–7 carry this wave's edits.

## VERIFY commands + actual outputs

```sh
nice -n 10 make test-xcheck
# (default build root build/abyss-harvest) — equivalent discover run verified:
CC=gcc    nice -n 10 env XCHECK_BUILD_ROOT=$PWD/build/w13-xcheck/gcc \
  python3 -m unittest discover -s tests/xcheck -v
# Ran 15 tests in 2.519s — OK
CC=clang  nice -n 10 env XCHECK_BUILD_ROOT=$PWD/build/w13-xcheck/clang \
  python3 -m unittest discover -s tests/xcheck -v
# Ran 15 tests in 1.915s — OK
python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

CLI classification demo (synthetic, ~1 s, no game data):

```sh
python3 - <<'EOF'
import importlib.util
from pathlib import Path
spec = importlib.util.spec_from_file_location("t", "tests/xcheck/test_abyss_xcheck.py")
t = importlib.util.module_from_spec(spec); spec.loader.exec_module(t)
p = Path("build/w13-xcheck/cli-demo"); p.mkdir(parents=True, exist_ok=True)
t.archive_multi(p / "font-sweep.mpq",
                [("(listfile)", b"(listfile)\r\ndata\\font\\odd.tbl\r\n"),
                 ("data\\font\\odd.tbl", b"NOPE" + bytes(28))])
EOF
nice -n 10 env XCHECK_BUILD_ROOT=$PWD/build/w13-xcheck/cli \
  python3 tools/xcheck/abyss_xcheck.py --assets build/w13-xcheck/cli-demo \
  --limit 10 --out build/w13-xcheck/cli/out; echo "exit=$?"
# font-sweep.mpq {'pass': 1, 'unsupported': 1}
# failures: 0 unsupported: 1
# exit=1   (retained: build/w13-xcheck/cli/out/summary.json)
```

Logs: `build/w13-xcheck/logs/{input-hashes.txt,synthetic-gcc.log,synthetic-clang.log}`.

## Limitations (honest)

- Real 1.4 GB corpus NOT rerun, per brief. Historical abyss-harvest numbers
  (552 attempted / 457 pass / 95 nonpassing) predate classification: under the
  new summary the 2 non-Woo font exclusions would be reported as
  `unsupported` (93 failures + 2 unsupported; exit still 1). Nothing that was
  a failure becomes a pass.
- `abyss_stages.py` still counts an unhandled compression mask (runner exit 4)
  as a failure with a retained repro, deliberately: against real sectors an
  unhandled mask is a genuine native coverage gap, unlike the member-level
  font precheck which the runner explicitly classifies as unsupported.
- Font remains a layout-only check (no native TBL decoder exists); upstream
  single-unit aborts (exit 255) and embedded-header failures remain failures —
  upstream oracle limitations, never scored as native passes.
- Synthetic work only: no gameplay, boot, device or determinism claims made or
  implied.

## NEXT

Root commits the package (all 11 files above). Optional follow-up (needs root
authorization, outside my brief): one bounded real-corpus rerun against
`priv/game/1.14d` with `--limit` reduced, to regenerate summary.json under the
new classification. Blocker for that: explicit go-ahead, since the brief
forbids the 1.4 GB sweep this wave.
