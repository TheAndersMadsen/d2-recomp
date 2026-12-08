# GHIDRA_FUNCTION_JSONL — per-function extractor for whole-document Ghidra exports

Lane glm2-ghidra-function-jsonl (wave 44 bench #54). Tool:
`tools/recomp/export_function_jsonl.py` (NEW, additive; `tools/ghidra/`
untouched). Retires the "manual grep dance" (`grep -a '"entry": N'` +
ad-hoc post-processing) carried twice as PROPOSALS 1 by the render lanes.

## Input

Any frozen export of the shape `tools/ghidra/export_pcode.py` (whole JSON)
or `export_pcode_jsonl.py` (JSONL) — the difftest lanes' `*_pcode.json[.l]`.
The JSONL shape is streamed (800 MB = one pass, bounded memory); census
exports (no `ops`) are rejected loudly.

## CLI

```
python3 tools/recomp/export_function_jsonl.py \
  --input build/glm2-d2win-difftest/d2u1_pcode.json \
  --function FUN_6f9119c0 \          # name, 0x.., bare hex, decimal; repeatable
  [--depth N] \                      # 0 root | 1 direct callees (default) | -1 closure
  [--module MOD] [--module-base A] \ # attach raw insn bytes (PE module / flat blob)
  --out out.jsonl                    # '-' for stdout
```

## Output (one JSON object per line, sort_keys, compact — deterministic)

- `{"kind":"export_function_jsonl",...}` run header: roots, selection, depth, totals, module.
- `{"kind":"function",...}` per body: name, entry/end/size, `insn_count`,
  `zero_op_gaps`, `callees[]` (target/name/in_export), `callers[]`
  (caller/name/sites — call-site pcs), `jumptables[]`, `root` flag.
- `{"kind":"insn",...}` per instruction: `fn`, `pc`, `next`, `len`,
  verbatim p-code `ops[]` (mnemonic + varnode operands), `bytes` (hex)
  when `--module` is given (null if unreadable).

Semantics: an instruction = the export's raw p-code ops sharing one pc;
`len = next - pc`. Zero-semantics instructions (x86 NOP) lift to NO ops;
they surface as `zero_op_gaps` {start,end,len}, so census `insns` ==
`insn_count` + instructions packed in gaps (FUN_6f916d60 34+1=35,
FUN_6fe289a0 34+1=35, verified). Direct-call targets follow the exporter's
own rule (CALL input0, const or ram space); callees without a body in the
export (thunks/imports) appear in xrefs only.

## Validation (real frozen wave-44 exports; independent recomputation)

| lane  | export/shape              | function     | insns  | census |
|-------|---------------------------|--------------|--------|--------|
| d2win | d2u1_pcode.json (JSON)    | FUN_6f9119c0 | 371    | 371 OK |
| d2win | + sandbox/D2Win.dll bytes | FUN_6f916d60 | 34+gap | 35 OK; bytes 83c9ff, NOP gap 90 |
| d2cmp | d2m1_pcode.json (JSON)    | FUN_6fe1c370 | 348    | 348 OK |
| d2cmp | d2cmp_pcode.jsonl (JSONL) | 0x6fe1c370   | 348    | 348 OK |
| d2cmp | + sandbox/D2CMP.dll bytes | FUN_6fe289a0 | 34+gap | 35 OK  |
| storm | stormw1_pcode.json (JSON) | FUN_6ffd3a50 | 400    | 400 OK |

Row-for-row: insn pcs, per-pc op lists, callee sets and whole-export caller
maps equal an independent scan of the raw export (different algorithm, in
`tests/glm_wave2/ghidra_function_jsonl_test.py`). Determinism: two runs and
name/hex/decimal refs → byte-identical output (sha256 equal).

## Reproduce

```
python3 tests/glm_wave2/ghidra_function_jsonl_test.py -v   # 12 tests
python3 tools/recomp/export_function_jsonl.py \
  --input build/glm2-storm-module-difftest/stormw1_pcode.json \
  --function 1878866512 --depth -1 \
  --module build/glm2-storm-module-difftest/sandbox/Storm.dll --out - | head
```

SKIP-not-fail: frozen-export tiers auto-skip when `build/` evidence is absent; authored fixtures always run.
