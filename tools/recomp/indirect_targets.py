#!/usr/bin/env python3
"""Facts-only PE32 indirect-target census; standard library, streaming exports.

No x86 execution, generated code, bytes, or P-code is written to metadata.
See docs/reversing/INDIRECT.md for the deliberately open-world confidence model.
"""
from __future__ import annotations

import argparse
from bisect import bisect_right
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import re
import struct
import sys
import tomllib

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pe import PEImage, PEError

ROOT = Path(__file__).resolve().parents[2]
EXEC = 0x20000000
MASK = 0xffffffff
UNKNOWN = ('unknown',)
# Zero-based argument indices. RegisterClass's callback lives in a structure.
CALLBACKS = {'CreateThread': 2, 'CreateRemoteThread': 3,
             'SetUnhandledExceptionFilter': 0, 'SetTimer': 3,
             'timeSetEvent': 2, 'qsort': 3, 'bsearch': 4,
             'atexit': 0, 'onexit': 0, 'RegisterClassA': ('field', 0, 4),
             'RegisterClassW': ('field', 0, 4),
             'RegisterClassExA': ('field', 0, 8),
             'RegisterClassExW': ('field', 0, 8)}
CALLBACKS.update({'DirectDrawEnumerateA': 0, 'DirectDrawEnumerateExA': 0,
                  'EnumWindows': 0, 'EnumChildWindows': 1,
                  'EnumDisplayMonitors': 2, 'EnumThreadWindows': 1,
                  'SetConsoleCtrlHandler': 0})


def hx(n):
    return f'0x{n:08x}'


def number(n):
    return int(n, 0) if isinstance(n, str) else int(n)


def sha(path):
    h = hashlib.sha256()
    with Path(path).open('rb') as f:
        for block in iter(lambda: f.read(1024 * 1024), b''):
            h.update(block)
    return h.hexdigest()


class Image:
    """Strict section-backed reads (PEImage.read can cross raw boundaries)."""
    def __init__(self, pe):
        self.pe = pe
        self.base = pe.image_base

    def section(self, va, size=1):
        rva = va - self.base
        for s in self.pe.sections:
            span = min(s.rawsize, s.vsize or s.rawsize)
            if s.vaddr <= rva and rva + size <= s.vaddr + span:
                off = s.rawptr + rva - s.vaddr
                if 0 <= off and off + size <= len(self.pe.data):
                    return s
        return None

    def read(self, va, size):
        s = self.section(va, size)
        if s is None:
            return None
        off = s.rawptr + va - self.base - s.vaddr
        return self.pe.data[off:off + size]

    def word(self, va, size=4):
        b = self.read(va, size)
        return int.from_bytes(b, 'little') if b is not None else None

    def executable(self, va):
        s = self.section(va)
        return bool(s and s.chars & EXEC)

    def relocations(self):
        directory = self.pe.directory(5)
        if not directory:
            return set()
        rva, size = directory
        pos, end, result = self.base + rva, self.base + rva + size, set()
        while pos < end:
            head = self.read(pos, 8)
            if head is None or pos + 8 > end:
                raise ValueError('truncated relocation block')
            page, length = struct.unpack('<II', head)
            if length < 8 or length % 2 or pos + length > end:
                raise ValueError('invalid relocation block size')
            raw = self.read(pos + 8, length - 8)
            if raw is None:
                raise ValueError('relocation block crosses section')
            for (entry,) in struct.iter_unpack('<H', raw):
                if entry >> 12 == 3:
                    slot = self.base + page + (entry & 4095)
                    if self.read(slot, 4) is None:
                        raise ValueError('relocation slot is not file-backed')
                    result.add(slot)
            pos += length
        return result


def key(v):
    return (v['space'], v['offset'], v['size'])


def const(v):
    return ('const', v & MASK)


def add(a, b):
    if a[0] == 'const' and b[0] != 'const':
        a, b = b, a
    if b == const(0):
        return a
    if a[0] == b[0] == 'const':
        return const(a[1] + b[1])
    if a[0] == 'stack' and b[0] == 'const':
        d = b[1] if b[1] < 0x80000000 else b[1] - 0x100000000
        return ('stack', a[1] + d)
    if a[0] == 'add' and a[2][0] == b[0] == 'const':
        return add(a[1], const(a[2][1] + b[1]))
    return ('add', a, b)


