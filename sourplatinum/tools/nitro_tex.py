import struct

FORMAT_BPP = {1: 8, 2: 2, 3: 4, 4: 8, 6: 8, 7: 16}
FORMAT_COLORS = {1: 32, 2: 4, 3: 16, 4: 256, 6: 8}
FORMAT_NAMES = {1: 'a3i5', 2: 'palette4', 3: 'palette16', 4: 'palette256', 5: 'tex4x4', 6: 'a5i3', 7: 'direct'}


def read_dict(data, off):
    count = data[off + 1]
    node_size = struct.unpack_from('<H', data, off + 6)[0]
    entries = off + node_size
    unit, section = struct.unpack_from('<HH', data, entries)
    values = [data[entries + 4 + i * unit:entries + 4 + (i + 1) * unit] for i in range(count)]
    names_at = entries + 4 + count * unit
    names = [data[names_at + i * 16:names_at + (i + 1) * 16].split(b'\0')[0].decode('latin-1') for i in range(count)]
    return list(zip(names, values))


def tex0_block(data):
    pos = struct.unpack_from('<H', data, 12)[0]
    blocks = struct.unpack_from('<H', data, 14)[0]
    for i in range(blocks):
        off = struct.unpack_from('<I', data, 16 + 4 * i)[0]
        if data[off:off + 4] == b'TEX0':
            return off
    return None


def textures(path):
    data = path if isinstance(path, (bytes, bytearray)) else open(path, 'rb').read()
    base = tex0_block(data)
    if base is None:
        return {}
    t = data[base:]
    tex_dict = struct.unpack_from('<H', t, 0x0E)[0]
    tex_data = struct.unpack_from('<I', t, 0x14)[0]
    pal_dict = struct.unpack_from('<I', t, 0x34)[0]
    pal_data = struct.unpack_from('<I', t, 0x38)[0]
    palettes = {}
    for name, value in read_dict(t, pal_dict):
        palettes[name] = struct.unpack_from('<H', value, 0)[0] << 3
    out = {}
    for name, value in read_dict(t, tex_dict):
        param = struct.unpack_from('<I', value, 0)[0]
        fmt = (param >> 26) & 7
        w = 8 << ((param >> 20) & 7)
        h = 8 << ((param >> 23) & 7)
        if fmt not in FORMAT_BPP:
            continue
        start = tex_data + ((param & 0xFFFF) << 3)
        size = w * h * FORMAT_BPP[fmt] // 8
        out[name] = {'format': FORMAT_NAMES[fmt], 'width': w, 'height': h, 'color0': bool((param >> 29) & 1),
                     'data': t[start:start + size]}
    pal_names = [n for n, v in read_dict(t, pal_dict)]
    for name, tex in out.items():
        fmt = [k for k, v in FORMAT_NAMES.items() if v == tex['format']][0]
        if fmt == 7:
            continue
        pal = name + '_pl' if name + '_pl' in palettes else (name if name in palettes else None)
        if pal is None:
            continue
        start = pal_data + palettes[pal]
        n = min(FORMAT_COLORS[fmt], (len(t) - start) // 2)
        tex['palette'] = list(struct.unpack_from('<%dH' % n, t, start))
        tex['palette_name'] = pal
    return out
