# status: root BRANCHIND closure probes — LANDED (2026-10-10)

Both named permanent census gaps verify outright with the CURRENT
harness (no tooling changes):

- D2Launch 0x6fa71ba0 (vtable tail-jump `jmp [eax+0x10]`):
  `python3 tools/recomp/difftest/run.py --funcs 0x6fa71ba0
  --supplement build/glm2-d2launch-widen2/d2launch_cj_supplement.jsonl
  --workdir build/glm2-d2launch-widen2/cj-probe --seeds 4 --seed-base 0
  --prefix 20001 --jobs 2 --pcode
  build/glm2-d2launch-widen2/d2launchw3/d2launchw3_pcode.jsonl --meta
  build/glm2-d2launch-widen2/d2launchw3/d2launchw3_meta.json --pe
  build/glm2-d2launch-widen2/sandbox/D2Launch.dll`
  -> pass 4/4 (emu=ok, lifted=ok); cj-probe2 x2 identical.
- D2MCPClient 0x6fa54298 (IAT tail-jumps): same shape without
  --supplement (already in d2m2_pcode.jsonl) into iat-probe{,2}
  -> pass 4/4; x2 identical.

Census: D2Launch 233/233, D2MCPClient 162/162 — FULLY CLOSED.
Evidence + policy rule: docs/fleet/BRANCHIND_CLOSURE.md.
Canonical: refresh-18 folds both probes as 1-row families.
