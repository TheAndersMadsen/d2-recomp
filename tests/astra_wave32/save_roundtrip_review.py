#!/usr/bin/env python3
"""Read-only sealed-save review; all frozen/derived artifacts stay in build/."""
from pathlib import Path
import hashlib
import json
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
NAME = 'w32-save-roundtrip-review'


def sha(data):
    return hashlib.sha256(data).hexdigest()


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def checksum(data):
    value = 0
    for i, byte in enumerate(data):
        value = ((value * 2 + (value >> 31)) +
                 (0 if 12 <= i < 16 else byte)) & 0xffffffff
    return value


PROBE = r'''
#define main historical_probe_main
#include "real_save_probe.c"
#undef main
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static unsigned bits(const unsigned char *p, unsigned start, unsigned n) {
    unsigned value=0;
    for (unsigned i=0;i<n;i++) value |= ((p[(start+i)/8] >> ((start+i)%8))&1u)<<i;
    return value;
}
int main(int argc, char **argv) {
    CHECK(argc==4);
    const char *names[]={"Armor","Weapons","Misc","ItemTypes","ItemStatCost"};
    d2r_d2s_txt txt[5]; d2r_d2s_itemdb *db=NULL;
    d2r_d2s_stat_def *defs=NULL; uint32_t count=0;
    for (unsigned i=0;i<5;i++) {
        char path[4096];
        CHECK(snprintf(path,sizeof(path),"%s/%s.txt",argv[1],names[i])<(int)sizeof(path));
        txt[i].data=(char *)read_file(path,&txt[i].size);
    }
    CHECK(!d2r_d2s_itemdb_create(txt[0],txt[1],txt[2],txt[3],&db));
    CHECK(!d2r_d2s_schema_from_isc(txt[4].data,txt[4].size,&defs,&count));
    d2r_d2s_stat_schema schema={defs,count};
    d2r_d2s_item_db view={db,lookup};
    size_t len; unsigned char *input=read_file(argv[2],&len);
    CHECK(len==980);
    unsigned char original[980],out[980]; memcpy(original,input,len);
    d2r_d2s_doc doc={0};
    CHECK(!d2r_d2s_parse_ex(input,len,&schema,&view,1,D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS,&doc));
    CHECK(!memcmp(input,original,len));
    CHECK(doc.hdr.timestamp==bits(original+48,0,32));
    CHECK(doc.hdr.checksum==bits(original+12,0,32));
    /*HEADER_CHECKS*/
    CHECK(doc.item_count==8);
    const unsigned starts[]={839,853,867,881,895,909,923,946};
    for (unsigned i=0;i<8;i++) {
        const unsigned char *p=original+starts[i]; d2r_d2s_item *it=doc.items+i;
        CHECK(p[0]=='J' && p[1]=='M');
        /*ITEM_CHECKS*/
        for(unsigned j=0;j<4;j++) CHECK(it->code_raw[j]==bits(p,76+j*8,8));
        CHECK(it->socket_of==0xffffffffu && it->sockets_filled==0);
    }
    /* Input lifetime is independent of the parsed document. */
    memset(input,0,len); free(input);
    size_t measured=0,written=0;
    CHECK(!d2r_d2s_measure(&doc,&schema,&measured) && measured==len);
    CHECK(!d2r_d2s_save(&doc,&schema,out,len,&written));
    CHECK(written==len && !memcmp(original,out,len));
    /* Authored edits with independently byte-patched expectations in Python. */
    doc.hdr.timestamp ^= 0x01020304u;
    doc.hdr.unknown_bf[17] ^= 0x5a;
    doc.items[0].unk_bits16_19 ^= 0xf;
    doc.items[0].picked_up ^= 1;
    CHECK(!d2r_d2s_save(&doc,&schema,out,len,&written) && written==len);
    CHECK(!memcmp(out+12,original+12,4));
    CHECK(d2r_d2s_verify(out,len)==D2R_D2S_ERR_CHECKSUM);
    char path[4096];
    CHECK(snprintf(path,sizeof(path),"%s.raw",argv[3])<(int)sizeof(path));
    FILE *f=fopen(path,"wb"); CHECK(f && fwrite(out,1,len,f)==len && !fclose(f));
    CHECK(!d2r_d2s_fix_checksum(out,len));
    CHECK(!d2r_d2s_verify(out,len));
    CHECK(snprintf(path,sizeof(path),"%s.fixed",argv[3])<(int)sizeof(path));
    f=fopen(path,"wb"); CHECK(f && fwrite(out,1,len,f)==len && !fclose(f));
    d2r_d2s_free(&doc); free(defs); d2r_d2s_itemdb_free(db);
    for(unsigned i=0;i<5;i++) free((void *)txt[i].data);
    puts("PASS fields, input ownership, exact roundtrip, controlled edits, checksum ownership");
    return 0;
}
'''


