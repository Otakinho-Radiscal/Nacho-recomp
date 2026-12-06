#!/usr/bin/env python3
"""Applies an Xbox 360 title update to default.xex, for recompiling.

A title update's default.xexp is a delta patch of the game's XEX: a console
applies it when the game loads. A recompiled game needs the patched code
before it is compiled, so this writes the patched XEX to disk (unencrypted
and uncompressed), keeping the original next to it.

Usage:
  python tools/apply_title_update.py <title update package or default.xexp> [--xex assets/default.xex]
         [--update-dir update]
  python tools/apply_title_update.py --revert [--xex assets/default.xex]

  <title update>  the TU package from the console's hard drive
                  (Content/0000000000000000/<TitleID>/000B0000/tu...), or a
                  default.xexp taken out of it
  --xex           the game's XEX; patched in place, the original is kept as
                  default.base.xex (and the patch is always applied to that)
  --update-dir    where the TU's other files go (patch.pak, AvatarAwards...),
                  mounted as update: (the game finds update/ next to assets/)
  --revert        puts the original XEX back (default.base.xex -> default.xex)

Pure Python; the `cryptography` package makes it faster when installed.
The LZX decoder is a port of libmspack's lzxd.c (LGPL 2.1, see
thirdparty/mspack/COPYING.LIB); the patch steps follow ReXGlue's
src/filesystem/xex.cpp and lzx.cpp.
"""
import argparse, hashlib, os, shutil, stat, struct, sys, tempfile

# ---------------------------------------------------------------------------
# AES-128, decryption (CBC with a zero IV, as XEX images use)
# ---------------------------------------------------------------------------

def _aes_tables():
    sbox = [0] * 256
    inv = [0] * 256
    p = q = 1
    while True:
        p = p ^ ((p << 1) & 0xFF) ^ (0x1B if p & 0x80 else 0)
        q ^= q << 1
        q ^= q << 2
        q ^= q << 4
        q &= 0xFF
        if q & 0x80:
            q ^= 0x09
        x = q ^ (q << 1 | q >> 7) ^ (q << 2 | q >> 6) ^ (q << 3 | q >> 5) ^ (q << 4 | q >> 4)
        x = (x ^ 0x63) & 0xFF
        sbox[p] = x
        inv[x] = p
        if p == 1:
            break
    sbox[0] = 0x63
    inv[0x63] = 0

    def mul(a, b):
        r = 0
        while b:
            if b & 1:
                r ^= a
            a = ((a << 1) ^ (0x1B if a & 0x80 else 0)) & 0xFF
            b >>= 1
        return r

    td = [[0] * 256 for _ in range(4)]
    for i in range(256):
        s = inv[i]
        w = (mul(s, 14) << 24) | (mul(s, 9) << 16) | (mul(s, 13) << 8) | mul(s, 11)
        for t in range(4):
            td[t][i] = w
            w = ((w >> 8) | (w << 24)) & 0xFFFFFFFF
    return sbox, inv, td


_SBOX, _INV_SBOX, _TD = _aes_tables()


