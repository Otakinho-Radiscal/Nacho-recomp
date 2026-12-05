#!/usr/bin/env python3
"""Dump dos headers de um XEX2 (Xbox 360). Uso: python3 xex_info.py default.xex"""
import struct, sys

KEYS = {
 0x000002FF:'RESOURCE_INFO',0x000003FF:'FILE_FORMAT_INFO',0x00000405:'BASE_REFERENCE',
 0x000005FF:'DELTA_PATCH_DESCRIPTOR',0x000080FF:'BOUNDING_PATH',0x00008105:'DEVICE_ID',
 0x00010001:'ORIGINAL_BASE_ADDRESS',0x00010100:'ENTRY_POINT',0x00010201:'IMAGE_BASE_ADDRESS',
 0x000103FF:'IMPORT_LIBRARIES',0x00018002:'CHECKSUM_TIMESTAMP',0x00018102:'ENABLED_FOR_CALLCAP',
 0x00018200:'ENABLED_FOR_FASTCAP',0x000183FF:'ORIGINAL_PE_NAME',0x000200FF:'STATIC_LIBRARIES',
 0x00020104:'TLS_INFO',0x00020200:'DEFAULT_STACK_SIZE',0x00020301:'DEFAULT_FILESYSTEM_CACHE_SIZE',
 0x00020401:'DEFAULT_HEAP_SIZE',0x00028002:'PAGE_HEAP_SIZE_AND_FLAGS',0x00030000:'SYSTEM_FLAGS',
 0x00040006:'EXECUTION_INFO',0x000401FF:'SERVICE_ID_LIST',0x00040201:'TITLE_WORKSPACE_SIZE',
 0x00040310:'GAME_RATINGS',0x00040404:'LAN_KEY',0x000405FF:'XBOX360_LOGO',
 0x000406FF:'MULTIDISC_MEDIA_IDS',0x000407FF:'ALTERNATE_TITLE_IDS',0x00040801:'ADDITIONAL_TITLE_MEMORY',
 0x00E10402:'EXPORTS_BY_NAME'}

def u32(b,o): return struct.unpack_from('>I',b,o)[0]
def u16(b,o): return struct.unpack_from('>H',b,o)[0]

def parse(path):
    d = open(path,'rb').read()
    assert d[:4]==b'XEX2', 'não é XEX2'
    flags, pe_off, _, sec_off, nopt = struct.unpack_from('>5I', d, 4)
    print(f'module_flags={flags:#x} pe_data_offset={pe_off:#x} security_info={sec_off:#x} opt_headers={nopt}')
    opts = {}
    for i in range(nopt):
        k, v = struct.unpack_from('>II', d, 0x18 + i*8)
        opts[k] = v
    for k, v in opts.items():
        name = KEYS.get(k, f'UNK_{k:08X}')
        lo = k & 0xFF
        if lo in (0, 1):
            print(f'  {name:32} = {v:#010x}')
        else:
            print(f'  {name:32} @ {v:#x}')
    info = {'data': d, 'opts': opts, 'pe_off': pe_off, 'sec_off': sec_off}

    if 0x000183FF in opts:
        o = opts[0x000183FF]; n = u32(d,o)
        print('  original PE name:', d[o+4:o+n].split(b'\0')[0].decode())
    if 0x00040006 in opts:
        o = opts[0x00040006]
        mid, ver, base, tid = struct.unpack_from('>IIII', d, o)
        print(f'  exec info: media_id={mid:08X} version={ver:#x} base_ver={base:#x} title_id={tid:08X}')
    if 0x000200FF in opts:
        o = opts[0x000200FF]; n = u32(d,o); p = o+4
        print('  static libraries (XDK):')
        while p < o+n:
            name = d[p:p+8].split(b'\0')[0].decode(); ma, mi, bu, qa = struct.unpack_from('>HHHH', d, p+8)
            print(f'     {name:10} {ma}.{mi}.{bu}.{qa & 0xFF}')
            p += 0x10
    if 0x00020104 in opts:
        o = opts[0x00020104]
        slots, raw, dsize, rsize = struct.unpack_from('>IIII', d, o)
        print(f'  TLS: slots={slots} raw_data={raw:#x} data_size={dsize:#x} raw_size={rsize:#x}')
    if 0x000002FF in opts:
        o = opts[0x000002FF]; n = u32(d,o); p = o+4
        while p < o+n:
            nm = d[p:p+8].split(b'\0')[0].decode(); a, s = struct.unpack_from('>II', d, p+8)
            print(f'  resource {nm!r} addr={a:#x} size={s:#x}'); p += 16
    if 0x000003FF in opts:
        o = opts[0x000003FF]
        sz, enc, comp = struct.unpack_from('>IHH', d, o)
        print(f'  file format: encryption={["none","normal"][enc] if enc<2 else enc} compression={ {0:"none",1:"basic",2:"normal(LZX)",3:"delta"}.get(comp,comp)}')
        if comp == 2:
            print(f'     LZX window={u32(d,o+8):#x} first_block_size={u32(d,o+12):#x}')
    # security info
    s = sec_off
    hdr_size, img_size = u32(d,s), u32(d,s+4)
    img_flags = u32(d, s+0x10C); load = u32(d, s+0x110)
    print(f'  security: image_size={img_size:#x} image_flags={img_flags:#x} load_address={load:#x}')
    region = u32(d, s+0x178); media = u32(d, s+0x17C); npages = u32(d, s+0x180)
    print(f'  region={region:#x} allowed_media={media:#x} page_descriptors={npages}')
    sections = []
    addr = load
    for i in range(npages):
        info_ = u32(d, s+0x184+i*0x18)
        pages, typ = info_ >> 4, info_ & 0xF
        psz = 0x1000 if img_flags & 0x10000000 else 0x10000
        sections.append((addr, pages*psz, {1:'code',2:'data',3:'readonly'}.get(typ,typ)))
        addr += pages*psz
    # merge adjacentes do mesmo tipo
    merged = []
    for a, sz, t in sections:
        if merged and merged[-1][2]==t and merged[-1][0]+merged[-1][1]==a:
            merged[-1] = (merged[-1][0], merged[-1][1]+sz, t)
        else: merged.append((a,sz,t))
    for a, sz, t in merged: print(f'     {a:#010x}-{a+sz:#010x}  {t}')
    info['aes_key_enc'] = d[s+0x150:s+0x160]
    # imports
    if 0x000103FF in opts:
        o = opts[0x000103FF]
        size, strsz, nstr = struct.unpack_from('>III', d, o)
        strs = d[o+12:o+12+strsz].split(b'\0'); strs = [x.decode() for x in strs if x]
        p = o + 12 + strsz
        while p < o + size:
            lsize = u32(d,p); ver = u32(d,p+0x1C); vmin = u32(d,p+0x20)
            ni, cnt = struct.unpack_from('>HH', d, p+0x24)
            def vs(v): return f'{v>>28}.{(v>>24)&0xF}.{(v>>8)&0xFFFF}.{v&0xFF}'
            print(f'  import lib {strs[ni]} v{vs(ver)} (min {vs(vmin)}) records={cnt}')
            p += lsize
    return info

if __name__ == '__main__':
    parse(sys.argv[1])
