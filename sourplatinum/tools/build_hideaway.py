import collections
import json
import math
import os
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import underground_block_builder as B

KIT = json.load(open(os.path.join(B.ASSETS, 'cave_kit.json')))
EDGES = json.load(open(os.path.join(B.ASSETS, 'ground_edges.json')))
WATER_KIT = json.load(open(os.path.join(B.ASSETS, 'water_kit.json')))
BANK_TEXTURE = WATER_KIT['bank']
WATER_SHADE = 0.81
SYMMETRIES = [(1, 0, 0, 1), (0, -1, 1, 0), (-1, 0, 0, -1), (0, 1, -1, 0), (-1, 0, 0, 1), (1, 0, 0, -1), (0, 1, 1, 0), (0, -1, -1, 0)]


def transformed_sig(sig, m):
    a, b, c, d = m
    out = [''] * 9
    for i in range(9):
        dx, dy = i % 3 - 1, i // 3 - 1
        tx, ty = a * dx + b * dy, c * dx + d * dy
        out[(ty + 1) * 3 + tx + 1] = sig[i]
    return ''.join(out)


def untransform(tris, m):
    a, b, c, d = m
    det = a * d - b * c
    ia, ib, ic, id_ = d / det, -b / det, -c / det, a / det
    out = []
    for t in tris:
        pts = []
        for p in t['p']:
            gx, gy = p[0] - 8.0, -(p[1] - 8.0)
            ux, uy = ia * gx + ib * gy, ic * gx + id_ * gy
            pts.append([ux + 8.0, -uy + 8.0, p[2]])
        uv, col = list(t['uv']), list(t['c'])
        if det < 0:
            pts = [pts[0], pts[2], pts[1]]
            uv = [uv[0], uv[2], uv[1]]
            col = [col[0], col[2], col[1]]
        out.append(dict(t, p=pts, uv=uv, c=col))
    return out
EDGE_OF = {f: v['edge'] for f, v in EDGES['families'].items() if 'material' not in v}
OVERLAY_EDGES = {v['edge'] for v in EDGES['families'].values() if v.get('overlay')}
EDGE_NEIGHBOURS = [tuple(n) for n in EDGES['neighbours']]
GRASS_RIM = EDGES.get('grass_rim')
GRASSY = ('ngrass', 'hage', 'lgreen', 'rhana', 'nhana', 'shana', 'bf_ngrass', 't3_fl_b.1', 't3_fl_p.1', 't3_fl_r.1', 't3_fl_y.1') + tuple(EDGE_OF.values())
SHORE = EDGES['families'].get('shore')
SHORE_LIQUIDS = ('sea_still',)
DECAL_EDGES = set(v['overlay_edge'] for v in EDGES['families'].values() if v.get('overlay_edge')) | ({GRASS_RIM['edge']} if GRASS_RIM else set())
SHORE_COLOUR = [0.807, 0.807, 0.807]
SINK_DEPTH = 0.4
SINK_REACH = 1.0


def canonical_mask(mask):
    m = list(mask)
    for d, a, b in ((0, 1, 3), (2, 1, 4), (5, 3, 6), (7, 4, 6)):
        if m[a] == '1' or m[b] == '1':
            m[d] = '0'
    return ''.join(m)


def shrink_corners(corners, texels=32.0, inset=0.6):
    cu = sum(c[0] for c in corners) / len(corners)
    cv = sum(c[1] for c in corners) / len(corners)
    d = inset / texels
    pull = lambda v, m: v + max(-d, min(d, m - v))
    return [(pull(c[0], cu), pull(c[1], cv)) for c in corners]


def bilinear(corners, x, y):
    s, t = x / B.T, y / B.T
    nw, ne, se, sw = corners
    return tuple(nw[k] * (1 - s) * t + ne[k] * s * t + se[k] * s * (1 - t) + sw[k] * (1 - s) * (1 - t) for k in range(2))
BIOMES = json.load(open(os.path.join(B.ASSETS, 'hideaway_biomes.json')))
TEX_DIR = os.path.join(B.ASSETS, 'hideaway_textures')
FLOOR_LEVEL = 16.0
STOREY = 16.0
COLL_FLOOR = 0x0008
COLL_BLOCK = 0x8000
COLL_WATER = 0x0010
OUTPUT_NAMES = {'sea_still': 'sea', 'lakep': 'lakep.1', 'magma': 'hmagma', 'seafoam_water': 'sf_river', 'seafoam_pond_band': 'sf_river_r'}
WORLD_SCALE = {'magma': 0.8}
NOT_SURFABLE = ('magma',)
GLOWING = ('magma',)
WATER_SURFACE = 8.0
WALL_TEXTURES = ['dun_wall_n', 'dun_wall_s', 'dun_wall_e', 'dun_wall_w', 'dun_wall_c', 'dun_floor', 'dun_floor2']
DOOR_TEXTURES = ['dun_dhole', 'dun_ent2']
RIM_FLOORS = {}
RIM_WIDTHS = {}
PATCH_EDGES = {'seafoam_snow': 'seafoam_snow_edge'}
PATCH_CORNERS = {'seafoam_snow': 'seafoam_snow_corner'}
PATCH_INNER = {'seafoam_snow': 'seafoam_snow_inner'}
WALL_EDGES = {'hgsf_ice': 'seafoam_snow'}
PONDS = {'seafoam_water': {'pond_bank': 'seafoam_pond_bank', 'pond_band': 'seafoam_pond_band'}}
RIM_WALLS = {}
RIM_BANKS = {}
BANK_MATERIALS = ('seaside3',)
RIM_WIDTH = 8.0
RIM_LENGTH = 32.0
RIM_LIFT = 0.4
BASE_FLOORS = ('dun_floor', 'dun_floor3', 'dun_floor4')
TOP_FLOORS = ('dun_floor2', 'black')
FRONT_TO_DOOR = {(0, 1): 'N', (0, -1): 'S', (1, 0): 'W', (-1, 0): 'E'}
STEP_BACK = {'N': 'South', 'S': 'North', 'W': 'East', 'E': 'West'}
WEIGHTS = [1, 2, 1, 2, 0, 2, 1, 2, 1]
ROCK_TOP = 'rock'
ALIASES = {'rock': 'dun_floor2', 'cave': 'dun_floor'}
LIGHTING = json.load(open(os.path.join(B.ASSETS, 'hideaway_lighting.json')))


def floor_light(seg):
    out = []
    for ch in range(3):
        c = seg['emission'][ch] / 31.0
        for light in seg['lights']:
            if not light['enabled']:
                continue
            lc = light['color'][ch] / 31.0
            ndl = max(0.0, -light['direction'][1])
            c += seg['ambient'][ch] / 31.0 * lc + seg['diffuse'][ch] / 31.0 * lc * ndl
        out.append(c)
    return out


def lighting_tint(name):
    seg = LIGHTING.get(name)
    if not seg or not seg.get('fixed'):
        return (1.0, 1.0, 1.0)
    here, ref = floor_light(seg), floor_light(LIGHTING['reference'])
    return tuple(min(1.0, here[k] / ref[k]) if ref[k] > 0 else 1.0 for k in range(3))
OBJ_DIR = os.path.join(B.ASSETS, 'hideaway_objects')
_OBJECTS = {}


def object_mesh(key):
    if key not in _OBJECTS:
        path = os.path.join(OBJ_DIR, key + '.json')
        _OBJECTS[key] = json.load(open(path)) if os.path.exists(path) else None
    return _OBJECTS[key]


def footprint(o):
    mesh = object_mesh(o['key'])
    w, h = (mesh['w'], mesh['h']) if mesh else (o.get('w', 1), o.get('h', 1))
    return (h, w) if o.get('rot', 0) % 2 else (w, h)
DEFAULT_ROCK_HEIGHT = 2
MAX_HEIGHT = 4
NEIGHBOURS = [(dx, dy) for dy in (-1, 0, 1) for dx in (-1, 0, 1)]


def invariant(tris, axis):
    if not tris:
        return False
    ends = ({}, {})
    for t in tris:
        for p, c in zip(t['p'], t['c']):
            v = p[axis]
            if abs(v) < 1e-3:
                side = 0
            elif abs(v - B.T) < 1e-3:
                side = 1
            else:
                return False
            rest = tuple(round(p[k], 2) for k in range(3) if k != axis) + tuple(round(x, 2) for x in c)
            ends[side][rest] = True
    return set(ends[0]) == set(ends[1])


def stretch(tris, axis, n):
    if n == 1:
        return tris
    out = []
    for t in tris:
        pts, uvs = [], []
        for i, p in enumerate(t['p']):
            if abs(p[axis] - B.T) < 1e-3:
                q = list(p)
                q[axis] = 0.0
                l = B.barycentric(tuple(q), *[tuple(v) for v in t['p']])
                base = [sum(l[k] * t['uv'][k][j] for k in range(3)) for j in range(2)]
                uvs.append([base[j] + (t['uv'][i][j] - base[j]) * n for j in range(2)])
                q[axis] = B.T * n
                pts.append(q)
            else:
                pts.append(list(p))
                uvs.append(list(t['uv'][i]))
        out.append(dict(t, p=pts, uv=uvs))
    return out


