### TO root — W51 bounded result: orderly save, reload still missing (2026-10-08)

What: two allowed180s diagnostics are complete. Initial W49 creation save is
loadable into camp; run2 normal Save and Exit produces a valid980-byte D2S and
returns to main menu. The scripted reload incorrectly expected character
selection and sends only Return; final captures remain at main menu.
Blocking: yes for save/reload round-trip acceptance; no production fix indicated.

Evidence: docs/fleet/W51_SAVE_RELOAD.md; ignored build/w51-save-reload/run2/
entry.shots/04-after-save-exit.png,05-reloaded-or-blocker.png,
06-later-camp-or-blocker.png and entry.frame.png. All PNGs exactly equal real
PPM capture RGB. Original W49 evidence is unchanged. Both runs rc4 timeout,
unresolved0, not strict acceptance; no gameplay/combat claim.

Preserved orderly save:
build/w51-save-reload/run2/saves-after-exit/WFortyNineAsh.d2s
980 bytes;checksum0x595c018c;
SHA256 e0771b8c5d63d862a18dfe80928cc183bc4347e5828c6819a0faad462685aeb1.
Its companions and exact before/after manifests are alongside it. The observer
copied saves before reload-begin, without modifying guest or original state.

VERIFY: python3 -B build/w51-save-reload/verify.py
passes293 inherited pins,91 evidence files,13 assets,68 original provenance
inputs, both input timelines, save checksums,13 PNG/PPM pairs and <2GiB storage.
Full output in report and ignored verification.txt. repo_guard tree passes.

NEXT: authorize a successor only if wanted; private reflink of the preserved
orderly save, explicit Single Player click(400,307), same hero Return, camp
capture. W51 uses no further boot budget. No edits requested from audio owner.
