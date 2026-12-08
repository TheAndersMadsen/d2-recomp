# astra-float-reduce — reproducible handoff

FILES: FLOAT_REDUCE_ASTRA.md, status/astra-float-reduce.md, this outbox.
STATUS: analysis complete for the supplied frozen rows; no production/comparator edits.
PROPOSALS: refresh the stale roll-up from SW_EXACT; retain the integer row as
untriaged-liveness pending an owner-authorized run with an extended prefix.
NEXT: preserve the boundary witness below; do not count it as a completed function.

## Read-only replay

Run from the repository root (no new corpus files; the extended case lives in memfd):

```sh
build/venv/bin/python -B -c 'from pathlib import Path; s=Path("docs/fleet/outbox/astra-float-reduce.md").read_text(); exec(s.split("```python\n",1)[1].split("```",1)[0])'
```

This uses run.py's index/image/seed/oracle/harness/compare flow without its
snapshot/cache/report writes. Existing harnesses and cases are replayed, not rebuilt.
The widen2 aggregate refers to rows in the earlier widen corpus, so that corpus
supplies the integer case. The surviving SW_EXACT harness_new supplies the after case;
sw-run1's per-function executable was pruned. All original evidence stays read-only.

```python
import json, os, struct, sys
from pathlib import Path
sys.path.insert(0, 'tools/recomp/difftest')
import index, image, emu, lifted, compare
from state import SeedState, Plausible, FLAGS, STACK_TOP

def setup(dirname, entry):
    d = Path('build') / dirname
    p = json.loads((d / 'report.json').read_text())['meta']['inputs']
    ix = index.build(p['pcode']['path'], p['pe']['path'])
    im = image.Image(p['pe']['path'], json.load(open(p['meta']['path'])), ix)
    rec = dict(ix['functions'][str(entry)], entry=entry)
    fn = index.read_function(p['pcode']['path'], rec)
    oracle = emu.Oracle(im, rec, fn['ops'], 200000)
    return d, fn, oracle, Plausible(im.data_lo, im.data_hi)

d, fn, oracle, plaus = setup('glm2-gameexe-float/float-run1', 0x604fe0)
f = d / 'fn/0x00604fe0'
for seed in (0, 3):
    data = SeedState(0x604fe0, seed, plaus).page(STACK_TOP)
    bits = struct.unpack_from('<Q', data, 0x14)[0]
    print('604fe0 input', seed, f'{bits:016x}', struct.unpack_from('<d', data, 0x14)[0])
for label, exe in [('before', f / 'harness'), ('after', Path(
        'build/glm2-sw-exact/repro/float-run1/harness_new'))]:
    results, err = lifted.run_harness(exe, str(d / 'image.bin'),
                                     str(d / 'stubs.bin'), f / 'cases.bin', 120)
    assert not err and len(results) == 4, err
    for seed, lr in results.items():
        er = oracle.run(SeedState(0x604fe0, seed, plaus))
        verdict, why = compare.classify(er, lr)
        print('604fe0', label, seed, verdict, why)
        assert verdict == ('fail' if label == 'before' and seed in (0, 3) else 'pass')

d, fn, oracle, plaus = setup('glm2-gameexe-widen/triage-4b7180-s1', 0x4b7180)
f = d / 'fn/0x004b7180'
raw = bytearray((f / 'prefix1.bin').read_bytes())
off = 16 + 4 * struct.unpack_from('<I', raw, 12)[0]
off += 4 + 4 * struct.unpack_from('<I', raw, off)[0]
for count in (20000, 20001):
    struct.pack_into('<I', raw, off, count)
    fd = os.memfd_create('astra-prefix')
    try:
        os.write(fd, raw)
        results, err = lifted.run_harness(f / 'harness', str(d / 'image.bin'),
            str(d / 'stubs.bin'), Path(f'/proc/{os.getpid()}/fd/{fd}'), 120)
        assert not err, err
        lr = results[1]
        er = oracle.run(SeedState(0x4b7180, 1, plaus), trace=True, limit=count)
        assert len(er.trace) == len(lr.trace) == count
        assert all(a[0] == b[0] and a[1][0] == b[1][0]
                   for a, b in zip(er.trace, lr.trace))
        assert er.writes == lr.writes and er.calls == lr.calls
        outcome, why, _ = compare.prefix_check(er, lr, fn['ops'])
        print('4b7180', count, outcome, why)
        print('matched pc/GPR snapshots:', count, 'writes:', len(er.writes),
              'calls:', len(er.calls))
        assert outcome == ('fail' if count == 20000 else 'untriaged-liveness')
        if count == 20000:
            opened = {}
            for j, (a, b) in enumerate(zip(er.trace, lr.trace)):
                for k, (name, _, _) in enumerate(FLAGS):
                    if name == 'AF': continue
                    pair = (a[1][1][k], b[1][1][k])
                    if pair[0] == pair[1]: opened.pop(name, None)
                    elif name not in opened: opened[name] = (pair, j)
                    else: assert opened[name][0] == pair
            print('open intervals at boundary:', opened)
    finally:
        os.close(fd)

# Original synthetic ISA probes: no bytes or instruction sequences from Game.exe.
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, x86_const as X
for name, words, body in [
    ('FLD minimum m64 subnormal; FNSTSW', (1, 0), 'dd00'),
    ('FLD 360; FADD 2^-60; FNSTSW',
     (0x4076800000000000, 0x3c30000000000000), 'dd00dc4008')]:
    u = Uc(UC_ARCH_X86, UC_MODE_32)
    u.mem_map(0x1000, 4096); u.mem_map(0x2000, 4096)
    u.mem_write(0x2000, struct.pack('<QQ', *words))
    u.reg_write(X.UC_X86_REG_EAX, 0x2000)
    u.reg_write(X.UC_X86_REG_FPCW, 0x027f)
    u.reg_write(X.UC_X86_REG_FPSW, 0)
    code = bytes.fromhex(body + 'dfe0')
    u.mem_write(0x1000, code)
    u.emu_start(0x1000, 0x1000 + len(code))
    sw = u.reg_read(X.UC_X86_REG_EAX) & 0xffff
    print(name, f'oracle SW={sw:04x} EXC={sw & 63:02x}')
    assert sw == 0x3800
```