MODEL_LIMIT = 0x16000
WELD_ONLY = None


def bank_uvs(pts, gx, gy):
    cx = sum(p[0] for p in pts) / len(pts)
    cy = sum(p[1] for p in pts) / len(pts)
    side = min((cx, 'W'), (B.T - cx, 'E'), (cy, 'S'), (B.T - cy, 'N'))[1]
    out = []
    for p in pts:
        if side == 'W':
            out.append([p[0] / RIM_WIDTH, (gy + p[1]) / RIM_LENGTH])
        elif side == 'E':
            out.append([(B.T - p[0]) / RIM_WIDTH, (gy + p[1]) / RIM_LENGTH])
        elif side == 'S':
            out.append([p[1] / RIM_WIDTH, (gx + p[0]) / RIM_LENGTH])
        else:
            out.append([(B.T - p[1]) / RIM_WIDTH, (gx + p[0]) / RIM_LENGTH])
    return out


POND_BANK = [(0.0, 0.0, 0.98), (3.2, -2.6, 0.652), (5.0, -7.6, 0.023)]
POND_BAND = [(5.0, -7.7, 0.41), (8.0, -7.7, 0.062)]
POND_CHAMFER = 4.0


def pond_tris(sig, gx, gy, runs=None, water_run=1):
    runs = runs or {}
    T = B.T
    wet = lambda dx, dy: sig[(dy + 1) * 3 + dx + 1] == 'w'
    land = {'W': not wet(-1, 0), 'E': not wet(1, 0), 'N': not wet(0, -1), 'S': not wet(0, 1)}
    out = []

    def quad(m, pts, uvs, world=False):
        for a, b, c in ((0, 1, 2), (0, 2, 3)):
            if len({tuple(pts[a]), tuple(pts[b]), tuple(pts[c])}) < 3:
                continue
            area = (pts[b][0] - pts[a][0]) * (pts[c][1] - pts[a][1]) - (pts[c][0] - pts[a][0]) * (pts[b][1] - pts[a][1])
            if abs(area) < 1e-6:
                continue
            if area < 0:
                b, c = c, b
            out.append({'m': m, 'p': [list(pts[a]), list(pts[b]), list(pts[c])], 'uv': [list(uvs[a]), list(uvs[b]), list(uvs[c])],
                         'c': [[1.0, 1.0, 1.0]] * 3, 'w': world})

    if water_run:
        out_pts = [[0, 0, -WATER_SURFACE], [T * water_run, 0, -WATER_SURFACE], [T * water_run, T, -WATER_SURFACE], [0, T, -WATER_SURFACE]]
        quad('water', out_pts, [[0, 0]] * 4, True)
    chamfer = lambda d: max(0.0, min(POND_CHAMFER, 8.0 - d))
    frame = {'W': lambda d, s: (d, s), 'E': lambda d, s: (T - d, s), 'S': lambda d, s: (s, d), 'N': lambda d, s: (s, T - d)}
    ends = {'W': ('S', 'N'), 'E': ('S', 'N'), 'S': ('W', 'E'), 'N': ('W', 'E')}
    along = {'W': gy, 'E': gy, 'S': gx, 'N': gx}

    def strip(side, prof, mat):
        lo_side, hi_side = ends[side]
        segs = []
        for d, z, v in prof:
            lo = d + chamfer(d) if land[lo_side] else 0.0
            hi = T - d - chamfer(d) if land[hi_side] else T * runs.get(side, 1)
            segs.append((d, z, v, lo, hi))
        for (d0, z0, v0, l0, h0), (d1, z1, v1, l1, h1) in zip(segs, segs[1:]):
            pts = [frame[side](d0, l0) + (z0,), frame[side](d0, h0) + (z0,), frame[side](d1, h1) + (z1,), frame[side](d1, l1) + (z1,)]
            uvs = [((along[side] + l0) / T, v0), ((along[side] + h0) / T, v0), ((along[side] + h1) / T, v1), ((along[side] + l1) / T, v1)]
            quad(mat, pts, uvs)

    def corner(cx, cy, sx, sy, prof, mat, chamfered):
        pts_of = lambda d: ((cx + sx * d, cy + sy * (d + chamfer(d))), (cx + sx * (d + chamfer(d)), cy + sy * d)) if chamfered \
            else ((cx, cy + sy * d), (cx + sx * d, cy))
        for (d0, z0, v0), (d1, z1, v1) in zip(prof, prof[1:]):
            (a0, b0), (a1, b1) = pts_of(d0), pts_of(d1)
            n0 = math.hypot(b0[0] - a0[0], b0[1] - a0[1]) / T
            n1 = math.hypot(b1[0] - a1[0], b1[1] - a1[1]) / T
            quad(mat, [a0 + (z0,), b0 + (z0,), b1 + (z1,), a1 + (z1,)], [(0, v0), (n0, v0), (n1, v1), (0, v1)])

    for side in ('W', 'E', 'S', 'N'):
        if land[side] and runs.get(side, 1):
            strip(side, POND_BANK, 'pond_bank')
            strip(side, POND_BAND, 'pond_band')
    for (h, v), (cx, cy, sx, sy), (dx, dy) in ((('W', 'S'), (0, 0, 1, 1), (-1, 1)), (('W', 'N'), (0, T, 1, -1), (-1, -1)),
                                              (('E', 'S'), (T, 0, -1, 1), (1, 1)), (('E', 'N'), (T, T, -1, -1), (1, -1))):
        if land[h] and land[v]:
            corner(cx, cy, sx, sy, POND_BANK, 'pond_bank', True)
            corner(cx, cy, sx, sy, POND_BAND, 'pond_band', True)
            k = chamfer(0.0)
            tri = [(cx, cy, 0.0), (cx, cy + sy * k, 0.0), (cx + sx * k, cy, 0.0)]
            if sx * sy > 0:
                tri = [tri[0], tri[2], tri[1]]
            out.append({'m': 'floor', 'p': [list(p) for p in tri], 'uv': [[0, 0]] * 3, 'c': [[1.0, 1.0, 1.0]] * 3, 'w': True})
        elif not land[h] and not land[v] and not wet(dx, dy):
            corner(cx, cy, sx, sy, POND_BANK, 'pond_bank', False)
            corner(cx, cy, sx, sy, POND_BAND, 'pond_band', False)
    return out


SQUARE_FACES = {'N': '000111222', 'S': '222111000', 'W': '012012012', 'E': '210210210'}
SIDE_INDEX = {'N': 1, 'W': 3, 'E': 5, 'S': 7}
CORNER_INDEX = {('N', 'W'): 0, ('N', 'E'): 2, ('S', 'W'): 6, ('S', 'E'): 8}


def clip_half(tris, a, b, c):
    out = []
    for t in tris:
        f = [a * p[0] + b * p[1] + c for p in t['p']]
        verts = list(zip(t['p'], t['uv'], t['c'], f))
        poly = []
        for i in range(3):
            p, q = verts[i], verts[(i + 1) % 3]
            if p[3] >= -1e-6:
                poly.append(p[:3])
            if (p[3] > 1e-6 and q[3] < -1e-6) or (p[3] < -1e-6 and q[3] > 1e-6):
                s = p[3] / (p[3] - q[3])
                mix = lambda u, v: [u[k] + (v[k] - u[k]) * s for k in range(len(u))]
                poly.append((mix(p[0], q[0]), mix(p[1], q[1]), mix(p[2], q[2])))
        for k in range(1, len(poly) - 1):
            tri = [poly[0], poly[k], poly[k + 1]]
            area = (tri[1][0][0] - tri[0][0][0]) * (tri[2][0][1] - tri[0][0][1]) - (tri[2][0][0] - tri[0][0][0]) * (tri[1][0][1] - tri[0][0][1])
            if abs(area) > 1e-6:
                out.append(dict(t, p=[list(v[0]) for v in tri], uv=[list(v[1]) for v in tri], c=[list(v[2]) for v in tri]))
    return out


def square_piece(sig):
    if sig[4] != '1' or any(f not in KIT['pieces'] for f in SQUARE_FACES.values()):
        return None
    low = {s for s, i in SIDE_INDEX.items() if sig[i] == '0'}
    corners = [k for k, i in CORNER_INDEX.items() if sig[i] == '0']
    if len(low) == 2 and len(low & {'N', 'S'}) == 1:
        v, h = next(iter(low & {'N', 'S'})), next(iter(low & {'W', 'E'}))
        convex = True
    elif not low and len(corners) == 1:
        v, h = corners[0]
        convex = False
    else:
        return None
    dv = (0.0, 1.0, 0.0) if v == 'S' else (0.0, -1.0, B.T)
    dh = (-1.0, 0.0, B.T) if h == 'E' else (1.0, 0.0, 0.0)
    diff = [dv[k] - dh[k] for k in range(3)]
    keep_v = [-x for x in diff] if convex else diff
    keep_h = diff if convex else [-x for x in diff]
    return clip_half(KIT['pieces'][SQUARE_FACES[v]]['tris'], *keep_v) + clip_half(KIT['pieces'][SQUARE_FACES[h]]['tris'], *keep_h)


