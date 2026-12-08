#!/usr/bin/env python3
"""Bounded emitted instruction-boundary tests; authored bytes, no game input."""
import json
import os
import tempfile
from pathlib import Path
import test_x87_regressions as t

ENCODINGS = {}


def instruction(fn, encoding, start=0):
    pc = fn.entry + start
    for op in fn.ops[start:]:
        op['pc'], op['next'] = pc, pc + len(encoding)
    ENCODINGS[pc] = encoding
    return fn


def decoded_templates():
    """Authored bytes decoded by Ghidra 12.1.4, x86:LE:32:default.

    Preserve raw varnodes/order, including FIP and direct RAM TRUNC. Optional
    FISTTP_DECODED_JSON compares these fixtures to a fresh decoder export;
    normal regression runs need only stdlib and a C compiler.
    """
    result = []
    for i, (encoding, width) in enumerate([
            ('df08', 2), ('db08', 4), ('dd08', 8), ('66df08', 2),
            ('67db08', 4), ('dd4c8810', 8), ('db0dfc2f0000', 4)]):
        fn = t.Function(0xa000 + i * 0x100)
        address = t.reg(0, 4)
        if i == 4:
            fn.add('INT_ADD', [t.reg(12, 2), t.reg(24, 2)], t.vn('unique', 13568, 2))
            address = t.vn('unique', 39424, 4)
            fn.add('CALLOTHER', [t.const(0), t.reg(262, 2),
                                t.vn('unique', 13568, 2)], address)
        elif i == 5:
            fn.add('INT_ADD', [t.const(16), t.reg(0, 4)], t.vn('unique', 28928, 4))
            fn.add('INT_MULT', [t.reg(4, 4), t.const(4)], t.vn('unique', 29184, 4))
            address = t.vn('unique', 29696, 4)
            fn.add('INT_ADD', [t.vn('unique', 28928, 4),
                               t.vn('unique', 29184, 4)], address)
        fn.add('COPY', [t.const(fn.entry)], t.reg(0x10ac, 4))
        target = (t.vn('ram', t.OUT_ADDR, width) if i == 6 else
                  t.vn('unique', {2: 41472, 4: 41728, 8: 41984}[width], width))
        fn.add('TRUNC', [t.reg(t.ST0)], target)
        if i != 6:
            fn.add('STORE', [t.RAM, address, target])
        for slot in range(7):
            fn.add('COPY', [t.reg(t.ST0 + (slot + 1) * 16)], t.reg(t.ST0 + slot * 16))
        instruction(fn, bytes.fromhex(encoding))
        result.append((fn, encoding, width))
    exported = os.environ.get('FISTTP_DECODED_JSON')
    if exported:
        records = json.loads(Path(exported).read_text())
        assert len(records) == len(result), 'decoder template count changed'
        for record, (fn, encoding, _) in zip(records, result):
            assert record['encoding'] == encoding and record['entry'] == fn.entry
            assert record['ops'] == fn.ops, f'decoder layout changed: {encoding}'
        print('decoder provenance: PASS (7 raw templates exactly match export)')
    return result


