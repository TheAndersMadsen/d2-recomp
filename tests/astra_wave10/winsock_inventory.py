#!/usr/bin/env python3
"""Read private 1.14b PE + Ghidra exports; emit address/name facts only.

P-code supplies instruction boundaries, not a complete control-flow proof.
Raw CALL/IAT operand validation checks each reported call against the PE.
Unexported functions and dynamic GetProcAddress lookups remain coverage limits.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys
import tomllib

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from tools.recomp.pe import PEImage  # noqa: E402

# Public Winsock ordinals; thunk addresses from the existing SOCKETS.md facts.
ROWS = [
    (1, 'accept', 0x6CB084), (2, 'bind', 0x6CB090),
    (3, 'closesocket', 0x6B1468), (4, 'connect', 0x6B1486),
    (5, 'getpeername', 0x6B14C8), (6, 'getsockname', 0x6B1480),
    (9, 'htons', 0x6B1492), (10, 'ioctlsocket', 0x6B1498),
    (11, 'inet_addr', 0x6B148C), (12, 'inet_ntoa', 0x6B147A),
    (13, 'listen', 0x6CB08A), (15, 'ntohs', 0x6B14DA),
    (16, 'recv', 0x6B14B0), (18, 'select', 0x6B14C2),
    (19, 'send', 0x6B14B6), (21, 'setsockopt', 0x6B149E),
    (23, 'socket', 0x6B14AA), (52, 'gethostbyname', 0x6B14CE),
    (57, 'gethostname', 0x6B14D4), (111, 'WSAGetLastError', 0x6B14A4),
    (112, 'WSASetLastError', 0x6CB096), (115, 'WSAStartup', 0x6B146E),
    (116, 'WSACleanup', 0x6B1474), (151, '__WSAFDIsSet', 0x6B14BC),
]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--pe', type=Path, default=ROOT / 'priv/game/1.14b/PC/Game.exe')
    p.add_argument('--meta', type=Path, default=ROOT / 'build/ghidra/game114b_meta.json')
    p.add_argument('--pcode', type=Path, default=ROOT / 'build/ghidra/game114b_pcode.jsonl')
    p.add_argument('--out', type=Path, required=True)
    args = p.parse_args()
    image = PEImage.from_file(str(args.pe))
    meta = json.loads(args.meta.read_text())
    dlls = {imp.dll.upper(): imp.thunks for imp in image.imports()
            if imp.dll.upper() in ('WS2_32.DLL', 'WSOCK32.DLL')}
    assert dlls == {'WS2_32.DLL': dlls.get('WS2_32.DLL')}, dlls
    assert sorted(dlls['WS2_32.DLL']) == [row[0] for row in ROWS], dlls
    imported = {int(row['name'].split('_')[1]): row['iat']
                for row in meta['imports'] if row['library'].upper() == 'WS2_32.DLL'}
    by_thunk = {}; by_iat = {}; records = {}
    for ordinal, name, thunk in ROWS:
        code = image.read(thunk - image.image_base, 6)
        assert code[:2] == b'\xff\x25' and struct.unpack_from('<I', code, 2)[0] == imported[ordinal]
        by_thunk[thunk] = ordinal; by_iat[imported[ordinal]] = ordinal
        records[ordinal] = {'ordinal': ordinal, 'name': name, 'thunk': hex(thunk),
                            'iat': hex(imported[ordinal]), 'calls': []}
    names = {}
    for path in sorted((ROOT / 'metadata/names').glob('*.toml')):
        for row in tomllib.loads(path.read_text()).get('entry', []):
            if 'address' in row and 'name' in row:
                names[row['address']] = row['name']
    functions = 0
    with args.pcode.open() as stream:
        for line in stream:
            fn = json.loads(line); functions += 1
            seen = set()
            for op in fn.get('ops', []):
                if op.get('op') not in ('CALL', 'CALLIND', 'BRANCH', 'BRANCHIND'):
                    continue
                pc = op['pc']
                if pc in seen or pc in by_thunk:
                    continue
                seen.add(pc)
                try:
                    raw = image.read(pc - image.image_base, 6)
                except (ValueError, KeyError):
                    continue
                ordinal = None
                if raw[:1] == b'\xe8':
                    target = pc + 5 + struct.unpack_from('<i', raw, 1)[0]
                    ordinal = by_thunk.get(target)
                elif raw[:2] == b'\xff\x15':
                    ordinal = by_iat.get(struct.unpack_from('<I', raw, 2)[0])
                if ordinal:
                    records[ordinal]['calls'].append({'pc': hex(pc), 'function': hex(fn['entry']),
                        'name': names.get(fn['entry'], fn['name'])})
    for row in records.values():
        row['calls'].sort(key=lambda c: int(c['pc'], 16))
    absent = [n for n in ('WSAAsyncSelect', 'WSAEventSelect', 'sendto', 'recvfrom')
              if n.encode().lower() not in image.data.lower()]
    result = {'pe_sha256': hashlib.sha256(image.data).hexdigest(),
              'export_functions_examined': functions, 'dlls': dlls,
              'absent_plaintext_api_names': absent, 'imports': list(records.values()),
              'limits': 'Direct calls at exported instruction boundaries only; no dynamic execution or proof of absent dynamic APIs.'}
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(result, indent=2) + '\n')
    count = sum(len(r['calls']) for r in records.values())
    print(f'winsock_inventory: 24 WS2_32 imports; 0 WSOCK32 imports; {count} direct call sites in {functions} exported functions')
    for row in records.values():
        print(f"{row['ordinal']:3} {row['name']:16} " + ', '.join(c['pc'] for c in row['calls']))
    print(f'facts: {args.out}')


if __name__ == '__main__':
    main()
