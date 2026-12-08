# outbox — glm2-boot-mining (wave 44)

FILES:
- tools/mine_boot_reports.py (new)
- tests/glm_wave2/test_mine_boot_reports.py (new)
- docs/fleet/ADAPTER_DEBT.md (new, 91 lines)
- docs/fleet/status/glm2-boot-mining.md (new)
- build/glm2-boot-mining/boot_mining.json, boot_mining.md (gitignored outputs)

VERIFY:
- python3 tests/glm_wave2/test_mine_boot_reports.py → 15 tests, OK
  (includes the explicit real-tree sweep: read-only snapshot-compare of all
  report.json under build/, SKIP-clean when evidence absent)
- python3 tools/mine_boot_reports.py --root build --out build/glm2-boot-mining
  → 107 reports / 118 runs / 34 waves; top debt rows in
  docs/fleet/ADAPTER_DEBT.md; selftest 365 + not-boot 1748 + unreadable 14
  excluded
- python3 tools/repo_guard.py tree → clean
- make poc test runtime → green (tail in final report)

STATUS: done.

PROPOSALS:
1. docs/fleet/OWNER_INDEX.md owner (w35-owner-refresh): when the next
   refresh runs, consider indexing the IJL11 lane question (no lane exists
   for IJL11!#2/#3/#5, unbound in 33 waves) — currently unclaimed surface.
2. w34-audio-contracts: DSOUND!#1/#2 are unbound in 90/33 reports; the
   `d2r_register_audio_stub_dsound_ordinals` registrar gap (BOOT_RUNNER.md
   §2) is the ready seam — contracts metadata exists, registration is the
   missing half.
3. w35-thread-membership: TlsGetValue dominates 64 surviving stall rings;
   a winshim TLS/get-last-error fidelity check would confirm or clear the
   top behavioral hotspot.
4. Boot-tail lane: 0x0068c9c9 remains the most frequent trap (17 reports,
   8 waves) — recorded here as lifter debt, deliberately not in the adapter
   list.

NEXT: re-run the sweep after the next boot wave freezes new reports; if a
report schema ever records world entry, extend the miner's outcome buckets
explicitly (it never infers success from exit codes).
