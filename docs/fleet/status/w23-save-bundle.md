# w23-save-bundle status

STATUS: done — exact manifest bundle validated against the frozen current
strict-policy save core. Real tables + synthetic records only, not real
game-save compatibility. No runtime defect demonstrated or core edit needed.

FILES / READY TO COMMIT (exact completed paths):
- tests/astra_wave23/save_bundle_test.c
- docs/reversing/D2S_BUNDLE_ACCEPTANCE.md
- docs/fleet/status/w23-save-bundle.md
- docs/fleet/outbox/w23-save-bundle.md

Private evidence only: build/w23-save-bundle/run-d0ab2mii/ frozen inputs,
verify.py, verify.log, verify-igaolc_g/ final results and verify-kbu1ckjt/
passing draft. Do not stage tables, generated expected.inc, snapshots,
verifier or compiler products.

VERIFY (executed; rerun from worktree root):

```sh
python3 build/w23-save-bundle/verify.py
python3 tools/repo_guard.py tree
```

Actual output, apart from expanded compiler command lines:

```text
Manifest target and tables: 6/6 size + SHA256 match
Independent oracle: 659 codes, 98 types; armor/weapon/stackable/tome/quest = 202/306/46/2/27
save_bundle: 659 items, 81921 checks, 0 failures
save_bundle: 659 items, 81921 checks, 0 failures
save_bundle: 659 items, 81921 checks, 0 failures
save_bundle: 659 items, 81921 checks, 0 failures
Frozen input drift: 0; live source/manifest/target drift: 0
VERIFY: PASS (gcc/clang plain + ASan/UBSan)
Evidence: /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w23-save-bundle/verify-igaolc_g
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

One nice10 compiler at a time; GCC/Clang C11 -Wall -Wextra -Werror, plain
and ASan/UBSan with leak detection and halt-on-error. No diagnostics.
Read all requested fleet and predecessor reports/tests. Independently
computed fixed-point type inheritance gives 659 codes / 98 types. All codes
roundtrip at top level and as socket children in each of four containers
(5272 synthetic documents per lane). Twelve unknown-code cases reject in
both header-strictness modes, stop lookup at the unknown code, and preserve
byte-exact fallback under both legacy APIs. Input and current core hashes
are recorded in the acceptance report and private inputs.json/results.json.

PROPOSALS: own outbox requests additive manifest/report linkage by its
owner, optional private-fixture runner integration by the test owner, and
aggregate verification by w21-aggregate. No runtime change requested.
NEXT: wire explicit manifest validation at schema selection and separately
validate a consented read-only corpus of full game-produced saves.

Limitations: test reproduction requires retained private inputs and runner;
no clean-checkout/CI claim. No real saves read or written; publisher
authenticity, BIN/TXT equivalence, real-save compatibility and 335-byte
initial-save support remain unproved. No shared aggregate builds were run;
w21-aggregate owns make poc/test/runtime. Preserved inherited dirt; no git
writes, shared outputs, installs, delegation or schedules. No boot, world
frame, guest resume, Apple launch or multiplayer evidence added; exclusive
boot owner remains w22-world-unit. Reported native menu/hero/save and
15/46 reviewed-target frontier unchanged.