class _PyAES:
    def __init__(self, key):
        rcon = 1
        w = list(struct.unpack('>4I', key))
        for i in range(4, 44):
            t = w[i - 1]
            if i % 4 == 0:
                t = ((t << 8) | (t >> 24)) & 0xFFFFFFFF
                t = (_SBOX[t >> 24] << 24) | (_SBOX[(t >> 16) & 255] << 16) | \
                    (_SBOX[(t >> 8) & 255] << 8) | _SBOX[t & 255]
                t ^= rcon << 24
                rcon = ((rcon << 1) ^ (0x1B if rcon & 0x80 else 0)) & 0xFF
            w.append(w[i - 4] ^ t)
        # Decryption round keys (equivalent inverse cipher).
        self.dk = [w[40:44]]
        for r in range(9, 0, -1):
            rk = []
            for x in w[4 * r:4 * r + 4]:
                rk.append(_TD[0][_SBOX[x >> 24]] ^ _TD[1][_SBOX[(x >> 16) & 255]] ^
                          _TD[2][_SBOX[(x >> 8) & 255]] ^ _TD[3][_SBOX[x & 255]])
            self.dk.append(rk)
        self.dk.append(w[0:4])

    def decrypt_cbc(self, data):
        td0, td1, td2, td3 = _TD
        inv = _INV_SBOX
        dk = self.dk
        out = bytearray(len(data) & ~15)
        prev = (0, 0, 0, 0)
        for off in range(0, len(out), 16):
            c = struct.unpack_from('>4I', data, off)
            k = dk[0]
            s0, s1, s2, s3 = c[0] ^ k[0], c[1] ^ k[1], c[2] ^ k[2], c[3] ^ k[3]
            for r in range(1, 10):
                k = dk[r]
                t0 = td0[s0 >> 24] ^ td1[(s3 >> 16) & 255] ^ td2[(s2 >> 8) & 255] ^ td3[s1 & 255] ^ k[0]
                t1 = td0[s1 >> 24] ^ td1[(s0 >> 16) & 255] ^ td2[(s3 >> 8) & 255] ^ td3[s2 & 255] ^ k[1]
                t2 = td0[s2 >> 24] ^ td1[(s1 >> 16) & 255] ^ td2[(s0 >> 8) & 255] ^ td3[s3 & 255] ^ k[2]
                t3 = td0[s3 >> 24] ^ td1[(s2 >> 16) & 255] ^ td2[(s1 >> 8) & 255] ^ td3[s0 & 255] ^ k[3]
                s0, s1, s2, s3 = t0, t1, t2, t3
            k = dk[10]
            p = (
                ((inv[s0 >> 24] << 24) | (inv[(s3 >> 16) & 255] << 16) | (inv[(s2 >> 8) & 255] << 8) | inv[s1 & 255]) ^ k[0],
                ((inv[s1 >> 24] << 24) | (inv[(s0 >> 16) & 255] << 16) | (inv[(s3 >> 8) & 255] << 8) | inv[s2 & 255]) ^ k[1],
                ((inv[s2 >> 24] << 24) | (inv[(s1 >> 16) & 255] << 16) | (inv[(s0 >> 8) & 255] << 8) | inv[s3 & 255]) ^ k[2],
                ((inv[s3 >> 24] << 24) | (inv[(s2 >> 16) & 255] << 16) | (inv[(s1 >> 8) & 255] << 8) | inv[s0 & 255]) ^ k[3],
            )
            struct.pack_into('>4I', out, off, p[0] ^ prev[0], p[1] ^ prev[1], p[2] ^ prev[2], p[3] ^ prev[3])
            prev = c
        return bytes(out)


def aes_cbc_decrypt(key, data):
    """AES-128-CBC with a zero IV over the whole 16-byte blocks of |data|."""
    data = bytes(data[:len(data) & ~15])
    try:
        from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
        d = Cipher(algorithms.AES(key), modes.CBC(b'\0' * 16)).decryptor()
        return d.update(data) + d.finalize()
    except ImportError:
        return _PyAES(key).decrypt_cbc(data)


# ---------------------------------------------------------------------------
# LZX decompression (port of libmspack lzxd.c, regular LZX with reference data)
# ---------------------------------------------------------------------------

_EXTRA_BITS = [0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8,
               9, 9, 10, 10, 11, 11, 12, 12, 13, 13, 14, 14, 15, 15, 16, 16]
_POSITION_SLOTS = [30, 32, 34, 36, 38, 42, 50, 66, 98, 162, 290]
_POSITION_BASE = [0]
for _i in range(1, 290):
    _eb = 17 if _i - 1 >= 36 else _EXTRA_BITS[_i - 1]
    _POSITION_BASE.append(_POSITION_BASE[-1] + (1 << _eb))


class LZXError(Exception):
    pass


