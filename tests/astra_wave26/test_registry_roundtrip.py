"""Compile the production codec verbatim; record its registry-import boundary."""
import importlib.util
import pathlib
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
HARNESS = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
static uint32_t got_type, got_len, calls;
static uint8_t got[512];
static int d2r_registry_import(const char *p, uint32_t t, const uint8_t *d, uint32_t n) {
    assert(!strcmp(p, "HKCU\\Codec\\value"));
    got_type=t; got_len=n; memcpy(got,d,n); calls++; return 1;
}
@CODE@
static void roundtrip(uint32_t type, const uint8_t *data, uint32_t len) {
    char line[2048];
    g_reglog=tmpfile(); assert(g_reglog);
    reg_save("HKCU\\Codec\\value",type,data,len,NULL);
    rewind(g_reglog); assert(fgets(line,sizeof line,g_reglog));
    assert(strchr(line,'\n')==line+strlen(line)-1);
    line[strlen(line)-1]=0;
    uint32_t before=calls; assert(reg_seed(line)==0); assert(calls==before+1);
    assert(got_type==type && got_len==len && !memcmp(got,data,len));
    fclose(g_reglog); g_reglog=NULL;
}
int main(void) {
    const uint8_t multi[]={'a',0,'b',0,0}, text[]="plain", raw[]={0,255,10,13,61};
    uint8_t limit[512]; for(unsigned i=0;i<512;i++) limit[i]=(uint8_t)i;
    for(uint32_t type=0;type<=11;type++) {
        roundtrip(type,multi,sizeof multi); roundtrip(type,raw,sizeof raw);
        roundtrip(type,text,sizeof text); roundtrip(type,text,sizeof text-1);
        roundtrip(type,limit,512); roundtrip(type,limit,0);
    }
    const char *legacy[]={"sz:hello","expand:%TEMP%","bin:00ff","dword:0x12345678"};
    const uint32_t types[]={1,2,3,4}, lens[]={6,7,2,4};
    const uint8_t *bytes[]={(const uint8_t*)"hello",(const uint8_t*)"%TEMP%",(const uint8_t*)"\0\xff",(const uint8_t*)"\x78\x56\x34\x12"};
    char spec[2048];
    for(unsigned i=0;i<4;i++) {
        snprintf(spec,sizeof spec,"HKCU\\Codec\\value=%s",legacy[i]);
        assert(!reg_seed(spec)); assert(got_type==types[i] && got_len==lens[i]);
        assert(!memcmp(got,bytes[i],lens[i]));
    }
    const char *bad[]={"hex(12):00","hex(4294967296):00","hex(-1):00","hex(7):0","hex(7):gg","hex(7)00","hex():00","bin:00  # non-binary type","dword:-1","unknown:00"};
    for(unsigned i=0;i<sizeof bad/sizeof bad[0];i++) {
        snprintf(spec,sizeof spec,"HKCU\\Codec\\value=%s",bad[i]);
        uint32_t before=calls; assert(reg_seed(spec)==-1 && calls==before);
    }
    strcpy(spec,"HKCU\\Codec\\value=hex(7):");
    size_t n=strlen(spec); memset(spec+n,'0',1026);spec[n+1026]=0;
    assert(reg_seed(spec)==-1);
    FILE *f=tmpfile(); assert(f);
    assert(reg_export(f,"HKCU\\Codec\\value",12,raw,5)==-1);
    assert(reg_export(f,"HKCU\\Codec\\value",7,NULL,5)==-1);
    assert(reg_export(f,"HKCU\\Codec\\value",7,limit,513)==-1);
    rewind(f); assert(fgets(spec,sizeof spec,f)); assert(strstr(spec,"=export-error:")); fclose(f);
    puts("PASS exact type/length/bytes: 72 roundtrips; legacy forms; malformed/unsupported/oversize rejection");
}
'''


class RegistryRoundtrip(unittest.TestCase):
    def test_production_codec(self):
        source = (ROOT / 'platform/host/boot_probe.c').read_text()
        code = source[source.index('static FILE           *g_reglog;'):source.index('/* Optional: the guest')]
        (ROOT / 'build/w26-registry-reload').mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='registry-', dir=ROOT / 'build/w26-registry-reload') as tmp:
            tmp = pathlib.Path(tmp)
            c = tmp / 'test.c'
            c.write_text(HARNESS.replace('@CODE@', code))
            for cc in ('gcc', 'clang'):
                exe = tmp / cc
                subprocess.run(['nice','-n','10',cc,'-std=c11','-Wall','-Wextra','-Werror','-O1','-pthread',str(c),'-o',str(exe)], check=True)
                subprocess.run([str(exe)], check=True)

    def test_runner_rejects_export_error_without_overwriting_state(self):
        spec = importlib.util.spec_from_file_location('registry_run_boot', ROOT/'tools/recomp/run_boot.py')
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        with tempfile.TemporaryDirectory() as tmp:
            p=pathlib.Path(tmp); state=p/'state';state.mkdir();sandbox=p/'sandbox';sandbox.mkdir()
            old='HKCU\\Codec\\value=hex(7):610000\n'
            (state/'registry.txt').write_text(old)
            log=p/'registry.log';log.write_text('HKCU\\Codec\\value=export-error:type-12-length-1\n')
            with self.assertRaisesRegex(ValueError,'registry export failed'):
                module.save_state(sandbox,state,{},log)
            self.assertEqual((state/'registry.txt').read_text(),old)
            log.write_text('HKCU\\Codec\\value=sz:literal=export-error:kept\n')
            module.save_state(sandbox,state,{},log)
            self.assertEqual((state/'registry.txt').read_text(),log.read_text())
            log.write_text('HKCU\\Codec\\value=hex(7):620000\n')
            module.save_state(sandbox,state,{},log)
            self.assertEqual((state/'registry.txt').read_text(),log.read_text())

if __name__ == '__main__':
    (ROOT/'build/w26-registry-reload').mkdir(parents=True,exist_ok=True)
    unittest.main()
