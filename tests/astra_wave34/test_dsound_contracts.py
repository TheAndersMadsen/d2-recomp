"""Bounded DSOUND metadata and actual emitted-table dispatch regression.

No game inputs required. Freeze inputs and retain outputs under a unique ignored
build/w34-audio-contracts directory; compile sequentially at nice 10.
Authored shims prove ABI transport, not DirectSound implementation or sound.
"""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]

HARNESS = r'''
#define main baseline_dispatch_main
#include "runtime/src/dispatch_test.c"
#undef main
extern const d2r_import_contract g_d2r_import_contracts[];
extern const uint32_t g_d2r_import_contract_count;
static unsigned invoked;
static uint32_t result_bits;
static uint32_t create_stub(d2r_cpu *c, const uint32_t *a) {
    CHECK(d2r_current_cpu() == c);
    CHECK(a[0] == 11 && a[1] == 22 && a[2] == 33);
    ++invoked; return result_bits;
}
static uint32_t enumerate_stub(d2r_cpu *c, const uint32_t *a) {
    CHECK(d2r_current_cpu() == c);
    CHECK(a[0] == 11 && a[1] == 22);
    ++invoked; return result_bits;
}
static void attempt(d2r_cpu *c, uint32_t target, int pop) {
    uint32_t s = D2R_MAIN_ESP - 128;
    uint32_t words[] = {0xcafe0123, 0x401234, 11, 22, 33, 0xfeed5678};
    unsigned before = invoked;
    for (unsigned i=0; i<6; ++i) d2r_store32(c->mem, s-4+4*i, words[i], 0);
    d2r_reg_put(c,D2R_REG_ESP,4,s);
    d2r_reg_put(c,D2R_REG_EIP,4,0x409999);
    d2r_reg_put(c,D2R_REG_EAX,4,0x12345678);
    d2r_reg_put(c,D2R_REG_EBX,4,0xaabbccdd);
    ntraps=0; d2r_dispatch(c,target,0x401000);
    CHECK(ntraps == (pop < 0 ? 1 : 0));
    CHECK(invoked == before + (pop < 0 ? 0u : 1u));
    CHECK(esp_of(c) == s + (pop < 0 ? 0u : 4u+(uint32_t)pop));
    CHECK(d2r_reg_get(c,D2R_REG_EIP,4) == (pop < 0 ? 0x409999u : 0x401234u));
    CHECK(d2r_reg_get(c,D2R_REG_EAX,4) == (pop < 0 ? 0x12345678u : result_bits));
    CHECK(d2r_reg_get(c,D2R_REG_EBX,4) == 0xaabbccddu);
    for (unsigned i=0; i<6; ++i) CHECK(d2r_load32(c->mem,s-4+4*i,0)==words[i]);
    CHECK(d2r_current_cpu() == NULL);
}
int main(void) {
    d2r_cpu_set_trap(count_trap,NULL);
    d2r_pe_reset_thunk_region();
    uint32_t len=build_pe();
    /* Replace the authored WS2 descriptor with two exact DSOUND ordinals. */
    memcpy(pe+0x770,"DSOUND.dll",11);
    p32(0x6f0,0x80000001); p32(0x730,0x80000001);
    p32(0x6f4,0x80000002); p32(0x734,0x80000002);
    d2r_memory *mem=d2r_mem_reserve(); CHECK(mem); if (!mem) return 1;
    d2r_pe_image *img=NULL;
    CHECK(d2r_pe_load(mem,pe,len,0,&img)==0); if (!img) return 1;
    d2r_dispatch_init(mem,targets,sizeof targets/sizeof targets[0]);
    CHECK(d2r_dispatch_add_image(img)==0);
    d2r_cpu c; CHECK(d2r_thread_setup_main(&c,mem)==0);
    CHECK(d2r_register_shim_ordinal("DSOUND.dll",1,create_stub,3,D2R_CONV_STDCALL)==0);
    CHECK(d2r_register_shim_ordinal("DSOUND.dll",2,enumerate_stub,2,D2R_CONV_STDCALL)==0);
    d2r_dispatch_set_contracts(g_d2r_import_contracts,g_d2r_import_contract_count);
    uint32_t one=d2r_load32(mem,IAT_WS2,0), two=d2r_load32(mem,IAT_WS2+4,0);
    const uint32_t returns[]={0,1,0x80004005u,0x88780032u};
    for (unsigned i=0;i<4;++i) {
        result_bits=returns[i]; attempt(&c,one,12); attempt(&c,two,8);
    }
    d2r_import_contract unknown[]={
        {"dsound.dll",NULL,1,D2R_CONTRACT_UNKNOWN,-1},
        {"dsound.dll",NULL,2,D2R_CONTRACT_UNKNOWN,-1}};
    d2r_dispatch_set_contracts(unknown,2);
    attempt(&c,one,-1); CHECK(strstr(last_trap,"unverified calling convention"));
    attempt(&c,two,-1); CHECK(strstr(last_trap,"unverified calling convention"));
    d2r_dispatch_set_contracts(g_d2r_import_contracts,g_d2r_import_contract_count);
    CHECK(d2r_register_shim_ordinal("DSOUND.dll",1,create_stub,2,D2R_CONV_STDCALL)==0);
    attempt(&c,one,-1);
    CHECK(d2r_register_shim_ordinal("DSOUND.dll",2,enumerate_stub,2,D2R_CONV_CDECL)==0);
    attempt(&c,two,-1);
    CHECK(d2r_register_shim_ordinal("DSOUND.dll",1,create_stub,3,D2R_CONV_STDCALL)==0);
    CHECK(d2r_register_shim_ordinal("DSOUND.dll",2,enumerate_stub,2,D2R_CONV_STDCALL)==0);
    attempt(&c,one,12); attempt(&c,two,8);
    d2r_shim_reset(); d2r_dispatch_set_contracts(NULL,0);
    d2r_pe_destroy(img); d2r_set_unresolved_hook(NULL); d2r_set_targets(NULL,0);
    d2r_mem_destroy(mem);
    if (failures) return 1;
    puts("PASS DSOUND generated ordinals: stdcall 3/12 and 2/8; ESP/EIP; HRESULT EAX bits; unknown/arity/convention rejection");
    return 0;
}
'''


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


class DSoundContractsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        parent = ROOT / 'build/w34-audio-contracts'
        parent.mkdir(parents=True, exist_ok=True)
        cls.out = Path(tempfile.mkdtemp(prefix='verify-', dir=parent))
        cls.source = cls.out / 'source'
        files = [
            'metadata/win32-import-contracts.json',
            'metadata/abi/game_audio_imports_verified.json',
            'tests/astra_wave34/test_dsound_contracts.py',
        ]
        files += [f'tools/recomp/{n}.py' for n in
                  ('build_game', 'pcodelift', 'pe', 'import_contracts')]
        files += [f'runtime/src/{n}.c' for n in
                  ('dispatch_test', 'dispatch', 'cpu', 'pe_image', 'address_space')]
        files += [str(p.relative_to(ROOT)) for p in sorted((ROOT / 'runtime/include').rglob('*.h'))]
        cls.hashes = {}
        for name in files:
            dest = cls.source / name
            dest.parent.mkdir(parents=True, exist_ok=True)
            data = (ROOT / name).read_bytes()
            dest.write_bytes(data)
            cls.hashes[name] = hashlib.sha256(data).hexdigest()
        (cls.out / 'inputs.json').write_text(json.dumps(cls.hashes, indent=2) + '\n')
        print(f'Frozen output: {cls.out.relative_to(ROOT)}', flush=True)
        cls.data = json.loads((cls.source / files[0]).read_text())
        cls.abi = json.loads((cls.source / files[1]).read_text())

    @classmethod
    def tearDownClass(cls):
        drift = [p for p, h in cls.hashes.items() if digest(ROOT / p) != h]
        (cls.out / 'drift.json').write_text(json.dumps(drift) + '\n')
        print(f'Source drift: {drift}', flush=True)
        if drift:
            raise AssertionError('live inputs drifted during verification')

    def test_metadata_provenance_and_return(self):
        rows = [r for r in self.data['contracts'] if r['dll'] == 'dsound.dll']
        self.assertEqual([r.get('ordinal') for r in rows], [1, 2])
        source = self.data['sources']['local:bundled-dsound-exports']
        self.assertEqual(source['sha256'], digest(self.source / source['path']))
        for key, value in self.abi['dll_export_evidence'].items():
            self.assertEqual(source[key], value)
        self.assertIs(source['reference_loaded_dll_verified'], False)
        self.assertIsNone(source['reference_loaded_dll'])
        self.assertEqual(source['scope'], 'exact_bundled_artifacts_only')
        self.assertEqual(self.data['observed_image']['sha256'], self.abi['image']['sha256'])
        for row, argc in zip(rows, (3, 2)):
            self.assertEqual((row['status'], row['calling_convention'], row['argument_count'], row['stack_bytes']),
                             ('verified', 'stdcall', argc, argc * 4))
            self.assertEqual(row['return'], {'type': 'HRESULT', 'kind': 'integer', 'bits': 32})
            self.assertEqual([p['stack_bytes'] for p in row['parameters']], [4] * argc)
        self.assertEqual([p['kind'] for p in rows[0]['parameters']], ['guest_pointer'] * 3)
        self.assertEqual([p['kind'] for p in rows[1]['parameters']], ['guest_code_pointer', 'guest_pointer'])
        self.assertEqual(self.abi['callback']['stack_bytes'], 16)

    def run_command(self, command, name):
        (self.out / f'{name}.command.json').write_text(json.dumps(command) + '\n')
        result = subprocess.run(command, cwd=self.source, text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60)
        (self.out / f'{name}.log').write_text(result.stdout)
        self.assertEqual(result.returncode, 0, result.stdout)
        return result.stdout

    def test_actual_generator_and_dispatch(self):
        generated = self.out / 'contracts.c'
        script = ('import sys; from pathlib import Path; '
                  'sys.path.insert(0,"tools/recomp"); import build_game; '
                  'Path(sys.argv[1]).write_text(build_game.emit_contracts())')
        self.run_command([sys.executable, '-B', '-c', script, str(generated)], 'generate')
        lines = [line.strip() for line in generated.read_text().splitlines() if '"dsound.dll"' in line]
        self.assertEqual(lines, [
            '{ "dsound.dll", NULL, 1u, D2R_CONTRACT_STDCALL, 12 },',
            '{ "dsound.dll", NULL, 2u, D2R_CONTRACT_STDCALL, 8 },'])
        harness = self.source / 'harness.c'
        harness.write_text(HARNESS)
        for cc in ('gcc', 'clang'):
            with self.subTest(compiler=cc):
                compiler = shutil.which(cc)
                self.assertIsNotNone(compiler, f'{cc} required; no installation attempted')
                self.run_command([compiler, '--version'], f'{cc}-version')
                binary = self.out / cc
                command = ['nice', '-n', '10', compiler, '-std=c11', '-O1', '-g',
                           '-Wall', '-Wextra', '-Werror', '-fno-strict-aliasing',
                           '-Iruntime/include', str(harness), 'runtime/src/dispatch.c',
                           'runtime/src/address_space.c', str(generated), '-pthread', '-lm',
                           '-o', str(binary)]
                self.run_command(command, f'{cc}-compile')
                print(f'{cc}: ' + self.run_command([str(binary)], f'{cc}-run').strip(), flush=True)


if __name__ == '__main__':
    unittest.main()