def _make_table(lens):
    """Canonical Huffman lookup: index by the next |maxlen| bits, get (symbol << 5) | length."""
    maxlen = max(lens) if lens else 0
    if maxlen == 0:
        return None, 0
    table = [-1] * (1 << maxlen)
    code = 0
    for bits in range(1, maxlen + 1):
        for sym, ln in enumerate(lens):
            if ln != bits:
                continue
            shift = maxlen - bits
            start = code << shift
            if start + (1 << shift) > len(table):
                raise LZXError('over-subscribed huffman tree')
            entry = (sym << 5) | bits
            for i in range(start, start + (1 << shift)):
                table[i] = entry
            code += 1
        code <<= 1
    return table, maxlen


def lzx_decompress(data, out_len, window_size, reference=b''):
    if window_size & (window_size - 1) or not (1 << 15) <= window_size <= (1 << 21):
        raise LZXError(f'bad window size {window_size:#x}')
    if len(reference) > window_size:
        raise LZXError('reference larger than the window')
    window_bits = window_size.bit_length() - 1
    num_offsets = _POSITION_SLOTS[window_bits - 15] << 3

    window = bytearray(window_size)
    ref_size = 0
    if reference:
        window[window_size - len(reference):] = reference
        ref_size = window_size

    data = bytes(data)
    n_in = len(data)
    st = {'pos': 0, 'buf': 0, 'bits': 0}

    # Bit reading: 16-bit little endian words, most significant bit first.
    def ensure(n):
        while st['bits'] < n:
            p = st['pos']
            b0 = data[p] if p < n_in else 0
            b1 = data[p + 1] if p + 1 < n_in else 0
            st['pos'] = p + 2
            st['buf'] = (st['buf'] << 16) | (b1 << 8) | b0
            st['bits'] += 16

    def read(n):
        if n == 0:
            return 0
        ensure(n)
        st['bits'] -= n
        v = st['buf'] >> st['bits']
        st['buf'] &= (1 << st['bits']) - 1
        return v

    def peek(n):
        ensure(n)
        return st['buf'] >> (st['bits'] - n)

    def remove(n):
        st['bits'] -= n
        st['buf'] &= (1 << st['bits']) - 1

    def sym(tree):
        table, maxlen = tree
        if table is None:
            raise LZXError('symbol from an empty tree')
        e = table[peek(maxlen)]
        if e < 0:
            raise LZXError('bad huffman code')
        remove(e & 31)
        return e >> 5

    def read_lens(lens, first, last):
        pre = [read(4) for _ in range(20)]
        tree = _make_table(pre)
        x = first
        while x < last:
            z = sym(tree)
            if z == 17:
                y = read(4) + 4
                lens[x:x + y] = [0] * y
                x += y
            elif z == 18:
                y = read(5) + 20
                lens[x:x + y] = [0] * y
                x += y
            elif z == 19:
                y = read(1) + 4
                z = sym(tree)
                z = lens[x] - z
                if z < 0:
                    z += 17
                lens[x:x + y] = [z] * y
                x += y
            else:
                z = lens[x] - z
                if z < 0:
                    z += 17
                lens[x] = z
                x += 1

    main_lens = [0] * (256 + num_offsets + 64)
    length_lens = [0] * (249 + 64)
    main_tree = length_tree = aligned_tree = None
    R0 = R1 = R2 = 1
    header_read = False
    intel_filesize = 0
    intel_started = False
    block_type = 0
    block_length = block_remaining = 0

    out = bytearray()
    offset = 0
    window_posn = 0
    frame_posn = 0
    frame = 0
    end_frame = out_len // 32768 + 1

    while frame < end_frame:
        if not header_read:
            j = 0
            i = read(1)
            if i:
                i = read(16)
                j = read(16)
            intel_filesize = (i << 16) | j
            header_read = True

        frame_size = 32768
        if out_len - offset < frame_size:
            frame_size = out_len - offset

        bytes_todo = frame_posn + frame_size - window_posn
        while bytes_todo > 0:
            if block_remaining == 0:
                if block_type == 3 and (block_length & 1):
                    st['pos'] += 1
                block_type = read(3)
                i = read(16)
                j = read(8)
                block_remaining = block_length = (i << 8) | j
                if block_type == 2:
                    aligned_tree = _make_table([read(3) for _ in range(8)])
                if block_type in (1, 2):
                    read_lens(main_lens, 0, 256)
                    read_lens(main_lens, 256, 256 + num_offsets)
                    main_tree = _make_table(main_lens[:256 + num_offsets])
                    if main_lens[0xE8]:
                        intel_started = True
                    read_lens(length_lens, 0, 249)
                    length_tree = _make_table(length_lens[:249])
                elif block_type == 3:
                    intel_started = True
                    if st['bits'] == 0:
                        ensure(16)
                    st['bits'] = 0
                    st['buf'] = 0
                    p = st['pos']
                    R0, R1, R2 = struct.unpack_from('<3I', data.ljust(p + 12, b'\0'), p)
                    st['pos'] = p + 12
                else:
                    raise LZXError(f'bad block type {block_type}')

            this_run = min(block_remaining, bytes_todo)
            bytes_todo -= this_run
            block_remaining -= this_run

            if block_type in (1, 2):
                aligned = block_type == 2
                while this_run > 0:
                    main = sym(main_tree)
                    if main < 256:
                        window[window_posn] = main
                        window_posn += 1
                        this_run -= 1
                        continue
                    main -= 256
                    match_length = main & 7
                    if match_length == 7:
                        match_length += sym(length_tree)
                    match_length += 2
                    slot = main >> 3
                    if slot == 0:
                        match_offset = R0
                    elif slot == 1:
                        match_offset = R1
                        R1 = R0
                        R0 = match_offset
                    elif slot == 2:
                        match_offset = R2
                        R2 = R0
                        R0 = match_offset
                    else:
                        extra = 17 if slot >= 36 else _EXTRA_BITS[slot]
                        match_offset = _POSITION_BASE[slot] - 2
                        if extra >= 3 and aligned:
                            if extra > 3:
                                match_offset += read(extra - 3) << 3
                            match_offset += sym(aligned_tree)
                        elif extra:
                            match_offset += read(extra)
                        R2 = R1
                        R1 = R0
                        R0 = match_offset
                    if window_posn + match_length > window_size:
                        raise LZXError('match ran over window wrap')
                    if match_offset > window_posn:
                        j = match_offset - window_posn
                        if match_offset > offset and j > ref_size:
                            raise LZXError('match offset beyond LZX stream')
                        if j > window_size:
                            raise LZXError('match offset beyond window boundaries')
                        src = window_size - j
                        if j < match_length:
                            window[window_posn:window_posn + j] = window[src:src + j]
                            rest = match_length - j
                            # what follows comes from the start of the window
                            for k in range(rest):
                                window[window_posn + j + k] = window[k]
                        else:
                            window[window_posn:window_posn + match_length] = window[src:src + match_length]
                    else:
                        src = window_posn - match_offset
                        if match_offset >= match_length:
                            window[window_posn:window_posn + match_length] = window[src:src + match_length]
                        else:
                            for k in range(match_length):
                                window[window_posn + k] = window[src + k]
                    this_run -= match_length
                    window_posn += match_length
            elif block_type == 3:
                p = st['pos']
                chunk = data[p:p + this_run]
                if len(chunk) < this_run:
                    raise LZXError('uncompressed block past the input')
                window[window_posn:window_posn + this_run] = chunk
                st['pos'] = p + this_run
                window_posn += this_run
                this_run = 0
            else:
                raise LZXError('bad block')

            if this_run < 0:
                if -this_run > block_remaining:
                    raise LZXError('overrun past end of block')
                block_remaining -= -this_run

        if window_posn - frame_posn != frame_size:
            raise LZXError('decode beyond output frame limits')

        # Re-align the input at the frame's end.
        if st['bits'] > 0:
            ensure(16)
        if st['bits'] & 15:
            remove(st['bits'] & 15)

        chunk = bytearray(window[frame_posn:frame_posn + frame_size])
        if intel_started and intel_filesize and frame < 32768 and frame_size > 10:
            curpos = offset
            i = 0
            while i < frame_size - 10:
                if chunk[i] != 0xE8:
                    i += 1
                    curpos += 1
                    continue
                abs_off = struct.unpack_from('<i', chunk, i + 1)[0]
                if -curpos <= abs_off < intel_filesize:
                    rel = abs_off - curpos if abs_off >= 0 else abs_off + intel_filesize
                    struct.pack_into('<i', chunk, i + 1, rel)
                i += 5
                curpos += 5
        out += chunk
        offset += frame_size
        frame_posn += frame_size
        frame += 1
        if window_posn == window_size:
            window_posn = 0
        if frame_posn == window_size:
            frame_posn = 0
        if offset >= out_len:
            break
    return bytes(out[:out_len])


