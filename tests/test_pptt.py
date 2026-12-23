"""Check the serialized PPTT by following each CPU's private resources."""
from pathlib import Path
import struct
import unittest


def inventory(table):
    assert table[:4] == b'PPTT' and sum(table) % 256 == 0
    assert struct.unpack_from('<I', table, 4)[0] == len(table)
    entries = {}
    offset = 36
    while offset < len(table):
        kind, size = table[offset:offset+2]
        assert kind in (0, 1) and size >= 20 and offset + size <= len(table)
        entries[offset] = table[offset:offset+size]
        offset += size
    # A cache is shared only through a common processor ancestor. Reusing a
    # cache offset in two different private chains does not imply sharing.
    caches = {}
    paths = {}
    for leaf, row in entries.items():
        if row[0] or not row[4] & 8:
            continue
        uid = struct.unpack_from('<I', row, 12)[0]
        assert row[4] & 2 and uid not in paths
        paths[uid] = []
        owner, base = leaf, 0
        while owner:
            assert owner not in paths[uid]
            paths[uid].append(owner)
            node = entries[owner]
            flags, parent, _, count = struct.unpack_from('<4I', node, 4)
            assert node[0] == 0 and len(node) == 20 + 4 * count
            assert bool(flags & 1) == (parent == 0)
            depth = 0
            for ref in struct.unpack_from(f'<{count}I', node, 20):
                seen = set()
                while ref:
                    assert ref not in seen
                    seen.add(ref)
                    cache = entries[ref]
                    assert cache[0] == 1 and cache[4] & 0x7f == 0x7f
                    nxt, size, sets, ways, attrs, line = struct.unpack_from('<IIIBBH', cache, 8)
                    assert size == sets * ways * line
                    key = (base + len(seen), owner, ref, attrs >> 2 & 3, size // 1024)
                    caches[key] = caches.get(key, 0) | (1 << uid)
                    ref = nxt
                depth = max(depth, len(seen))
            owner, base = parent, base + depth
    assert sorted(paths) == list(range(8))
    return sorted((level, mask, kind, size) for (level, _, _, kind, size), mask in caches.items())


class TestTopology(unittest.TestCase):
    def test_cache_owners(self):
        table = Path(__file__).resolve().parents[1] / 'AcpiTables/PPTT.aml'
        rows = inventory(table.read_bytes())
        expected = [(1, 1 << i, k, 64 if i == 7 else 32) for i in range(8) for k in (0, 1)]
        expected += [(2, 1, 2, 128), (2, 6, 2, 256), (2, 128, 2, 1024)]
        expected += [(2, 1 << i, 2, 512) for i in range(3, 7)]
        expected += [(3, 255, 2, 8192)]
        self.assertEqual(rows, sorted(expected))


if __name__ == '__main__':
    unittest.main()
