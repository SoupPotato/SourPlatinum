import base64
import io
import json
import os
import struct

from PIL import Image

R = '/mnt/c/cygwin/home/Matt/SourPlatinum/'
ASSETS = R + 'sourplatinum/tools/underground_block_editor_assets/'
matrix = json.load(open(R + 'res/field/matrices/map_matrix_002.json'))
import re
STUB = int(re.search(r'^STUB = (\d+)', open(R + 'sourplatinum/tools/import_underground_layout.py').read(), re.M).group(1))
manifest = json.load(open(ASSETS + 'imported_layout.json')) if os.path.exists(ASSETS + 'imported_layout.json') else {}
layout = manifest.get('layout')
if layout:
    grid = layout['maps']
    links = layout.get('hideaway_links', {})
else:
    grid = matrix['maps']
    links = {}
ids = sorted({int(c.split('_')[1]) for row in grid for c in row if c.startswith('MAP_')} | {649})
ids = [i for i in ids if os.path.exists(R + 'res/field/maps/data/map_data_%03d.bin' % i)]
rooms = {}
if os.path.exists(ASSETS + 'installed_hideaways.json'):
    for name, h in json.load(open(ASSETS + 'installed_hideaways.json'))['hideaways'].items():
        rooms[name] = {'header': h.get('header'), 'biome': h.get('biome'),
                       'exits': sorted({e['facing'] for e in h.get('exits', [])}, key='NESW'.index)}
FRONT_TO_DOOR = {(0, 1): 'N', (0, -1): 'S', (1, 0): 'W', (-1, 0): 'E'}
for fn in sorted(os.listdir(ASSETS + 'hideaways')) if os.path.isdir(ASSETS + 'hideaways') else []:
    if not fn.endswith('.json'):
        continue
    data = json.load(open(ASSETS + 'hideaways/' + fn))
    name = data.get('name') or fn[:-5]
    if name in rooms:
        continue
    tiles = data['tiles']
    exits = set()
    for r, row in enumerate(tiles):
        for c, ch in enumerate(row):
            if ch != 'X':
                continue
            for (fx, fy), facing in FRONT_TO_DOOR.items():
                if 0 <= r + fy < len(tiles) and 0 <= c + fx < len(row) and tiles[r + fy][c + fx] == '.':
                    exits.add(facing)
                    break
    header = (data.get('header') or '').strip().upper() or re.sub(r'[^A-Z0-9]+', '_', name.upper()).strip('_')
    if not header.startswith('MAP_HEADER_'):
        header = 'MAP_HEADER_GRAND_UNDERGROUND_' + header
    rooms[name] = {'header': header, 'biome': data.get('biome'), 'exits': sorted(exits, key='NESW'.index), 'installed': False}

SMALL_ICON_AT = {'grassland': (10, 26), 'dazzling': (34, 26), 'fountainspring': (58, 26), 'rocky': (10, 49), 'swampy': (34, 49),
                 'icy': (58, 49), 'whiteout': (10, 72), 'volcanic': (34, 72), 'spacious': (58, 72), 'riverbank': (10, 100),
                 'sandsear': (34, 100)}
BIG_ICON_AT = {'grassland': (93, 6), 'dazzling': (129, 6), 'riverbank': (166, 6), 'rocky': (93, 41), 'swampy': (129, 41),
               'icy': (166, 41), 'spacious': (93, 76)}


def crop_icon(img, x, y, size):
    out = io.BytesIO()
    img.crop((x, y, x + size, y + size)).save(out, 'PNG')
    return 'data:image/png;base64,' + base64.b64encode(out.getvalue()).decode()


room_icons = {'small': {}, 'big': {}}
icon_sheet = ASSETS.replace('underground_block_editor_assets', 'underground_layout_editor_assets') + 'hideaway_room_icons.png'
if os.path.exists(icon_sheet):
    sheet_icons = Image.open(icon_sheet).convert('RGBA')
    for biome, (x, y) in SMALL_ICON_AT.items():
        room_icons['small'][biome] = crop_icon(sheet_icons, x, y, 16)
    for biome, (x, y) in BIG_ICON_AT.items():
        room_icons['big'][biome] = crop_icon(sheet_icons, x, y, 32)
typhlo = icon_sheet.replace('hideaway_room_icons.png', 'hideaway_icon_typhlo.png')
if os.path.exists(typhlo):
    room_icons['big']['sandsear'] = crop_icon(Image.open(typhlo).convert('RGBA'), 0, 0, 32)

pieces = {}
for mid in ids:
    d = open(R + 'res/field/maps/data/map_data_%03d.bin' % mid, 'rb').read()
    p = d[16:16 + struct.unpack_from('<I', d, 0)[0]]
    bits = ''.join('1' if struct.unpack_from('<H', p, 2 * i)[0] & 0x8000 else '0' for i in range(1024))
    pieces[mid] = ''.join('%x' % int(bits[i:i + 4], 2) for i in range(0, 1024, 4))

entrances = []
OLD_WALL = (58, 40, 30)
NEW_WALL = (26, 23, 43)