def combine(kind, ins, size):
    if kind in ('COPY', 'INT_ZEXT', 'CAST'):
        return ins[0]
    if kind == 'INT_SEXT' and ins[0][0] == 'const':
        return ins[0]  # Only pointer-width constants are used as addresses.
    if kind == 'LOAD':
        return ('load', ins[1], size)
    if kind in ('INT_ADD', 'INT_SUB', 'INT_MULT', 'INT_LEFT', 'INT_AND'):
        a, b = ins
        if kind == 'INT_SUB' and b[0] == 'const':
            return add(a, const(-b[1]))
        if kind == 'INT_ADD':
            return add(a, b)
        if a[0] == b[0] == 'const':
            funcs = {'INT_MULT': lambda: a[1] * b[1],
                     'INT_LEFT': lambda: a[1] << b[1] if b[1] < 32 else 0,
                     'INT_AND': lambda: a[1] & b[1]}
            return const(funcs[kind]()) if kind in funcs else UNKNOWN
        if kind == 'INT_MULT':
            if a[0] == 'const':
                a, b = b, a
            return ('mul', a, b)
        if kind == 'INT_LEFT' and b[0] == 'const' and b[1] < 32:
            return ('mul', a, const(1 << b[1]))
    return UNKNOWN


def bounded(expr, depth=0):
    if depth > 10:
        return False
    return all(bounded(x, depth + 1) for x in expr[1:] if isinstance(x, tuple))


def affine(expr):
    """(base, stride, index), only one unresolved term is accepted."""
    if expr[0] == 'const':
        return expr[1], 0, UNKNOWN
    if expr[0] == 'add' and expr[2][0] == 'const':
        part = affine(expr[1])
        return ((part[0] + expr[2][1]) & MASK, part[1], part[2])
    if expr[0] == 'mul' and expr[2][0] == 'const':
        return 0, expr[2][1], expr[1]
    return 0, 1, expr