def lzx_apply_delta(patch, window_size, image):
    """ReXGlue's LZXApplyDelta: entries of (old, new, length, compressed) over |image|."""
    off = 0
    n = len(patch)
    while off + 12 <= n:
        old, new, length, comp = struct.unpack_from('>IIHH', patch, off)
        if not (old or new or length or comp):
            break
        if new + length > len(image):
            raise LZXError('delta target out of range')
        size = 12
        if comp == 0:
            image[new:new + length] = bytes(length)
        elif comp == 1:
            image[new:new + length] = image[old:old + length]
        else:
            if off + 12 + comp > n or old + length > len(image):
                raise LZXError('delta source out of range')
            ref = bytes(image[old:old + length])
            image[new:new + length] = lzx_decompress(patch[off + 12:off + 12 + comp], length,
                                                     window_size, ref)
            size += comp
        off += size


# ---------------------------------------------------------------------------
# XEX
# ---------------------------------------------------------------------------

MASTER_KEYS = [
    bytes([0x20, 0xB1, 0x85, 0xA5, 0x9D, 0x28, 0xFD, 0xC3, 0x40, 0x58, 0x3F, 0xBB, 0x08, 0x96, 0xBF, 0x91]),  # retail
    bytes(16),  # devkit
]
FILE_FORMAT_INFO = 0x000003FF
DELTA_PATCH_DESCRIPTOR = 0x000005FF