def recolour(img):
    img = img.convert('RGBA')
    px = img.load()
    for y in range(img.size[1]):
        for x in range(img.size[0]):
            if px[x, y][:3] == OLD_WALL:
                px[x, y] = NEW_WALL + (px[x, y][3],)
    out = io.BytesIO()
    img.save(out, 'PNG')
    return base64.b64encode(out.getvalue()).decode()


small_icon = recolour(Image.open(R + 'sourplatinum/tools/underground_layout_editor_assets/small_hideaway_icon.png'))
sheet = Image.open(R + 'sourplatinum/tools/underground_layout_editor_assets/dual_tunnel_tiles.png').convert('RGB')
FLOOR = (214, 186, 140)
variants = {
    653: (55, 95), 654: (93, 95), 656: (143, 95), 657: (182, 95), 662: (228, 95), 663: (267, 95), 659: (318, 95),
    652: (55, 133), 651: (93, 133), 655: (143, 133), 658: (182, 133), 661: (228, 133), 664: (267, 133), 660: (318, 133),
}
h_tiles = {}
h_centers = {}
for mid, (sx, sy) in variants.items():
    bits = ''.join('0' if sheet.getpixel((sx + i % 32, sy + i // 32)) == FLOOR else '1' for i in range(1024))
    pieces[1000 + mid] = ''.join('%x' % int(bits[i:i + 4], 2) for i in range(0, 1024, 4))
    block = R + 'sourplatinum/tools/underground_block_editor_assets/blocks/block_%d_H.json' % mid
    if os.path.exists(block):
        h_tiles[1000 + mid] = ''.join(json.load(open(block))['tiles'])
        rows = json.load(open(block))['tiles']
        xs, zs = [], []
        for z in range(32):
            for x in range(32):
                if rows[z][x] != 'D':
                    continue
                for (dx, dz) in ((0, -1), (0, 1), (-1, 0), (1, 0)):
                    if 0 <= x + dx < 32 and 0 <= z + dz < 32 and rows[z + dz][x + dx] == '.':
                        if dz:
                            xs.append(x)
                            zs.append(z + 8 * -dz)
                        else:
                            zs.append(z)
                            xs.append(x + 8 * -dx)
                        break
        if xs:
            h_centers[1000 + mid] = [sum(xs) / len(xs), sum(zs) / len(zs)]
icon = recolour(sheet.crop((9, 114, 41, 146)))

html = r'''<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Underground Layout Editor</title>
<style>
:root {
  --bg: #1d1b1a;
  --panel: #2a2725;
  --text: #ece6df;
  --muted: #a99f95;
  --accent: #e0a458;
  --bad: #e5484d;
  --ok: #46a758;
  --line: #3d3835;
}
* { box-sizing: border-box; }
body { margin: 0; background: var(--bg); color: var(--text); font: 14px/1.4 system-ui, sans-serif; }
header { padding: 12px 16px; border-bottom: 1px solid var(--line); display: flex; flex-wrap: wrap; gap: 8px; align-items: center; }
header h1 { font-size: 16px; margin: 0 12px 0 0; }
#selected { display: flex; align-items: center; gap: 8px; margin-left: auto; color: var(--muted); }
#selected canvas { image-rendering: pixelated; width: 40px; height: 40px; border: 2px solid var(--accent); border-radius: 4px; }
#selected b { color: var(--text); }
button, label.btn { background: var(--panel); color: var(--text); border: 1px solid var(--line); border-radius: 6px; padding: 6px 10px; cursor: pointer; font: inherit; }
button:hover, label.btn:hover { border-color: var(--accent); }
button.on { border-color: var(--accent); color: var(--accent); }
select { background: var(--panel); color: var(--text); border: 1px solid var(--line); border-radius: 6px; padding: 4px 6px; font: inherit; }
#links { background: var(--panel); padding: 10px; border-radius: 8px; }
#links h2 { font-size: 13px; margin: 0 0 8px; color: var(--muted); text-transform: uppercase; letter-spacing: .04em; }
#links .row { display: flex; gap: 8px; align-items: center; margin: 6px 0; }
#links .row span { min-width: 110px; color: var(--muted); }
#links .warn { color: var(--bad); }
main { display: flex; gap: 16px; padding: 16px; align-items: flex-start; flex-wrap: wrap; }
#palette { display: grid; grid-template-columns: repeat(5, 74px); gap: 8px; background: var(--panel); padding: 10px; border-radius: 8px; }
.piece { display: flex; flex-direction: column; align-items: center; gap: 2px; padding: 4px; border-radius: 6px; border: 2px solid transparent; cursor: pointer; }
.piece.sel { border-color: var(--accent); }
.piece canvas { image-rendering: pixelated; width: 64px; height: 64px; }
.piece span { font-size: 12px; color: var(--muted); }
#side { display: flex; flex-direction: column; gap: 12px; width: 420px; }
#info { background: var(--panel); padding: 10px; border-radius: 8px; color: var(--muted); }
#info b { color: var(--text); }
#grid { image-rendering: pixelated; cursor: crosshair; background: #000; max-width: 100%; }
#status { min-height: 1.4em; }
.bad { color: var(--bad); }
.ok { color: var(--ok); }
</style>
</head>
<body>
<header>
  <h1>Underground Layout Editor</h1>
  <button id="modePlace" class="on">Place pieces</button>
  <button id="modeEntrance" hidden>Wall entrances</button>
  <button id="modeLinks">Hideaway links</button>
  <button id="toggleLock" class="on">Lock secret base area</button>
  <button id="toggleCheck" class="on">Show mismatches</button>
  <button id="undo">Undo</button>
  <button id="reset">Reset to current</button>
  <button id="save">Save layout file</button>
  <label class="btn">Open layout file<input id="open" type="file" accept=".json" hidden></label>
  <div id="selected">Selected: <canvas id="selCanvas" width="32" height="32"></canvas><b id="selName"></b></div>
</header>
<main>
  <canvas id="grid"></canvas>
  <div id="side">
    <div id="palette"></div>
    <div id="links" hidden></div>
    <div id="info">
      <div id="status"></div>
      <p><b>Place pieces:</b> pick a piece from the palette, or right-click a square on the grid to pick up its piece. Then left-click or drag to place it.</p>
      <p>Pieces marked <b>H</b> are tunnel pieces with a small hideaway built in.</p>
      <p><b>Big</b> is a big walk-through hideaway. Tunnels that run into it become its doors.</p>
      <p><b>Mismatches</b> (red edges) are tunnels that run into rock in the next square.</p>
      <p>The top two rows and the left column hold the secret base rooms (block 649).</p>
      <p><b>Hideaway links:</b> click a hideaway square (Big or H) to choose which hideaway room it opens into, and which exit of that room each of its doors connects to. Doors are shown as dots: green when linked, red when they stay shut. Leaving a room through an exit takes you to the door linked to that exit, or back to the door you came in by.</p>
      <p>Save the layout and send me the file to put it in the game.</p>
    </div>
  </div>
</main>
<script>
const PIECES = __PIECES__;
const START = __GRID__;
const START_ENTRANCES = __ENTRANCES__;
const ROOMS = __ROOMS__;
const H_TILES = __H_TILES__;
const H_CENTERS = __H_CENTERS__;
const ROOM_ICONS = __ROOM_ICONS__;
const iconImages = {};
function roomIcon(kind, biome) {
  const src = ROOM_ICONS[kind][biome];
  if (!src) return null;
  if (!iconImages[src]) { iconImages[src] = new Image(); iconImages[src].onload = () => draw(); iconImages[src].src = src; }
  return iconImages[src].complete ? iconImages[src] : null;
}
function drawRoomIcons() {
  ctx.imageSmoothingEnabled = false;
  for (let z = 0; z < N; z++) for (let x = 0; x < N; x++) {
    const id = grid[z][x], link = linkOf(x, z), room = link && ROOMS[link.room];
    if (!isHideawayCell(id) || !room || !room.biome) continue;
    if (id === HIDEAWAY) {
      const img = roomIcon('big', room.biome) || roomIcon('small', room.biome);
      if (img) ctx.drawImage(img, x * T * S, z * T * S, T * S, T * S);
    } else {
      const img = roomIcon('small', room.biome);
      const box = boxOf(id);
      if (!img) continue;
      if (box) ctx.drawImage(img, (x * T + box[0]) * S, (z * T + box[1]) * S, box[2] * S, box[3] * S);
      else {
        const c = H_CENTERS[id] || [T / 2, T / 2];
        ctx.drawImage(img, (x * T + c[0] - 8) * S, (z * T + c[1] - 8) * S, 16 * S, 16 * S);
      }
    }
  }
}
const START_LINKS = __LINKS__;
const BASE_BLOCK = 649, STUB = __STUB__;
const SIDE_NAMES = { N: 'North', S: 'South', W: 'West', E: 'East' };
const OPPOSITE = { N: 'S', S: 'N', W: 'E', E: 'W' };
const DELTA = { N: [0, -1], S: [0, 1], W: [-1, 0], E: [1, 0] };
const HIDEAWAY = -1;
const SMALL = -2;
function label(id) { return id === HIDEAWAY ? 'Big' : id === SMALL ? 'Small' : id >= 1000 ? (id - 1000) + ' H' : String(id); }
function parseCell(v) {
  v = String(v);
  if (v === 'HIDEAWAY') return HIDEAWAY;
  if (v === 'SMALL_HIDEAWAY') return SMALL;
  const n = parseInt(v.replace('MAP_', ''), 10);
  return v.endsWith('_HIDEAWAY') ? 1000 + n : n;
}
const icon = new Image();
icon.src = 'data:image/png;base64,__ICON__';
const smallIcon = new Image();
smallIcon.src = 'data:image/png;base64,__SMALL_ICON__';
const N = 15, T = 32, S = 2;
const WALL = '#1a172b', FLOOR = '#d6ba8c', BASE_TINT = 'rgba(120,110,170,0.35)';

const solid = {};
for (const id in PIECES) {
  const hex = PIECES[id], a = new Uint8Array(1024);
  for (let i = 0; i < 256; i++) {
    const v = parseInt(hex[i], 16);
    for (let b = 0; b < 4; b++) a[i * 4 + b] = (v >> (3 - b)) & 1;
  }
  solid[id] = a;
}
solid[HIDEAWAY] = new Uint8Array(1024).fill(1);

function smallBase() {
  const a = new Uint8Array(1024).fill(1);
  for (let z = 11; z <= 20; z++) for (let x = 11; x <= 20; x++) a[z * T + x] = 0;
  return a;
}
solid[SMALL] = smallBase();

function edgeOpen(id, side, i) {
  if (id === undefined || id === SMALL || id === HIDEAWAY) return false;
  const a = solid[id];
  if (side === 'w') return a[i * T + T - 1] === 0;
  if (side === 'e') return a[i * T] === 0;
  if (side === 'n') return a[(T - 1) * T + i] === 0;
  return a[i] === 0;
}

function cellSolid(x, z) {
  const id = grid[z][x];
  if (id !== SMALL) return solid[id];
  const a = smallBase();
  const w = x > 0 ? grid[z][x - 1] : undefined, e = x < N - 1 ? grid[z][x + 1] : undefined;
  const n = z > 0 ? grid[z - 1][x] : undefined, s = z < N - 1 ? grid[z + 1][x] : undefined;
  for (let i = 0; i < T; i++) {
    if (edgeOpen(w, 'w', i)) for (let k = 0; k <= 15; k++) a[i * T + k] = 0;
    if (edgeOpen(e, 'e', i)) for (let k = 16; k < T; k++) a[i * T + k] = 0;
    if (edgeOpen(n, 'n', i)) for (let k = 0; k <= 15; k++) a[k * T + i] = 0;
    if (edgeOpen(s, 's', i)) for (let k = 16; k < T; k++) a[k * T + i] = 0;
  }
  return a;
}

let grid = START.map(r => r.map(parseCell));
let links = JSON.parse(JSON.stringify(START_LINKS));
let selectedCell = null;

function isHideawayCell(id) { return id === HIDEAWAY || id >= 1000; }
function edgeFloor(a, side, i) {
  if (side === 'N') return a[i] === 0;
  if (side === 'S') return a[(T - 1) * T + i] === 0;
  if (side === 'W') return a[i * T] === 0;
  return a[i * T + T - 1] === 0;
}
function sideTile(arr, side, along, depth) {
  if (along < 0 || along >= T || depth < 0 || depth >= T) return 1;
  const [lx, lz] = side === 'N' ? [along, depth] : side === 'S' ? [along, T - 1 - depth] : side === 'W' ? [depth, along] : [T - 1 - depth, along];
  return arr[lz * T + lx];
}
function wallsOff(arr, side, a, b) {
  if (sideTile(arr, side, a - 1, 0) === 0 || sideTile(arr, side, b + 1, 0) === 0) return false;
  let len = 0;
  while (len < T) {
    let ok = sideTile(arr, side, a - 1, len) !== 0 && sideTile(arr, side, b + 1, len) !== 0;
    for (let k = a; k <= b && ok; k++) ok = sideTile(arr, side, k, len) === 0;
    if (!ok) break;
    len++;
  }
  return len > STUB && len < T ? len : 0;
}
function doorsOf(x, z) {
  const id = grid[z][x];
  if (!isHideawayCell(id)) return [];
  const tiles = H_TILES[id];
  let mine = solid[id];
  const found = [];
  if (tiles) {
    mine = new Uint8Array(1024);
    for (let i = 0; i < 1024; i++) mine[i] = tiles[i] === '.' ? 0 : 1;
    for (let lz = 0; lz < T; lz++) for (let lx = 0; lx < T; lx++) {
      if (tiles[lz * T + lx] !== 'D') continue;
      for (const side of ['N', 'S', 'W', 'E']) {
        const zz = lz + DELTA[side][1], xx = lx + DELTA[side][0];
        if (zz >= 0 && zz < T && xx >= 0 && xx < T && tiles[zz * T + xx] === '.') { found.push({ side, lx, lz }); break; }
      }
    }
  }
  for (const side of ['N', 'S', 'W', 'E']) {
    const nx = x + DELTA[side][0], nz = z + DELTA[side][1];
    if (nx < 0 || nz < 0 || nx >= N || nz >= N || grid[nz][nx] === BASE_BLOCK) continue;
    const nt = H_TILES[grid[nz][nx]];
    let theirs = cellSolid(nx, nz);
    if (nt) {
      theirs = new Uint8Array(1024);
      for (let i = 0; i < 1024; i++) theirs[i] = nt[i] === '.' ? 0 : 1;
    }
    let start = -1;
    for (let i = 0; i <= T; i++) {
      const open = i < T && edgeFloor(theirs, OPPOSITE[side], i) && !edgeFloor(mine, side, i);
      if (open && start < 0) start = i;
      const len = !open && start >= 0 && !isHideawayCell(grid[nz][nx]) ? wallsOff(theirs, OPPOSITE[side], start, i - 1) : 0;
      if (len) {
        const along = Math.floor((start + i - 1) / 2), depth = len - STUB - 1, os = OPPOSITE[side];
        const [nlx, nlz] = os === 'N' ? [along, depth] : os === 'S' ? [along, T - 1 - depth] : os === 'W' ? [depth, along] : [T - 1 - depth, along];
        found.push({ side, lx: nlx + DELTA[side][0] * T, lz: nlz + DELTA[side][1] * T });
        start = -1;
        continue;
      }
      if (!open && start >= 0) {
        const along = Math.floor((start + i - 1) / 2);
        const [lx, lz] = side === 'N' ? [along, STUB] : side === 'S' ? [along, T - 1 - STUB] : side === 'W' ? [STUB, along] : [T - 1 - STUB, along];
        found.push({ side, lx, lz });
        start = -1;
      }
    }
  }
  const out = [];
  for (const side of ['N', 'S', 'W', 'E']) {
    found.filter(d => d.side === side)
      .sort((a, b) => (side === 'N' || side === 'S') ? a.lx - b.lx || a.lz - b.lz : a.lz - b.lz || a.lx - b.lx)
      .forEach((d, lane) => out.push({ key: side + lane, side, lane, tx: x * T + d.lx, tz: z * T + d.lz }));
  }
  return out;
}
function linkOf(x, z) { return links[z + ',' + x] || null; }
function exitFor(link, door) {
  const room = link && ROOMS[link.room];
  if (!room || !room.header || !room.exits.length) return null;
  const want = (link.doors && link.doors[door.key]) || door.side;
  return room.exits.includes(want) ? want : room.exits[0];
}
function renderLinks() {
  const box = document.getElementById('links');
  box.hidden = mode !== 'links';
  if (box.hidden) return;
  if (!selectedCell || !isHideawayCell(grid[selectedCell.z][selectedCell.x])) {
    box.innerHTML = '<h2>Hideaway links</h2><p>Click a Big or H square on the map.</p>';
    return;
  }
  const { x, z } = selectedCell, key = z + ',' + x, link = linkOf(x, z) || { room: '', doors: {} };
  const doors = doorsOf(x, z);
  let html = '<h2>Row ' + z + ', column ' + x + ' &middot; ' + (grid[z][x] === HIDEAWAY ? 'Big hideaway' : 'Small hideaway (' + label(grid[z][x]) + ')') + '</h2>';
  html += '<div class="row"><span>Hideaway room</span><select id="roomSel"><option value="">None (doors stay shut)</option>';
  for (const [name, room] of Object.entries(ROOMS)) {
    html += '<option value="' + name + '"' + (link.room === name ? ' selected' : '') + (room.header ? '' : ' disabled') + '>' + name + (room.header ? (room.installed === false ? ' (not installed yet)' : '') : ' (not in the game yet)') + '</option>';
  }
  html += '</select></div>';
  if (!doors.length) html += '<p class="warn">No tunnels run into this square, so it has no doors.</p>';
  const room = ROOMS[link.room];
  for (const d of doors) {
    html += '<div class="row"><span>' + SIDE_NAMES[d.side] + ' door' + (doors.filter(o => o.side === d.side).length > 1 ? ' ' + (d.lane + 1) : '') + '</span>';
    if (!room || !room.header) { html += '<em>shut</em></div>'; continue; }
    const cur = exitFor(link, d);
    html += '<select data-door="' + d.key + '">' + room.exits.map(e => '<option value="' + e + '"' + (e === cur ? ' selected' : '') + '>' + SIDE_NAMES[e] + ' exit</option>').join('') + '</select>';
    if (!room.exits.includes(d.side) && !(link.doors && link.doors[d.key])) html += ' <span class="warn">no ' + SIDE_NAMES[d.side].toLowerCase() + ' exit</span>';
    html += '</div>';
  }
  box.innerHTML = html;
  document.getElementById('roomSel').onchange = ev => {
    snapshot();
    if (ev.target.value) links[key] = { room: ev.target.value, doors: (links[key] && links[key].doors) || {} };
    else delete links[key];
    renderLinks(); draw();
  };
  box.querySelectorAll('select[data-door]').forEach(sel => sel.onchange = () => {
    snapshot();
    links[key].doors = links[key].doors || {};
    links[key].doors[sel.dataset.door] = sel.value;
    renderLinks(); draw();
  });
}
let entrances = START_ENTRANCES.map(e => e.slice());
let current = 650, mode = 'place', locked = true, check = true;
const history = [];

const cv = document.getElementById('grid');
cv.width = N * T * S; cv.height = N * T * S;
const ctx = cv.getContext('2d');

function isBaseCell(x, z) { return z < 2 || x === 0; }

function tileSolid(tx, tz) {
  if (tx < 0 || tz < 0 || tx >= N * T || tz >= N * T) return true;
  return cellSolid(Math.floor(tx / T), Math.floor(tz / T))[(tz % T) * T + (tx % T)] === 1;
}

function drawPiece(c, id, ox, oy, s, arr) {
  if (id === HIDEAWAY) {
    c.fillStyle = WALL;
    c.fillRect(ox, oy, T * s, T * s);
    c.imageSmoothingEnabled = false;
    c.drawImage(icon, ox, oy, T * s, T * s);
    return;
  }
  const a = arr || solid[id];
  for (let z = 0; z < T; z++) for (let x = 0; x < T; x++) {
    c.fillStyle = a[z * T + x] ? WALL : FLOOR;
    c.fillRect(ox + x * s, oy + z * s, s, s);
  }
  if (id === SMALL) {
    c.imageSmoothingEnabled = false;
    c.drawImage(smallIcon, ox + 11 * s, oy + 11 * s, 10 * s, 10 * s);
  }
}

function doorSide(rockCell) { return isHideawayCell(rockCell); }
const realCache = {};
function realSolid(x, z) {
  const id = grid[z][x], tiles = H_TILES[id];
  if (!tiles) return cellSolid(x, z);
  if (!realCache[id]) {
    realCache[id] = new Uint8Array(1024);
    for (let i = 0; i < 1024; i++) realCache[id][i] = tiles[i] === '.' ? 0 : 1;
  }
  return realCache[id];
}
function mismatches() {
  const bad = [];
  for (let z = 0; z < N; z++) for (let x = 0; x < N; x++) {
    if (x + 1 < N) for (let i = 0; i < T; i++) {
      const a = realSolid(x, z)[i * T + T - 1], b = realSolid(x + 1, z)[i * T];
      if (a === b) continue;
      if (doorSide(a ? grid[z][x] : grid[z][x + 1])) continue;
      bad.push([(x + 1) * T, z * T + i, 'v']);
    }
    if (z + 1 < N) for (let i = 0; i < T; i++) {
      const a = realSolid(x, z)[(T - 1) * T + i], b = realSolid(x, z + 1)[i];
      if (a === b) continue;
      if (doorSide(a ? grid[z][x] : grid[z + 1][x])) continue;
      bad.push([x * T + i, (z + 1) * T, 'h']);
    }
  }
  return bad;
}
function hideawayBox(id) {
  const a = solid[id], reach = new Uint8Array(1024), q = [];
  for (let i = 0; i < T; i++) for (const k of [i, (T - 1) * T + i, i * T, i * T + T - 1]) if (!a[k] && !reach[k]) { reach[k] = 1; q.push(k); }
  while (q.length) {
    const k = q.pop(), x = k % T, z = (k / T) | 0;
    for (const [dx, dz] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
      const nx = x + dx, nz = z + dz, n = nz * T + nx;
      if (nx >= 0 && nz >= 0 && nx < T && nz < T && !a[n] && !reach[n]) { reach[n] = 1; q.push(n); }
    }
  }
  let x0 = T, z0 = T, x1 = -1, z1 = -1;
  for (let k = 0; k < 1024; k++) if (!a[k] && !reach[k]) {
    const x = k % T, z = (k / T) | 0;
    x0 = Math.min(x0, x); z0 = Math.min(z0, z); x1 = Math.max(x1, x); z1 = Math.max(z1, z);
  }
  return x1 < 0 ? null : [x0 - 4, z0 - 4, 16, 16];
}
const boxCache = {};
function boxOf(id) { if (!(id in boxCache)) boxCache[id] = hideawayBox(id); return boxCache[id]; }

function draw() {
  for (let z = 0; z < N; z++) for (let x = 0; x < N; x++) {
    drawPiece(ctx, grid[z][x], x * T * S, z * T * S, S, cellSolid(x, z));
    if (isBaseCell(x, z)) { ctx.fillStyle = BASE_TINT; ctx.fillRect(x * T * S, z * T * S, T * S, T * S); }
  }
  drawRoomIcons();
  ctx.strokeStyle = 'rgba(255,255,255,0.35)'; ctx.lineWidth = 1;
  for (let i = 0; i <= N; i++) {
    ctx.beginPath(); ctx.moveTo(i * T * S + 0.5, 0); ctx.lineTo(i * T * S + 0.5, N * T * S); ctx.stroke();
    ctx.beginPath(); ctx.moveTo(0, i * T * S + 0.5); ctx.lineTo(N * T * S, i * T * S + 0.5); ctx.stroke();
  }
  ctx.fillStyle = 'rgba(255,255,255,0.8)'; ctx.font = '10px system-ui';
  for (let z = 0; z < N; z++) for (let x = 0; x < N; x++) ctx.fillText(label(grid[z][x]), x * T * S + 3, z * T * S + 11);
  const bad = check ? mismatches() : [];
  ctx.fillStyle = '#e5484d';
  for (const [x, z, d] of bad) {
    if (d === 'v') ctx.fillRect(x * S - 2, z * S, 4, S);
    else ctx.fillRect(x * S, z * S - 2, S, 4);
  }
  if (hover && mode === 'place') {
    ctx.strokeStyle = '#e0a458'; ctx.lineWidth = 3;
    ctx.strokeRect(hover.x * T * S + 1.5, hover.z * T * S + 1.5, T * S - 3, T * S - 3);
  }
  if (mode === 'links') {
    for (let z = 0; z < N; z++) for (let x = 0; x < N; x++) {
      if (!isHideawayCell(grid[z][x])) continue;
      const link = linkOf(x, z);
      if (link) {
        ctx.fillStyle = 'rgba(0,0,0,0.6)'; ctx.fillRect(x * T * S + 2, z * T * S + T * S - 14, T * S - 4, 12);
        ctx.fillStyle = '#9fe0a8'; ctx.font = '9px system-ui'; ctx.fillText(link.room.replace('hideaway_', ''), x * T * S + 4, z * T * S + T * S - 5);
      }
      for (const d of doorsOf(x, z)) {
        ctx.fillStyle = exitFor(link, d) ? '#46a758' : '#e5484d';
        ctx.beginPath(); ctx.arc(d.tx * S + S / 2, d.tz * S + S / 2, 4, 0, Math.PI * 2); ctx.fill();
        ctx.strokeStyle = '#000'; ctx.lineWidth = 1; ctx.stroke();
      }
    }
    if (selectedCell) {
      ctx.strokeStyle = '#e0a458'; ctx.lineWidth = 3;
      ctx.strokeRect(selectedCell.x * T * S + 1.5, selectedCell.z * T * S + 1.5, T * S - 3, T * S - 3);
    }
  }
  ctx.strokeStyle = '#ff2b2b'; ctx.lineWidth = 3;
  ctx.imageSmoothingEnabled = false;
  for (const [x, z] of entrances) {
    ctx.drawImage(smallIcon, x * S + S / 2 - 8, z * S + S / 2 - 8, 16, 16);
    ctx.lineWidth = 1;
    ctx.strokeRect(x * S + S / 2 - 8.5, z * S + S / 2 - 8.5, 17, 17);
  }
  const st = document.getElementById('status');
  const edges = new Set(bad.map(b => b[2] + Math.floor(b[0] / T) + ',' + Math.floor(b[1] / T))).size;
  st.innerHTML = (check ? (bad.length ? '<span class="bad">' + edges + ' mismatched edge(s)</span>' : '<span class="ok">All edges line up</span>') + ' &middot; ' : '') + grid.flat().filter(v => v === HIDEAWAY).length + ' big, ' + grid.flat().filter(v => v >= 1000).length + ' small hideaway(s)';
}

function showSelected() {
  const c = document.getElementById('selCanvas').getContext('2d');
  drawPiece(c, current, 0, 0, 1);
  document.getElementById('selName').textContent = 'block ' + label(current);
}

function buildPalette() {
  showSelected();
  const pal = document.getElementById('palette');
  pal.innerHTML = '';
  for (const id of Object.keys(PIECES).map(Number).sort((a, b) => a - b).concat([HIDEAWAY])) {
    const d = document.createElement('div');
    d.className = 'piece' + (id === current ? ' sel' : '');
    const c = document.createElement('canvas'); c.width = T; c.height = T;
    drawPiece(c.getContext('2d'), id, 0, 0, 1);
    const sp = document.createElement('span');
    const used = grid.flat().filter(v => v === id).length;
    sp.textContent = label(id) + ' (' + used + ')';
    d.append(c, sp);
    d.onclick = () => { current = id; buildPalette(); };
    pal.append(d);
  }
}

function snapshot() {
  history.push(JSON.stringify({ grid, entrances, links }));
  if (history.length > 200) history.shift();
}

function cellAt(ev) {
  const r = cv.getBoundingClientRect();
  const px = (ev.clientX - r.left) * (cv.width / r.width) / S, pz = (ev.clientY - r.top) * (cv.height / r.height) / S;
  return { tx: Math.floor(px), tz: Math.floor(pz), x: Math.floor(px / T), z: Math.floor(pz / T) };
}

let painting = false, strokeSaved = false, hover = null;
function place(ev) {
  const { x, z } = cellAt(ev);
  if (x < 0 || z < 0 || x >= N || z >= N) return;
  if (locked && isBaseCell(x, z)) return;
  if (grid[z][x] === current) return;
  if (!strokeSaved) { snapshot(); strokeSaved = true; }
  grid[z][x] = current;
  draw(); buildPalette();
}

cv.addEventListener('contextmenu', ev => {
  ev.preventDefault();
  const { x, z } = cellAt(ev);
  if (x >= 0 && z >= 0 && x < N && z < N) { current = grid[z][x]; setMode('place'); buildPalette(); draw(); }
});
cv.addEventListener('mousedown', ev => {
  if (ev.button !== 0) return;
  if (mode === 'place') { painting = true; strokeSaved = false; place(ev); return; }
  if (mode === 'links') {
    const c = cellAt(ev);
    if (c.x >= 0 && c.z >= 0 && c.x < N && c.z < N) {
      selectedCell = isHideawayCell(grid[c.z][c.x]) ? { x: c.x, z: c.z } : null;
      if (!selectedCell) flash('That square is not a hideaway. Pick a Big or H square.');
      renderLinks(); draw();
    }
    return;
  }
  const { tx, tz } = cellAt(ev);
  const i = entrances.findIndex(e => e[0] === tx && e[1] === tz);
  if (i >= 0) { snapshot(); entrances.splice(i, 1); draw(); return; }
  if (!tileSolid(tx, tz)) { flash('Entrances go on rock tiles, next to a tunnel.'); return; }
  if (tileSolid(tx - 1, tz) && tileSolid(tx + 1, tz) && tileSolid(tx, tz - 1) && tileSolid(tx, tz + 1)) { flash('That rock tile is not next to a tunnel.'); return; }
  snapshot(); entrances.push([tx, tz]); draw();
});
cv.addEventListener('mousemove', ev => {
  const c = cellAt(ev);
  const h = c.x >= 0 && c.z >= 0 && c.x < N && c.z < N ? { x: c.x, z: c.z } : null;
  if (!hover || !h || hover.x !== h.x || hover.z !== h.z) { hover = h; draw(); }
  if (painting) place(ev);
});
cv.addEventListener('mouseleave', () => { hover = null; draw(); });
window.addEventListener('mouseup', () => { painting = false; });

function flash(msg) { const st = document.getElementById('status'); st.innerHTML = '<span class="bad">' + msg + '</span>'; setTimeout(draw, 1800); }

function setMode(m) {
  mode = m;
  document.getElementById('modePlace').classList.toggle('on', m === 'place');
  document.getElementById('modeEntrance').classList.toggle('on', m === 'entrance');
  document.getElementById('modeLinks').classList.toggle('on', m === 'links');
  document.getElementById('palette').hidden = m === 'links';
  renderLinks(); draw();
}
document.getElementById('modeLinks').onclick = () => setMode('links');
document.getElementById('modePlace').onclick = () => setMode('place');
document.getElementById('modeEntrance').onclick = () => setMode('entrance');
document.getElementById('toggleLock').onclick = ev => { locked = !locked; ev.target.classList.toggle('on', locked); };
document.getElementById('toggleCheck').onclick = ev => { check = !check; ev.target.classList.toggle('on', check); draw(); };
document.getElementById('undo').onclick = () => {
  if (!history.length) return;
  const s = JSON.parse(history.pop()); grid = s.grid; entrances = s.entrances; links = s.links || {}; draw(); buildPalette(); renderLinks();
};
document.getElementById('reset').onclick = () => {
  if (!confirm('Go back to the current game layout? Your changes will be lost.')) return;
  snapshot(); grid = START.map(r => r.map(parseCell)); entrances = START_ENTRANCES.map(e => e.slice()); links = JSON.parse(JSON.stringify(START_LINKS)); draw(); buildPalette(); renderLinks();
};
document.getElementById('save').onclick = () => {
  const out = { name: 'ugmap', headers: [], altitudes: [], maps: grid.map(r => r.map(v => v === HIDEAWAY ? 'HIDEAWAY' : v === SMALL ? 'SMALL_HIDEAWAY' : v >= 1000 ? 'MAP_' + (v - 1000) + '_HIDEAWAY' : 'MAP_' + v)), hideaway_entrances: entrances, hideaway_links: links };
  const blob = new Blob([JSON.stringify(out, null, 4) + '\n'], { type: 'application/json' });
  const a = document.createElement('a'); a.href = URL.createObjectURL(blob); a.download = 'underground_layout.json'; a.click();
  URL.revokeObjectURL(a.href);
};
document.getElementById('open').onchange = ev => {
  const f = ev.target.files[0]; if (!f) return;
  f.text().then(t => {
    try {
      const d = JSON.parse(t);
      const g = d.maps.map(r => r.map(parseCell));
      if (g.length !== N || g.some(r => r.length !== N || r.some(v => v !== HIDEAWAY && v !== SMALL && !(v in PIECES)))) throw new Error('not a 15x15 layout of known pieces');
      snapshot(); grid = g; entrances = []; links = d.hideaway_links || {}; selectedCell = null; draw(); buildPalette(); renderLinks();
    } catch (e) { flash('Could not open that file: ' + e.message); }
  });
  ev.target.value = '';
};

icon.onload = () => { buildPalette(); draw(); };
smallIcon.onload = () => draw();
buildPalette(); draw();
</script>
</body>
</html>
'''

html = (html.replace('__STUB__', str(STUB)).replace('__PIECES__', json.dumps({str(k): v for k, v in pieces.items()}))
        .replace('__GRID__', json.dumps(grid))
        .replace('__ENTRANCES__', json.dumps(entrances))
        .replace('__ROOMS__', json.dumps(rooms))
        .replace('__H_TILES__', json.dumps({str(k): v for k, v in h_tiles.items()}))
        .replace('__H_CENTERS__', json.dumps({str(k): v for k, v in h_centers.items()}))
        .replace('__ROOM_ICONS__', json.dumps(room_icons))
        .replace('__LINKS__', json.dumps(links))
        .replace('__ICON__', icon)
        .replace('__SMALL_ICON__', small_icon))
open(R + 'sourplatinum/tools/underground_layout_editor.html', 'w', encoding='utf-8').write(html)
print('ok', len(html))
