import json
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import nitro_tex as N
import underground_block_builder as B

SETS = os.path.join(ROOT, 'res', 'field', 'maps', 'texture_sets')
NARC = os.path.join(ROOT, 'res', 'prebuilt', 'data', 'fldtanime.narc')
REGISTRY = os.path.join(B.ASSETS, 'animated_textures.json')
FLOORS = os.path.join(B.ASSETS, 'hideaway_textures', 'floors')
WORK = os.path.join(ROOT, 'build', 'tile_animations')

ORIGINALS = {
    'sea': '006',
    'lakep.1': '008',
    'searock': '006',
    'numa_b': '012',
    'numa_c': '012',
    'rhana': '006',
    't3_fl_b.1': '008',
    't3_fl_p.1': '008',
    't3_fl_r.1': '008',
    't3_fl_y.1': '008',
}
PAINTABLE = ('rhana', 't3_fl_b.1', 't3_fl_p.1', 't3_fl_r.1', 't3_fl_y.1')
GRASS_BEHIND = {'t3_fl_b.1': 0x4BEA, 't3_fl_p.1': 0x4BEA, 't3_fl_r.1': 0x4BEA, 't3_fl_y.1': 0x4BEA}
LAVA = 'hmagma'
LAVA_SOURCE = ('017', 'magma')
LAVA_FRAMES = 16
LAVA_TIMING = [4, 4, 4, 3] * 4
ENTRY_SIZE = 16 + 36


def png_rgba(w, h, rows):
    raw = b''.join(b'\x00' + bytes(v for px in row for v in px) for row in rows)
    chunk = lambda kind, data: struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff)
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


