#!/usr/bin/env python3
"""Generate the Windows-only autonomous CPPC v3 SSDT for the 12 GiB trial."""
from pathlib import Path
import struct
import subprocess
import sys
ROOT = Path(__file__).resolve().parents[1]


def fdt_nodes(raw):
    magic, size, pos, strings = struct.unpack_from('>4I', raw)
    assert magic == 0xd00dfeed and size <= len(raw)
    stack, nodes = [], {}
    while pos < size:
        token, = struct.unpack_from('>I', raw, pos)
        pos += 4
        if token == 1:
            end = raw.index(b'\0', pos)
            stack.append(raw[pos:end].decode())
            nodes['/'.join(stack)] = {}
            pos = (end + 4) & ~3
        elif token == 2:
            stack.pop()
        elif token == 3:
            length, offset = struct.unpack_from('>II', raw, pos)
            pos += 8
            name = strings + offset
            key = raw[name:raw.index(b'\0', name)].decode()
            nodes['/'.join(stack)][key] = raw[pos:pos+length]
            pos = (pos + length + 3) & ~3
        elif token == 9:
            assert not stack
            return nodes
        elif token != 4:
            raise ValueError('invalid FDT token')
    raise ValueError('missing FDT end token')

# Relocation cookies only. The boot manager allocates the reserved backing page.
COOKIE = 0x53484E4700000000
NULL = 'ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) }'


def domains(nodes):
    for domain, (first, count, low, high) in enumerate([
            (0, 3, 3072, 20160), (3, 4, 4992, 28032), (7, 1, 5952, 31872)]):
        name = f'/opp-table-cpu{first}'
        table = nodes[name]
        assert 'opp-shared' in table
        hz = sorted(int.from_bytes(n['opp-hz'], 'big') for p, n in nodes.items()
                    if p.startswith(name + '/opp-'))
        assert (hz[0], hz[-1]) == (low * 100000, high * 100000)
        for i in range(count):
            uid = first + i
            cpu = nodes[f'/cpus/cpu@{uid * 256:x}']
            assert cpu['operating-points-v2'] == table['phandle']
            assert struct.unpack('>II', cpu['qcom,freq-domain'])[1] == domain
            yield uid, domain, count, rf'\_SB.SYSM.CLS{domain}.CPU{i}', low, high


