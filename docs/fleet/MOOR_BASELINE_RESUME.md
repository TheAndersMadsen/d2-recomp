# Blood Moor baseline and seed-provenance repair

2026-10-11, starting revision4f4d962b. Root + waypoint_resume independently
viewed fresh shot25: **Blood Moor / v1.14b / EXPANSION**. Normal input crosses
from camp into the wilderness; no teleport, packet injection or save-bit edits.
Cold Plains exit/waypoint remains unlocated. This is a new baseline with a
pinned documented source bundle, not an exact historical starting-state replay.

## Why provenance needed a fix

Both reviewers found walkfix seed1 byte-identical to its post-run sandbox.
`run_boot.save_state()` copies guest output back to STATE/files. Historical
reports list those filenames but exclude their starting hashes from frozen
source provenance; the77 source entries do not bind saves. seed11 is the source
named in the historical walkfix report, but its old pre-input identity cannot
be recovered from that report. No map ID alone proves complete RNG equivalence.

`tools/recomp/run_boot.py` now adds `install.state_files_before`: relative path
mapped to size and SHA256 of the copied sandbox bytes, before guest execution.
The existing `state_files` list remains compatible. Later guest writes/save-back
cannot replace the report's input digest. This does not repair old manifests
retroactively or snapshot live RNG state.

Root independently ran:

- `python3 -B tests/astra_waypoint_state/boot_state_provenance_test.py`:3 tests
  passed, including mocked guest write/save-back and independent digest values.
- `nice -n 10 make -j1 poc test runtime`:exit0;
  `/tmp/d2-moor-resume-gates.log`, session69838 completed.
- Additional reviewer check `tests/test_summarize_boot_report.py`:35/36 passed;
  `test_initial_save_present` relies on an absent historical W12 sandbox save.
  This fixture-dependent failure remains open; no full optional-suite pass claimed.

## Fresh bounded experiment

Command executed:

```sh
nice -n 10 python3 build/moor-resume/run.py run1 build/moor-resume/baseline.txt
```

Frozen input is also tracked as `metadata/boot/single-player-moor-baseline.txt`.
It retains walkfix commands through after-map, omits save/exit, and logs done.
Private runner copies run1 sandbox/probe/image with reflinks, overwrites the
four save files from `build/impl-actexit/seed11/files/Diablo II/Save`, rebinds
output descriptors, preserves historical registry arguments, and bounds guest
execution210s with host ceiling220s. No guessed host-memory offsets used.
Use a NEW run directory for reproduction; never overwrite this evidence.

- PE1.14b SHA256 `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
- Retained walkfix probe SHA256 `5d2f782d4320376b9f28a3d70dc9330869cf3fcc825fd5a5d33c0019789d0b8f`.
- d2s SHA256 `94214825e58ea0a89ae49ad5a6aa6066fd24b4670e86e2d852178e3104979369`.
- ma0 SHA256 `427758ef986d42d6d007048f4fd657199eac2bc804ad4ec5f87420612bf7161a`.
- map SHA256 `2c2e0b4d313deae7f5b7b474b4e699bca7eaaca52d107bb8f602fb8c3a0d7991`.
- key SHA256 `72d69744f69c0328f3350448bdb536020b97701d879327b4a5fa1f9cdfc60159`.

Manifest records load0.17/0.64/0.87, free65,478,266,880 bytes, start10:09:59UTC,
PID1313216. Session50388 completed, outer runner0, guest watchdog4 at210.061s.
All213 steps executed,27 shots; route completed at3320 presents, final4959,
unresolved0. Root verified actual probe/image/input hashes and all four save
files against manifest AND source bytes. Saves unchanged; independent d2s
checksum0x952cb033 matches stored. No save-execution claim (tail omitted).

Evidence under `build/moor-resume/run1/`:

| File | SHA256 |
|---|---|
| manifest.json | `edc25ceb6162775e981475e3a786fa97d7cf32431aa19e693f95cf4a77fcb2fb` |
| baseline.png | `9738ae4189d5e93c6584fec0ad0b7633d37a736195397d58e1cb643fa8839bb4` |
| input.txt | `3284c662b13b269dfb6d01756d63ffc5e2e9520531944f893d5eaabb87b29d9a` |

Original assets/version limits: BOOT_INVENTORY_RESUME.md. Uses frozen lifted
original1.14b code and effective1.14b patch assets on ARM64 Linux, not a fresh
HEAD gameplay build or target1.14d/native Apple acceptance. Shared archive
unchanged. No active jobs or agents remain.

Next: extend this exact seed/input baseline with short ordinary exploration
legs chosen from its fresh world/automap frames. Require a visible Cold Plains
transition before any waypoint activation/travel claim. Preserve source bundle
and evidence; do not substitute the different waypoint-test seed.
