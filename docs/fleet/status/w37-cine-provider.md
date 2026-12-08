# w37-cine-provider

FILES:
- platform/host/cine_playback_provider.c
- platform/host/cine_playback_provider.h
- tests/astra_wave37/cine_playback_provider_test.c
- docs/fleet/CINE_PLAYBACK_PROVIDER.md
- docs/fleet/status/w37-cine-provider.md
- outbox/w37-cine-provider.md

STATUS: done for the opt-in concrete adapter and isolated routed real decoding;
production surface integration remains blocked. READY TO COMMIT exactly the
files above. Existing modules/build rules are unchanged by this owner.

VERIFY:
```sh
ulimit -c 0
bash build/w37-cine-provider/verify-e1ug324l/verify.sh > build/w37-cine-provider/verify-e1ug324l/results.log 2>&1
cat build/w37-cine-provider/verify-e1ug324l/results.log
python3 - <<'PYDRIFT'
import hashlib, json
from pathlib import Path
out = Path('build/w37-cine-provider/verify-e1ug324l')
m = json.loads((out / 'manifest.json').read_text())
drift = [p for p, h in m.items() if hashlib.sha256(Path(p).read_bytes()).hexdigest() != h]
print('input drift:', drift)
assert not drift
PYDRIFT
python3 tools/repo_guard.py tree
```

Actual output:
```text
authored provider: PASS frames=2 IAT/binding/copy/clock/lease/rollback/teardown
real provider: PASS frames=184 dimensions=640x240 IAT/binding/FFmpeg/copy/guards/teardown (no vendor parity)
authored provider: PASS frames=2 IAT/binding/copy/clock/lease/rollback/teardown
real provider: PASS frames=184 dimensions=640x240 IAT/binding/FFmpeg/copy/guards/teardown (no vendor parity)
authored provider: PASS frames=2 IAT/binding/copy/clock/lease/rollback/teardown
real provider: PASS frames=184 dimensions=640x240 IAT/binding/FFmpeg/copy/guards/teardown (no vendor parity)
input drift: []
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

GCC/Clang normal and Clang ASan+UBSan authored/real lanes passed, sequential
nice-10 compilers on a unique frozen source snapshot. Exact full compiler and
fresh snapshot commands are in CINE_PLAYBACK_PROVIDER.md and the run's verify.sh.
First exploratory snapshot failed a fixture cursor-rewind assertion; corrected
before the final frozen run. No aggregate/canonical rebuild, git writes,
installation, nested agents or schedules. Real fixture and outputs stay under
build/w37-cine-provider only (input read from existing build/dbg_bliz.bik).

PROPOSALS: native graphics owner implements the scoped lease in
cine_playback_provider.h from its private active Glide allocation records.
The w36 surface proposal was read and followed; current GDI snapshots do not
satisfy it. Build owner may add an opt-in isolated test recipe; do not activate
Bink in boot/newgame_runtime from this result. Binding header/docs owner may
update stale wording that no frame import routing exists.

NEXT: review the surface lease contract with the future native Glide owner.
Keep gameplay uninstalled until real lock lifetime/capacity integration exists.
No guest boot, sound/presentation or vendor colorimetry/timing parity claimed.