def source(nodes):
    body = ['DefinitionBlock ("", "SSDT", 2, "XIAOMI", "SHNGCPPC", 3)', '{']
    for uid, domain, count, path, low, high in domains(nodes):
        def slot(index):
            address = COOKIE + 8 * uid + 4 * index
            return f'ResourceTemplate () {{ Register (SystemMemory, 32, 0, 0x{address:X}, 3) }}'
        # Units of 100 kHz preserve 19.2 MHz AMU reference precision. With
        # autonomous selection fixed on, Desired is unused. No EPSS mapping.
        fields = [23, 3, high, high, low, low, NULL, slot(0), NULL, NULL, NULL, NULL,
                  # FxPPM expects a register buffer even for an unspecified
                  # Counter Wraparound Time. Integer Zero fails package parsing.
                  NULL, 'ResourceTemplate () { Register (FFixedHW, 64, 0, 1, 4) }',
                  'ResourceTemplate () { Register (FFixedHW, 64, 0, 0, 4) }',
                  slot(1), NULL, 1, NULL, NULL, 192, (low + 5)//10, (high + 5)//10]
        assert len(fields) == 23
        body += [f'  External ({path}, DeviceObj)', f'  Scope ({path})', '  {',
                 f'    Name (_PSD, Package () {{ Package () {{ 5, 0, {domain}, 0xFE, {count} }} }})',
                 '    Name (_CPC, Package (23) {', '      ' + ',\n      '.join(map(str, fields)),
                 '    })', '  }']
    return '\n'.join(body + ['}', ''])


def check_packages(aml):
    # Check the compiler output, including the actual type of every element.
    # The generator only emits AML constants and fixed-size GAS buffers here.
    packages = aml.split(b'\x08_CPC\x12')
    assert len(packages) == 9
    # Only WordConst payloads are relocated. Validate every offset against
    # the DTB and the actual compiled AML, including repeated values.
    ratings = []
    starts = [i + 6 for i in range(len(aml)) if aml.startswith(b'\x08_CPC\x12', i)]
    topology = list(domains(fdt_nodes((ROOT / 'Resources/sheng.dtb').read_bytes())))
    for cpu, pkg in enumerate(packages[1:]):
        uid, domain, _, _, low, high = topology[cpu]
        assert uid == cpu
        words = {}
        assert pkg[0] >> 6 == 1  # two-byte PkgLength
        end = (pkg[0] & 15) | (pkg[1] << 4)
        assert pkg[2] == 23
        pos = 3
        for field in range(23):
            if 6 <= field <= 16 or field in (18, 19):
                assert pkg[pos:pos+7] == bytes.fromhex('11 14 0a 11 82 0c 00'), (cpu, field)
                if field == 12:
                    assert pkg[pos+7:pos+19] == bytes(12), (cpu, 'wraparound')
                assert pkg[pos+19:pos+21] == b'\x79\x00'
                pos += 21
            else:
                assert pkg[pos] in (0, 1, 0x0a, 0x0b), (cpu, field)
                if field in (2, 3, 4, 5, 21, 22):
                    expected = {2: high, 3: high, 4: low, 5: low,
                                21: (low+5)//10, 22: (high+5)//10}[field]
                    assert pkg[pos] == 0x0b and struct.unpack_from('<H', pkg, pos+1)[0] == expected
                    words[field] = starts[cpu] + pos + 1
                pos += {0: 1, 1: 1, 0x0a: 2, 0x0b: 3}[pkg[pos]]
        assert pos == end
        ratings.append((domain, low, high, words[3], words[22]))
    return ratings


def header(aml):
    assert aml[:4] == b'SSDT' and aml[16:24] == b'SHNGCPPC' and sum(aml) % 256 == 0
    assert len(aml) == int.from_bytes(aml[4:8], 'little') and len(aml) < 65536
    ratings = check_packages(aml)
    assert aml.count(b'_CPC') == aml.count(b'_PSD') == 8
    for counter in (0, 1):
        assert aml.count(struct.pack('<BBBBQ', 0x7f, 64, 0, 4, counter)) == 8
    offsets = []
    for i in range(16):
        cookie = struct.pack('<Q', COOKIE + i * 4)
        assert aml.count(cookie) == 1
        pos = aml.index(cookie)
        assert aml[pos-4:pos] == bytes([0, 32, 0, 3])
        offsets.append(pos)
    for base in (0x90000000, 0x310000000):
        test = bytearray(aml)
        for domain, low, high, perf_pos, mhz_pos in ratings:
            nominal = (16704, 27072, 29568)[domain]  # test fixture only
            assert low < nominal <= high
            assert struct.unpack_from('<H', test, perf_pos)[0] == high
            assert struct.unpack_from('<H', test, mhz_pos)[0] == (high+5)//10
            struct.pack_into('<H', test, perf_pos, nominal)
            struct.pack_into('<H', test, mhz_pos, (nominal+5)//10)
        for i, pos in enumerate(offsets):
            struct.pack_into('<Q', test, pos, base + 4*i)
        test[9] = (test[9] - sum(test)) % 256
        assert sum(test) % 256 == 0 and test.count(struct.pack('<I', COOKIE >> 32)) == 0
    rows = [', '.join(f'0x{x:02x}' for x in aml[i:i+16]) for i in range(0, len(aml), 16)]
    rating_rows = [', '.join(map(str, row)) for row in ratings]
    return ('STATIC CONST UINT16 mShengCppcRatings[][5] = {\n  { ' +
            ' },\n  { '.join(rating_rows) + ' }\n};\n'
            'STATIC CONST UINT8 mShengCppcAml[] = {\n  ' + ',\n  '.join(rows) + '\n};\n'
            'STATIC CONST UINT16 mShengCppcOffsets[] = { ' + ', '.join(map(str, offsets)) + ' };\n')


if __name__ == '__main__':
    out = Path(sys.argv[1])
    asl = out / 'ShengCppc.asl'
    asl.write_text(source(fdt_nodes((ROOT / 'Resources/sheng.dtb').read_bytes())))
    subprocess.run(['iasl', '-p', str(asl.with_suffix('')), str(asl)], check=True)
    (out / 'ShengCppcAml.h').write_text(header(asl.with_suffix('.aml').read_bytes()))