def indices(tex):
    bpp = {'palette4': 2, 'palette16': 4, 'palette256': 8, 'a3i5': 8, 'a5i3': 8}[tex['format']]
    out = []
    for byte in tex['data']:
        for k in range(8 // bpp):
            out.append((byte >> (k * bpp)) & ((1 << bpp) - 1))
    return out


def pack(tex, idx):
    bpp = {'palette4': 2, 'palette16': 4, 'palette256': 8, 'a3i5': 8, 'a5i3': 8}[tex['format']]
    per = 8 // bpp
    data = bytearray()
    for i in range(0, len(idx), per):
        v = 0
        for k in range(per):
            v |= idx[i + k] << (k * bpp)
        data.append(v)
    return bytes(data)


def to_rgba(tex):
    w, h, pal = tex['width'], tex['height'], tex['palette']
    rows = []
    raw = indices(tex) if tex['format'] != 'a3i5' else list(tex['data'])
    for y in range(h):
        row = []
        for x in range(w):
            v = raw[y * w + x]
            if tex['format'] == 'a3i5':
                c, a = pal[v & 31], ((v >> 5) * 255 + 3) // 7
            else:
                c, a = pal[v], 0 if (tex['color0'] and v == 0) else 255
            row.append(((c & 31) * 255 // 31, ((c >> 5) & 31) * 255 // 31, ((c >> 10) & 31) * 255 // 31, a))
        rows.append(row)
    return rows


def entry_json(tex):
    return {'format': tex['format'], 'width': tex['width'], 'height': tex['height'], 'color0': tex['color0'],
            'data': tex['data'].hex(), 'palette': tex['palette']}


def lava_frames(tex):
    w, h = tex['width'], tex['height']
    idx = indices(tex)
    frames = []
    for k in range(LAVA_FRAMES):
        sx, sy = k * w // LAVA_FRAMES, k * h // LAVA_FRAMES
        shifted = [idx[((y - sy) % h) * w + (x + sx) % w] for y in range(h) for x in range(w)]
        frames.append(pack(tex, shifted))
    return frames


def read_narc(path):
    d = open(path, 'rb').read()
    pos = 16
    size, n = struct.unpack_from('<IH', d, pos + 4)
    fat = [struct.unpack_from('<II', d, pos + 12 + 8 * i) for i in range(n)]
    pos += size
    pos += struct.unpack_from('<I', d, pos + 4)[0]
    img = pos + 8
    return [d[img + a:img + b] for a, b in fat]


def write_narc(path, members):
    fimg = b''
    fat = []
    for m in members:
        fat.append((len(fimg), len(fimg) + len(m)))
        fimg += m
        fimg += b'\xff' * ((-len(fimg)) % 4)
    fatb = b'BTAF' + struct.pack('<IHH', 12 + 8 * len(fat), len(fat), 0) + b''.join(struct.pack('<II', a, b) for a, b in fat)
    fntb = b'BTNF' + struct.pack('<IIHH', 16, 4, 0, 1)
    gmif = b'GMIF' + struct.pack('<I', 8 + len(fimg)) + fimg
    body = fatb + fntb + gmif
    open(path, 'wb').write(b'NARC' + struct.pack('<HHIHH', 0xFFFE, 0x0100, 16 + len(body), 16, 3) + body)


def frames_nsbtx(tex, frames, conv):
    os.makedirs(WORK, exist_ok=True)
    names = ['%s.%02d' % (LAVA, k) for k in range(len(frames))]
    for name, data in zip(names, frames):
        B.EXACT_TEXTURES[name] = dict(entry_json(tex), data=data.hex())
    png = os.path.join(WORK, LAVA + '.png')
    open(png, 'wb').write(png_rgba(tex['width'], tex['height'], to_rgba(tex)))
    import build_hideaway as BH
    out = BH.write_texture_set(conv, {n: png for n in names}, os.path.join(WORK, LAVA + '_frames'))
    if out is None:
        raise SystemExit('could not build the lava frames')
    return out


def main():
    registry = {}
    for name, s in ORIGINALS.items():
        tex = N.textures(os.path.join(SETS, 'map_texture_set_%s.nsbtx' % s))[name]
        if name in GRASS_BEHIND:
            tex['palette'][0] = GRASS_BEHIND[name]
            tex['color0'] = False
        registry[name] = entry_json(tex)
        if name in PAINTABLE:
            open(os.path.join(FLOORS, name + '.png'), 'wb').write(png_rgba(tex['width'], tex['height'], to_rgba(tex)))
    lava = N.textures(os.path.join(SETS, 'map_texture_set_%s.nsbtx' % LAVA_SOURCE[0]))[LAVA_SOURCE[1]]
    registry[LAVA] = entry_json(lava)
    json.dump(registry, open(REGISTRY, 'w'), indent=1)
    B.EXACT_TEXTURES.update(registry)

    conv = B.find_converter()
    if not conv:
        print('g3dcvtr.exe not found; set G3DCVTR to its path')
        return 1
    nsbtx = frames_nsbtx(lava, lava_frames(lava), conv)

    members = read_narc(NARC)
    header = members[0]
    count = struct.unpack_from('<I', header, 0)[0]
    entries = [header[4 + i * ENTRY_SIZE:4 + (i + 1) * ENTRY_SIZE] for i in range(count)]
    files = members[1:1 + count]
    keep = [(e, f) for e, f in zip(entries, files) if e[:16].split(b'\0')[0].decode() != LAVA]
    timing = b''.join(bytes([k, t]) for k, t in enumerate(LAVA_TIMING)) + b'\xff\x00'
    timing = (timing + b'\xff\x00' * 18)[:36]
    keep.append((LAVA.encode().ljust(16, b'\0') + timing, nsbtx))
    header = struct.pack('<I', len(keep)) + b''.join(e for e, f in keep)
    write_narc(NARC, [header] + [f for e, f in keep])
    print('wrote %d exact textures to animated_textures.json, %d flower textures for painting, and the %s animation (%d frames) to fldtanime.narc'
          % (len(registry), len(PAINTABLE), LAVA, LAVA_FRAMES))
    return 0


if __name__ == '__main__':
    sys.exit(main())