## Verification output

Replay command above exited 0, with this output:

```text
604fe0 input 0 000000062002f3b0 1.29973197996e-313
604fe0 input 3 bae34e8800000000 -4.990681185226418e-25
604fe0 before 0 fail reg EAX: expected 0x9c663000 got 0x9c663002
604fe0 before 1 pass
604fe0 before 2 pass
604fe0 before 3 fail reg EAX: expected 0x00002900 got 0x00002920
604fe0 after 0 pass
604fe0 after 1 pass
604fe0 after 2 pass
604fe0 after 3 pass
4b7180 20000 fail prefix divergence: after 0x004b7183: PF: expected 0 got 1; SF: expected 0 got 1; OF: expected 0 got 1
matched pc/GPR snapshots: 20000 writes: 5 calls: 0
open intervals at boundary: {'PF': ((0, 1), 19999), 'SF': ((0, 1), 19999)}
4b7180 20001 untriaged-liveness prefix agrees for 20001 instructions except the CF/OF/PF/SF/ZF images the lifted TU elides as dead flag writes (LIFTER.md §11, HL-003/w13): the pc stream, registers, memory and calls are identical throughout and every differing image is constant until it re-converges
matched pc/GPR snapshots: 20001 writes: 5 calls: 0
FLD minimum m64 subnormal; FNSTSW oracle SW=3800 EXC=00
FLD 360; FADD 2^-60; FNSTSW oracle SW=3800 EXC=00
```

`build/glm2-sw-exact/t/fp80_test_gcc` exited 0:

```text
runtime fp80: PASS (50 status-word checks)
```

`make poc test runtime 2>&1 | tail -20` completed (pipeline exit 0):

```text
touch_cursor_test: 34779 checks, 0 failures
PASS runtime/touch_cursor
  unitcomp paths: exact
  unitcomp compose order flip: exact
  unitcomp compose details: exact
runtime unitcomp: PASS
PASS runtime/unitcomp
d2r-user32: CreateWindowExA: unknown class 0x01000280
[d2r-user32] MessageBox (Error): boom
d2r-user32: StretchBlt without a 32bpp dst DIB draws nothing (8bpp DIB -> window DC publishes present info)
d2r-user32: StretchBlt without a 32bpp dst DIB draws nothing (8bpp DIB -> window DC publishes present info)
[d2r-user32] MessageBox (Message):
d2r-user32: StretchBlt without a 32bpp dst DIB draws nothing (8bpp DIB -> window DC publishes present info)
user32shim_test: all checks passed
PASS runtime/user32shim
wavfile_test: 59 checks, 0 failures
PASS runtime/wavfile
d2r: UnhandledExceptionFilter hit at 00001234
runtime winshim: PASS
PASS runtime/winshim
```

`python3 tools/repo_guard.py tree` exited 0:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

`wc -l docs/fleet/FLOAT_REDUCE_ASTRA.md`: `84 docs/fleet/FLOAT_REDUCE_ASTRA.md`.

Limitations: native x87 probing was attempted before checking the host architecture
and exited 132 (SIGILL); `uname -m` returned `aarch64`. No native-hardware result is
claimed. ISA conclusions use Intel's tables plus software primitive tests.