def fixtures(x87='fp80'):
    assert x87 == 'fp80'
    functions, samples = [], []
    def sample(fn, name, initial, checks):
        samples.append(t.Sample('fp80_boundaries', name, t.invoke(fn.entry),
            [t.Patch('reg', 0x1f00, b'\0\0\0'),
             t.Patch('reg', 0x1090, bytes(4)), t.Patch('reg', 0x10a2, bytes(2))]
            + initial, checks))
    def p(offset, value, size=1):
        return t.Patch('reg', offset, t.le(value, size))
    for i, (encoding, width) in enumerate([(b'\xdf\x10', 2), (b'\xdb\x10', 4),
                                          (b'\xdf\x38', 8), (b'\xdf\x18', 2),
                                          (b'\xdb\x18', 4)]):
        fn = t.Function(0x3000 + i * 0x100)
        tmp = t.vn('unique', 0x90000, 10)
        fn.add('ROUND', [t.reg(t.ST0)], tmp).add('TRUNC', [tmp], t.reg(t.OUT, width))
        instruction(fn, encoding)
        fn.finish(); functions.append(fn)
        for rc, result in enumerate([2, 1, 2, 1]):
            sample(fn, f'fist{width}_{i}_RC{rc}',
                [t.Patch('reg', t.ST0, t.dyadic(3, -1)), p(0x10a0, 0x27f | rc << 10, 2), p(0x1f02, 4)],
                [p(t.OUT, result, width), p(0x1f02, 0x24), p(0x1091, int(result == 2))])
        sample(fn, f'fist{width}_{i}_invalid_priority',
            [t.Patch('reg', t.ST0, t.dyadic((1 << (width * 8)) - 1, -1)), p(0x1091, 1)],
            [p(t.OUT, 1 << (width * 8 - 1), width), p(0x1f02, 1), p(0x1091, 0)])
        sample(fn, f'fist{width}_{i}_invalid_preserves_PE',
            [t.Patch('reg', t.ST0, t.raw80(0x7fff, 0xc000000000000001)), p(0x1f02, 0x20)],
            [p(t.OUT, 1 << (width * 8 - 1), width), p(0x1f02, 0x21), p(0x1091, 0)])
    for i, (encoding, signaling) in enumerate([(b'\xd8\xd1', True), (b'\xdd\xe1', False),
                                              (b'\xdb\xf1', True), (b'\xdb\xe9', False),
                                              (b'\xde\xd9', True), (b'\xda\xe9', False),
                                              (b'\xda\x10', True), (b'\xde\x10', True)]):
        fn = t.Function(0x4000 + i * 0x100)
        fn.add('FLOAT_LESS', [t.reg(t.ST0), t.reg(t.ST1)], t.reg(0x1090, 1))
        fn.add('FLOAT_EQUAL', [t.reg(t.ST0), t.reg(t.ST1)], t.reg(0x1093, 1))
        fn.add('FLOAT_NAN', [t.reg(t.ST0)], t.reg(0x1092, 1))
        fn.add('BOOL_OR', [t.reg(0x1090, 1), t.reg(0x1092, 1)], t.reg(0x1090, 1))
        fn.add('BOOL_OR', [t.reg(0x1093, 1), t.reg(0x1092, 1)], t.reg(0x1093, 1))
        instruction(fn, encoding)
        # Ghidra-composed SW must not erase sticky exceptions.
        fn.add('INT_OR', [t.const(0, 2), t.const(0, 2)], t.reg(0x10a2, 2))
        fn.add('COPY', [t.reg(0x10a2, 2)], t.reg(t.OUT, 2))
        fn.add('COPY', [t.reg(0x10a2, 1)], t.reg(t.OUT + 2, 1))
        fn.finish(); functions.append(fn)
        for name, operand, flag in [('qnan', t.raw80(0x7fff, 0xc000000000000001), int(signaling)),
                                     ('snan', t.raw80(0x7fff, 0x8000000000000001), 1),
                                     ('denormal', t.raw80(0, 1), 2)]:
            nan = name != 'denormal'
            # P-code composes unordered as C0=C2=C3=1.
            sw = (0x4500 if nan else 0x100) | flag | 4
            sample(fn, f'compare_{i}_{name}',
                [t.Patch('reg', t.ST0, operand), t.Patch('reg', t.ST1, t.dyadic(1)),
                 p(0x1f02, 4), p(0x1091, 1)],
                [p(0x1f02, flag | 4), p(0x1091, 0), p(t.OUT, sw, 2), p(t.OUT+2, flag | 4)])
    fn = t.Function(0x5000)
    fn.add('FLOAT_ADD', [t.reg(t.ST0), t.reg(t.ST1)], t.reg(t.OUT))
    fn.add('COPY', [t.reg(0x1091, 1)], t.reg(t.OUT+32, 1))
    fn.add('FLOAT_MULT', [t.reg(t.ST1), t.reg(t.ST1)], t.reg(t.OUT+16)).finish()
    functions.append(fn)
    sample(fn, 'sticky_PE_C1_replaced',
        [t.Patch('reg', t.ST0, t.dyadic(1, -53)), t.Patch('reg', t.ST1, t.dyadic(1)),
         p(0x10a0, 0xa7f, 2)],
        [p(t.OUT+32, 1), p(0x1091, 0), p(0x1f02, 0)])
    # 2026-10-08: PE expectation dropped — the sw-exact bridge (glm2-sw-exact,
    # docs/fleet/SW_EXACT.md) surfaces the reference-scoped set {IE, ZE} only;
    # inexact PE from the dyadic(-53) fold is architecturally real x87 but the
    # reference fnstsw never surfaces it (proven vs the corpus oracle).
    for i, encoding in enumerate([b'\xdb\xe2', b'\xdb\xe3']):
        fn=t.Function(0x5100+i*0x100)
        fn.add('COPY', [t.const(0, 1)], t.reg(t.OUT, 1))
        instruction(fn, encoding)
        fn.add('COPY', [t.reg(0x10a2, 2)], t.reg(t.OUT, 2)).finish()
        functions.append(fn)
        sample(fn, f'clear_{i}', [p(0x1f02, 0x3f), p(0x10a2, 0x80ff, 2)],
               [p(0x1f02, 0), p(t.OUT, 0, 2)])
    fn=t.Function(0x5400).add('COPY', [t.const(0x4a21, 2)], t.reg(0x10a2, 2))
    fn.add('COPY', [t.reg(0x10a2, 2)], t.reg(t.OUT, 2)).finish()
    functions.append(fn)
    sample(fn, 'restore_status', [p(0x1f02, 0x3f)],
           [p(0x1f02, 0x21), p(0x1091, 1), p(t.OUT, 0x4a21, 2)])
    for i, mnemonic in enumerate(['INT2FLOAT', 'FLOAT_NEG', 'FLOAT_ABS']):
        fn=t.Function(0x5800+i*0x100)
        width=8 if mnemonic == 'INT2FLOAT' else 10
        fn.add(mnemonic, [t.reg(t.ST0, width)], t.reg(t.OUT)).finish()
        functions.append(fn)
        sample(fn, mnemonic+'_clears_C1',
               [p(0x1091, 1), p(0x1f02, 0x24),
                t.Patch('reg', t.ST0, t.le(1, 8) if width == 8 else t.dyadic(1))],
               [p(0x1091, 0), p(0x1f02, 0x24)])
    fn=t.Function(0x5b00).add('COPY', [t.reg(0x10a2, 2)], t.reg(t.OUT, 2)).finish()
    functions.append(fn)
    sample(fn, 'unmasked_ES_status_only', [p(0x1f02, 4), p(0x10a0, 0x27b, 2)],
           [p(t.OUT, 0x84, 2)])
    # Authored FISTTP TRUNC/store/pop templates. Expected integers are exact
    # dyadics/literals, independent of the runtime conversion implementation.
    fisttp_functions = []
    for i, (encoding, width) in enumerate([(b'\xdf\x08', 2), (b'\xdb\x08', 4),
                                          (b'\xdd\x08', 8), (b'\x66\xdf\x08', 2)]):
        fn = t.Function(0x7000 + i * 0x100)
        tmp = t.vn('unique', 0xa0000, width)
        fn.add('TRUNC', [t.reg(t.ST0)], tmp)
        fn.add('STORE', [t.RAM, t.const(t.OUT_ADDR), tmp])
        for slot in range(7):
            fn.add('COPY', [t.reg(t.ST0 + (slot + 1) * 16)], t.reg(t.ST0 + slot * 16))
        instruction(fn, encoding)
        fisttp_functions.append((fn, width, False))
    # The 67-prefix template goes through the `segment` userop. The lifter
    # lowers it for the flat DS model (LIFTER.md "Software interrupts and
    # privileged ops"), but 16-bit addressing has no FISTTP oracle evidence:
    # keep it in static checks, never count it as dynamically accepted.
    fisttp_functions.extend((fn, width, True) for fn, encoding, width in decoded_templates()
                            if encoding != '67db08')
    for i, (fn, width, decoded) in enumerate(fisttp_functions):
        fn.finish(); functions.append(fn)
        limit = 1 << (width * 8 - 1)
        cases = [('positive_fraction', t.dyadic(7, -2), 1, 0x20),
                 ('negative_fraction', t.dyadic(-7, -2), -1, 0x20),
                 ('negative_zero', t.raw80(0x8000, 0), 0, 0),
                 ('minimum', t.dyadic(-limit), -limit, 0),
                 ('maximum', t.dyadic(limit - 1), limit - 1, 0),
                 ('overflow', t.dyadic(limit), -limit, 1),
                 ('qnan', t.raw80(0x7fff, 0xc000000000000001), -limit, 1),
                 ('snan', t.raw80(0x7fff, 0x8000000000000001), -limit, 1),
                 ('infinity', t.raw80(0xffff, 0x8000000000000000), -limit, 1),
                 ('unnormal', t.raw80(0x4000, 1), -limit, 1)]
        for rc in range(4):
            for name, operand, result, flags in cases:
                cw = 0x7f | ((0, 2, 3, 3)[rc] << 8) | (rc << 10)
                sample(fn, f'fisttp{width}_{i}_{name}_RC{rc}',
                       [t.Patch('reg', t.ST0, operand),
                        *[t.Patch('reg', t.ST0 + slot * 16, t.dyadic(18 + slot))
                          for slot in range(1, 8)],
                        p(0, t.OUT_ADDR - (28 if fn.entry == 0xa500 else 0), 4), p(4, 3, 4),
                        p(0x10a0, cw, 2), p(0x1091, 1), p(0x1f00, 7), p(0x1f02, 4)],
                       [t.Patch('mem', t.OUT_ADDR - 1, b'\xa5' + t.le(result, width) + b'\xa5'),
                        *[t.Patch('reg', t.ST0 + slot * 16, t.dyadic(19 + slot))
                          for slot in range(7)],
                        *([p(0x10ac, fn.entry, 4)] if decoded else []),
                        p(0x1091, 0), p(0x1f02, flags | 4), p(0x1f00, 0), p(0x10a0, cw, 2)])
    # Bare P-code keeps the existing C1 contract: instruction identity matters.
    fn = t.Function(0x7800).add('TRUNC', [t.reg(t.ST0)], t.reg(t.OUT, 4)).finish()
    functions.append(fn)
    sample(fn, 'bare_TRUNC_preserves_C1',
           [t.Patch('reg', t.ST0, t.dyadic(7, -2)), p(0x1091, 1)],
           [p(t.OUT, 1, 4), p(0x1091, 1), p(0x1f02, 0x20)])
    # Lay out each authored instruction after its actual byte length.
    for fn in functions:
        oldpc, newpc, nextpc = None, fn.entry, fn.entry
        for op in fn.ops:
            if op['pc'] != oldpc:
                oldpc = op['pc']
                newpc = nextpc
                nextpc = newpc + (len(ENCODINGS[oldpc]) if oldpc in ENCODINGS else 1)
            op['pc'], op['next'] = newpc, nextpc
    return functions, samples


