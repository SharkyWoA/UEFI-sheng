# SPDX-License-Identifier: MIT
"""Generate both CPPC memory layouts from the pinned sheng DTB."""
import struct, subprocess, sys
from pathlib import Path
root = Path(__file__).resolve().parents[1]
out = root / 'out'
out.mkdir(exist_ok=True)
sys.path.insert(0, str(Path(sys.argv[1]).resolve() / 'scripts'))
ROOT = Path(__file__).resolve().parents[2]
NULL = 'ResourceTemplate () { Register (SystemMemory, 0, 0, 0, 0) }'

def fdt_nodes(raw):
    import struct
    magic, size, pos, strings = struct.unpack_from('>4I', raw)
    assert magic == 0xd00dfeed and size <= len(raw)
    stack, nodes = [], {}
    while pos < size:
        token, = struct.unpack_from('>I', raw, pos); pos += 4
        if token == 1:
            end = raw.index(b'\0', pos); stack.append(raw[pos:end].decode())
            nodes['/'.join(stack)] = {}; pos = (end + 4) & ~3
        elif token == 2: stack.pop()
        elif token == 3:
            length, offset = struct.unpack_from('>II', raw, pos); pos += 8
            name = strings + offset
            key = raw[name:raw.index(b'\0', name)].decode()
            nodes['/'.join(stack)][key] = raw[pos:pos+length]
            pos = (pos + length + 3) & ~3
        elif token == 9:
            assert not stack; return nodes
        elif token != 4: raise ValueError('invalid FDT token')
    raise ValueError('missing FDT end token')

def domains(nodes):
    for domain, (first, count, low, high) in enumerate([
            (0, 3, 3072, 20160), (3, 4, 4992, 28032), (7, 1, 5952, 31872)]):
        name = f'/opp-table-cpu{first}'; table = nodes[name]
        assert 'opp-shared' in table
        hz = sorted(int.from_bytes(n['opp-hz'], 'big') for p, n in nodes.items()
                    if p.startswith(name + '/opp-'))
        assert (hz[0], hz[-1]) == (low * 100000, high * 100000)
        for i in range(count):
            uid = first + i; cpu = nodes[f'/cpus/cpu@{uid * 256:x}']
            assert cpu['operating-points-v2'] == table['phandle']
            assert struct.unpack('>II', cpu['qcom,freq-domain'])[1] == domain
            yield uid, domain, count, rf'\_SB.SYSM.CLS{domain}.CPU{i}', low, high
nodes = fdt_nodes((ROOT/'Resources/sheng.dtb').read_bytes())
cpus = list(domains(nodes))
assert [x[0] for x in cpus] == list(range(8))
def generate(name, sgvr):
    base = sgvr - 4096
    lines = [r'''DefinitionBlock ("", "SSDT", 2, "XIAOMI", "SHNGPMU1", 1)
    {
      Scope (\_SB) {
        Device (SCFB) {
          Name (_HID, "SHNG0010")
          Name (_UID, Zero)
          Name (_CRS, ResourceTemplate () {
            QWordMemory (ResourceConsumer, PosDecode, MinFixed, MaxFixed,
              NonCacheable, ReadWrite, 0, @BASE@, @END@, 0, 0x1000)
          })
        }
      }'''.replace('@BASE@', hex(base)).replace('@END@', hex(base + 4095))]
    regs = {}
    for uid, domain, count, path, low, high in cpus:
        # Keep the DTB peak as a static trial rating, never copy it to counters.
        def reg(offset, bits):
            address = base + 64*(uid+1) + offset
            assert address not in regs and address%8 == 0 and address+8 <= base+4096
            access = 4 if bits == 64 else 3
            regs[address] = struct.pack('<BBBBQ',0,bits,0,access,address)
            return f'ResourceTemplate () {{ Register (SystemMemory, {bits}, 0, 0x{address:X}, {access}) }}'
        fields = [23,3,high,high,low,low,NULL,reg(16,32),NULL,NULL,NULL,NULL,NULL,
                  reg(0,64),reg(8,64),reg(24,32),NULL,1,NULL,NULL,192,(low+5)//10,(high+5)//10]
        lines += [f'  External ({path}, DeviceObj)', f'  Scope ({path}) {{',
                  f'    Name (_PSD, Package () {{ Package () {{ 5, 0, {domain}, 0xFE, {count} }} }})',
                  '    Name (_CPC, Package (23) {', '      ' + ',\n      '.join(map(str,fields)), '    })','  }']
    asl=out/(name+'.asl')
    asl.write_text('\n'.join(lines+['}','']),encoding='ascii')
    subprocess.run([sys.argv[2],'-we','-p',str(asl.with_suffix('')),str(asl)],check=True)
    aml=asl.with_suffix('.aml').read_bytes()
    assert aml[:4]==b'SSDT' and aml[16:24]==b'SHNGPMU1' and sum(aml)%256==0
    assert len(aml)==int.from_bytes(aml[4:8],'little') and aml.count(b'SHNG0010')==1
    assert aml.count(b'_PSD')==8 and len(regs)==32
    crs=struct.pack('<5Q',0,base,base+4095,0,4096)
    assert aml.count(crs)==1
    for value in regs.values(): assert aml.count(value)==1
    packages=aml.split(b'\x08_CPC\x12')[1:]
    assert len(packages)==8
    for (uid,domain,count,path,low,high), data in zip(cpus,packages):
        assert data[0]>>6==1 and data[2]==23
        end=(data[0]&15)+(data[1]<<4)
        pos=3
        for idx in range(23):
            if 6<=idx<=16 or idx in (18,19):
                assert data[pos:pos+7]==bytes.fromhex('11 14 0a 11 82 0c 00')
                offset={7:16,13:0,14:8,15:24}.get(idx)
                expected=bytes(12) if offset is None else regs[base+64*(uid+1)+offset]
                assert data[pos+7:pos+19]==expected and data[pos+19:pos+21]==b'\x79\x00'
                pos+=21
            else:
                n={0:0,1:0,10:1,11:2}[data[pos]]
                val=int.from_bytes(data[pos+1:pos+1+n],'little') if n else data[pos]
                assert val=={0:23,1:3,2:high,3:high,4:low,5:low,17:1,20:192,21:(low+5)//10,22:(high+5)//10}[idx]
                pos+=1+n
        assert pos==end
    rows=[', '.join(f'0x{x:02x}' for x in aml[i:i+16]) for i in range(0,len(aml),16)]
    (out/(name+'Aml.h')).write_text(f'#define FB_AML_BASE 0x{base:X}ULL\n' + 'STATIC CONST UINT8 mQcomCpuPerf[] = {\n  '+',\n  '.join(rows)+'\n};\n',encoding='ascii')
    print('PASS AML: 8 CPUs, 23 fields each, 32 distinct slots, zero FFH, one bounded noncached page')


generate('QcomCpuPerf8', 0x940000000)
generate('QcomCpuPerf', 0xA40000000)
