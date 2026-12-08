# w36-cine-surface-contract — 2026-10-07

FILES:
- `docs/fleet/CINE_SURFACE_RESOLUTION.md`
- `tests/astra_wave36/cine_surface_resolution_test.c`
- `docs/fleet/status/w36-cine-surface-contract.md`
- `outbox/w36-cine-surface-contract.md` (root outbox path explicitly authorized
  by this task; not the usual docs/fleet/outbox path)

STATUS: done — source investigation, exact proposed API/callsite, and real
public-GDI evidence test complete. Production integration BLOCKED: there is no
native Glide active-lock owner supplying capacity plus a lifetime pin. No fake
resolver, production edits, pixel-copy duplicate tests, or playback activation.

READY TO COMMIT: exactly the four files above. Inherited changes preserved.
Read docs/FLEET.md, docs/fleet/README.md, wave-36 ownership and prior cine ABI /
playback proposal. No applicable AGENTS.md found in the searched ancestry/tree.

VERIFY: frozen closure `build/w36-cine-surface-contract/verify-n2zn7xqg`.
`manifest.json` contains SHA256s of runtime headers, user32shim.c,
address_space.c and the authored test. Separately frozen source/ABI documents
are in `evidence/` with `evidence-manifest.json`. Full fresh-freeze reproduction
is in CINE_SURFACE_RESOLUTION.md. Exact compile/run commands used:

```sh
out=build/w36-cine-surface-contract/verify-n2zn7xqg
src="$out/src"
for cc in gcc clang; do
 nice -n 10 "$cc" -std=c11 -Wall -Wextra -Werror -O1 -g -I"$src/runtime/include" "$src/tests/astra_wave36/cine_surface_resolution_test.c" "$src/runtime/src/user32shim.c" "$src/runtime/src/address_space.c" -pthread -o "$out/test-$cc" && nice -n 10 "$out/test-$cc" >"$out/$cc.log" 2>&1 || exit 1
 cat "$out/$cc.log"
done
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -I"$src/runtime/include" "$src/tests/astra_wave36/cine_surface_resolution_test.c" "$src/runtime/src/user32shim.c" "$src/runtime/src/address_space.c" -pthread -o "$out/test-san" && ASAN_OPTIONS=detect_leaks=1 nice -n 10 "$out/test-san" >"$out/san.log" 2>&1
cat "$out/san.log"
```

GCC 16.1.1 and Clang 22.1.8; sequential nice-10 compiles, each exited 0.
All three runs printed the same output (including the expected GDI diagnostic):

```text
d2r-user32: StretchBlt without a 32bpp dst DIB draws nothing (8bpp DIB -> window DC publishes present info)
cine surface evidence: PASS public-GDI lifecycle / stale mapped address / snapshot-not-lease / RW translation
cine surface provider: BLOCKED no native Glide lock owner or public capacity+lease API
```

Drift command, rerun after testing/documentation:

```sh
python3 - <<'PY'
import hashlib,json,pathlib
out=pathlib.Path('build/w36-cine-surface-contract/verify-n2zn7xqg')
for f in ['manifest.json','evidence-manifest.json']:
 m=json.loads((out/f).read_text())
 d=[p for p,h in m.items() if hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()!=h]
 print(f+' drift:',d)
 assert not d
PY
python3 tools/repo_guard.py tree
```

```text
manifest.json drift: []
evidence-manifest.json drift: []
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

`git diff --check -- docs/fleet/CINE_SURFACE_RESOLUTION.md tests/astra_wave36/cine_surface_resolution_test.c`
exited 0 (no output). Explicit byte-level whitespace/newline checks also passed
for both new files, since untracked files are not covered by git diff.

LIMITS: test exercises actual public DIB creation, selection/deletion, snapshot,
reset/reuse and arena permission APIs. It proves no live Glide lease, concurrent
pin implementation, packed presentation, vendor conversion parity, audio or game
playback. No global aggregate/canonical build, boot, git writes, installs,
schedules, nested agents or private game bytes. Aggregate green is not claimed.

PROPOSALS: graphics ownership needs a native Glide lock registry and scoped
`d2r_cine_surface_with_locked_destination` seam specified in the contract.
Invoke only around the host wrapper's `d2r_cine_binding_copy`; copy failures
must use the routing owner's explicit failure path. GDI snapshots/page queries
cannot authorize the callback. Unlocked/dead/wrong-arena/wrong-pitch surfaces
must reject before invoking it; these future provider behaviors are not claimed
as implemented by this test.

NEXT: assign a graphics owner to implement allocation-recorded capacity and
active-lock lifetime, with negative unlocked/released/wrong-context tests,
before opting guest playback in. Routing owner can finish isolated ABI routing
without installing a playback table in production.
