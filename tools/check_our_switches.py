"""Build/config checks only: not live hardware, parser or adoption acceptance."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
TARGETS = {
    'KEEPLINK_KP_9000_9XHML_X_V3_1': '2M_PCB23_V3_1',
    'DOTX_DX_1009N': 'PCB_SWTG118AS_V1_0_11430',
}


def crc16(data):
    value = 0
    for byte in data:
        value ^= byte
        for _ in range(8):
            value = (value >> 1) ^ (0xA001 if value & 1 else 0)
    return value


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--images', action='store_true')
    parser.add_argument('--revision', help='Verify archived images from this committed revision rather than HEAD')
    args = parser.parse_args()
    config = (ROOT/'configs/our-switches.txt').read_bytes()
    assert config.endswith(b'\n') and b'\r' not in config
    lines = config.decode().splitlines()
    assert lines[:7] == ['ip dhcp', 'lldp on', 'ntp server 0.ubnt.pool.ntp.org',
                        'ntp interval 60', 'ntp timezone +00:00', 'ntp dst eu', 'ntp on']
    assert lines[-2:] == ['stp off', 'unifi off']
    vlans, pvids, names = {}, {}, {}
    for line in lines[7:-2]:
        words = line.split()
        if words[0] == 'vlan':
            vid = int(words[1])
            assert 1 <= vid <= 4094 and vid not in vlans
            members = {}
            for token in words[2:]:
                assert re.fullmatch(r'[1-9]t?', token)
                port = int(token[0])
                assert port not in members
                members[port] = token.endswith('t')
            vlans[vid] = members
        elif words[0] == 'pvid':
            assert len(words) == 3
            port, vid = map(int, words[1:])
            assert 1 <= port <= 9 and port not in pvids
            pvids[port] = vid
        else:
            assert len(words) == 4 and words[0] == 'port' and words[2] == 'name'
            port = int(words[1])
            assert 1 <= port <= 9 and port not in names
            names[port] = words[3]
    assert set(vlans) == {1, 22, 101, 102, 103, *range(201, 208)}
    assert vlans[1] == {1: True, 9: False}
    assert vlans[201] == {1: False, 9: True}
    assert vlans[203] == {1: True, **dict.fromkeys(range(2, 9), False), 9: True}
    for vid in {22, 101, 102, 103, 202, 204, 205, 206, 207}:
        assert vlans[vid] == {1: True, 9: True}
    assert pvids == {1: 201, **dict.fromkeys(range(2, 9), 203), 9: 1}
    for port, vid in pvids.items():
        assert vlans[vid].get(port) is False
    assert names == {1: 'PVE3', 2: 'DESK', 3: 'MARCO', 4: 'YFAP-OFFICE', 9: '10GBUPLINK'}
    registry = json.loads((ROOT/'machine/machines.json').read_text())
    for target, pcb in TARGETS.items():
        assert [r['pcb'] for r in registry if r['machine'] == target] == [pcb]
        source = (ROOT/'machine/pcb'/f'{pcb}.c').read_text()
        assert '#define MACHINE_CHIPSET RTL8373' in source
        assert 'MACHINE_POE_CHIP' not in source
        assert '.log_to_phys_port = {1, 2, 3, 4, 5, 6, 7, 8, 9}' in source
        if 'sds_settings' in source:
            assert '#define MACHINE_UNIFI_MODEL USWED36' in source
            reset = 'GPIO30_ACL_BIT3_EN' if target.startswith('KEEPLINK') else 'GPIO_NA'
            assert f'.sds_settings[0] = EPHY_RTL8224({reset})' in source
            assert '.sds_settings[1].usage = SDS_SFP' in source
    print('PASS: targets, non-PoE hardware, complete shared VLAN/PVID/name/NTP configuration')
    if not args.images:
        return
    revision = subprocess.check_output(['git', 'rev-parse', '--verify', (args.revision or 'HEAD')+'^{commit}'], cwd=ROOT, text=True).strip()
    assert not subprocess.check_output(['git', 'status', '--porcelain', '--untracked-files=no'], cwd=ROOT), 'Commit source before final builds'
    makefile = subprocess.check_output(['git', 'show', f'{revision}:Makefile'], cwd=ROOT, text=True)
    assert subprocess.check_output(['git', 'show', f'{revision}:configs/our-switches.txt'], cwd=ROOT) == config
    version = re.search(r'^GT_VERSION = (.+)$', makefile, re.M).group(1)
    results = []
    for target, pcb in TARGETS.items():
        directory = ROOT/'output'/target
        matches = list(directory.glob(f'rtlplayground-v{version}-{revision[:7]}-{target}.bin'))
        assert len(matches) == 1, (target, matches)
        image = matches[0]
        data = image.read_bytes()
        assert len(data) == 0x80000 and data[:2] == b'\x00\x40' and crc16(data) == 0xB001
        for start, end in ((0x6F000, 0x70000), (0x70000, 0x80000)):
            assert config in data[start:end]
        marker = f'\x7fuf-image USWED36 {pcb}\n'.encode()
        assert marker in data[:0x6F000]
        flags = (directory/'.ccflags').read_text()
        assert all(flag in flags for flag in ('-DUNIFI ', '-DUF_SHAPE_FLEX8', '-DNO_POE', '-DFLASH_DUMP'))
        assert '-DUF_SHAPE_POE' not in flags and '-DMACHINE_POE_CHIP' not in flags
        memory = (directory/'rtlplayground.mem').read_text()
        xram = re.search(r'EXTERNAL RAM\s+0x[0-9a-fA-F]+\s+0x[0-9a-fA-F]+\s+(\d+)\s+(\d+)', memory)
        stack = re.search(r'initial stack starts at: (0x[0-9a-fA-F]+).*with (\d+) bytes available', memory)
        assert xram and stack
        used, maximum = map(int, xram.groups())
        assert used < maximum
        map_text = (directory/'rtlplayground.map').read_text()
        banks = {name: (int(start, 16), int(size, 16)) for name, start, size in
                 re.findall(r'^(BANK[1-5])\s+([0-9A-F]+)\s+([0-9A-F]+)\s+=', map_text, re.M)}
        assert len(banks) == 5
        for name, (start, size) in banks.items():
            assert start == int(name[-1])*0x10000 + 0x4000 and size <= 0xC000
        row = {'machine': target, 'pcb': pcb, 'model': 'USWED36',
               'file': str(image.relative_to(ROOT)), 'bytes': len(data),
               'sha256': hashlib.sha256(data).hexdigest(), 'crc16': '0xb001',
               'config_sha256': hashlib.sha256(config).hexdigest(),
               'xram_used': used, 'xram_limit': maximum, 'xram_linker_headroom': maximum-used,
               'initial_stack_reservation': int(stack.group(2)),
               'code_bank_bytes': {name: size for name, (_, size) in sorted(banks.items())}}
        results.append(row)
        print('PASS:', target, row['sha256'], f'XRAM {used}/{maximum}, initial stack {stack.group(2)}')
    (ROOT/'output/our-switches-manifest.json').write_text(json.dumps({
        'source_revision': revision, 'images': results, 'installed': False,
        'agent_compiled': True, 'embedded_agent_autostart': False,
        'startup_and_agent_record_migration_required': True,
        'runtime_stack_high_water_measured': False,
    }, indent=2)+'\n')


if __name__ == '__main__':
    main()
