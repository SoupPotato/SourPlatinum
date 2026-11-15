import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
from underground_block_builder import read_png

DIR = os.path.join(REPO, 'res', 'graphics', 'underground_top_screen')
FULL = os.path.join(DIR, 'background_full.png')
TILES = os.path.join(DIR, 'background_tiles.png')
NSCR = os.path.join(DIR, 'background.NSCR')
ZOOM = os.path.join(DIR, 'zoom_full.png')
BASE = os.path.join(DIR, 'background_full_original.png')
FIRST_EXTRA_BANK = 2
EXTRA_BANKS = 8
ZOOM_MAP = os.path.join(DIR, 'zoom_map.bin')
ZOOM_SIZE = 60
MAX_TILES = 832
TEXT_TILES = range(404, 512)
MAZE_X = 32
MAZE_Z = 64
MAZE_W = ZOOM_SIZE * 8 - MAZE_X
MAZE_H = ZOOM_SIZE * 8 - MAZE_Z


def png_palette(path):
    d = open(path, 'rb').read()
    pos = 8
    while pos < len(d):
        ln, = struct.unpack('>I', d[pos:pos + 4])
        if d[pos + 4:pos + 8] == b'PLTE':
            p = d[pos + 8:pos + 8 + ln]
            return [tuple(p[i:i + 3]) for i in range(0, len(p), 3)]
        pos += 12 + ln
    return None


