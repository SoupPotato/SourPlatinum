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
    'hamabe': '006',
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
STEPS_PER_ENTRY = 17
CONTINUES = 0xfe
HGSS_SET_104 = os.path.join(ROOT, 'build', 'hgss_ice_path', 'set_104', 'hgss_map_texture_set_104.nsbtx')


def spread(total, count):
    return [round((k + 1) * total / count) - round(k * total / count) - 1 for k in range(count)]


SCROLLS = [
    ('sf_river', HGSS_SET_104, 'driver', 32, (1, 1), spread(180, 32)),
    ('sf_river_r', HGSS_SET_104, 'driver_r', 16, (1, 0), spread(180, 16)),
]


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


def scroll_frames(tex, count, step):
    w, h = tex['width'], tex['height']
    idx = indices(tex) if tex['format'] != 'a3i5' else list(tex['data'])
    frames = []
    for k in range(count):
        sx, sy = k * step[0], k * step[1]
        shifted = [idx[((y - sy) % h) * w + (x - sx) % w] for y in range(h) for x in range(w)]
        frames.append(pack(tex, shifted) if tex['format'] != 'a3i5' else bytes(shifted))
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


def frames_nsbtx(tex, frames, conv, base=LAVA):
    os.makedirs(WORK, exist_ok=True)
    names = ['%s.%02d' % (base, k) for k in range(len(frames))]
    for name, data in zip(names, frames):
        B.EXACT_TEXTURES[name] = dict(entry_json(tex), data=data.hex())
    png = os.path.join(WORK, base + '.png')
    open(png, 'wb').write(png_rgba(tex['width'], tex['height'], to_rgba(tex)))
    import build_hideaway as BH
    out = BH.write_texture_set(conv, {n: png for n in names}, os.path.join(WORK, base + '_frames'))
    if out is None:
        raise SystemExit('could not build the %s frames' % base)
    return out


def load_anims(path):
    members = read_narc(path)
    header = members[0]
    count = struct.unpack_from('<I', header, 0)[0]
    size = (len(header) - 4) // count
    anims = []
    i = 0
    while i < count:
        name = header[4 + i * size:4 + i * size + 16].split(b'\0')[0].decode('latin-1')
        anim = {'name': name, 'steps': [], 'data': members[1 + i]}
        while i < count:
            pairs = header[4 + i * size + 16:4 + (i + 1) * size]
            n = len(pairs) // 2
            i += 1
            more = False
            for k in range(n):
                f, t = pairs[2 * k], pairs[2 * k + 1]
                if f == CONTINUES and k == n - 1:
                    more = True
                    break
                if f == 0xff:
                    break
                anim['steps'].append((f, t))
            if not more:
                break
        anims.append(anim)
    return anims


def save_anims(path, anims):
    entries, files = [], []
    for a in anims:
        steps = list(a['steps'])
        first = True
        while True:
            block, steps = steps[:STEPS_PER_ENTRY], steps[STEPS_PER_ENTRY:]
            block = block + [(CONTINUES if steps else 0xff, 0)]
            data = b''.join(bytes(p) for p in block)
            data = (data + b'\xff\x00' * 18)[:36]
            entries.append((a['name'].encode('latin-1') if first else b'').ljust(16, b'\0') + data)
            files.append(a['data'] if first else b'\0' * 4)
            first = False
            if not steps:
                break
    header = struct.pack('<I', len(entries)) + b''.join(entries)
    write_narc(path, [header] + files)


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
    scrolls = []
    for name, src, tex_name, count, step, timing in SCROLLS:
        if not os.path.exists(src):
            print('skipping %s: %s not found' % (name, src))
            continue
        tex = N.textures(src)[tex_name]
        registry[name] = entry_json(tex)
        scrolls.append((name, tex, count, step, timing))
    json.dump(registry, open(REGISTRY, 'w'), indent=1)
    B.EXACT_TEXTURES.update(registry)

    conv = B.find_converter()
    if not conv:
        print('g3dcvtr.exe not found; set G3DCVTR to its path')
        return 1
    made = [(LAVA, frames_nsbtx(lava, lava_frames(lava), conv), LAVA_TIMING)]
    for name, tex, count, step, timing in scrolls:
        made.append((name, frames_nsbtx(tex, scroll_frames(tex, count, step), conv, name), timing))

    ours = set(n for n, f, t in made)
    anims = [a for a in load_anims(NARC) if a['name'] not in ours]
    for name, nsbtx, timing in made:
        anims.append({'name': name, 'steps': list(enumerate(timing)), 'data': nsbtx})
    save_anims(NARC, anims)
    print('wrote %d exact textures to animated_textures.json, %d flower textures for painting, and %s to fldtanime.narc'
          % (len(registry), len(PAINTABLE), ', '.join('%s (%d frames)' % (n, len(t)) for n, f, t in made)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
