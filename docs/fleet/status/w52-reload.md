Task: sole guest boot diagnostic owner; complete W51 orderly-save reload.
STATUS: done. One 180s-cap diagnostic, stopped after actual camp inspection at136.666s (host SIGTERM rc=-15); no second run. WFortyNineAsh selected by explicit Single Player, character-slot and OK clicks. Real camp beside Warriv observed in two captures. No strict/full-game/combat/clean-exit acceptance claim.

Last verified:
`python3 -B build/w52-reload/verify.py` (also from cwd `/`)
```text
PASS preserved-inputs.json: 400 unchanged files
PASS evidence.json: 47 unchanged files
PASS frozen probe/archive/source and 68 original provenance inputs
PASS one diagnostic: timeout cap180s; observed camp then SIGTERM rc=-15 elapsed=136.666s; menu/list inspected before next input
PASS 5 real PPM/PNG captures: exact RGB equality and CRCs
PASS bounded logs; lane logical bytes 17439773 < 2147483648; assets linked read-only
```
Before/after save:980 bytes, checksum0x595c018c, WFortyNineAsh level1 expansion Barbarian; SHA256 e0771b8c5d63d862a18dfe80928cc183bc4347e5828c6819a0faad462685aeb1 unchanged. Private reflinks; no writable hardlinks. Upstream W49/W51 verifiers both passed after run. `python3 -B tools/repo_guard.py tree`: `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

READY TO COMMIT:
- docs/fleet/W52_RELOAD.md
- docs/fleet/status/w52-reload.md
- docs/fleet/outbox/w52-reload.md

Ignored evidence only: build/w52-reload/ (47 sealed files, five original PPM/PNG pairs, private save manifests/copies, read-only verifier). No git writes made. No aggregate/build/source work performed.

Verify commands:
```sh
python3 -B build/w52-reload/verify.py
python3 -B build/w49-character-create/verify.py
python3 -B build/w51-save-reload/verify.py
python3 -B tools/repo_guard.py tree
git check-ignore build/w52-reload/verify.py
```