def png_indices(path):
    d = open(path, 'rb').read()
    pos = 8
    idat = b''
    while pos < len(d):
        ln, = struct.unpack('>I', d[pos:pos + 4])
        typ = d[pos + 4:pos + 8]
        data = d[pos + 8:pos + 8 + ln]
        pos += 12 + ln
        if typ == b'IHDR':
            w, h, bd, ct = struct.unpack('>IIBB', data[:10])
        elif typ == b'IDAT':
            idat += data
    if ct != 3:
        raise SystemExit('%s must be an indexed (palette) PNG' % os.path.basename(path))
    raw = zlib.decompress(idat)
    stride = (w * bd + 7) // 8
    rows, prev, off = [], bytearray(stride), 0
    for _ in range(h):
        ft = raw[off]
        line = bytearray(raw[off + 1:off + 1 + stride])
        off += 1 + stride
        for i in range(stride):
            left = line[i - 1] if i >= 1 else 0
            up = prev[i]
            ul = prev[i - 1] if i >= 1 else 0
            if ft == 1:
                line[i] = (line[i] + left) & 255
            elif ft == 2:
                line[i] = (line[i] + up) & 255
            elif ft == 3:
                line[i] = (line[i] + (left + up) // 2) & 255
            elif ft == 4:
                p = left + up - ul
                pa, pb, pc = abs(p - left), abs(p - up), abs(p - ul)
                line[i] = (line[i] + (left if pa <= pb and pa <= pc else (up if pb <= pc else ul))) & 255
        rows.append(line)
        prev = line
    per = 8 // bd
    out = []
    for line in rows:
        out.append([(line[x // per] >> (8 - bd * (x % per + 1))) & ((1 << bd) - 1) for x in range(w)])
    return w, h, out


def write_png(path, w, h, rows, palette):
    def chunk(t, data):
        return struct.pack('>I', len(data)) + t + data + struct.pack('>I', zlib.crc32(t + data) & 0xffffffff)
    raw = b''.join(b'\x00' + bytes(r) for r in rows)
    out = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 3, 0, 0, 0))
    out += chunk(b'PLTE', b''.join(bytes(c) for c in palette)) + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b'')
    open(path, 'wb').write(out)


def ds(c):
    return (c[0] >> 3, c[1] >> 3, c[2] >> 3)


def read_cells(path, w, h):
    pw, ph, rgb = read_png(path)
    if (pw, ph) != (w, h):
        return None
    return {(tx, ty): [ds(rgb[ty * 8 + y][tx * 8 + x][:3]) for y in range(8) for x in range(8)]
            for ty in range(h // 8) for tx in range(w // 8)}


def main():
    base = png_palette(BASE)[:16]
    base += [(0, 0, 0)] * (16 - len(base))
    base_index = {}
    for i, c in enumerate(base):
        base_index.setdefault(ds(c), i)
    backdrop = ds(base[0])

    full = read_cells(FULL, 256, 192)
    if full is None:
        raise SystemExit('background_full.png must be 256x192')
    zoom = read_cells(ZOOM, MAZE_W, MAZE_H)
    if zoom is None:
        raise SystemExit('zoom_full.png must be %dx%d (the maze only)' % (MAZE_W, MAZE_H))
    black = [backdrop] * 64
    zoom = {(tx + MAZE_X // 8, ty + MAZE_Z // 8): px for (tx, ty), px in zoom.items()}
    for ty in range(ZOOM_SIZE):
        for tx in range(ZOOM_SIZE):
            zoom.setdefault((tx, ty), black)

    usage = {}
    for px in zoom.values():
        for c in set(px) - {backdrop}:
            usage[c] = usage.get(c, 0) + 1
    zoom_base = [backdrop] + sorted(usage, key=lambda c: -usage[c])[:15]
    zoom_index = {c: i for i, c in enumerate(zoom_base)}

    extra = [('full', k) for k, px in full.items() if not set(px) <= set(base_index)]
    extra += [('zoom', k) for k, px in zoom.items() if not set(px) <= set(zoom_index)]
    cells = {'full': full, 'zoom': zoom}
    banks = []
    assigned = {}
    for key in sorted(extra, key=lambda k: -len(set(cells[k[0]][k[1]]) - {backdrop})):
        need = set(cells[key[0]][key[1]]) - {backdrop}
        if len(need) > 15:
            raise SystemExit('the 8x8 square at pixel (%d, %d) of %s uses %d colours; one square can use at most 15 plus black'
                             % (key[1][0] * 8, key[1][1] * 8, 'background_full.png' if key[0] == 'full' else 'zoom_full.png', len(need)))
        for b, cols in enumerate(banks):
            if len(cols | need) <= 15:
                cols |= need
                assigned[key] = b
                break
        else:
            if len(banks) == EXTRA_BANKS:
                raise SystemExit('the pictures need more than %d extra palettes; use fewer different colours in the squares that have icons' % EXTRA_BANKS)
            banks.append(set(need))
            assigned[key] = len(banks) - 1
    bank_lists = [[backdrop] + sorted(cols) for cols in banks]

    tiles = [tuple([0] * 64)]
    lookup = {tiles[0]: 0}

    def entry(t):
        for flip in range(4):
            v = tuple(t[(7 - y if flip & 2 else y) * 8 + (7 - x if flip & 1 else x)] for y in range(8) for x in range(8))
            if v in lookup:
                return lookup[v] | (0x400 if flip & 1 else 0) | (0x800 if flip & 2 else 0)
        while len(tiles) in TEXT_TILES:
            tiles.append(tuple([0] * 64))
        lookup[tuple(t)] = len(tiles)
        tiles.append(tuple(t))
        return len(tiles) - 1

    def encode(kind, key, px, own_index, own_bank):
        if (kind, key) in assigned:
            b = assigned[(kind, key)]
            idx = {c: i for i, c in enumerate(bank_lists[b])}
            return entry([idx[c] for c in px]) | ((FIRST_EXTRA_BANK + b) << 12)
        return entry([own_index[c] for c in px]) | (own_bank << 12)

    entries = [0] * 1024
    for (tx, ty), px in full.items():
        entries[ty * 32 + tx] = encode('full', (tx, ty), px, base_index, 0)
    overview = len(tiles)
    zoom_entries = [encode('zoom', (tx, ty), zoom[(tx, ty)], zoom_index, 1) for ty in range(ZOOM_SIZE) for tx in range(ZOOM_SIZE)]
    used = len(tiles) - len([i for i in TEXT_TILES if i < len(tiles)])
    room = MAX_TILES - len(TEXT_TILES)
    if len(tiles) > MAX_TILES:
        raise SystemExit('the pictures need %d different 8x8 squares (%d for the small map); the game has room for %d'
                         % (used, overview, room))
    open(ZOOM_MAP, 'wb').write(struct.pack('<%dH' % len(zoom_entries), *zoom_entries))
    up = lambda cols: [(r << 3, g << 3, b << 3) for r, g, b in cols] + [(0, 0, 0)] * (16 - len(cols))
    palette = base + up(zoom_base)
    for cols in bank_lists:
        palette += up(cols)
    palette += [(0, 0, 0)] * (256 - len(palette))
    sheet = [[0] * 256 for _ in range(256)]
    for i, tile in enumerate(tiles):
        sx, sy = (i % 32) * 8, (i // 32) * 8
        for y in range(8):
            for x in range(8):
                sheet[sy + y][sx + x] = tile[y * 8 + x]
    write_png(TILES, 256, 256, sheet, palette)
    old = open(NSCR, 'rb').read()
    open(NSCR, 'wb').write(old[:0x24] + struct.pack('<1024H', *entries) + old[0x24 + 2048:])
    print('wrote background_tiles.png (%d squares of %d: %d small map, %d close-up; %d extra palette(s) of %d), '
          'background.NSCR and zoom_map.bin' % (used, room, overview, used - overview, len(banks), EXTRA_BANKS))
    return 0

if __name__ == '__main__':
    sys.exit(main())