class Census:
    def __init__(self, image, meta=None, dispatch=(), consumers=()):
        self.image = image
        self.meta = meta or {}
        self.dispatch = set(dispatch)
        self.relocs = image.relocations()
        self.refs = defaultdict(set)  # target -> (kind, source)
        self.slots = {}
        self.instructions = {}       # PC -> (end, unique owner or None)
        self.entries = set()
        self.names = {f['entry']: f['name'] for f in self.meta.get('functions', [])}
        self.iat = {i['iat']: i['name'] for i in self.meta.get('imports', [])}
        self.consumers = {a: n.lstrip('_') for a, n in self.names.items()
                          if n.lstrip('_') in CALLBACKS}
        self.callback_specs = dict(CALLBACKS)
        for spec in consumers:
            address, argument = number(spec['address']), number(spec['argument'])
            if not image.executable(address) or not 0 <= argument < 32:
                raise ValueError('invalid reviewed callback consumer')
            self.consumers[address] = spec['name']
            self.callback_specs[spec['name']] = argument
        self.sites = []
        self.callbacks = []
        self.jumps = []
        self.tables = []
        self.crosschecks = []
        self.value_constants = defaultdict(set)
        self.alt_seeds = set()
        self.recovered_jumps = {}
        self.data_xrefs = defaultdict(set)
        self.source_files = defaultdict(set)
        self.probe_inputs = {}
        self.strings = {s['address']: s['value'] for s in self.meta.get('strings', [])
                        if s.get('value', '').lower().endswith(('.cpp', '.c'))}
        self.thunk_imports = {}
        for f in self.meta.get('functions', []):
            if f.get('is_thunk'):
                a = f['entry']
                b = image.read(a, 6)
                if b and b[:2] == b'\xff\x25':
                    slot = int.from_bytes(b[2:6], 'little')
                    if slot in self.iat:
                        self.thunk_imports[a] = self.iat[slot]

    def ref(self, target, kind, source):
        if self.image.executable(target):
            self.refs[target].add((kind, source))

    def pointers(self):
        for slot in sorted(self.relocs):
            value = self.image.word(slot)
            if self.image.executable(value):
                self.slots[slot] = value
                self.ref(value, 'relocation', slot)
        # Every byte offset, not just aligned words; catches packed records.
        for s in self.image.pe.sections:
            if s.chars & EXEC or s.name == '.reloc':
                continue
            span = min(s.rawsize, s.vsize or s.rawsize)
            raw = self.image.pe.data[s.rawptr:s.rawptr + span]
            base = self.image.base + s.vaddr
            for off in range(max(0, len(raw) - 3)):
                slot = base + off
                if slot in self.slots:
                    continue
                value = struct.unpack_from('<I', raw, off)[0]
                if self.image.executable(value):
                    self.slots[slot] = value
                    self.ref(value, 'unrelocated_data', slot)

    def scan_file(self, path):
        with Path(path).open() as f:
            for line in f:
                if not line.strip():
                    continue
                doc = json.loads(line)
                self.alt_seeds.update(map(number, doc.get('alt_seeds', [])))
                if 'ops' in doc:
                    self.scan_function(doc)
                for row in doc.get('functions', []):
                    self.scan_function(row)

    def scan_function(self, f):
        entry = f['entry']
        if entry in self.entries:
            raise ValueError(f'duplicate function {hx(entry)}')
        self.entries.add(entry)
        self.names.setdefault(entry, f.get('name', ''))
        ops = f['ops']
        leaders = {entry}
        for o in ops:
            pc, end = o['pc'], o.get('next', o['pc'] + 1)
            old = self.instructions.get(pc)
            if old and old != (end, entry):
                self.instructions[pc] = (max(old[0], end), None)
            else:
                self.instructions[pc] = (end, entry)
            if o['op'] in ('BRANCH', 'CBRANCH') and o.get('inputs'):
                v = o['inputs'][0]
                if v['space'] == 'ram':
                    leaders.add(v['offset'])
                    leaders.add(end)
        jt = f.get('jumptables', [])
        if isinstance(jt, dict):
            jt = [{'pc': number(k), 'targets': v} for k, v in jt.items()]
        for row in jt:
            targets = sorted(set(map(number, row['targets'])))
            self.jumps.append(dict(pc=row['pc'], owner=entry, targets=targets))
            leaders.update(targets)
            for t in targets:
                self.ref(t, 'resolved_jump', row['pc'])
        state, memory, previous = {}, {}, None
        # Local, straight-line propagation. Joins invalidate previous values.
        for o in ops:
            pc, kind = o['pc'], o['op']
            if pc != previous:
                state = {k: v for k, v in state.items() if k[0] != 'unique'}
                if pc in leaders or (previous is not None and
                                      self.instructions[previous][0] != pc):
                    state, memory = {}, {}
                state.setdefault(('register', 16, 4), ('stack', 0))
                previous = pc

            def value(v):
                if v['space'] == 'const':
                    return const(v['offset'])
                if v['space'] == 'ram':
                    return memory.get(const(v['offset']), ('load', const(v['offset']), v['size']))
                return state.get(key(v), ('var', v.get('reg', v['space']), v['offset']))

            ins = [value(v) for v in o.get('inputs', [])]
            for v in o.get('inputs', []):
                if v['space'] in ('ram', 'const') and v['size'] == 4:
                    a = v['offset']
                    section = self.image.section(a)
                    if section and not section.chars & EXEC:
                        self.data_xrefs[a].add((pc, entry))
                    if a in self.strings:
                        self.source_files[entry].add(self.strings[a].replace('\\', '/').split('/')[-1])
            if kind in ('COPY', 'STORE') and ins and ins[-1][0] == 'const':
                t = ins[-1][1]
                if self.image.executable(t):
                    self.value_constants[t].add(pc)
            if kind == 'STORE' and len(ins) >= 3:
                memory[ins[1]] = ins[2]
            if kind in ('CALLIND', 'BRANCHIND'):
                expression = ins[0]
                row = dict(pc=pc, owner=entry, kind=kind, expression=expression)
                if expression[0] == 'load':
                    base, stride, index = affine(expression[1])
                    if base in self.iat and not stride:
                        row['import'] = self.iat[base]
                    elif self.image.section(base):
                        row.update(base=base, stride=stride, index=index,
                                   pointer_width=expression[2])
                self.sites.append(row)
            if kind in ('CALL', 'CALLIND'):
                target = (o['inputs'][0]['offset'] if kind == 'CALL' and
                          o['inputs'][0]['space'] == 'ram' else None)
                name = self.consumers.get(target) or self.thunk_imports.get(target)
                if kind == 'CALLIND' and ins[0][0] == 'load' and ins[0][1][0] == 'const':
                    name = self.iat.get(ins[0][1][1])
                if name and name.lstrip('_') in self.callback_specs:
                    name = name.lstrip('_')
                    spec = self.callback_specs[name]
                    arg = spec[1] if isinstance(spec, tuple) else spec
                    sp = state.get(('register', 16, 4), UNKNOWN)
                    # Raw x86 CALL P-code already pushed its return address.
                    callback = memory.get(add(sp, const(4 * (arg + 1))), UNKNOWN)
                    if isinstance(spec, tuple):
                        field = add(callback, const(spec[2]))
                        callback = memory.get(field, UNKNOWN)
                        if callback == UNKNOWN and field[0] == 'const':
                            word = self.image.word(field[1])
                            callback = const(word) if word is not None else UNKNOWN
                    t = callback[1] if callback[0] == 'const' else None
                    proven = t is not None and self.image.executable(t)
                    self.callbacks.append(dict(pc=pc, owner=entry, consumer=name,
                                               target=t if proven else 0,
                                               status='resolved' if proven else
                                               ('null' if t == 0 else 'unresolved')))
                    if proven:
                        self.ref(t, 'callback_argument', pc)
                # Calls invalidate volatile GPRs and memory aliases. Keep no
                # stack values across calls with unknown cleanup/side effects.
                state, memory = {}, {}
            for out in o.get('out', []):
                ex = combine(kind, ins, out['size'])
                if kind == 'INT_SEXT' and ins[0][0] == 'const':
                    bits = o['inputs'][0]['size'] * 8
                    n = ins[0][1] & ((1 << bits) - 1)
                    ex = const(n - (1 << bits) if n & (1 << (bits - 1)) else n)
                if kind == 'LOAD':
                    ex = memory.get(ins[1], ex)
                if not bounded(ex):
                    ex = UNKNOWN
                if out['space'] == 'ram':
                    memory[const(out['offset'])] = ex
                else:
                    # Invalidate overlapping register aliases, e.g. AL/EAX.
                    k = key(out)
                    for old in list(state):
                        if old[0] == k[0] == 'register' and old[1] < k[1] + k[2] and k[1] < old[1] + old[2]:
                            del state[old]
                    state[k] = ex
            if kind in ('BRANCH', 'CBRANCH', 'BRANCHIND', 'RETURN', 'CALLOTHER'):
                # Clear only after this architectural instruction; micro-flow
                # is not treated as an independently proved path.
                state, memory = {}, {}

    def covering(self, va):
        i = bisect_right(self.starts, va) - 1
        if i >= 0:
            pc = self.starts[i]
            if va < self.instructions[pc][0]:
                return pc
        return None

    def classify_tables(self):
        self.starts = sorted(self.instructions)
        # Data runs are only vtable candidates until RTTI validates them.
        run = []
        def finish():
            if len(run) < 2:
                return
            base = run[0]
            section = self.image.section(base)
            if section.chars & EXEC:
                kind = 'embedded_code_pointer_run'
            else:
                kind = 'data_callback_or_vtable_candidate'
            row = dict(base=base, stride=4, count=len(run), kind=kind,
                       confidence='candidate', targets=sorted({self.slots[s] for s in run}),
                       sites=[])
            # MSVC x86 complete-object locator: signature, offset, cdOffset,
            # TypeDescriptor*, ClassHierarchyDescriptor*. Validate descriptors.
            col = self.image.word(base - 4)
            if col and self.image.read(col, 20):
                sig, offset, cd, td, ch = struct.unpack('<IIIII', self.image.read(col, 20))
                prefix = self.image.read(td + 8, 4)
                hierarchy = self.image.read(ch, 16)
                if sig == 0 and offset < 0x100000 and cd < 0x100000 and prefix in (b'.?AV', b'.?AU') and hierarchy:
                    hsig, attrs, count, array = struct.unpack('<IIII', hierarchy)
                    if hsig == 0 and 0 < count < 4096 and self.image.read(array, 4 * count):
                        row.update(kind='msvc_rtti_vtable', confidence='high', locator=col,
                                   type_descriptor=td, hierarchy=ch)
                        name = bytearray()
                        for i in range(512):
                            char = self.image.read(td + 8 + i, 1)
                            if not char or char == b'\0':
                                break
                            name.extend(char)
                        row['type_name'] = name.decode('ascii', errors='replace')
            self.tables.append(row)
        for slot in sorted(self.slots):
            if slot not in self.relocs or self.covering(slot) is not None:
                continue
            if run and (slot != run[-1] + 4 or self.image.section(slot) != self.image.section(run[-1])):
                finish()
                run = []
            run.append(slot)
        finish()
        for site in self.sites:
            if 'base' not in site or site.get('pointer_width') != 4:
                continue
            base, stride = site['base'], site['stride']
            if stride == 0:
                t = self.image.word(base)
                if t is not None:
                    self.ref(t, 'indirect_slot', site['pc'])
                continue
            if not 4 <= stride <= 256:
                continue
            pointers, slots, holes = [], [], 0
            stop = 'scan_limit'
            for i in range(1024):
                slot = base + i * stride
                t = self.image.word(slot)
                if t is None:
                    stop = 'section_end'
                    break
                if t == 0:
                    holes += 1
                    if holes > 16:
                        stop = 'null_run'
                        break
                    continue
                if not self.image.executable(t):
                    stop = 'non_code_value'
                    break
                holes = 0
                pointers.append(t)
                slots.append(slot)
                self.ref(t, 'indexed_slot', slot)
            if not pointers:
                continue
            index = site['index']
            two_level = (index[0] == 'load' and index[2] == 1 and
                         self.image.section(affine(index[1])[0]) is not None)
            row = dict(base=base, stride=stride, count=(slots[-1] - base) // stride + 1,
                       kind=('two_level_switch' if two_level else 'switch') if site['kind'] == 'BRANCHIND' else 'indexed_callback',
                       confidence='candidate', bound_proven=False, stop_reason=stop,
                       sites=[site['pc']], owners=[site['owner']],
                       targets=sorted(set(pointers)))
            if two_level:
                ib, istride, _ = affine(index[1])
                row.update(index_base=ib, index_stride=istride)
            self.tables.append(row)
        # Relocations inside instructions can be data addresses (LEA of a
        # jump table) rather than callable addresses. Value-use distinguishes.
        for t, pcs in self.value_constants.items():
            for pc in pcs:
                if any(pc <= s < self.instructions[pc][0] and self.slots.get(s) == t
                       for s in range(pc, self.instructions[pc][0])):
                    self.ref(t, 'code_address_value', pc)

        for row in self.tables:
            refs = self.data_xrefs.get(row['base'], set())
            row['reference_pcs'] = sorted(pc for pc, _ in refs)
            row['reference_owners'] = sorted(e for _, e in refs)
            row['source_files'] = sorted({n for _, e in refs for n in self.source_files[e]})

    def review(self, document):
        """Apply human-reviewed address/count facts, never silently infer bounds."""
        for spec in document.get('table', []):
            base, count, stride = (number(spec[k]) for k in ('base', 'count', 'stride'))
            if not 0 < count <= 4096 or not 4 <= stride <= 256:
                raise ValueError('invalid reviewed table dimensions')
            rows, targets = [], set()
            for index in range(count):
                slot = base + index * stride
                t = self.image.word(slot)
                if t is None or t != 0 and not self.image.executable(t):
                    raise ValueError(f'reviewed table {hx(base)} has invalid pointer at {hx(slot)}')
                rows.append(dict(index=index, slot=slot, target=t))
                if t:
                    targets.add(t)
                    self.ref(t, 'reviewed_switch' if spec['kind'] == 'switch' else 'reviewed_callback_table', slot)
            pcs = list(map(number, spec.get('sites', [])))
            row = dict(spec, base=base, count=count, stride=stride, targets=sorted(targets),
                       slots=rows, confidence='high',
                       bound_proven=spec.get('bound_proven', True), sites=pcs)
            if spec['kind'] == 'switch':
                for pc in pcs:
                    if not any(s['pc'] == pc and s['kind'] == 'BRANCHIND' and s.get('base') == base for s in self.sites):
                        raise ValueError(f'reviewed switch {hx(pc)} is absent or base disagrees')
                    self.recovered_jumps[pc] = sorted(targets)
            self.tables.append(row)
        for spec in document.get('callback', []):
            pc, t = number(spec['pc']), number(spec.get('target', 0))
            matches = [c for c in self.callbacks if c['pc'] == pc and c['consumer'] == spec['consumer']]
            if len(matches) != 1:
                raise ValueError(f'reviewed callback {hx(pc)} must match exactly one exported call')
            if t and not self.image.executable(t):
                raise ValueError('reviewed callback target is not executable')
            matches[0].update(target=t, status='resolved' if t else spec['status'], evidence=spec['evidence'])
            if 'import_symbol' in spec:
                matches[0]['import_symbol'] = spec['import_symbol']
            if t:
                self.ref(t, 'callback_review', pc)

    def add_crosschecks(self, menu=None, logs=None):
        if menu and Path(menu).is_file():
            data = tomllib.loads(Path(menu).read_text())
            for h in data.get('hazard', []):
                if h.get('kind') == 'missing_control_target':
                    t = number(h['target'])
                    self.crosschecks.append(dict(source=str(menu), id=h['id'], target=t,
                                                 pc=number(h['address']), kind='menu_hazard'))
                    self.ref(t, 'menu_hazard', number(h['address']))
        if logs and Path(logs).exists():
            pattern = re.compile(r'unresolved control transfer to (0x[\da-fA-F]+).*?from (0x[\da-fA-F]+)')
            for p in sorted(Path(logs).rglob('*')):
                # Build/test transcripts deliberately contain fabricated misses.
                # Restrict to actual probe per-plan streams and reports.
                if not p.is_file() or not (p.name == 'report.json' or
                         p.name.endswith(('.stderr.txt', '.stdout.txt', '.trace.txt'))):
                    continue
                self.probe_inputs[str(p.relative_to(Path(logs)))] = sha(p)
                with p.open(errors='replace') as f:
                    for lineno, line in enumerate(f, 1):
                        for m in pattern.finditer(line):
                            t, pc = (int(x, 16) for x in m.groups())
                            self.crosschecks.append(dict(source=str(p), line=lineno,
                                                         target=t, pc=pc, kind='runtime_missing'))
                            self.ref(t, 'runtime_missing', pc)

    def results(self):
        local_targets = defaultdict(set)
        exported_jumps = {j['pc']: set(j['targets']) for j in self.jumps}
        for row in self.jumps:
            for t in row['targets']:
                if t in self.instructions and self.instructions[t][1] == row['owner']:
                    local_targets[t].add(row['pc'])
        rows, seeds, decode = [], [], {}
        for t, evidence in sorted(self.refs.items()):
            kinds = {k for k, _ in evidence}
            roles = set()
            for kind, src in evidence:
                if kind == 'relocation':
                    s = self.image.section(src)
                    roles.add('code_operand' if self.covering(src) is not None else
                              ('embedded_table' if s.chars & EXEC else 'data_pointer'))
            actionable = bool(kinds & {'callback_argument', 'callback_review', 'reviewed_callback_table', 'code_address_value', 'runtime_missing', 'indirect_slot', 'menu_hazard'} or 'data_pointer' in roles)
            actionable |= any(t in targets and t not in exported_jumps.get(pc, set())
                              for pc, targets in self.recovered_jumps.items())
            if t in self.dispatch:
                coverage = 'dispatch'
            elif t in local_targets and not actionable:
                coverage = 'local_switch'
            elif t in self.instructions and self.instructions[t][1] is not None:
                coverage = 'missing_dispatch'
            elif self.covering(t) is not None:
                coverage = 'mid_instruction_or_ambiguous'
            else:
                coverage = 'not_decoded'
            confidence = ('high' if kinds & {'callback_argument', 'callback_review', 'reviewed_callback_table', 'reviewed_switch', 'code_address_value', 'resolved_jump', 'runtime_missing'}
                          or 'data_pointer' in roles else 'medium' if 'relocation' in kinds else 'low')
            # Local switch targets do not need a global entry. Raw words never
            # become seeds without stronger evidence and an instruction start.
            if coverage == 'missing_dispatch' and actionable and confidence == 'high':
                seeds.append(t)
            if coverage == 'not_decoded' and confidence == 'high':
                decode[hx(t)] = sorted({hx(s) for k, s in evidence if k == 'relocation'})
            rows.append(dict(address=t, confidence=confidence, coverage=coverage,
                             name=self.names.get(t, ''), evidence=[{'kind': k, 'source': src} for k, src in sorted(evidence)],
                             roles=sorted(roles), owner=self.instructions.get(t, (0, 0))[1] or 0))
        missing = [r['address'] for r in rows if r['coverage'] not in ('dispatch', 'local_switch') and r['confidence'] == 'high']
        candidates = [r['address'] for r in rows if r['coverage'] not in ('dispatch', 'local_switch') and r['confidence'] != 'high']
        for row in self.crosschecks:
            row['coverage'] = 'dispatch' if row['target'] in self.dispatch else (
                'local_switch' if row['target'] in local_targets else 'missing')
        return dict(schema='d2r-indirect-targets/1', complete=False,
                    missing_entries=missing, candidate_missing_entries=candidates,
                    alt_seeds=seeds, decode_seeds=decode,
                    recovered_jumps={hx(k): v for k, v in sorted(self.recovered_jumps.items())},
                    probe_inputs=self.probe_inputs,
                    summary=dict(targets=len(rows), coverage=dict(Counter(r['coverage'] for r in rows)),
                                 confidence=dict(Counter(r['confidence'] for r in rows)),
                                 relocation_slots=len(self.relocs), executable_pointer_slots=len(self.slots),
                                 functions=len(self.entries), instruction_starts=len(self.instructions),
                                 dispatch_entries=len(self.dispatch), tables=len(self.tables),
                                 indirect_sites=len(self.sites), imports=sum('import' in s for s in self.sites),
                                 callback_sites=len(self.callbacks), callbacks=dict(Counter(c['status'] for c in self.callbacks)),
                                 alt_seeds=len(seeds), decode_seeds=len(decode),
                                 missing_entries=len(missing), candidate_missing_entries=len(candidates),
                                 reviewed_switch_sites=len(self.recovered_jumps),
                                 probe_files=len(self.probe_inputs)),
                    targets=rows, tables=self.tables, callbacks=self.callbacks,
                    crosschecks=self.crosschecks,
                    unresolved_sites=[{k: v for k, v in s.items() if k in ('pc', 'owner', 'kind')}
                                      for s in self.sites if 'import' not in s and 'base' not in s
                                      and s['pc'] not in {pc for t in self.tables if t.get('confidence') == 'high'
                                                          for pc in t.get('sites', [])}
                                      and not any(j['pc'] == s['pc'] and j['targets'] for j in self.jumps)])


