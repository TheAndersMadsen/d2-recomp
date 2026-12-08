#!/usr/bin/env python3
"""Authored regressions for flag liveness and recovered jump-table unions.

Run with CC=gcc or CC=clang. Native cases use C11, warnings as errors and
UBSan, and unique private outputs. No game data or oracle is required.
"""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import pcodelift as pl
import test_pcodelift_regressions as native


class LifterFlagsTests(unittest.TestCase):
    def setUp(self):
        parent = native.ROOT / 'build/lifter-wave11'
        parent.mkdir(parents=True, exist_ok=True)
        self.directory = Path(tempfile.mkdtemp(prefix='flags-', dir=parent))

    def module(self, *functions):
        path = self.directory / 'fixture.json'
        path.write_text(json.dumps({'functions': [f.doc() for f in functions]}))
        return pl.load_module(str(path))

    @staticmethod
    def chain():
        reader = native.Function(0x2000)
        reader.insn(0x2000, 0x2001,
                    ('COPY', [native.reg(pl.CF_OFF, 1)], native.reg(0x300, 1)))
        reader.ret(0x2001)
        wrapper = native.Function(0x3000)
        wrapper.insn(0x3000, 0x2000,
                     ('COPY', [native.const(7)], native.reg(native.EAX)))
        return reader, wrapper

    def test_summary_implicit_tail_dependency(self):
        reader, wrapper = self.chain()
        module = self.module(reader, wrapper)
        module.compute_flag_summaries()
        self.assertEqual(module.flag_entry_reads[wrapper.entry],
                         pl.flag_mask(native.reg(pl.CF_OFF, 1)))

    def test_summary_self_alt_dependency(self):
        # Main entry calls its own alt entry. That entry tail-calls a lower
        # address reader; discovering the alt summary must revisit this owner.
        reader, owner = self.chain()
        owner.ops.clear()
        owner.insn(0x3000, 0x3001, ('CALL', [native.ram(0x3010)], None))
        owner.ret(0x3001)
        owner.insn(0x3010, 0x3011, ('BRANCH', [native.ram(0x2000)], None))
        module = self.module(reader, owner)
        module.alt_seeds.add(0x3010)
        module.compute_alt_entries()
        module.compute_flag_summaries()
        self.assertEqual(module.flag_entry_reads[owner.entry],
                         pl.flag_mask(native.reg(pl.CF_OFF, 1)))

    def test_dead_overwrite_and_live_exit(self):
        f = native.Function(0x1000)
        f.linear(('COPY', [native.const(1, 1)], native.reg(pl.CF_OFF, 1)),
                 ('COPY', [native.const(0, 1)], native.reg(pl.CF_OFF, 1)))
        f.ret(0x1002)
        module = self.module(f)
        lifter = pl.FuncLifter(module.functions[f.entry], module, {f.entry})
        lifter.emit()
        self.assertEqual(lifter.flags_elided, 1)

    def test_dead_load_keeps_memory_effect(self):
        f = native.Function(0x1000)
        f.linear(('LOAD', [native.RAM_SPACE, native.const(0x400)],
                  native.reg(pl.CF_OFF, 1)),
                 ('COPY', [native.const(0, 1)], native.reg(pl.CF_OFF, 1)))
        f.ret(0x1002)
        module = self.module(f)
        lifter = pl.FuncLifter(module.functions[f.entry], module, {f.entry})
        lifter.emit()
        self.assertEqual(lifter.flags_elided, 0)

    def test_unknown_call_keeps_flags(self):
        f = native.Function(0x1000)
        f.linear(('COPY', [native.const(1, 1)], native.reg(pl.CF_OFF, 1)),
                 ('CALL', [native.ram(0x9000)], None),
                 ('COPY', [native.const(0, 1)], native.reg(pl.CF_OFF, 1)))
        f.ret(0x1003)
        module = self.module(f)
        module.compute_flag_summaries()
        lifter = pl.FuncLifter(module.functions[f.entry], module, {f.entry})
        lifter.emit()
        self.assertEqual(lifter.flags_elided, 0)

    def test_supplement_unions_local_and_global_tables(self):
        for initial in ([], [0x2000]):
            with self.subTest(initial=initial):
                owner = native.Function(0x1000)
                owner.linear(('BRANCHIND', [native.reg(native.EAX)], None))
                owner.extra['jumptables'] = [{'pc': 0x1000, 'targets': initial}]
                target = native.Function(0x2000)
                target.linear(('COPY', [native.const(1)], native.reg(native.EAX)))
                target.ret(0x2001)
                module = self.module(owner, target)
                supplement = self.directory / 'seeds.jsonl'
                supplement.write_text(json.dumps({'jumptables': [
                    {'pc': '0x1000', 'targets': ['0x2001', '0x2001']}]}) + '\n')
                # Exercise public JSONL loading and merge, including alt discovery.
                module = pl.load_module(str(self.directory / 'fixture.json'),
                                        [str(supplement)])
                lifter = pl.FuncLifter(module.functions[0x1000], module,
                                       set(module.functions))
                self.assertEqual(set(lifter.jt_targets[0x1000]),
                                 set(initial) | {0x2001})
                self.assertEqual(module.alt_owner[0x2001], 0x2000)
                emitted = lifter.emit()
                self.assertEqual(emitted.count('case 0x2001u:'), 1)

    def test_native_call_through_implicit_tail(self):
        reader, wrapper = self.chain()
        caller = native.Function(0x4000)
        caller.insn(0x4000, 0x4001,
                    ('COPY', [native.const(1, 1)], native.reg(pl.CF_OFF, 1)),
                    ('INT_SUB', [native.reg(native.ESP), native.const(4)],
                     native.reg(native.ESP)),
                    ('STORE', [native.RAM_SPACE, native.reg(native.ESP),
                               native.const(0x4001)], None),
                    ('CALL', [native.ram(wrapper.entry)], None))
        caller.insn(0x4001, 0x4002,
                    ('COPY', [native.const(0, 1)], native.reg(pl.CF_OFF, 1)))
        caller.ret(0x4002)
        sample = native.Sample('callee_observes_CF_before_caller_overwrite', caller.entry,
            [native.value('reg', native.ESP, native.STACK_TOP - 4),
             native.value('reg', pl.CF_OFF, 0, 1),
             native.value('mem', native.STACK_TOP - 4, native.SENTINEL)],
            [native.value('reg', 0x300, 1, 1),
             native.value('reg', pl.CF_OFF, 0, 1),
             native.value('reg', native.ESP, native.STACK_TOP),
             native.value('reg', native.EIP, native.SENTINEL)])
        fixture = native.Fixture('implicit_tail_flag', [reader, wrapper, caller], [sample])
        cc = native.compiler()
        objects = native.runtime_objects(cc, '-O1', True, self.directory)
        original_loader = pl.load_module
        for enabled in (False, True):
            def loader(*args, **kwargs):
                module = original_loader(*args, **kwargs)
                module.elide_dead_flags = enabled
                if enabled:
                    module.compute_flag_summaries()
                return module
            with self.subTest(optimized=enabled), patch.object(pl, 'load_module', loader):
                result = native.run_fixture(fixture, cc, '-O1', True, objects,
                                             self.directory / str(enabled))
                self.assertEqual(result['status'], 'pass', result['detail'])


if __name__ == '__main__':
    unittest.main(verbosity=2)
