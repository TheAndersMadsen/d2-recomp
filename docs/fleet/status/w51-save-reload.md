W51 save/reload: PARTIAL; bounded diagnostics finished, no active boot.
Exactly two180s runs against frozen W47 probe/archive; both rc4 timeout,
unresolved0. W49 initial save loads camp. Run2 Save and Exit writes valid980-byte
D2S and returns main menu. Reload input assumed character selection; Return
leaves main menu, so reload-after-save and round-trip camp are NOT proven.
No gameplay/combat/strict acceptance. No production changes or extra run.

READY TO COMMIT (reports only; result remains partial):
- docs/fleet/W51_SAVE_RELOAD.md
- docs/fleet/status/w51-save-reload.md
- docs/fleet/outbox/w51-save-reload.md

Evidence: ignored build/w51-save-reload/run1/ and run2/.
Orderly save: build/w51-save-reload/run2/saves-after-exit/WFortyNineAsh.d2s
SHA256 e0771b8c5d63d862a18dfe80928cc183bc4347e5828c6819a0faad462685aeb1

Root rerun (read-only):
python3 -B build/w51-save-reload/verify.py
python3 -B build/w49-character-create/verify.py
python3 -B tools/repo_guard.py tree

Verified:293 inherited files unchanged;91 evidence files;13 read-only private
assets;68 original probe inputs;13 exact PNG/PPM pairs;logical bytes2056477253
at initial verification, under2GiB. Full actual output in W51 report and ignored
verification.txt. Input/probe/archive/save hashes preserved. W49 saves untouched.

NEXT: separately authorized bounded reload of a private copy of run2's orderly
save, explicitly clicking Single Player from main menu before selecting hero.
No production fix proposed; observed blocker is input plan, not engine failure.