def inset(u, texels=8):
    return (0.5 + u * (texels - 1)) / texels


def weld_faces(faces, only=None):
    cell = 8.0
    grid = {}
    for mat, pts, uvs, cols in faces:
        for p in pts:
            key = (round(p[0], 3), round(p[1], 3), round(p[2], 3))
            grid.setdefault((int(math.floor(p[0] / cell)), int(math.floor(p[1] / cell))), set()).add(key)
    out = []
    for mat, pts, uvs, cols in faces:
        if only is not None and not only(mat):
            out.append((mat, pts, uvs, cols))
            continue
        poly = []
        added = False
        n = len(pts)
        for k in range(n):
            a, b = pts[k], pts[(k + 1) % n]
            poly.append((tuple(a), tuple(uvs[k]), tuple(cols[k])))
            d = [b[i] - a[i] for i in range(3)]
            l2 = sum(v * v for v in d)
            if l2 < 1e-6:
                continue
            found = []
            for gx in range(int(math.floor(min(a[0], b[0]) / cell)) - 1, int(math.floor(max(a[0], b[0]) / cell)) + 2):
                for gy in range(int(math.floor(min(a[1], b[1]) / cell)) - 1, int(math.floor(max(a[1], b[1]) / cell)) + 2):
                    for v in grid.get((gx, gy), ()):
                        t = sum((v[i] - a[i]) * d[i] for i in range(3)) / l2
                        if t <= 1e-3 or t >= 1 - 1e-3:
                            continue
                        if sum((a[i] + d[i] * t - v[i]) ** 2 for i in range(3)) < 0.0025:
                            found.append((t, v))
            for t, v in sorted(set(found)):
                uv = tuple(uvs[k][i] + (uvs[(k + 1) % n][i] - uvs[k][i]) * t for i in range(2))
                col = tuple(cols[k][i] + (cols[(k + 1) % n][i] - cols[k][i]) * t for i in range(3))
                poly.append((v, uv, col))
                added = True
        if not added:
            out.append((mat, pts, uvs, cols))
            continue
        m = len(poly)
        corner = {tuple(p) for p in pts}
        origin = next((k for k in range(m) if poly[k][0] in corner and poly[(k + 1) % m][0] in corner
                       and poly[(k - 1) % m][0] in corner), None)
        if origin is not None:
            ring = poly[origin:] + poly[:origin]
            for k in range(1, m - 1):
                out.append((mat, [ring[0][0], ring[k][0], ring[k + 1][0]], [ring[0][1], ring[k][1], ring[k + 1][1]],
                            [ring[0][2], ring[k][2], ring[k + 1][2]]))
            continue
        c = tuple(sum(p[0][i] for p in poly) / m for i in range(3))
        cu = tuple(sum(p[1][i] for p in poly) / m for i in range(2))
        cc = tuple(sum(p[2][i] for p in poly) / m for i in range(3))
        for k in range(m):
            p, q = poly[k], poly[(k + 1) % m]
            out.append((mat, [c, p[0], q[0]], [cu, p[1], q[1]], [cc, p[2], q[2]]))
    return out


def plain_floor(tris):
    if len(tris) != 2 or not all(t['w'] for t in tris) or tris[0]['m'] != tris[1]['m']:
        return None
    zs = [p[2] for t in tris for p in t['p']]
    cols = set(tuple(round(v, 3) for v in col) for t in tris for col in t['c'])
    area = sum(abs((t['p'][1][0] - t['p'][0][0]) * (t['p'][2][1] - t['p'][0][1]) - (t['p'][2][0] - t['p'][0][0]) * (t['p'][1][1] - t['p'][0][1])) / 2 for t in tris)
    if max(zs) - min(zs) > 0.01 or len(cols) != 1 or abs(area - B.T * B.T) > 0.5:
        return None
    a, b, c = tris[0]['p']
    up = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]) > 0
    return (tris[0]['m'], round(zs[0], 2), cols.pop(), up)


def fan(key, nx, ny):
    mat, z, col, up = key
    w, h = nx * B.T, ny * B.T
    ring = [(k * B.T, 0.0) for k in range(nx)] + [(w, k * B.T) for k in range(ny)] + \
           [(w - k * B.T, h) for k in range(nx)] + [(0.0, h - k * B.T) for k in range(ny)]
    centre = (w / 2, h / 2)
    out = []
    for i in range(len(ring)):
        a, b = ring[i], ring[(i + 1) % len(ring)]
        pts = [centre, a, b] if up else [centre, b, a]
        out.append({'m': mat, 'p': [[p[0], p[1], z] for p in pts], 'uv': [[0, 0]] * 3, 'c': [list(col)] * 3, 'w': True})
    return out


class Faces:
    def __init__(self, name):
        self.name = name
        self.faces = []


def normalise(data):
    biome = BIOMES[data['biome']]
    tiles = [list(r) for r in data['tiles']]
    h, w = len(tiles), len(tiles[0])
    palette = list(data.get('palette') or [biome['floor'], biome['floor2'], biome['liquid']])
    heights = data.get('heights')
    levels = data.get('levels')
    paint = data.get('paint')
    legacy = {'.': biome['floor'], ',': biome['floor2'], '~': biome['liquid']}

    def index(name):
        if name not in palette:
            palette.append(name)
        return palette.index(name)
    H = [[0] * w for _ in range(h)]
    P = [[None] * w for _ in range(h)]
    for r in range(h):
        for c in range(w):
            ch = tiles[r][c]
            if ch == ',':
                tiles[r][c] = '.'
            if levels:
                H[r][c] = int(levels[r][c])
            else:
                hv = heights[r][c] if heights else None
                if tiles[r][c] in '#X':
                    H[r][c] = int(hv) if hv and hv.isdigit() and int(hv) > 0 else DEFAULT_ROCK_HEIGHT
                elif tiles[r][c] == '~':
                    H[r][c] = -int(hv) if hv and hv.isdigit() else 0
            pv = paint[r][c] if paint else None
            if pv is not None and pv != '-' and pv != ' ':
                P[r][c] = palette[int(pv, 36)]
            elif pv is None and ch in legacy:
                P[r][c] = legacy[ch]
            elif ch in '.~' and pv is None:
                P[r][c] = legacy[ch]
            if tiles[r][c] in '.~' and P[r][c] is None:
                P[r][c] = legacy[tiles[r][c]]
            if P[r][c] and P[r][c].startswith('@'):
                P[r][c] = biome.get(P[r][c][1:], biome['floor'])
    return tiles, H, P