def dispatch_entries(path, report):
    values = set()
    if path and Path(path).is_file():
        values.update(int(m, 16) for m in re.findall(r'\{\s*(0x[\da-fA-F]+)u?\s*,\s*f_', Path(path).read_text()))
    if not values:
        raise ValueError('need generated targets.c: build_report.per_function is only a filtered subset')
    if report:
        d = json.loads(Path(report).read_text())
        expected = d['functions'] + d['thunks'] + len(d.get('cross_body', {}).get('alt_entries', []))
        if len(values) != expected:
            raise ValueError(f'targets.c/report mismatch: {len(values)} vs {expected}; retry after build completes')
    return values


def known_coverage(inventory, dispatch, report):
    """Recheck a fixed reviewed set; never reinterpret a historical census."""
    paths = [Path(inventory), Path(dispatch), Path(report)]
    before = {str(p): sha(p) for p in paths}
    facts = tomllib.loads(paths[0].read_text())
    if facts.get('complete') is not False:
        raise ValueError('known inventory must retain complete=false')
    known = facts['known_entries']
    if (not known or any(type(t) is not int or not 0 <= t <= MASK for t in known)
            or len(known) != len(set(known))):
        raise ValueError('known entries must be unique uint32 addresses')
    entries = dispatch_entries(paths[1], paths[2])
    after = {str(p): sha(p) for p in paths}
    if before != after:
        raise ValueError('input changed during known coverage check')
    return dict(schema='d2r-indirect-known-coverage/1', complete=False,
                scope='fixed reviewed targets; generated dispatch membership only',
                known_entries=sorted(known), covered_entries=sorted(set(known) & entries),
                missing_entries=sorted(set(known) - entries),
                dispatch_entries=len(entries), inputs=before)