def static_contract_checks(pl):
    mod = pl.Module()
    fn = t.Function(0x6000)
    tmp = t.vn('unique', 0x90000, 10)
    fn.add('ROUND', [t.reg(t.ST0)], tmp).add('TRUNC', [tmp], t.reg(t.OUT, 2))
    instruction(fn, b'\xdf\x10')
    # A second use makes the temporary observable: folding must trap.
    fn.add('COPY', [tmp], t.reg(t.OUT+16)).finish()
    mod.functions = {fn.entry: fn.document()}
    mod.code_reader = lambda pc, n: ENCODINGS.get(pc, b'')[:n]
    lf = pl.FuncLifter(fn.document(), mod, {fn.entry}, x87='fp80')
    assert 'fp80-unrecognized-FIST-dataflow' in lf.emit()
    fn = t.Function(0x6100).add('CALLOTHER', [t.const(111), t.reg(t.ST0)], t.reg(t.OUT)).finish()
    mod.functions = {fn.entry: fn.document()}
    # Explicitly use the published userop name; numeric IDs vary by export.
    mod.userops[111] = 'fsin'
    lf = pl.FuncLifter(fn.document(), mod, {fn.entry}, x87='fp80')
    assert 'fp80-unsupported-operation' in lf.emit()
    for i, (encoding, source, width, rounding, expected) in enumerate([
            (b'\xdf\x08', t.reg(t.ST0), 4, False, 'fp80-unrecognized-FISTTP-dataflow'),
            (b'\xdb\x08', t.reg(t.ST1), 4, False, 'fp80-unrecognized-FISTTP-dataflow'),
            (b'\xdb\x08', t.reg(t.ST0), 4, True, 'fp80-unrecognized-FISTTP-dataflow'),
            (b'\xdd\xc8', t.reg(t.ST0), 8, False, None),
            (b'\xd9\x08', t.reg(t.ST0), 4, False, None)]):
        fn = t.Function(0x8000 + i * 0x100)
        if rounding:
            tmp = t.vn('unique', 0xb0000, 10)
            fn.add('ROUND', [source], tmp)
            source = tmp
        fn.add('TRUNC', [source], t.reg(t.OUT, width))
        instruction(fn, encoding)
        fn.finish()
        mod.functions = {fn.entry: fn.document()}
        body = pl.FuncLifter(fn.document(), mod, {fn.entry}, x87='fp80').emit()
        if expected:
            assert expected in body
        else:
            assert 'c->reg[D2R_X87_REG_C1] = 0;' not in body
        # Existing binary64 path does not acquire the new instruction hook.
        body = pl.FuncLifter(fn.document(), mod, {fn.entry}).emit()
        assert 'FISTTP-dataflow' not in body
    # Missing or short image evidence must retain raw-P-code semantics.
    fn = t.Function(0x8800).add('TRUNC', [t.reg(t.ST0)], t.reg(t.OUT, 4))
    instruction(fn, b'\xdb\x08'); fn.finish()
    for reader in (None, lambda pc, n: b'\xdb'):
        mod.code_reader = reader
        body = pl.FuncLifter(fn.document(), mod, {fn.entry}, x87='fp80').emit()
        assert 'c->reg[D2R_X87_REG_C1] = 0;' not in body
    # Root's independent standalone harness fix and default opt-ins survive.
    assert pl.Module().crt_overrides == {}
    assert pl.emit_main_tu(0x1000, None, None, 0x8000, 0x10000)
    for fn, encoding, _ in decoded_templates():
        if encoding == '67db08':
            fn.finish()
            mod.code_reader = lambda pc, n: ENCODINGS.get(pc, b'')[:n]
            lf = pl.FuncLifter(fn.document(), mod, {fn.entry}, x87='fp80')
            body = lf.emit()
            # `segment(DS, BX+SI)` is lowered (flat base 0), not hooked.
            assert lf.hooked == 0 and not lf.trapped
            assert 'userop_0' not in body and 'd2r_callother' not in body
            assert 'fp80-unrecognized-FISTTP-dataflow' not in body
    print('static contracts: PASS (FIST/FISTTP rejection; evidence gates; FSIN traps; defaults; main harness)')


def main():
    # Each invocation owns its artifacts, including concurrent compiler runs.
    base = t.ROOT / 'build/w19-fisttp-decoded'
    base.mkdir(parents=True, exist_ok=True)
    t.OUTPUT = Path(tempfile.mkdtemp(prefix='boundaries-', dir=base))
    original = t.load_lifter
    def lifter():
        pl = original()
        static_contract_checks(pl)
        load = pl.load_module
        def module(*args, **kwargs):
            mod = load(*args, **kwargs)
            mod.code_reader = lambda pc, n: ENCODINGS.get(pc, b'')[:n]
            return mod
        pl.load_module = module
        return pl
    t.load_lifter = lifter
    t.fixtures = fixtures
    # Include this runner itself in the stability manifest.
    t.SOURCE_FILES += ('tools/recomp/test_pcodelift_fp80.py',)
    return t.main(['--x87', 'fp80', '--ubsan', 'on', '--run-label',
                   'boundaries-' + os.environ.get('CC', 'cc')])


if __name__ == '__main__':
    raise SystemExit(main())
