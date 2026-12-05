#!/usr/bin/env python3
"""Extrator simples de pacotes STFS (CON/LIVE/PIRS) do Xbox 360.
Uso: python3 stfs_extract.py <pacote> <pasta_saida>
"""
import struct, sys, os

def u32(b, o): return struct.unpack_from('>I', b, o)[0]
def i24le(b, o): return b[o] | (b[o+1] << 8) | (b[o+2] << 16)
def i24be(b, o): return (b[o] << 16) | (b[o+1] << 8) | b[o+2]

class STFS:
    def __init__(self, path):
        self.f = open(path, 'rb')
        h = self.f.read(0x10000)
        self.h = h
        self.magic = h[:4]
        self.header_size = u32(h, 0x340)
        self.content_type = u32(h, 0x344)
        self.meta_version = u32(h, 0x348)
        self.title_id = u32(h, 0x360)
        vd = 0x379
        self.block_sep = h[vd + 2]
        self.ft_block_count = struct.unpack_from('<H', h, vd + 3)[0]
        self.ft_block_num = i24le(h, vd + 5)
        self.alloc_blocks = u32(h, vd + 0x1C)
        self.unalloc_blocks = u32(h, vd + 0x20)
        self.display_name = h[0x411:0x491].decode('utf-16-be', 'replace').split('\0')[0]
        self.title_name = h[0x1691:0x1711].decode('utf-16-be', 'replace').split('\0')[0]
        self.publisher = h[0x1611:0x1691].decode('utf-16-be', 'replace').split('\0')[0]
        self.sex = (~self.block_sep) & 1           # 0 = female (read-only), 1 = male
        self.step = (0xAB, 0x718F) if self.sex == 0 else (0xAC, 0x723A)
        self.first_hash = (self.header_size + 0xFFF) & 0xFFFFF000
        if self.alloc_blocks <= 0xAA: self.top_level = 0
        elif self.alloc_blocks <= 0x70E4: self.top_level = 1
        else: self.top_level = 2

    # --- mapeamento de blocos -------------------------------------------
    def backing_data_block(self, n):
        r = (((n + 0xAA) // 0xAA) << self.sex) + n
        if n < 0xAA: return r
        if n < 0x70E4: return r + (((n + 0x70E4) // 0x70E4) << self.sex)
        return (1 << self.sex) + r + (((n + 0x70E4) // 0x70E4) << self.sex)

    def block_addr(self, n):
        return (self.backing_data_block(n) << 12) + self.first_hash

    def l0_hash_block(self, n):
        if n < 0xAA: return 0
        num = (n // 0xAA) * self.step[0]
        num += ((n // 0x70E4) + 1) << self.sex
        if n < 0x70E4: return num
        return num + (1 << self.sex)

    def l1_hash_block(self, n):
        if n < 0x70E4: return self.step[0]
        return (1 << self.sex) + (n // 0x70E4) * self.step[1]

    def hash_entry_addr(self, n):
        addr = (self.l0_hash_block(n) << 12) + self.first_hash + (n % 0xAA) * 0x18
        if self.sex == 1:  # pacote "male": duas cópias de cada tabela de hash
            if self.top_level == 0:
                addr += (self.block_sep & 2) << 0xB
            else:
                top = (self.l1_hash_block(0) << 12) + self.first_hash
                if self.top_level == 1:
                    st = self.read_at(top + (n // 0xAA) * 0x18 + 0x14, 1)[0]
                    addr += (st & 0x40) << 6
                else:
                    raise NotImplementedError('pacote male nível 2')
        return addr

    def next_block(self, n):
        e = self.read_at(self.hash_entry_addr(n), 0x18)
        return i24be(e, 0x15)

    def read_at(self, off, size):
        self.f.seek(off); return self.f.read(size)

    def read_block(self, n):
        return self.read_at(self.block_addr(n), 0x1000)

    # --- tabela de arquivos ---------------------------------------------
    def file_table(self):
        entries = []
        blk = self.ft_block_num
        for _ in range(self.ft_block_count):
            data = self.read_block(blk)
            for i in range(0x40):
                e = data[i*0x40:(i+1)*0x40]
                flags = e[0x28]
                nlen = flags & 0x3F
                if nlen == 0: continue
                entries.append(dict(
                    name=e[:nlen].decode('latin-1'),
                    dir=bool(flags & 0x80), consecutive=bool(flags & 0x40),
                    blocks=i24le(e, 0x29), start=i24le(e, 0x2F),
                    parent=struct.unpack_from('>h', e, 0x32)[0],
                    size=u32(e, 0x34)))
            blk = self.next_block(blk)
        return entries

    def extract_file(self, ent, out_path):
        remaining = ent['size']; blk = ent['start']; i = 0
        with open(out_path, 'wb') as o:
            while remaining > 0:
                d = self.read_block(blk)
                o.write(d[:min(0x1000, remaining)])
                remaining -= 0x1000; i += 1
                if remaining <= 0: break
                blk = (ent['start'] + i) if ent['consecutive'] else self.next_block(blk)

def main():
    pkg, out = sys.argv[1], sys.argv[2]
    s = STFS(pkg)
    print(f"magic={s.magic} title='{s.title_name}' display='{s.display_name}' publisher='{s.publisher}'")
    print(f"titleID={s.title_id:08X} contentType={s.content_type:08X} headerSize={s.header_size:#x} "
          f"sex={'male' if s.sex else 'female'} topLevel={s.top_level} allocBlocks={s.alloc_blocks} "
          f"ftBlock={s.ft_block_num} ftCount={s.ft_block_count}")
    ents = s.file_table()
    def path_of(idx):
        parts = []
        while idx != -1:
            parts.append(ents[idx]['name']); idx = ents[idx]['parent']
        return os.path.join(*reversed(parts))
    os.makedirs(out, exist_ok=True)
    for idx, e in enumerate(ents):
        p = os.path.join(out, path_of(idx))
        if e['dir']:
            os.makedirs(p, exist_ok=True); continue
        os.makedirs(os.path.dirname(p), exist_ok=True)
        s.extract_file(e, p)
        print(f"  {e['size']:>10}  {'C' if e['consecutive'] else '-'}  {path_of(idx)}")

if __name__ == '__main__':
    main()