def toml_value(v):
    if isinstance(v, bool):
        return str(v).lower()
    if isinstance(v, int):
        return str(v)
    if isinstance(v, str):
        return json.dumps(v, ensure_ascii=True)
    if isinstance(v, list):
        return '[' + ', '.join(toml_value(x) for x in v) + ']'
    if isinstance(v, dict):
        return '{ ' + ', '.join(f'{json.dumps(str(k))} = {toml_value(x)}' for k, x in v.items()) + ' }'
    raise TypeError(type(v).__name__)


def write_toml(path, report):
    lines = ['# Facts only: addresses, names, evidence and confidence. No game code.',
             '# Generated by tools/recomp/indirect_targets.py; complete=false is intentional.']
    for k in ('schema', 'complete', 'missing_entries', 'candidate_missing_entries', 'alt_seeds', 'summary', 'inputs', 'limitations'):
        lines.append(f'{k} = {toml_value(report[k])}')
    for key, label in [('targets', 'target'), ('tables', 'table'), ('callbacks', 'callback'),
                       ('crosschecks', 'crosscheck'), ('unresolved_sites', 'unresolved_site')]:
        for row in report[key]:
            lines += ['', f'[[{label}]]']
            for k, v in row.items():
                lines.append(f'{k} = {toml_value(v)}')
    Path(path).write_text('\n'.join(lines) + '\n')


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--image', type=Path, default=ROOT/'priv/game/1.14b/PC/Game.exe')
    ap.add_argument('--meta', type=Path, default=ROOT/'build/ghidra/game114b_meta.json')
    ap.add_argument('--pcode', type=Path, default=ROOT/'build/ghidra/game114b_pcode.jsonl')
    ap.add_argument('--supplement', action='append', type=Path)
    ap.add_argument('--dispatch', type=Path, default=ROOT/'build/game/src/targets.c')
    ap.add_argument('--report', type=Path, default=ROOT/'build/game/build_report.json')
    ap.add_argument('--menu', type=Path, default=ROOT/'metadata/boot/menu_path.toml')
    ap.add_argument('--logs', type=Path, default=ROOT/'build/boot-lead')
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--metadata', type=Path)
    ap.add_argument('--reviewed', type=Path, default=ROOT/'metadata/indirect/reviewed.toml')
    ap.add_argument('--check-known', type=Path,
                    help='only check a fixed known_entries TOML against dispatch/report')
    ap.add_argument('--decode', action='store_true',
                    help='decode high-confidence unowned seeds in one private Ghidra process')
    args = ap.parse_args(argv)
    try:
        out = args.out.resolve()
        if not any(out.is_relative_to(ROOT/p) for p in
                   ('build/indirect-targets', 'build/w15-indirect', 'build/bnet')):
            raise ValueError('--out must be under build/indirect-targets/, build/w15-indirect/, or build/bnet/')
        if args.check_known:
            if args.decode or args.metadata:
                raise ValueError('--check-known cannot be combined with --decode/--metadata')
            result = known_coverage(args.check_known, args.dispatch, args.report)
            out.mkdir(parents=True, exist_ok=True)
            (out/'coverage.json').write_text(json.dumps(result, indent=2) + '\n')
            print(f"known={len(result['known_entries'])} covered={len(result['covered_entries'])} "
                  f"missing={len(result['missing_entries'])} complete=false")
            return 0
        if args.metadata and not args.metadata.resolve().is_relative_to(ROOT/'metadata/indirect'):
            raise ValueError('--metadata must be under metadata/indirect/')
        supplements = args.supplement
        if supplements is None:
            gap = ROOT/'build/ghidra/game114b_gaps.jsonl'
            supplements = [gap] if gap.is_file() else []
        paths = [args.image, args.meta, args.pcode, *supplements, args.dispatch, args.report]
        if args.menu.is_file():
            paths.append(args.menu)
        if args.reviewed.is_file():
            paths.append(args.reviewed)
        def path_name(p):
            return str(p.absolute().relative_to(ROOT)) if p.absolute().is_relative_to(ROOT) else str(p)
        before = {path_name(p): sha(p) for p in paths}
        reviewed = tomllib.loads(args.reviewed.read_text()) if args.reviewed.is_file() else {}
        if reviewed and reviewed.get('image_sha256') != before[path_name(args.image)]:
            raise ValueError('reviewed facts are for a different image')
        analyzer = Census(Image(PEImage.from_file(str(args.image))),
                          json.loads(args.meta.read_text()), dispatch_entries(args.dispatch, args.report),
                          reviewed.get('consumer', []))
        analyzer.pointers()
        for p in [args.pcode, *supplements]:
            analyzer.scan_file(p)
        analyzer.classify_tables()
        if reviewed:
            analyzer.review(reviewed)
        analyzer.add_crosschecks(args.menu, args.logs)
        report = analyzer.results()
        after = {path_name(p): sha(p) for p in paths}
        if before != after:
            raise ValueError('input changed during analysis; retry after concurrent build finishes')
        report['inputs'] = before
        report['inputs']['tools/recomp/indirect_targets.py'] = sha(Path(__file__))
        report['inputs']['tools/recomp/pcodelift.py'] = sha(ROOT/'tools/recomp/pcodelift.py')
        report['limitations'] = [
            'Open-world census; computed, heap-written, decoded or external-module pointers may remain unresolved.',
            'Unrelocated words and table scan lengths are candidates; bounds are not proven.',
            'Only straight-line callback argument constants are resolved; joins/calls invalidate state.',
            'A dispatch entry proves address coverage, not correct lifted semantics or runtime reachability.',
            'Family attribution requires separate evidence; pointer runs alone do not prove a C++ vtable.']
        out.mkdir(parents=True, exist_ok=True)
        (out/'report.json').write_text(json.dumps(report, indent=2) + '\n')
        (out/'alt_seeds.jsonl').write_text(json.dumps({'alt_seeds': report['alt_seeds']}) + '\n')
        (out/'seeds.jsonl').write_text(json.dumps({'alt_seeds': report['alt_seeds'],
                                                 'jumptables': report['recovered_jumps']}) + '\n')
        (out/'decode_seeds.json').write_text(json.dumps(report['decode_seeds'], indent=2) + '\n')
        # Expressions stay private; useful for reviewing unresolved table bases.
        (out/'sites.json').write_text(json.dumps(analyzer.sites, indent=2) + '\n')
        if args.decode:
            # Reuse boot-lead's vetted decode-only recovery, never the shared
            # live Ghidra project or canonical export destinations.
            import recover_boot_targets as recovery
            lo = min(analyzer.instructions)
            hi = max(end for end, _ in analyzer.instructions.values())
            request = {'seeds': sorted(number(t) for t in report['decode_seeds']),
                       'entries': sorted(analyzer.entries | set(analyzer.names)),
                       'owned_lo': lo, 'max_insns': 20000}
            (out/'decode_request.json').write_text(json.dumps(request) + '\n')
            (out/'owned.bin').write_bytes(recovery._owned_map(analyzer.instructions, lo, hi))
            if request['seeds']:
                (out/'decode_gaps.py').write_text(recovery.GAPS_SCRIPT)
                print('decode:', recovery._run_ghidra(args.image, out/'decode_gaps.py',
                      out/'decode_request.json', out/'owned.bin', out/'decoded.jsonl', out/'decode.log'))
        if args.metadata:
            args.metadata.parent.mkdir(parents=True, exist_ok=True)
            write_toml(args.metadata, report)
        print(json.dumps(report['summary'], sort_keys=True))
        print('missing_entries:', len(report['missing_entries']), 'complete: false')
        return 0
    except (ValueError, OSError, PEError, struct.error) as exc:
        print(f'indirect_targets: {exc}', file=sys.stderr)
        return 2


if __name__ == '__main__':
    raise SystemExit(main())
