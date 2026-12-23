#!/usr/bin/env python3
"""Rebuild the sheng PPTT from the DTB used by the boot image."""
from pathlib import Path
import struct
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


def build(nodes):
    out = bytearray(struct.pack('<4sIBB6s8sI4sI', b'PPTT', 0, 2, 0, b'XIAOMI',
                                b'SHENG855', 0x8552, b'SHNG', 2))
    def cpu(flags, parent, uid, *resources):
        offset = len(out)
        count = len(resources)
        out.extend(struct.pack('<BBH4I' + 'I'*count, 0, 20+4*count, 0, flags,
                               parent, uid, count, *resources))
        return offset

    def num(node, key):
        return int.from_bytes(node[key], 'big')

    def cache(node, prefix, attributes, parent):
        offset = len(out)
        size, sets, line = (num(node, prefix+'cache-'+k) for k in ('size','sets','line-size'))
        ways, remainder = divmod(size, sets*line)
        assert ways and not remainder
        out.extend(struct.pack('<BBHIIIIBBH', 1, 24, 0, 0x7f, parent,
                               size, sets, ways, attributes, line))
        return offset

    cpus = [nodes[f'/cpus/cpu@{i*256:x}'] for i in range(8)]
    handles = {num(n, 'phandle'): n for n in nodes.values() if 'phandle' in n}
    l2_nodes = [handles[num(n, 'next-level-cache')] for n in cpus]
    l3_ids = {num(n, 'next-level-cache') for n in l2_nodes}
    assert len(l3_ids) == 1
    l3_node = handles[l3_ids.pop()]
    assert num(l3_node, 'cache-level') == 3 and num(l3_node, 'cache-size') == 8388608
    l3 = cache(l3_node, '', 10, 0)
    package = cpu(3, 0, 3, l3)
    clusters = [cpu(2, package, i) for i in range(3)]
    # Windows counts cache levels below the first common ancestor as private.
    # End each Next Level chain at the ownership boundary. All cores inherit
    # L3 from the package and the A510 pair inherits L2 from a PPTT-only node.
    l2 = {num(c, 'next-level-cache') for c in cpus}
    assert len(l2) == 7 and l2_nodes[1] is l2_nodes[2]
    assert num(l2_nodes[1], 'cache-size') == 256 * 1024
    shared = cache(l2_nodes[1], '', 10, 0)
    pair = cpu(0, clusters[0], 0, shared)  # No ACPI namespace UID for this pair.
    for i, (core, second) in enumerate(zip(cpus, l2_nodes)):
        assert num(second, 'cache-level') == 2
        parent = clusters[0 if i < 3 else 1 if i < 7 else 2]
        if second is l2_nodes[1]:
            parent, private = pair, 0
        else:
            private = cache(second, '', 10, 0)
        data = cache(core, 'd-', 2, private)
        code = cache(core, 'i-', 4, private)
        cpu(10, parent, i, data, code)
    assert sum(num(handles[h], 'cache-size') for h in l2) == 3456 * 1024
    for kind in ('i', 'd'):
        assert sum(num(c, kind+'-cache-size') for c in cpus) == 288 * 1024
    for index, hz in [(0, 2016000000), (3, 2803200000), (7, 3187200000)]:
        assert max(num(n, 'opp-hz') for path, n in nodes.items()
                   if path.startswith(f'/opp-table-cpu{index}/opp-')) == hz
    struct.pack_into('<I', out, 4, len(out))
    out[9] = (-sum(out)) & 255
    return bytes(out)


if __name__ == '__main__':
    table = build(fdt_nodes((ROOT / 'Resources/sheng.dtb').read_bytes()))
    dest = ROOT / 'AcpiTables/PPTT.aml'
    if sys.argv[1:] == ['--write']:
        dest.write_bytes(table)
    assert dest.read_bytes() == table and sum(table) % 256 == 0
    print('PPTT matches sheng.dtb: 8 CPUs, 7 L2 caches, one shared L3, valid OPP maxima')