class Hideaway:
    def __init__(self, data):
        self.name = data['name']
        self.biome_key = data['biome']
        self.biome = BIOMES[data['biome']]
        self.grid, self.height, self.paint = normalise(data)
        self.h = len(self.grid)
        self.w = len(self.grid[0])
        if self.w not in (32, 64) or self.h not in (32, 64) or any(len(r) != self.w for r in self.grid):
            raise ValueError('hideaway must be 32x32 or 64x64 tiles')
        self.objects = data.get('objects', [])
        self.square = set(tuple(p) for p in data.get('square', []))
        self.walls = data.get('walls') or self.biome['walls']
        wall_info = json.load(open(os.path.join(B.ASSETS, 'hideaway_walls.json'))).get(self.walls, {})
        self.wall_shade = float(wall_info.get('shade', 1.0))
        self.brightness = float(data.get('brightness', 1.0))
        tint = lighting_tint(data.get('lighting'))
        self.mult = tuple(self.brightness * t for t in tint)
        self.levels()
        self.missing = {}
        self.warnings = []
        self.exits = []

    def inside(self, c, r):
        return 0 <= c < self.w and 0 <= r < self.h

    def at(self, c, r):
        return self.grid[r][c] if self.inside(c, r) else '#'

    def levels(self):
        w, h = self.w, self.h
        L = [[self.height[r][c] for c in range(w)] for r in range(h)]
        for _ in range(4 * (w + h)):
            changed = False
            for r in range(h):
                for c in range(w):
                    t = self.grid[r][c]
                    near = [(c + dx, r + dy) for dx, dy in NEIGHBOURS if (dx or dy) and self.inside(c + dx, r + dy)]
                    if t in '#X':
                        v = min(self.height[r][c], min([L[y][x] for x, y in near] or [L[r][c]]) + 1)
                    elif t == '~':
                        rims = [L[y][x] if self.grid[y][x] == '~' else L[y][x] + 1 for x, y in near if self.grid[y][x] not in '#X']
                        v = max(self.height[r][c], max(rims) - 1) if rims else self.height[r][c]
                    else:
                        continue
                    if v != L[r][c]:
                        L[r][c] = v
                        changed = True
            if not changed:
                break
        self.L = L
        for r in range(h):
            for c in range(w):
                if self.grid[r][c] == '.':
                    for dx, dy in NEIGHBOURS:
                        if self.inside(c + dx, r + dy) and self.grid[r + dy][c + dx] == '.' and abs(L[r + dy][c + dx] - L[r][c]) > 1:
                            self.level_warnings = getattr(self, 'level_warnings', set()) | {(c, r)}
        self.slope = [[any(self.inside(c + dx, r + dy) and L[r + dy][c + dx] < L[r][c] for dx, dy in NEIGHBOURS)
                       for c in range(w)] for r in range(h)]

    def info(self, c, r):
        if not self.inside(c, r):
            return None
        return self.L[r][c], self.slope[r][c]

    def code(self, c, r):
        here = self.info(c, r)
        level, slope = here
        if slope:
            base = level - 1
            low_flat = any(self.info(c + dx, r + dy) == (base, False) for dx, dy in NEIGHBOURS if dx or dy)
            centre, o = (1, base) if low_flat else (2, base - 1)
        else:
            centre, o = 0, level
        sig = []
        for dx, dy in NEIGHBOURS:
            if not dx and not dy:
                sig.append(str(centre))
                continue
            n = self.info(c + dx, r + dy)
            if n is None:
                sig.append('3')
                continue
            rel = n[0] - o
            if n[1]:
                v = max(0, min(3, rel))
            elif rel <= 0:
                v = 0
            elif rel == 1:
                v = 2 if centre != 2 else 1
            else:
                v = 3
            sig.append(str(v))
        return ''.join(sig), o

    def piece(self, sig):
        pieces = KIT['pieces']
        if sig in pieces:
            return pieces[sig]['tris']
        self.missing[sig] = self.missing.get(sig, 0) + 1
        best = None
        for cand in pieces:
            if cand[4] != sig[4]:
                continue
            score = sum(w * abs(int(a) - int(b)) for w, a, b in zip(WEIGHTS, cand, sig))
            if best is None or score < best[0]:
                best = (score, cand)
        if best is None:
            return []
        return pieces[best[1]]['tris']

    def paint_at(self, c, r, level):
        if self.info(c, r) == (level, False) and self.paint[r][c]:
            return self.paint[r][c]
        for k in range(1, 5):
            for dy in range(-k, k + 1):
                for dx in range(-k, k + 1):
                    if max(abs(dx), abs(dy)) != k:
                        continue
                    if self.info(c + dx, r + dy) == (level, False) and self.paint[r + dy][c + dx]:
                        return self.paint[r + dy][c + dx]
        return self.paint[r][c] or self.biome['floor']

    def is_water(self, c, r, level):
        return self.inside(c, r) and self.grid[r][c] == '~' and self.L[r][c] == level and not self.slope[r][c]

    def water_sig(self, c, r):
        level = self.L[r][c]
        if self.grid[r][c] not in '.~' or self.slope[r][c]:
            return None
        sig = ''
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if self.inside(c + dx, r + dy) and self.L[r + dy][c + dx] < level:
                    return None
                sig += 'w' if self.is_water(c + dx, r + dy, level) else 'l'
        return sig if 'w' in sig else None

    def water_piece(self, sig, kit='sea'):
        pieces = WATER_KIT['kits'][kit]['pieces']
        best = None
        for m in SYMMETRIES:
            t = transformed_sig(sig, m)
            if t in pieces and (best is None or pieces[t]['count'] > pieces[best[0]]['count']):
                best = (t, m)
        if best:
            return untransform(pieces[best[0]]['tris'], best[1])
        self.missing[sig] = self.missing.get(sig, 0) + 1
        best = None
        for m in SYMMETRIES:
            t = transformed_sig(sig, m)
            for cand in pieces:
                if cand[4] != t[4]:
                    continue
                score = (sum(w for w, a, b in zip(WEIGHTS, cand, t) if a != b), -pieces[cand]['count'])
                if best is None or score < best[0]:
                    best = (score, cand, m)
        return untransform(pieces[best[1]]['tris'], best[2]) if best else []

    def nearest_paint(self, c, r, kind):
        if self.grid[r][c] == kind and self.paint[r][c]:
            return self.paint[r][c]
        for k in range(1, 5):
            for dy in range(-k, k + 1):
                for dx in range(-k, k + 1):
                    if max(abs(dx), abs(dy)) == k and self.inside(c + dx, r + dy) and self.grid[r + dy][c + dx] == kind and self.paint[r + dy][c + dx]:
                        return self.paint[r + dy][c + dx]
        return self.biome['liquid' if kind == '~' else 'floor']

    def pond_cell(self, c, r, level, liquid):
        return self.inside(c, r) and self.grid[r][c] == '~' and self.L[r][c] == level and not self.slope[r][c] \
            and self.nearest_paint(c, r, '~') == liquid

    def pond_plain(self, c, r, side, level, liquid):
        if not self.pond_cell(c, r, level, liquid):
            return False
        wet = lambda dx, dy: self.is_water(c + dx, r + dy, level)
        land = {'W': not wet(-1, 0), 'E': not wet(1, 0), 'N': not wet(0, -1), 'S': not wet(0, 1)}
        if side == 'water':
            return True
        across = ('S', 'N') if side in 'WE' else ('W', 'E')
        return land[side] and not land[across[0]] and not land[across[1]]

    def pond_run(self, c, r, side):
        level, liquid = self.L[r][c], self.nearest_paint(c, r, '~')
        if not self.pond_plain(c, r, side, level, liquid):
            return 1
        step = (0, -1) if side in 'WE' else (1, 0)
        prev = (c - step[0], r - step[1])
        same_block = lambda a, b: a // 32 == c // 32 and b // 32 == r // 32
        if same_block(*prev) and self.pond_plain(prev[0], prev[1], side, level, liquid):
            return 0
        n = 1
        while same_block(c + step[0] * n, r + step[1] * n) and self.pond_plain(c + step[0] * n, r + step[1] * n, side, level, liquid):
            n += 1
        return n

    def resolve_pond(self, c, r, sig):
        liquid = self.nearest_paint(c, r, '~')
        land = self.nearest_paint(c, r, '.')
        out = []
        runs = {side: self.pond_run(c, r, side) for side in 'WESN'}
        for t in pond_tris(sig, c * B.T, (self.h - r - 1) * B.T, runs, self.pond_run(c, r, 'water')):
            mat = {'water': liquid, 'floor': land}.get(t['m']) or PONDS[liquid][t['m']]
            out.append(dict(t, m=mat, p=[[p[0], p[1], p[2] + self.L[r][c] * STOREY] for p in t['p']]))
        return out

    def resolve_water(self, c, r, sig):
        out = []
        liquid = self.nearest_paint(c, r, '~')
        kit = liquid if liquid in WATER_KIT['kits'] else 'sea'
        land = self.nearest_paint(c, r, '.')
        rim = RIM_FLOORS.get(land) or RIM_WALLS.get(self.walls)
        if rim not in RIM_BANKS:
            rim = RIM_WALLS.get(self.walls)
        for t in self.water_piece(sig, kit):
            mat, world = t['m'], False
            uv = t['uv']
            if mat == 'floor':
                mat, world = land, True
            elif mat == 'water':
                mat, world = liquid, True
            elif mat in ('puddle_b',):
                world = True
            elif mat in BANK_MATERIALS and rim:
                mat, uv = RIM_BANKS[rim], bank_uvs(t['p'], c * B.T, (self.h - r - 1) * B.T)
            shade = 1.0 if t['m'] in ('water', 'puddle_b', 'lakep') else WATER_SHADE
            cols = [[v * shade for v in col] for col in t['c']]
            out.append({'m': mat, 'p': [[p[0], p[1], p[2] + self.L[r][c] * STOREY] for p in t['p']], 'uv': uv, 'c': cols, 'w': world})
        return out

    def edge_for(self, c, r):
        level = self.L[r][c]
        if self.grid[r][c] != '.' or self.slope[r][c] or self.paint[r][c] in EDGE_OF:
            return None
        best = None
        for fam in EDGE_OF:
            mask = ''.join('1' if self.info(c + dx, r + dy) == (level, False) and self.grid[r + dy][c + dx] == '.' and self.paint[r + dy][c + dx] == fam else '0'
                           for dx, dy in EDGE_NEIGHBOURS)
            n = mask.count('1')
            if n and (best is None or n > best[0]):
                best = (n, fam, mask)
        if best is None:
            return None
        fam, mask = best[1], best[2]
        entry = EDGES['families'][fam]['masks'].get(mask) or EDGES['canonical'].get(canonical_mask(mask))
        if entry is None:
            return ('fill', fam)
        corners = entry.get('%d%d' % (c % 2, r % 2)) or next(iter(entry.values()))
        own = self.paint[r][c]
        family = EDGES['families'][fam]
        if family.get('overlay_edge') and own not in GRASSY:
            return (family['overlay_edge'], corners, own)
        if EDGE_OF[fam] in OVERLAY_EDGES:
            return (EDGE_OF[fam], corners, self.paint_at(c, r, level))
        return (EDGE_OF[fam], corners, None)

    def grass_rim(self, c, r):
        level = self.L[r][c]
        if not GRASS_RIM or self.grid[r][c] != '.' or self.slope[r][c] or self.paint[r][c] != GRASS_RIM['material']:
            return None
        mask, under = '', collections.Counter()
        for dx, dy in EDGE_NEIGHBOURS:
            a, b = c + dx, r + dy
            floor = self.info(a, b) == (level, False) and self.grid[b][a] == '.'
            paint = self.paint[b][a] if floor else self.rocky_wall(a, b, level)
            on = bool(paint) and paint not in GRASSY and paint not in EDGE_OF
            mask += '1' if on else '0'
            if on:
                under[paint] += 2 if dx == 0 or dy == 0 else 1
        if not under:
            return None
        entry = EDGES['families'][GRASS_RIM['masks_from']]['masks'].get(mask) or EDGES['canonical'].get(canonical_mask(mask))
        if entry is None:
            return ('fill', under.most_common(1)[0][0])
        corners = entry.get('%d%d' % (c % 2, r % 2)) or next(iter(entry.values()))
        return (GRASS_RIM['edge'], corners, under.most_common(1)[0][0])

    def rocky_wall(self, c, r, level):
        if not self.inside(c, r) or self.grid[r][c] != '#' or self.L[r][c] <= level:
            return None
        seen = collections.Counter()
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                a, b = c + dx, r + dy
                if (dx or dy) and self.info(a, b) == (level, False) and self.grid[b][a] == '.':
                    p = self.paint[b][a]
                    if p and p not in GRASSY and p not in EDGE_OF:
                        seen[p] += 2 if dx == 0 or dy == 0 else 1
        if not seen or not any(self.info(c + dx, r + dy) == (level, False) and self.grid[r + dy][c + dx] == '.' and self.paint[r + dy][c + dx] == GRASS_RIM['material']
                               for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dx or dy):
            return None
        return seen.most_common(1)[0][0]

    def floor_paint(self, c, r, level, pts):
        if self.grid[r][c] == '.' and self.info(c, r) == (level, False) and self.paint[r][c]:
            return self.paint[r][c]
        rocky = GRASS_RIM and self.rocky_wall(c, r, level)
        if rocky:
            return rocky
        cx = sum(p[0] for p in pts) / len(pts)
        cy = sum(p[1] for p in pts) / len(pts)
        best = None
        for dx, dy in ((0, -1), (-1, 0), (1, 0), (0, 1), (-1, -1), (1, -1), (-1, 1), (1, 1)):
            a, b = c + dx, r + dy
            if self.info(a, b) != (level, False) or self.grid[b][a] != '.' or not self.paint[b][a]:
                continue
            x0, y0 = dx * B.T, -dy * B.T
            d = math.hypot(max(x0 - cx, 0, cx - x0 - B.T), max(y0 - cy, 0, cy - y0 - B.T))
            if best is None or d < best[0] - 1e-6:
                best = (d, self.paint[b][a])
        return best[1] if best else self.paint_at(c, r, level)

    def sunk_floor(self, c, r, o, mat, cols):
        level = self.L[r][c]
        reach = lambda dx, dy: SINK_REACH if self.inside(c + dx, r + dy) and self.grid[r + dy][c + dx] != '~' and self.L[r + dy][c + dx] >= level else 0.0
        x0, x1 = -reach(-1, 0), B.T + reach(1, 0)
        y0, y1 = -reach(0, 1), B.T + reach(0, -1)
        z = o * STOREY - SINK_DEPTH
        quad = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
        return [{'m': mat, 'p': [[x, y, z] for x, y in (quad[a], quad[b], quad[d])], 'uv': [[0, 0]] * 3, 'c': [cols[0]] * 3, 'w': True, 'sunk': True}
                for a, b, d in ((0, 1, 2), (0, 2, 3))]

    def shore_land(self, c, r, level):
        return self.info(c, r) == (level, False) and self.grid[r][c] == '.' and self.paint[r][c] == SHORE['material']

    def shore_water(self, c, r):
        level = self.L[r][c]
        if not SHORE or self.grid[r][c] != '~' or self.nearest_paint(c, r, '~') not in SHORE_LIQUIDS:
            return False
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                a, b = c + dx, r + dy
                if self.inside(a, b) and not self.is_water(a, b, level) and not self.shore_land(a, b, level):
                    return False
        return True

    def is_shore(self, c, r):
        if self.grid[r][c] == '~':
            return self.shore_water(c, r)
        level = self.L[r][c]
        if not SHORE or not self.shore_land(c, r, level):
            return False
        return all(self.shore_water(c + dx, r + dy) for dy in (-1, 0, 1) for dx in (-1, 0, 1)
                   if self.inside(c + dx, r + dy) and self.is_water(c + dx, r + dy, level))

    def resolve_shore(self, c, r, wsig):
        level = self.L[r][c]
        land = lambda a, b: self.inside(a, b) and not self.is_water(a, b, level)
        mask = ''.join('1' if land(c + dx, r + dy) else '0' for dx, dy in EDGE_NEIGHBOURS)
        base = level * STOREY
        col = [[1.0, 1.0, 1.0]] * 3
        T_ = B.T
        if mask == '00000000':
            quad = [(0, 0, -WATER_SURFACE), (T_, 0, -WATER_SURFACE), (T_, T_, -WATER_SURFACE), (0, T_, -WATER_SURFACE)]
            return [{'m': 'sea_still', 'p': [[x, y, z + base] for x, y, z in (quad[a], quad[b], quad[d])], 'uv': [[0, 0]] * 3, 'c': col, 'w': True}
                    for a, b, d in ((0, 1, 2), (0, 2, 3))]
        entry = SHORE['masks'].get(mask) or SHORE['canonical'].get(canonical_mask(mask))
        if entry is None:
            self.missing['shore ' + mask] = self.missing.get('shore ' + mask, 0) + 1
            return self.resolve_water(c, r, wsig)
        corners = entry.get('%d%d' % (c % 2, r % 2)) or next(iter(entry.values()))
        high = lambda dx, dy: land(c + dx, r) or land(c, r + dy) or land(c + dx, r + dy)
        pts = [(0, T_, high(-1, -1)), (T_, T_, high(1, -1)), (T_, 0, high(1, 1)), (0, 0, high(-1, 1))]
        pts = [(x, y, 0.0 if h else -WATER_SURFACE) for x, y, h in pts]
        nw, ne, se, sw = pts
        tris = ((nw, se, ne), (nw, sw, se)) if ne[2] != sw[2] else ((nw, sw, ne), (ne, sw, se))
        shade = lambda z: list(SHORE_COLOUR) if z == 0.0 else [1.0, 1.0, 1.0]
        return [{'m': 'hamabe', 'p': [[x, y, z + base] for x, y, z in tri], 'uv': [list(bilinear(corners, x, y)) for x, y, z in tri],
                 'c': [shade(z) for x, y, z in tri], 'w': False} for tri in tris]

    def resolve(self, c, r):
        level, slope = self.L[r][c], self.slope[r][c]
        wsig = self.water_sig(c, r)
        if wsig and self.nearest_paint(c, r, '~') in PONDS:
            if self.grid[r][c] == '~':
                return self.resolve_pond(c, r, wsig)
            wsig = None
        if wsig and self.is_shore(c, r):
            if self.grid[r][c] == '~':
                return self.resolve_shore(c, r, wsig)
            wsig = None
        if wsig:
            return self.resolve_water(c, r, wsig)
        if not slope and self.grid[r][c] in '#X' and not self.paint[r][c]:
            return []
        sig, o = self.code(c, r)
        out = []
        top_paint = self.paint[r][c] if self.grid[r][c] in '#X' else None
        edge = self.edge_for(c, r) or self.grass_rim(c, r)
        square = square_piece(sig) if (c, r) in self.square else None
        sunk = False
        for t in square or self.piece(sig):
            mat, cols = t['m'], t['c']
            zs = [p[2] for p in t['p']]
            flat = max(zs) - min(zs) < 0.01
            world_uv = False
            uv = t['uv']
            lift = 0.0
            if mat in BASE_FLOORS and max(zs) < 1.0 and edge and edge[0] == 'fill':
                mat = edge[1]
                world_uv = True
            elif mat in BASE_FLOORS and max(zs) < 1.0 and edge:
                corners = edge[1]
                if edge[2] and edge[0] in DECAL_EDGES:
                    if not sunk:
                        out.extend(self.sunk_floor(c, r, o, edge[2], cols))
                        sunk = True
                    corners = shrink_corners(corners)
                elif edge[2]:
                    out.append({'m': edge[2], 'p': [[p[0], p[1], p[2] + o * STOREY] for p in t['p']], 'uv': uv, 'c': cols, 'w': True})
                    lift = RIM_LIFT
                    corners = shrink_corners(corners)
                mat = edge[0]
                uv = [bilinear(corners, p[0], p[1]) for p in t['p']]
            elif mat in BASE_FLOORS and max(zs) < 1.0:
                mat = WALL_EDGES[self.walls] if slope and self.walls in WALL_EDGES and self.grid[r][c] == '#' else self.floor_paint(c, r, o, t['p'])
                world_uv = True
            elif flat and mat in TOP_FLOORS + BASE_FLOORS and top_paint and abs(o * STOREY + zs[0] - level * STOREY) < 0.5:
                mat = top_paint
                world_uv = True
                cols = [[0.81, 0.81, 0.81]] * 3
            elif mat in BASE_FLOORS:
                mat = 'dun_floor'
            elif mat == 'black':
                mat = 'dun_floor2'
                cols = [[0.0, 0.0, 0.0]] * 3
            if mat == ROCK_TOP:
                mat = 'dun_floor2'
            out.append({'m': mat, 'p': [[p[0], p[1], p[2] + o * STOREY + lift] for p in t['p']], 'uv': uv, 'c': cols, 'w': world_uv})
        return out

    def tile_pieces(self):
        tiles = {}
        self.stamped = set()
        for r in range(self.h):
            for c in range(self.w):
                tiles[(c, r)] = self.resolve(c, r)
        for r in range(self.h):
            for c in range(self.w):
                if self.grid[r][c] != 'X':
                    continue
                front = None
                for f, name in FRONT_TO_DOOR.items():
                    if self.at(c + f[0], r + f[1]) == '.':
                        front = (f, name)
                        break
                if front is None:
                    self.warnings.append('exit at %d,%d has no floor in front of it' % (c, r))
                    continue
                (fx, fy), name = front
                base = self.L[r + fy][c + fx]
                stamp = KIT['doors'][name]
                for cell in stamp['cells']:
                    depth = cell['dy'] if fx == 0 else cell['dx']
                    depth_sign = fy if fx == 0 else fx
                    want = base + (0 if depth * depth_sign > 0 else (1 if depth == 0 else 2))
                    pos = (c + cell['dx'], r + cell['dy'])
                    if not self.inside(*pos) or self.L[pos[1]][pos[0]] != want:
                        self.warnings.append('exit at %d,%d needs a straight wall 3 tiles wide with floor in front' % (c, r))
                    own = self.inside(*pos) and self.grid[pos[1]][pos[0]] == '.' and self.L[pos[1]][pos[0]] == base and pos not in self.stamped
                    tris = [t for t in tiles[pos] if max(p[2] for p in t['p']) < base * STOREY + 1.0] if own else []
                    for t in cell['tris']:
                        mat, uv, world = t['m'], t['uv'], False
                        if (mat in BASE_FLOORS or mat == 'dun_ent2') and max(p[2] for p in t['p']) < 1.0 and own:
                            continue
                        if (mat in BASE_FLOORS or mat == 'dun_ent2') and max(p[2] for p in t['p']) < 1.0 and self.inside(*pos):
                            mat, world = self.paint_at(pos[0], pos[1], base), True
                        elif mat == 'black':
                            continue
                        tris.append({'m': mat, 'p': [[p[0], p[1], p[2] + base * STOREY] for p in t['p']], 'uv': uv, 'c': t['c'], 'w': world})
                    tiles[pos] = tris
                    self.stamped.add(pos)
                self.exits.append({'tile': [c, r], 'facing': name, 'arrive': [c + fx, r + fy], 'step_back': STEP_BACK[name], 'level': base})
        self.add_rims(tiles)
        return tiles

    def rim_texture(self, tris):
        for t in tris:
            if max(p[2] for p in t['p']) - min(p[2] for p in t['p']) > 0.01:
                continue
            if t['m'] in RIM_FLOORS:
                return RIM_FLOORS[t['m']]
            if t['m'] == 'dun_floor' and self.walls in RIM_WALLS:
                return RIM_WALLS[self.walls]
        return None

    def lower(self, c, r, level):
        return self.inside(c, r) and self.grid[r][c] != 'X' and self.L[r][c] < level

    def higher(self, c, r, level):
        if not self.inside(c, r):
            return True
        return self.grid[r][c] != 'X' and (self.grid[r][c] == '#' or self.L[r][c] > level)

    def add_rims(self, tiles):
        flat = {}
        for key, tris in tiles.items():
            zs = [p[2] for t in tris for p in t['p']]
            if zs and max(zs) - min(zs) < 0.01:
                flat[key] = zs[0]
        for (c, r), tris in tiles.items():
            top = self.grid[r][c] == '#' and self.walls in WALL_EDGES and (c, r) in flat and bool(self.paint[r][c])
            if (c, r) in self.stamped or (self.grid[r][c] != '.' and not top) or (self.slope[r][c] and not top) or not tris:
                continue
            wall_tex = None if top else self.rim_texture(tris)
            own = self.paint[r][c]
            level = self.L[r][c]
            if top:
                source = lambda a, b, h=flat[(c, r)]: self.inside(a, b) and self.grid[b][a] != 'X' and not ((a, b) in flat and abs(flat[(a, b)] - h) < 0.5)
            else:
                source = lambda a, b, level=level: self.higher(a, b, level)
            z = min(p[2] for t in tris for p in t['p']) + RIM_LIFT
            col = tris[0]['c'][0]
            gx, gy = c * B.T, (self.h - r - 1) * B.T
            sides = {}
            patch_of = {}
            for side, (dx, dy) in (('W', (-1, 0)), ('E', (1, 0)), ('N', (0, -1)), ('S', (0, 1))):
                nc, nr = c + dx, r + dy
                inside = self.inside(nc, nr)
                if wall_tex and not (inside and self.grid[nr][nc] != '#' and not self.L[nr][nc] > level) \
                        and not (inside and self.grid[nr][nc] == 'X'):
                    sides[side] = wall_tex
                elif inside and self.grid[nr][nc] == '.' and self.L[nr][nc] == level and not self.slope[nr][nc] \
                        and self.paint[nr][nc] in PATCH_EDGES and own != self.paint[nr][nc]:
                    sides[side] = PATCH_EDGES[self.paint[nr][nc]]
                    patch_of[side] = self.paint[nr][nc]
                elif self.walls in WALL_EDGES and own != WALL_EDGES[self.walls] and source(nc, nr):
                    sides[side] = PATCH_EDGES[WALL_EDGES[self.walls]]
                    patch_of[side] = WALL_EDGES[self.walls]
            T_ = B.T
            inner = [(a, b) for a, b in (('W', 'S'), ('W', 'N'), ('E', 'S'), ('E', 'N'))
                     if a in patch_of and patch_of.get(b) == patch_of[a] and patch_of[a] in PATCH_INNER]
            cut = lambda s, t: any(s in pair and t in pair for pair in inner)
            for side, tex in sides.items():
                W = RIM_WIDTHS.get(tex, RIM_WIDTH)
                if side in ('W', 'E'):
                    lo, hi = (W if cut(side, 'S') else 0), (T_ - W if cut(side, 'N') else T_)
                    x0, x1 = (0, W) if side == 'W' else (T_ - W, T_)
                    quad = [(x0, lo), (x1, lo), (x1, hi), (x0, hi)]
                else:
                    lo, hi = (W if cut(side, 'W') else 0), (T_ - W if cut(side, 'E') else T_)
                    y0, y1 = (T_ - W, T_) if side == 'N' else (0, W)
                    quad = [(lo, y0), (hi, y0), (hi, y1), (lo, y1)]
                if side == 'W':
                    uv = lambda x, y: (inset(x / W), (gy + y) / RIM_LENGTH)
                elif side == 'E':
                    uv = lambda x, y: (inset((T_ - x) / W), (gy + y) / RIM_LENGTH)
                elif side == 'N':
                    uv = lambda x, y: (inset((T_ - y) / W), (gx + x) / RIM_LENGTH)
                else:
                    uv = lambda x, y: (inset(y / W), (gx + x) / RIM_LENGTH)
                for a, b, d in ((0, 1, 2), (0, 2, 3)):
                    pts = [quad[a], quad[b], quad[d]]
                    tris.append({'m': tex, 'p': [[x, y, z] for x, y in pts], 'uv': [list(uv(x, y)) for x, y in pts],
                                 'c': [list(col)] * 3, 'w': False})
            for a, b in inner:
                cx = 0.0 if a == 'W' else T_
                cy = 0.0 if b == 'S' else T_
                xs = (0.0, 8.0) if a == 'W' else (T_ - 8.0, T_)
                ys = (0.0, 8.0) if b == 'S' else (T_ - 8.0, T_)
                quad = [(xs[0], ys[0]), (xs[1], ys[0]), (xs[1], ys[1]), (xs[0], ys[1])]
                iuv = lambda x, y, cx=cx, cy=cy: (inset(abs(x - cx) / 8.0), inset(1.0 - abs(y - cy) / 8.0))
                for i0, i1, i2 in ((0, 1, 2), (0, 2, 3)):
                    pts = [quad[i0], quad[i1], quad[i2]]
                    tris.append({'m': PATCH_INNER[patch_of[a]], 'p': [[x, y, z] for x, y in pts], 'uv': [list(iuv(x, y)) for x, y in pts],
                                 'c': [list(col)] * 3, 'w': False})
            wall_patch = WALL_EDGES.get(self.walls)
            for dx, dy in ((1, 1), (-1, 1), (1, -1), (-1, -1)):
                nc, nr = c + dx, r + dy
                if wall_patch and source(nc, nr):
                    patch = wall_patch
                elif not self.inside(nc, nr) or self.grid[nr][nc] != '.' or self.L[nr][nc] != level or self.slope[nr][nc]:
                    continue
                else:
                    patch = self.paint[nr][nc]
                if patch not in PATCH_CORNERS or own == patch:
                    continue
                if any((self.inside(a, b) and self.paint[b][a] == patch) or (patch == wall_patch and source(a, b))
                       for a, b in ((nc, r), (c, nr))):
                    continue
                xs = (8.0, 16.0) if dx > 0 else (0.0, 8.0)
                ys = (0.0, 8.0) if dy > 0 else (8.0, 16.0)
                quad = [(xs[0], ys[0]), (xs[1], ys[0]), (xs[1], ys[1]), (xs[0], ys[1])]
                cuv = lambda x, y, dx=dx, dy=dy: (inset(((16 - x) if dx > 0 else x) / 8.0), inset(1.0 - (y if dy > 0 else (16 - y)) / 8.0))
                for a, b, d in ((0, 1, 2), (0, 2, 3)):
                    pts = [quad[a], quad[b], quad[d]]
                    tris.append({'m': PATCH_CORNERS[patch], 'p': [[x, y, z] for x, y in pts], 'uv': [list(cuv(x, y)) for x, y in pts],
                                 'c': [list(col)] * 3, 'w': False})

    def material_paths(self, used):
        walls = os.path.join(TEX_DIR, 'walls_' + self.walls)
        paths = {}
        for n in used:
            if n in WALL_TEXTURES:
                paths[n] = os.path.join(walls, n + '.png')
            elif n in DOOR_TEXTURES:
                paths[n] = os.path.join(B.ASSETS, n + '.png')
            elif os.path.exists(os.path.join(TEX_DIR, 'floors', n + '.png')):
                paths[n] = os.path.join(TEX_DIR, 'floors', n + '.png')
            elif os.path.exists(os.path.join(TEX_DIR, 'decals', n + '.png')):
                paths[n] = os.path.join(TEX_DIR, 'decals', n + '.png')
            else:
                paths[n] = os.path.join(OBJ_DIR, 'tex', n + '.png')
        return paths

    def groups(self, tiles):
        keys = {}
        for (c, r), tris in tiles.items():
            if (c, r) in self.stamped or not tris:
                continue
            shape = tuple((t['m'], t['w'], tuple(tuple(round(v, 2) for v in p) for p in t['p']),
                           tuple(round(u, 3) for uv in t['uv'] for u in uv) if not t['w'] else (),
                           tuple(round(v, 2) for col in t['c'] for v in col)) for t in tris)
            flat = max(p[2] for t in tris for p in t['p']) - min(p[2] for t in tris for p in t['p']) < 0.01
            plain = plain_floor(tris)
            if plain:
                keys[(c, r)] = (plain, True, True)
            else:
                keys[(c, r)] = (hash(shape), invariant(tris, 0) and not flat, invariant(tris, 1) and not flat)
        done = set()
        out = []
        for my in range(self.h // 32):
            for mx in range(self.w // 32):
                for r in range(my * 32, my * 32 + 32):
                    for c in range(mx * 32, mx * 32 + 32):
                        if (c, r) in done or not tiles.get((c, r)):
                            continue
                        key = keys.get((c, r))
                        nx = ny = 1
                        if key and key[1]:
                            while c + nx < mx * 32 + 32 and keys.get((c + nx, r)) == key and (c + nx, r) not in done:
                                nx += 1
                        if key and key[2]:
                            while r + ny < my * 32 + 32 and all(keys.get((c + k, r + ny)) == key and (c + k, r + ny) not in done for k in range(nx)):
                                ny += 1
                        if key and isinstance(key[0], tuple) and nx * ny <= nx + ny:
                            nx = ny = 1
                        for k in range(nx):
                            for j in range(ny):
                                done.add((c + k, r + j))
                        if key and isinstance(key[0], tuple) and (nx > 1 or ny > 1):
                            out.append((c, r, nx, ny, fan(key[0], nx, ny)))
                        else:
                            out.append((c, r, nx, ny, stretch(stretch(tiles[(c, r)], 0, nx), 1, ny)))
        return out

    def build(self):
        tiles = self.tile_pieces()
        used = set(WALL_TEXTURES) | set(DOOR_TEXTURES)
        for tris in tiles.values():
            for t in tris:
                t['m'] = ALIASES.get(t['m'], t['m'])
                used.add(t['m'])
        for o in self.objects:
            mesh = object_mesh(o['key'])
            if mesh is None:
                self.warnings.append('object %s at %d,%d is not in the catalogue' % (o['key'], o['x'], o['z']))
                continue
            used.update(g['tex'] for g in mesh['groups'] if g['tex'])
        paths = self.material_paths(used)
        sizes = {n: B.read_png(p)[:2] for n, p in paths.items()}
        maps = {}
        unwelded = {}
        for c, r, nx, ny, tris in self.groups(tiles):
            mx, my = c // 32, r // 32
            lc, lr = c % 32, r % 32
            x0 = -B.HALF + lc * B.T
            y0 = B.HALF - (lr + ny) * B.T
            gx0 = c * B.T
            gy0 = (self.h - r - ny) * B.T
            holder = maps.setdefault((mx, my), Faces('%s_%d_%d' % (self.name, mx, my)))
            for t in tris:
                mat = t['m']
                pts = [(x0 + p[0], y0 + p[1], FLOOR_LEVEL + p[2]) for p in t['p']]
                uvs = [tuple(u) for u in t['uv']]
                if t['w']:
                    w, h = [v * WORLD_SCALE.get(mat, 1.0) for v in sizes[mat]]
                    uvs = [((gx0 + p[0]) / w, (gy0 + p[1]) / h) for p in t['p']]
                su = math.floor(min(u[0] for u in uvs))
                sv = math.floor(min(u[1] for u in uvs))
                cols = [[1.0, 1.0, 1.0]] * len(t['c']) if mat in GLOWING else t['c']
                if mat.startswith('dun_wall') and self.wall_shade != 1.0:
                    cols = [[1.0 - (1.0 - v) * self.wall_shade for v in c] for c in cols]
                face = (mat, pts, [(u[0] - su, u[1] - sv) for u in uvs], [tuple(c[k] * self.mult[k] for k in range(3)) for c in cols])
                if t.get('sunk'):
                    unwelded.setdefault(id(holder), []).append(face)
                else:
                    holder.faces.append(face)
        for my in range(self.h // 32):
            for mx in range(self.w // 32):
                maps.setdefault((mx, my), Faces('%s_%d_%d' % (self.name, mx, my)))
        for holder in maps.values():
            holder.faces = weld_faces(holder.faces, WELD_ONLY) + unwelded.get(id(holder), [])
        for o in self.objects:
            mesh = object_mesh(o['key'])
            if mesh is None:
                continue
            w, h = footprint(o)
            mx, my = min(self.w // 32 - 1, (o['x'] + w // 2) // 32), min(self.h // 32 - 1, (o['z'] + h // 2) // 32)
            cx = -B.HALF + (o['x'] - mx * 32 + w / 2.0) * B.T
            cy = B.HALF - (o['z'] - my * 32 + h / 2.0) * B.T
            cz = FLOOR_LEVEL + self.L[o['z']][o['x']] * STOREY
            if self.grid[o['z']][o['x']] == '~':
                cz -= WATER_SURFACE
            ca, sa = [(1, 0), (0, 1), (-1, 0), (0, -1)][o.get('rot', 0) % 4]
            holder = maps[(mx, my)]
            for g in mesh['groups']:
                mat = g['tex'] or 'dun_floor2'
                pos, uv, col = g['pos'], g['uv'], g['col']
                for i in range(0, len(pos) // 3, 3):
                    pts, uvs, cols = [], [], []
                    for k in range(i, i + 3):
                        x, y, z = pos[3 * k:3 * k + 3]
                        pts.append((cx + x * ca - y * sa, cy + x * sa + y * ca, cz + z))
                        uvs.append((uv[2 * k], uv[2 * k + 1]))
                        cols.append(tuple(col[3 * k + j] * self.mult[j] for j in range(3)))
                    su = math.floor(min(u[0] for u in uvs))
                    sv = math.floor(min(u[1] for u in uvs))
                    holder.faces.append((mat, pts, [(u[0] - su, u[1] - sv) for u in uvs], cols))
        return maps, paths

    def blocked(self):
        out = set()
        for o in self.objects:
            mesh = object_mesh(o['key'])
            if mesh is None or mesh.get('walkable'):
                continue
            w, h = footprint(o)
            for dx in range(w):
                for dy in range(h):
                    out.add((o['x'] + dx, o['z'] + dy))
        return out

    def walk_levels(self, mx, my):
        exits = {tuple(e['tile']): e['level'] for e in self.exits}
        out = {}
        for lr in range(32):
            for lc in range(32):
                c, r = mx * 32 + lc, my * 32 + lr
                if (c, r) in exits:
                    out[(lc, lr)] = FLOOR_LEVEL + exits[(c, r)] * STOREY
                elif self.grid[r][c] == '.' and not self.slope[r][c]:
                    out[(lc, lr)] = FLOOR_LEVEL + self.L[r][c] * STOREY
                elif self.surfable(c, r):
                    out[(lc, lr)] = FLOOR_LEVEL + self.L[r][c] * STOREY - WATER_SURFACE
        return out

    def surfable(self, c, r):
        if self.grid[r][c] != '~' or self.slope[r][c] or self.water_sig(c, r) is None:
            return False
        return self.nearest_paint(c, r, '~') not in NOT_SURFABLE

    def collision(self, mx, my):
        blocked = self.blocked()
        out = bytearray()
        for lr in range(32):
            for lc in range(32):
                c, r = mx * 32 + lc, my * 32 + lr
                ch = self.grid[r][c]
                walk = (ch == 'X' or (ch == '.' and not self.slope[r][c])) and (c, r) not in blocked
                if walk:
                    out += struct.pack('<H', COLL_FLOOR)
                elif (c, r) not in blocked and self.surfable(c, r):
                    out += struct.pack('<H', COLL_WATER)
                else:
                    out += struct.pack('<H', COLL_BLOCK)
        return bytes(out)


def level_bdhc(levels):
    if not levels or len(set(levels.values())) == 1:
        return flat_bdhc(next(iter(levels.values())) if levels else FLOOR_LEVEL)
    rects = []
    done = set()
    for r in range(32):
        for c in range(32):
            if (c, r) in done or (c, r) not in levels:
                continue
            lv = levels[(c, r)]
            w = 1
            while (c + w, r) in levels and levels[(c + w, r)] == lv and (c + w, r) not in done:
                w += 1
            h = 1
            while all((c + k, r + h) in levels and levels[(c + k, r + h)] == lv and (c + k, r + h) not in done for k in range(w)):
                h += 1
            for k in range(w):
                for j in range(h):
                    done.add((c + k, r + j))
            rects.append((c, r, w, h, lv))
    points, consts, plates = [], [], []
    for c, r, w, h, lv in rects:
        p0 = len(points)
        points.append((-B.HALF + c * B.T, -B.HALF + r * B.T))
        points.append((-B.HALF + (c + w) * B.T, -B.HALF + (r + h) * B.T))
        height = -lv
        if height not in consts:
            consts.append(height)
        plates.append((p0, p0 + 1, 0, consts.index(height)))
    bounds = sorted(set(v for c, r, w, h, lv in rects for v in (-B.HALF + r * B.T, -B.HALF + (r + h) * B.T)))
    strips, access = [], []
    for i in range(1, len(bounds)):
        lo, hi = bounds[i - 1], bounds[i]
        members = [k for k, (c, r, w, h, lv) in enumerate(rects) if -B.HALF + r * B.T <= hi and -B.HALF + (r + h) * B.T >= lo]
        strips.append((hi, len(members), len(access)))
        access += members
    out = bytearray(b'BDHC')
    out += struct.pack('<6H', len(points), 1, len(consts), len(plates), len(strips), len(access))
    for x, z in points:
        out += struct.pack('<2i', int(x * 4096), int(z * 4096))
    out += struct.pack('<3i', 0, 4096, 0)
    for k in consts:
        out += struct.pack('<i', int(k * 4096))
    for p in plates:
        out += struct.pack('<4H', *p)
    for hi, n, start in strips:
        out += struct.pack('<iHH', int(hi * 4096), n, start)
    for a in access:
        out += struct.pack('<H', a)
    return bytes(out)


def flat_bdhc(height):
    data = bytearray(open(os.path.join(B.ASSETS, 'reference.bdhc'), 'rb').read())
    pc, nc, cc = struct.unpack_from('<3H', data, 4)
    struct.pack_into('<i', data, 16 + 8 * pc + 12 * nc, -int(height * 4096))
    return bytes(data)


def convert(conv, imd, out, flag):
    if os.path.exists(out):
        os.remove(out)
    run = subprocess.run([conv, os.path.abspath(imd), flag, '-o', os.path.abspath(out)],
                         cwd=os.path.dirname(conv), capture_output=True, text=True)
    if not os.path.exists(out):
        print(run.stdout)
        print(run.stderr)
        return None
    return open(out, 'rb').read()


def texture_set_imd(paths, title):
    holder = Faces(title)
    names = sorted(paths)
    for i, n in enumerate(names):
        x = i * 0.1
        holder.faces.append((n, [(x, 0.0, 0.0), (x + 0.05, 0.0, 0.0), (x, 0.05, 0.0)],
                             [(0.0, 0.0), (1.0, 0.0), (0.0, 1.0)], [(1.0, 1.0, 1.0)] * 3))
    return holder, [(n, n, 0, 0) for n in names]


def write_texture_set(conv, paths, base):
    holder, mats = texture_set_imd(paths, os.path.basename(base))
    B.write_imd(holder, base + '.imd', mats, paths)
    return convert(conv, base + '.imd', base + '.nsbtx', '-etex')


def build(path, out_dir=None):
    data = json.load(open(path))
    hide = Hideaway(data)
    out_dir = out_dir or os.path.join(ROOT, 'build', 'hideaways', hide.name)
    os.makedirs(out_dir, exist_ok=True)
    maps, paths = hide.build()
    paths = {OUTPUT_NAMES.get(n, n): p for n, p in paths.items()}
    for holder in maps.values():
        holder.faces = [(OUTPUT_NAMES.get(f[0], f[0]),) + tuple(f[1:]) for f in holder.faces]
    conv = B.find_converter()
    if not conv:
        print('g3dcvtr.exe not found; set G3DCVTR to its path')
        return 1
    materials = [(n, n, 0, 0) for n in sorted(paths)]

    info = {'name': hide.name, 'biome': data['biome'], 'size': [hide.w // 32, hide.h // 32], 'maps': [], 'exits': hide.exits,
            'textures': sorted(paths), 'objects': len(hide.objects)}
    for (mx, my), holder in sorted(maps.items(), key=lambda kv: (kv[0][1], kv[0][0])):
        base = os.path.join(out_dir, holder.name)
        if not holder.faces:
            holder.faces.append(('dun_floor2', [(0.0, 0.0, 0.0), (0.01, 0.0, 0.0), (0.0, 0.01, 0.0)],
                                 [(0.0, 0.0), (1.0, 0.0), (0.0, 1.0)], [(0.0, 0.0, 0.0)] * 3))
        tris = B.write_imd(holder, base + '.imd', materials, paths)
        model = convert(conv, base + '.imd', base + '.nsbmd', '-emdl')
        if model is None:
            return 1
        if len(model) > MODEL_LIMIT:
            print('error: %s is %d bytes; the game only has room for %d per map. Simplify this part of the hideaway.' % (holder.name, len(model), MODEL_LIMIT))
            return 1
        perm = hide.collision(mx, my)
        bdhc = level_bdhc(hide.walk_levels(mx, my))
        blob = struct.pack('<4I', len(perm), 0, len(model), len(bdhc)) + perm + model + bdhc
        open(base + '_map_data.bin', 'wb').write(blob)
        info['maps'].append({'x': mx, 'y': my, 'file': os.path.basename(base) + '_map_data.bin', 'triangles': tris, 'bytes': len(blob)})
    if write_texture_set(conv, paths, os.path.join(out_dir, hide.name + '_textures')) is None:
        return 1
    info['texture_set'] = hide.name + '_textures.nsbtx'
    info['texture_paths'] = {n: os.path.relpath(p, B.ASSETS) for n, p in paths.items()}
    info['missing_shapes'] = hide.missing
    info['warnings'] = hide.warnings
    json.dump(info, open(os.path.join(out_dir, hide.name + '_info.json'), 'w'), indent=2)
    print('built %s (%s): %d map(s), %d exit(s)' % (hide.name, hide.biome['label'], len(info['maps']), len(hide.exits)))
    for m in info['maps']:
        print('  %s: %d triangles, %d bytes' % (m['file'], m['triangles'], m['bytes']))
    if hide.missing:
        print('  %d tile shape(s) had no exact cave match and used the closest one' % sum(hide.missing.values()))
    for w in hide.warnings:
        print('  warning: ' + w)
    return 0


def main():
    if len(sys.argv) < 2:
        print('usage: build_hideaway.py hideaway.json [output_dir]')
        return 1
    return build(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None)


if __name__ == '__main__':
    sys.exit(main())