def u32(b, o):
    return struct.unpack_from('>I', b, o)[0]


class XEX:
    def __init__(self, data):
        if data[:4] != b'XEX2':
            raise ValueError('not an XEX2 file')
        self.data = data
        self.header_size = u32(data, 8)
        self.header = bytearray(data[:self.header_size])
        self.parse()

    def parse(self):
        h = self.header
        self.module_flags = u32(h, 4)
        self.security = u32(h, 0x10)
        self.opt = {}
        for i in range(u32(h, 0x14)):
            key, value = struct.unpack_from('>II', h, 0x18 + i * 8)
            self.opt[key] = value
        self.image_size = u32(h, self.security + 4)
        self.aes_key = bytes(h[self.security + 0x150:self.security + 0x160])
        self.rsa_signature = bytes(h[self.security + 8:self.security + 0x108])

    @property
    def is_patch(self):
        return bool(self.module_flags & (0x10 | 0x20 | 0x40))  # module, delta or full patch

    def file_format(self):
        o = self.opt[FILE_FORMAT_INFO]
        info_size, enc, comp = struct.unpack_from('>IHH', self.header, o)
        return o, info_size, enc, comp

    def decode(self):
        """The image (decrypted and decompressed) and the key index that worked."""
        o, info_size, enc, comp = self.file_format()
        body = self.data[self.header_size:]
        for key_index, master in enumerate(MASTER_KEYS):
            session = aes_cbc_decrypt(master, self.aes_key)
            plain = aes_cbc_decrypt(session, body) if enc == 1 else body
            image = bytearray(self.image_size)
            if comp == 0:
                image[:len(plain)] = plain
            elif comp == 1:
                inp = out = 0
                for n in range((info_size - 8) // 8):
                    ds, zs = struct.unpack_from('>II', self.header, o + 8 + n * 8)
                    image[out:out + ds] = plain[inp:inp + ds]
                    inp += ds
                    out += ds + zs
            elif comp == 2:
                window = u32(self.header, o + 8)
                block_size = u32(self.header, o + 12)
                expected = bytes(self.header[o + 16:o + 36])
                compressed = bytearray()
                off = 0
                ok = True
                while block_size:
                    block = plain[off:off + block_size]
                    if hashlib.sha1(block).digest() != expected:
                        ok = False
                        break
                    next_size = u32(block, 0)
                    expected = bytes(block[4:24])
                    p = 24
                    while True:
                        chunk = (block[p] << 8) | block[p + 1]
                        p += 2
                        if not chunk:
                            break
                        compressed += block[p:p + chunk]
                        p += chunk
                    off += block_size
                    block_size = next_size
                if not ok:
                    continue
                image[:] = lzx_decompress(compressed, self.image_size, window)
            else:
                raise ValueError(f'unsupported compression {comp}')
            if image[:2] == b'MZ':
                return image, key_index, session
        raise ValueError('could not decode the XEX image (wrong key or damaged file)')


def apply_patch(base, patch):
    """Returns (patched header bytes, patched image) — ReXGlue's ApplyHeaderDelta + ApplyImageDelta."""
    if not patch.is_patch:
        raise ValueError('the update XEX is not a patch')
    d = patch.opt[DELTA_PATCH_DESCRIPTOR]
    ph = patch.header
    desc_size = u32(ph, d)
    target_version, source_version = u32(ph, d + 4), u32(ph, d + 8)
    digest_source = bytes(ph[d + 12:d + 32])
    image_key_source = bytes(ph[d + 32:d + 48])
    (target_headers, h_src_off, h_src_size, h_tgt_off,
     i_src_off, i_src_size, i_tgt_off) = struct.unpack_from('>7I', ph, d + 48)
    _, _, _, p_comp = patch.file_format()
    window = u32(ph, patch.opt[FILE_FORMAT_INFO] + 8)

    if hashlib.sha1(base.rsa_signature).digest() != digest_source:
        print('warning: the update was made for another build of this XEX', file=sys.stderr)

    image, key_index, base_session = base.decode()

    # Header.
    header = bytearray(base.header)
    target_size = target_headers if target_headers else h_tgt_off + h_src_size
    if target_size > len(header):
        header += bytes(target_size - len(header))
    if h_src_off:
        header[h_tgt_off:h_tgt_off + h_src_size] = bytes(header[h_src_off:h_src_off + h_src_size])
    if target_size < len(header):
        header[target_size:] = bytes(len(header) - target_size)
    info = ph[d + 0x4C:min(d + desc_size, len(ph))]
    lzx_apply_delta(bytes(info), window, header)
    del header[target_size:]
    patched = XEX.__new__(XEX)
    patched.data = b''
    patched.header = header
    patched.header_size = len(header)
    patched.parse()
    new_session = aes_cbc_decrypt(MASTER_KEYS[key_index], patched.aes_key)

    # Image.
    patch_key = aes_cbc_decrypt(new_session, patch.aes_key)
    if aes_cbc_decrypt(new_session, image_key_source) != base_session:
        raise ValueError('the update does not match this XEX (image key)')
    _, _, p_enc, _ = patch.file_format()
    payload = patch.data[patch.header_size:]
    if p_enc == 1:
        payload = aes_cbc_decrypt(patch_key, payload)
    size = max(len(image), patched.image_size)
    image += bytes(size - len(image))
    if i_src_off:
        image[i_tgt_off:i_tgt_off + i_src_size] = bytes(image[i_src_off:i_src_off + i_src_size])
    end = i_tgt_off + i_src_size
    if end < len(image):
        image[end:] = bytes(len(image) - end)
    o = patch.opt[FILE_FORMAT_INFO]
    block_size = u32(ph, o + 12)
    expected = bytes(ph[o + 16:o + 36])
    off = 0
    blocks = 0
    while block_size:
        block = payload[off:off + block_size]
        if hashlib.sha1(block).digest() != expected:
            raise ValueError('update block hash does not match (damaged file?)')
        next_size = u32(block, 0)
        expected = bytes(block[4:24])
        lzx_apply_delta(bytes(block[24:]), window, image)
        off += block_size
        block_size = next_size
        blocks += 1
    del image[patched.image_size:]

    def version(v):
        return f'{v >> 28}.{(v >> 24) & 15}.{(v >> 8) & 0xFFFF}.{v & 255}'
    print(f'patched {version(source_version)} -> {version(target_version)} '
          f'({blocks} blocks, image {len(image):#x} bytes)')
    return header, image


def write_plain_xex(header, image, path):
    """An XEX with the image stored as is: no encryption, no compression."""
    header = bytearray(header)
    x = XEX.__new__(XEX)
    x.data = b''
    x.header = header
    x.header_size = len(header)
    x.parse()
    o = x.opt[FILE_FORMAT_INFO]
    struct.pack_into('>HH', header, o + 4, 0, 0)  # encryption none, compression none
    struct.pack_into('>I', header, 8, len(header))
    with open(path, 'wb') as f:
        f.write(header)
        f.write(image)


def make_writable(path):
    """Files copied off a console or a disc are often read only."""
    if os.path.exists(path):
        os.chmod(path, os.stat(path).st_mode | stat.S_IWRITE | stat.S_IREAD)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('update', nargs='?', help='title update package (tu...) or default.xexp')
    ap.add_argument('--xex', default=os.path.join('assets', 'default.xex'))
    ap.add_argument('--update-dir', default='update')
    ap.add_argument('--revert', action='store_true', help='put the original XEX back')
    a = ap.parse_args()

    base_path = os.path.join(os.path.dirname(a.xex), 'default.base.xex')
    if a.revert:
        if not os.path.exists(base_path):
            sys.exit(f'there is no {base_path}: {a.xex} is already the original')
        make_writable(a.xex)
        os.replace(base_path, a.xex)
        os.utime(a.xex)  # newer than the build files, so the next build sees the change
        print(f'{a.xex} is the original again ({a.update_dir}/ was left as is); refresh the '
              'achievements with rexglue init achievements and build again')
        return
    if not a.update:
        ap.error('give the title update package or default.xexp (or --revert)')

    raw = open(a.update, 'rb').read()
    other_files = {}
    if raw[:4] in (b'CON ', b'LIVE', b'PIRS'):
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        from stfs_extract import STFS
        pkg = STFS(a.update)
        with tempfile.TemporaryDirectory() as td:
            for e in pkg.file_table():
                if e['dir']:
                    continue
                out = os.path.join(td, e['name'])
                pkg.extract_file(e, out)
                other_files[e['name']] = open(out, 'rb').read()
        xexp = other_files.pop('default.xexp', None)
        if xexp is None:
            sys.exit('the package has no default.xexp')
    else:
        xexp = raw
    if not XEX(xexp).is_patch:
        sys.exit(f'{a.update} is not an XEX patch')

    if os.path.exists(base_path):
        base_data = open(base_path, 'rb').read()
    else:
        base_data = open(a.xex, 'rb').read()
        if XEX(base_data).file_format()[2:] == (0, 0):
            sys.exit(f'{a.xex} is not an original XEX (already patched?) and there is no {base_path}')

    header, image = apply_patch(XEX(base_data), XEX(xexp))
    if not os.path.exists(base_path):
        shutil.copyfile(a.xex, base_path)
        print(f'original kept as {base_path}')
    make_writable(a.xex)
    write_plain_xex(header, image, a.xex)
    print(f'wrote {a.xex}')

    if other_files:
        os.makedirs(a.update_dir, exist_ok=True)
        for name, data in other_files.items():
            out = os.path.join(a.update_dir, name)
            make_writable(out)
            with open(out, 'wb') as f:
                f.write(data)
            print(f'{a.update_dir}/{name} ({len(data)} bytes)')
    print('next: refresh the achievements (the update adds three) and build again:')
    print('  rexglue init achievements assets/default.xex assets/metadata')
    print('  cmake --build --preset <preset>-release')


if __name__ == '__main__':
    main()
