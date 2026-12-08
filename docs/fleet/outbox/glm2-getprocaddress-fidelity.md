# outbox — glm2-getprocaddress-fidelity (wave 44)

FILES:
- tests/glm_wave2/getprocaddress_fidelity_test.c (new — 8-row fidelity
  harness; drives the shipped pair through the dispatcher only)
- docs/fleet/GETPROCADDRESS_FIDELITY.md (new, 107 lines)
- docs/fleet/status/glm2-getprocaddress-fidelity.md (new)
- docs/fleet/outbox/glm2-getprocaddress-fidelity.md (new)
- build/glm2-getprocaddress/ (gitignored: binaries + per-run report.json)

VERIFY:
- gcc -std=c11 -Wall -Wextra -Werror -Iruntime/include -o
  build/glm2-getprocaddress/bin/gpa_fidelity_gcc
  tests/glm_wave2/getprocaddress_fidelity_test.c runtime/src/misc_adapters.c
  runtime/src/winshim.c runtime/src/user32shim.c runtime/src/dispatch.c
  runtime/src/cpu.c runtime/src/pe_image.c runtime/src/address_space.c
  -pthread -lm  → OK (clang same line → OK)
- ./build/glm2-getprocaddress/bin/gpa_fidelity_gcc  → tail:
  [R08] gpa-nonmodule-handle-126 real=NULL; code undocumented,
  module-not-found convention shipped=0 + 126 (presence first) PASS
  getprocaddress-fidelity: 8/8 rows match the real Win32 contract;
  0 mismatch(es)  — exit 0 (gate green on the current tree; clang table
  byte-identical, exit 0)
- Exit semantics: 0 = faithful or SKIP; 1 = MISMATCH rows listed (regression
  gate). SKIP paths proven organically during bring-up (PE rejected /
  surface unreachable), e.g. build/glm2-getprocaddress/
  getprocaddress-fidelity-931249/report.json contains
  "skip": "GetModuleHandleA/GetProcAddress not reachable in this build",
  exit 0.
- make poc test runtime → exit 0; tail: "runtime winshim: PASS / PASS
  runtime/winshim" (and PASS runtime/tbl; the tbl_test.c:141 FAIL prints
  are pre-existing inside the passing suite — not this lane's files).
- python3 tools/repo_guard.py tree → "repo_guard: clean — no Blizzard
  binaries/assets tracked (0 violations)"

STATUS: done.

PROPOSALS: none owed. Characterization REFUTES the need for 126/127 or
presence-ordering diffs in the current tree (failing paths already set
exactly 126/127; success paths already preserve stale errors, which is the
documented Win32 behavior for these two APIs; misc_adapters.c lines
210-216/453-460/496-512 are the pin sites). Latent, evidence-free, NOT
proposed: forwarder-export resolution (0 forwarders in both shipped
images) and a KERNEL32-ordinal bypass of the deny policy (zero KERNEL32
ordinal thunks in both images).

NEXT: boot lane re-runs the canonical ring on the current tree — both
module-pair suspects are refuted and TLS P1 is applied, so the spin driver
must be FLS_FAMILY §5 item 1 or 2 (EncodePointer XOR-emulation state /
emulated-FLS slot-0 function-pointer contract). If a future regression
flips a row, this test exits 1 listing it — that is the acceptance gate
for any pair touching misc_adapters.c/winshim.c.
