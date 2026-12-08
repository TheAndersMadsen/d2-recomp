# w42-new-host-headers — outbox

### TO root / orchestrator — MANUAL_ONLY registration for the new headers runner  (2026-10-07T21:35Z)
What: add a curated MANUAL_ONLY entry to `tools/check_test_registration.py`
for `tests/astra_wave42/host_integration_headers_test.py`, mirroring the
existing entry for `tests/astra_wave21/public_header_verify.py`:
command `python3 tests/astra_wave42/host_integration_headers_test.py`,
ci=no, note: "direct: dual-compiler C11/C++17 standalone probes plus
real-C-object C++17 link mains for the three new wave-42 host headers
(cine_graphics_lock, cine_packed_present, game_runtime_session); unique
per-run dirs under gitignored build/w42-new-host-headers/; serial nice -n10
compiles; required modules fail closed; sdl3 explicit logged dependency".
Why: the runner is new and currently classifies
`UNREGISTERED … needs human triage`:
```
$ python3 tools/check_test_registration.py --scan | grep host_integration
UNREGISTERED   tests/astra_wave42/host_integration_headers_test.py  ci=no
    no registration reference and no curated command; needs human triage
```
The file is not mine to edit; two consecutive green runs are published in
`docs/fleet/HOST_INTEGRATION_HEADERS.md` and
`docs/fleet/status/w42-new-host-headers.md`.
Blocking: no