def main():
    base = ROOT / 'build' / NAME
    base.mkdir(parents=True, exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix='run-', dir=base))
    watched = {}
    frozen = {}

    def freeze(src, dest):
        data = src.read_bytes()
        watched[str(src)] = sha(data)
        path = out / dest
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        path.chmod(0o444)
        frozen[str(path)] = sha(data)
        return data

    for src in ['runtime/src/d2s.c', 'runtime/src/d2s_itemdb.c',
                'runtime/include/d2r/d2s.h', 'runtime/include/d2r/d2s_itemdb.h',
                'tests/astra_wave28/real_save_probe.c',
                'metadata/assets/d2s_114b_tables.json',
                'tests/astra_wave32/save_roundtrip_review.py']:
        freeze(ROOT / src, src)
    manifest = json.loads((out / 'metadata/assets/d2s_114b_tables.json').read_text())
    target = ROOT / manifest['target']['path']
    data = target.read_bytes()
    require(len(data) == manifest['target']['size'] and sha(data) == manifest['target']['sha256'], 'target mismatch')
    watched[str(target)] = sha(data)
    tables = Path((ROOT / 'build/w23-save-bundle/current').read_text().strip()) / 'tables'
    for row in manifest['tables']:
        data = freeze(tables / (row['name'] + '.txt'), 'tables/' + row['name'] + '.txt')
        require(len(data) == row['size'] and sha(data) == row['sha256'], 'table mismatch')
    sealed = ROOT / 'build/w24-world-play/run-3fneosm3'
    seal = json.loads(freeze(sealed / 'artifact-seal.json', 'artifact-seal.json'))
    saves = []
    hashes = ['be543a0e25c662ef2fb4c3fe88fea8c535e7db847c5c53c4e17584f623bda812',
              'e769d3235ecbd45759e18853bef0bd7c52e61fe27d6aa0c6c1adc7862bdea6a8']
    for index, state in enumerate(['state4', 'state6']):
        src = sealed / 'frozen/build' / state / 'files/Diablo II/Save/SaveHero.d2s'
        data = freeze(src, state + '.d2s')
        entry = next(row for row in seal if Path(row['path']).resolve() == src.resolve())
        require(sha(data) == entry['sha256'] == hashes[index], 'seal mismatch')
        require(len(data) == 980 and checksum(data) == int.from_bytes(data[12:16], 'little'), 'save envelope mismatch')
        saves.append(data)
    require([i for i in range(980) if saves[0][i] != saves[1][i]] ==
            [12,13,14,15,48,49,842,856,870,884,898,912,926,949], 'cross-save differences')
    header = [('unknown_26',38), ('unknown_29',41), ('unknown_2c',44),
              ('unknown_34',52), ('unknown_af',175), ('unknown_bf',191),
              ('quest',345), ('waypoint',641), ('npc',716), ('hotkeys',56),
              ('menu_appearance',136), ('difficulty',168)]
    items = [('identified',20,1), ('socketed',27,1), ('picked_up',29,1),
             ('ear',32,1), ('starter',33,1), ('simple',37,1), ('ethereal',38,1),
             ('personalized',40,1), ('runeword',42,1), ('unk_bits16_19',16,4),
             ('unk_bits21_26',21,6), ('unk_bit28',28,1), ('unk_bits30_31',30,2),
             ('unk_bits34_36',34,3), ('unk_bit39',39,1), ('unk_bit41',41,1),
             ('unk_bits43_47',43,5), ('version',48,10), ('loc',58,3),
             ('equip_slot',61,4), ('x',65,4), ('y',69,4), ('store',73,3)]
    source = PROBE.replace('/*HEADER_CHECKS*/', '\n'.join(
        f'CHECK(!memcmp(doc.hdr.{field},original+{offset},sizeof(doc.hdr.{field})));'
        for field, offset in header)).replace('/*ITEM_CHECKS*/', '\n'.join(
        f'CHECK(it->{field}==bits(p,{offset},{width}));' for field, offset, width in items))
    (out / 'probe.c').write_text(source)
    frozen[str(out / 'probe.c')] = sha(source.encode())
    print('PASS target, five tables, two sealed saves and exact cross-save differences', flush=True)
    for cc in ['gcc', 'clang']:
        cmd = ['nice','-n','10',cc,'-std=c11','-O1','-g','-Wall','-Wextra','-Werror',
               '-I'+str(out/'runtime/include'), '-I'+str(out/'tests/astra_wave28'),
               str(out/'probe.c'),str(out/'runtime/src/d2s.c'),str(out/'runtime/src/d2s_itemdb.c'),'-o',str(out/cc)]
        print(shlex.join(cmd), flush=True)
        subprocess.run(cmd, check=True)
        for index, state in enumerate(['state4','state6']):
            prefix = out / (cc + '-' + state)
            run = subprocess.run([str(out/cc),str(out/'tables'),str(out/(state+'.d2s')),str(prefix)], text=True, capture_output=True)
            Path(str(prefix)+'.log').write_text(run.stdout + run.stderr)
            require(run.returncode == 0, run.stdout + run.stderr)
            expected = bytearray(saves[index])
            for offset, value in [(48,4),(49,3),(50,2),(51,1),(208,0x5a),(841,15),(842,32)]:
                expected[offset] ^= value
            require(Path(str(prefix)+'.raw').read_bytes() == expected, 'edited bytes differ')
            expected[12:16] = checksum(expected).to_bytes(4,'little')
            require(Path(str(prefix)+'.fixed').read_bytes() == expected, 'checksum repair differs')
        print(f'PASS {cc}: 2/2 field/ownership/roundtrip cases; 2/2 independent edited-byte and checksum oracles', flush=True)
    require(all(sha(Path(p).read_bytes()) == h for p,h in watched.items()), 'live/original drift')
    require(all(sha(Path(p).read_bytes()) == h for p,h in frozen.items()), 'frozen drift')
    (out/'inputs.json').write_text(json.dumps({'originals':watched,'frozen':frozen},indent=2)+'\n')
    print('PASS original/live/frozen drift: 0\nEvidence: '+str(out))


if __name__ == '__main__':
    main()
