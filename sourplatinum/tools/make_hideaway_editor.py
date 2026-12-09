import base64
import json
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import underground_block_builder as B
ASSETS = os.path.join(HERE, 'underground_block_editor_assets')
TEX_DIR = os.path.join(ASSETS, 'hideaway_textures')
OBJ_DIR = os.path.join(ASSETS, 'hideaway_objects')


def data_uri(path):
    return 'data:image/png;base64,' + base64.b64encode(open(path, 'rb').read()).decode()


def png_size(path):
    raw = open(path, 'rb').read(24)
    return [int.from_bytes(raw[16:20], 'big'), int.from_bytes(raw[20:24], 'big')]


kit = json.load(open(os.path.join(ASSETS, 'cave_kit.json')))
walls_info = json.load(open(os.path.join(ASSETS, 'hideaway_walls.json')))
lighting_info = json.load(open(os.path.join(ASSETS, 'hideaway_lighting.json')))
battle = {'backgrounds': {}, 'terrains': {}}
bdir = os.path.join(ASSETS, 'battle_previews')
if os.path.exists(os.path.join(bdir, 'index.json')):
    bidx = json.load(open(os.path.join(bdir, 'index.json')))
    for name, times in bidx['backgrounds'].items():
        battle['backgrounds'][name] = {t: data_uri(os.path.join(bdir, f)) for t, f in times.items()}
    for name, sides in bidx['terrains'].items():
        battle['terrains'][name] = {s: {t: data_uri(os.path.join(bdir, f)) for t, f in times.items()} for s, times in sides.items()}
GENERATED = os.path.join(os.path.dirname(os.path.dirname(HERE)), 'generated')
backgrounds = [l.strip() for l in open(os.path.join(GENERATED, 'battle_backgrounds.txt')) if l.strip() and not l.strip().endswith('_MAX')]
terrains = [l.strip() for l in open(os.path.join(GENERATED, 'battle_terrains.txt')) if l.strip() and not l.strip().endswith('_MAX')]
REPO = os.path.dirname(os.path.dirname(HERE))
SPECIAL_NAMES = {'NIDORAN_F': 'Nidoran F', 'NIDORAN_M': 'Nidoran M', 'MR_MIME': 'Mr. Mime', 'MIME_JR': 'Mime Jr.',
                 'PORYGON_Z': 'Porygon-Z', 'HO_OH': 'Ho-Oh', 'FARFETCHD': "Farfetch'd"}


def png_bytes(w, h, rows):
    raw = b''.join(b'\x00' + bytes(v for px in row for v in px) for row in rows)
    chunk = lambda kind, data: struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff)
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


species = []
for line in open(os.path.join(GENERATED, 'species.txt')):
    const = line.strip()
    if not const.startswith('SPECIES_') or const in ('SPECIES_NONE', 'SPECIES_EGG', 'SPECIES_BAD_EGG'):
        continue
    key = const[len('SPECIES_'):]
    label = SPECIAL_NAMES.get(key, key.replace('_', ' ').title())
    icon = None
    path = os.path.join(REPO, 'res', 'pokemon', key.lower(), 'icon.png')
    if os.path.exists(path):
        w, h, px = B.read_png(path)[:3]
        back = px[0][0]
        rows = [[(0, 0, 0, 0) if p == back else p for p in row[:32]] for row in px[:32]]
        icon = 'data:image/png;base64,' + base64.b64encode(png_bytes(32, 32, rows)).decode()
    species.append({'id': const, 'name': label, 'icon': icon})
edges = json.load(open(os.path.join(ASSETS, 'ground_edges.json')))
water_kit = json.load(open(os.path.join(ASSETS, 'water_kit.json')))
edge_sheets = set(v['edge'] for v in edges['families'].values()) | {water_kit['bank'], 'puddle_b'}
biomes = json.load(open(os.path.join(ASSETS, 'hideaway_biomes.json')))
tex, sizes, floors, alpha = {}, {}, [], {}
for sub in sorted(os.listdir(TEX_DIR)):
    for fn in sorted(os.listdir(os.path.join(TEX_DIR, sub))):
        if fn.endswith('.png'):
            key = sub + '/' + fn[:-4]
            tex[key] = data_uri(os.path.join(TEX_DIR, sub, fn))
            sizes[key] = png_size(os.path.join(TEX_DIR, sub, fn))
            alphas = set(a for row in B.read_png(os.path.join(TEX_DIR, sub, fn))[2] for r, g, b, a in row)
            if len(alphas) == 1 and 0 < min(alphas) < 255:
                alpha[tex[key]] = round(min(alphas) / 255.0, 3)
            if sub == 'floors' and fn[:-4] not in edge_sheets:
                floors.append(fn[:-4])
for name in ('dun_dhole', 'dun_ent2'):
    tex[name] = data_uri(os.path.join(ASSETS, name + '.png'))
    sizes[name] = png_size(os.path.join(ASSETS, name + '.png'))


def tile_animations():
    import nitro_tex
    import make_tile_animations as TA
    import build_hideaway as BH
    if not os.path.exists(TA.REGISTRY) or not os.path.exists(TA.NARC):
        return {}
    registry = json.load(open(TA.REGISTRY))
    editor_key = {v: k for k, v in BH.OUTPUT_NAMES.items()}
    out = {}
    for anim in TA.load_anims(TA.NARC):
        name = anim['name']
        key = next((d + '/' + editor_key.get(name, name) for d in ('floors', 'decals') if d + '/' + editor_key.get(name, name) in tex), 'floors/' + editor_key.get(name, name))
        if name not in registry or key not in tex:
            continue
        reg = registry[name]
        frames = list(nitro_tex.textures(anim['data']).values())
        steps = [(frame, time + 1) for frame, time in anim['steps']]
        if len(steps) < 2 or any(f >= len(frames) for f, t in steps):
            continue
        uris = {}
        for f, t in steps:
            if f not in uris:
                ft = dict(frames[f], palette=reg['palette'], color0=reg['color0'])
                uris[f] = 'data:image/png;base64,' + base64.b64encode(png_bytes(ft['width'], ft['height'], TA.to_rgba(ft))).decode()
        order = sorted(uris)
        out[key] = {'frames': [uris[f] for f in order], 'steps': [[order.index(f), t] for f, t in steps]}
    return out


anims = tile_animations()


def installed_hideaways():
    state_path = os.path.join(ASSETS, 'installed_hideaways.json')
    state = json.load(open(state_path)).get('hideaways', {}) if os.path.exists(state_path) else {}
    hide_dir = os.path.join(ASSETS, 'hideaways')
    out = {}
    for fn in sorted(os.listdir(hide_dir)) if os.path.isdir(hide_dir) else []:
        if not fn.endswith('.json'):
            continue
        d = json.load(open(os.path.join(hide_dir, fn)))
        name = d.get('name') or fn[:-5]
        out[name] = {'data': d, 'header': (state.get(name) or {}).get('header')}
    return out


installed = installed_hideaways()

props = {}
catalogue = os.path.join(ASSETS, 'hideaway_objects.json')
if os.path.exists(catalogue):
    for entry in json.load(open(catalogue)):
        mesh_path = os.path.join(OBJ_DIR, entry['key'] + '.json')
        if not os.path.exists(mesh_path):
            continue
        mesh = json.load(open(mesh_path))
        for g in mesh['groups']:
            png = os.path.join(OBJ_DIR, *mesh['textures'][g['tex']].replace(chr(92), '/').split('/')) if g['tex'] in mesh['textures'] else None
            g['img'] = data_uri(png) if png and os.path.exists(png) else None
        item = {'label': mesh['label'], 'w': mesh['w'], 'h': mesh['h'], 'walkable': mesh.get('walkable', False), 'mesh': mesh['groups']}
        icon = os.path.join(OBJ_DIR, 'icon_' + entry['key'] + '.png')
        if os.path.exists(icon):
            item['icon'] = data_uri(icon)
        props[entry['key']] = item

html = r'''<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Hideaway Editor</title>
<style>
:root {
  --bg: #1d1b1a;
  --panel: #2a2725;
  --text: #ece6df;
  --muted: #a99f95;
  --accent: #e0a458;
  --bad: #e5484d;
  --line: #3d3835;
}
* { box-sizing: border-box; }
[hidden] { display: none !important; }
body { margin: 0; background: var(--bg); color: var(--text); font: 14px/1.4 system-ui, sans-serif; }
header { padding: 12px 16px; border-bottom: 1px solid var(--line); display: flex; flex-wrap: wrap; gap: 8px; align-items: center; }
header h1 { font-size: 16px; margin: 0 12px 0 0; }
button, label.btn, select, input[type=text] { background: var(--panel); color: var(--text); border: 1px solid var(--line); border-radius: 6px; padding: 6px 10px; font: inherit; }
button, label.btn { cursor: pointer; }
button:hover, label.btn:hover { border-color: var(--accent); }
button.on { border-color: var(--accent); color: var(--accent); }
#encPanel { margin: 0 16px 16px; }
#encPanel table { border-collapse: collapse; width: 100%; max-width: 760px; }
#encPanel th { text-align: left; color: var(--muted); font-weight: 600; font-size: 12px; padding: 4px 6px; border-bottom: 1px solid var(--line); }
#encPanel td { padding: 2px 6px; border-bottom: 1px solid var(--line); }
#encPanel td.num { color: var(--muted); width: 36px; }
#encPanel .mon { width: 32px; height: 32px; image-rendering: pixelated; display: block; }
#encPanel input { background: var(--bg); color: var(--text); border: 1px solid var(--line); border-radius: 4px; padding: 4px 6px; font: inherit; }
#encPanel input.species { width: 180px; }
#encPanel input.species.bad { border-color: var(--bad); }
#encPanel input.lv { width: 56px; }
#encSummary { margin-top: 8px; }
#encWarn { color: var(--bad); }
main { display: flex; gap: 16px; padding: 16px; align-items: flex-start; flex-wrap: wrap; }
#mapCol { display: flex; flex-direction: column; gap: 16px; min-width: 0; max-width: 100%; width: min-content; }
#mapRow { width: max-content; max-width: 100%; }
#mapRow { display: flex; gap: 16px; align-items: flex-start; flex-wrap: wrap; }
#mapCol #encPanel { margin: 0; }
#grid { image-rendering: pixelated; cursor: crosshair; background: #000; max-width: 100%; touch-action: none; }
#view { position: relative; }
#view canvas { display: block; width: 640px; height: 640px; max-width: 100%; border-radius: 4px; cursor: grab; touch-action: none; background: #26232a; }
#view canvas:active { cursor: grabbing; }
#viewHint { position: absolute; left: 8px; bottom: 8px; font-size: 12px; color: var(--muted); pointer-events: none; }
#side { display: flex; flex-direction: column; gap: 12px; width: 400px; max-width: 100%; }
.panel { background: var(--panel); padding: 10px 12px; border-radius: 8px; }
.panel h2 { font-size: 13px; margin: 0 0 8px; color: var(--muted); font-weight: 600; text-transform: uppercase; letter-spacing: .04em; }
.tools { display: flex; gap: 6px; flex-wrap: wrap; }
.row { display: flex; gap: 6px; align-items: center; flex-wrap: wrap; margin-top: 8px; }
.row span.label { color: var(--muted); min-width: 92px; }
.swatch { display: inline-block; width: 12px; height: 12px; border-radius: 2px; margin-right: 6px; vertical-align: -1px; }
.palette { display: grid; grid-template-columns: repeat(auto-fill, minmax(56px, 1fr)); gap: 6px; max-height: 260px; overflow: auto; }
.palette button { padding: 3px; font-size: 10px; line-height: 1.2; display: flex; flex-direction: column; align-items: center; gap: 2px; overflow: hidden; }
.palette .thumb { width: 40px; height: 40px; border-radius: 3px; image-rendering: pixelated; background-size: 20px 20px; }
.palette .thumb.icon { background-size: cover; image-rendering: auto; }
.palette .name { max-width: 52px; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
#status { min-height: 1.4em; }
#warnings { color: var(--bad); }
code { background: #00000055; padding: 1px 4px; border-radius: 4px; }
p { margin: 6px 0; color: var(--muted); }
p b { color: var(--text); }
kbd { background: #00000055; border: 1px solid var(--line); border-radius: 3px; padding: 0 4px; font-size: 12px; }
</style>
</head>
<body>
<header>
  <h1>Hideaway Editor</h1>
  <select id="biome" title="Hideaway type"></select>
  <select id="size" title="Hideaway size"><option value="32">Small (32x32)</option><option value="64">Big (64x64)</option></select>
  <input type="text" id="name" size="20" title="Hideaway name">
  <button id="undo">Undo</button>
  <button id="redo">Redo</button>
  <button id="new">New</button>
  <button id="saveRepo" title="Save into sourplatinum/tools/underground_block_editor_assets/hideaways">Save to game folder</button>
  <button id="save">Download hideaway file</button>
  <label class="btn">Open hideaway file<input id="open" type="file" accept=".json" hidden></label>
  <select id="installed" title="Open a hideaway that is in the game"><option value="">Open in-game hideaway...</option></select>
  <button id="toggle3d" class="on">3D view</button>
  <button id="resetView">Reset camera</button>
</header>
<div id="settings" style="padding:8px 16px;border-bottom:1px solid var(--line);display:flex;flex-wrap:wrap;gap:8px;align-items:center">
  <label>Cave walls <select id="walls"></select></label>
  <label>Lighting <select id="lighting"></select></label>
  <label>Brightness <input type="range" id="brightness" min="40" max="100" step="5" style="vertical-align:middle"> <span id="brightnessValue"></span></label>
  <label>Battle background <select id="battleBg"></select></label>
  <label>Battle ground <select id="battleTerrain"></select></label>
  <label title="Background for battles while surfing in this room.">Surf battle background <select id="waterBattleBg"></select></label>
  <label title="Which day, evening or night palette battles in this room use. Real time follows the DS clock. Only backgrounds with time-of-day palettes change (outdoor ones and custom ones like Icy Cave).">Battle time of day <select id="battleTime"><option value="">Real time</option><option value="day">Day</option><option value="evening">Evening</option><option value="night">Night</option></select></label>
  <label title="Overworld weather in this room. Snow and the blizzard also start battles with Hail, as on Route 217; cold mist on its own does not. The blue and red glows only change how the room looks.">Weather <select id="weather"></select></label>
  <label title="The game map this room uses. Leave empty to make one from the hideaway name. Two rooms must not share one.">Map header <input type="text" id="mapHeader" size="40" spellcheck="false"></label>
</div>
<main>
  <div id="mapCol">
  <div id="mapRow">
  <canvas id="grid"></canvas>
  <div id="view"><canvas id="view3d"></canvas><div id="viewHint">Drag to orbit &middot; right-drag to pan &middot; scroll to zoom</div></div>
  </div>
<section class="panel" id="encPanel">
  <h2>Encounters</h2>
  <div class="tools">
    <button data-enc="land" class="on">Land (cave floor)</button>
    <button data-enc="water">Water (surfing)</button>
  </div>
  <div class="row">
    <span class="label">Encounter rate</span>
    <input type="number" id="encRate" min="0" max="255" class="lv">
    <span id="encRateHint" style="color:var(--muted)"></span>
  </div>
  <table>
    <thead><tr><th>Slot</th><th></th><th>PokÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â©mon</th><th>Min level</th><th>Max level</th><th>Encounter chance</th><th>Slot ratio</th></tr></thead>
    <tbody id="encRows"></tbody>
  </table>
  <datalist id="speciesList"></datalist>
  <div id="encSummary"></div>
  <p id="encWarn"></p>
  <p>Hideaways work like caves: every floor tile can start a battle, and surfable water uses the water table. Each slot has its own level range. The rate is how often battles start (caves in Platinum use about 10; 0 turns them off). If any slot is empty while the rate is above 0, the installer turns that table off.</p>
</section>
  </div>
  <div id="side">
    <div class="panel">
      <h2>Terrain</h2>
      <div class="tools">
        <button data-tool="." class="on"><span class="swatch" style="background:#6fbf4a"></span>Floor <kbd>1</kbd></button>
        <button data-tool="#"><span class="swatch" style="background:#3a281e"></span>Rock <kbd>2</kbd></button>
        <button data-tool="~"><span class="swatch" style="background:#4a7fc0"></span>Water / lava <kbd>3</kbd></button>
        <button data-tool="X"><span class="swatch" style="background:#000;border:1px solid #b5713f"></span>Exit <kbd>4</kbd></button>
        <button data-tool="height"><span class="swatch" style="background:linear-gradient(#ece6df,#3a281e)"></span>Height only <kbd>5</kbd></button>
        <button data-tool="square"><span class="swatch" style="background:#fff;clip-path:polygon(0 0,100% 0,100% 30%,30% 30%,30% 100%,0 100%)"></span>Square corner <kbd>9</kbd></button>
      </div>
      <p>Square corner: brush over the bank tiles at a bend to give them square, stepped corners instead of the rounded or diagonal ones. Brush again to turn it off.</p>
      <div class="row"><span class="label">Floor level</span><span class="tools" id="floorLevels"></span></div>
      <div class="row"><span class="label">Rock height</span><span class="tools" id="rockHeights"></span></div>
      <div class="row"><span class="label">Water level</span><span class="tools" id="liquidLevels"></span></div>
      <p>Levels are in storeys; 0 is the normal floor. Floors at other levels stay walkable, and a one-tile cave bank forms where levels meet (the higher tile becomes the bank). Rock rises one storey per tile; height 2 is the normal cave wall. Water level 0 is a pond with an overworld shoreline; lower water sinks into a pit with cave-wall banks (good for lava).</p>
    </div>
    <div class="panel">
      <h2>Textures <kbd>6</kbd></h2>
      <div class="palette" id="texPalette"></div>
      <p>Paints floors, water and the flat tops of rock. <b>None</b> leaves a rock top black, like the cave walls. Bright grass, path, sand, snow, puddles and lakes get rounded edges and corners automatically on the floor around them, using the same edge tiles as the overworld.</p>
    </div>
    <div class="panel">
      <h2>Objects <kbd>7</kbd></h2>
      <div class="palette" id="objPalette"></div>
      <div class="row"><button id="rotate">Rotate <kbd>R</kbd></button><button data-tool="erase"><span class="swatch" style="background:#e5484d"></span>Remove object <kbd>8</kbd></button></div>
      <p id="objHint">Objects stand on the level of the tile under their corner and block the tiles they cover (flowers, pebbles, craters and pools stay walkable). <b>R</b> turns the next object.</p>
    </div>
    <div class="panel">
      <h2>Previews</h2>
      <canvas id="battlePreview" width="256" height="192" style="width:256px;height:192px;image-rendering:pixelated;border-radius:4px;background:#000;display:block"></canvas>
      <div class="row" style="align-items:flex-start">
        <canvas id="lightPreview" width="96" height="96" style="width:96px;height:96px;border-radius:4px;background:#000"></canvas>
        <p id="lightText" style="flex:1;margin:0"></p>
      </div>
      <p>The battle preview uses the chosen background and ground, in the day, evening or night palette that matches the lighting. The ball shows how the lighting shades the player, PokÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â©mon and NPCs. Fixed times of day also tint the hideaway map itself.</p>
    </div>
    <div class="panel">
      <h2>Hideaway</h2>
      <div id="status"></div>
      <div id="warnings"></div>
    </div>
    <div class="panel">
      <h2>Adding it to the game</h2>
      <p>Drag to paint. Hold <b>Shift</b> while dragging to fill a rectangle. Right-click a tile to pick up its terrain, height and texture.</p>
      <p><b>Exit</b> goes in a straight cave wall two storeys above the floor in front of it, with rock on both sides. Every exit leads back to the Underground; players arrive at the first one.</p>
      <p>Save the file into <code>tools/underground_block_editor_assets/hideaways</code>, then run <code>py -3 install_hideaways.py</code> in the tools folder.</p>
    </div>
  </div>
</main>

<script>
const BIOMES = __BIOMES__;
const HTEX = __HTEX__;
const ANIM = __ANIM__;
const BANK_RIM_FLOORS = {};
const BANK_RIM_WALLS = {};
const WALL_EDGES = { hgsf_ice: 'seafoam_snow' };
const inset = (u, n = 8) => (0.5 + u * (n - 1)) / n;
const PONDS = { seafoam_water: { pond_bank: 'decals/seafoam_pond_bank', pond_band: 'decals/seafoam_pond_band' } };
const POND_BANK = [[0, 0, 0.98], [3.2, -2.6, 0.652], [5, -7.6, 0.023]];
const POND_BAND = [[5, -7.7, 0.41], [8, -7.7, 0.062]];
function pondTris(sig, gx, gy) {
  const T = 16, out = [], white = [1, 1, 1];
  const wet = (dx, dy) => sig[(dy + 1) * 3 + dx + 1] === 'w';
  const land = { W: !wet(-1, 0), E: !wet(1, 0), N: !wet(0, -1), S: !wet(0, 1) };
  const quad = (m, pts, uvs, w) => {
    for (const [a0, b0, c0] of [[0, 1, 2], [0, 2, 3]]) {
      let a = a0, b = b0, c = c0;
      const area = (pts[b][0] - pts[a][0]) * (pts[c][1] - pts[a][1]) - (pts[c][0] - pts[a][0]) * (pts[b][1] - pts[a][1]);
      if (Math.abs(area) < 1e-6) continue;
      if (area < 0) [b, c] = [c, b];
      out.push({ m, p: [pts[a], pts[b], pts[c]], uv: [uvs[a], uvs[b], uvs[c]], c: [white, white, white], w: !!w });
    }
  };
  quad('water', [[0, 0, -8], [T, 0, -8], [T, T, -8], [0, T, -8]], [[0, 0], [0, 0], [0, 0], [0, 0]], true);
  const chamfer = d => Math.max(0, Math.min(4, 8 - d));
  const frame = { W: (d, s) => [d, s], E: (d, s) => [T - d, s], S: (d, s) => [s, d], N: (d, s) => [s, T - d] };
  const ends = { W: ['S', 'N'], E: ['S', 'N'], S: ['W', 'E'], N: ['W', 'E'] };
  const along = { W: gy, E: gy, S: gx, N: gx };
  const strip = (side, prof, m) => {
    const segs = prof.map(([d, zz, v]) => [d, zz, v, land[ends[side][0]] ? d + chamfer(d) : 0, land[ends[side][1]] ? T - d - chamfer(d) : T]);
    for (let i = 0; i + 1 < segs.length; i++) {
      const [d0, z0, v0, l0, h0] = segs[i], [d1, z1, v1, l1, h1] = segs[i + 1];
      quad(m, [[...frame[side](d0, l0), z0], [...frame[side](d0, h0), z0], [...frame[side](d1, h1), z1], [...frame[side](d1, l1), z1]],
        [[(along[side] + l0) / T, v0], [(along[side] + h0) / T, v0], [(along[side] + h1) / T, v1], [(along[side] + l1) / T, v1]]);
    }
  };
  const corner = (cx, cy, sx, sy, prof, m, chamfered) => {
    const ptsOf = d => chamfered ? [[cx + sx * d, cy + sy * (d + chamfer(d))], [cx + sx * (d + chamfer(d)), cy + sy * d]] : [[cx, cy + sy * d], [cx + sx * d, cy]];
    for (let i = 0; i + 1 < prof.length; i++) {
      const [d0, z0, v0] = prof[i], [d1, z1, v1] = prof[i + 1];
      const [a0, b0] = ptsOf(d0), [a1, b1] = ptsOf(d1);
      const n0 = Math.hypot(b0[0] - a0[0], b0[1] - a0[1]) / T, n1 = Math.hypot(b1[0] - a1[0], b1[1] - a1[1]) / T;
      quad(m, [[...a0, z0], [...b0, z0], [...b1, z1], [...a1, z1]], [[0, v0], [n0, v0], [n1, v1], [0, v1]]);
    }
  };
  for (const side of ['W', 'E', 'S', 'N']) if (land[side]) { strip(side, POND_BANK, 'pond_bank'); strip(side, POND_BAND, 'pond_band'); }
  for (const [h, v, cx, cy, sx, sy, dx, dy] of [['W', 'S', 0, 0, 1, 1, -1, 1], ['W', 'N', 0, T, 1, -1, -1, -1], ['E', 'S', T, 0, -1, 1, 1, 1], ['E', 'N', T, T, -1, -1, 1, -1]]) {
    if (land[h] && land[v]) {
      corner(cx, cy, sx, sy, POND_BANK, 'pond_bank', true);
      corner(cx, cy, sx, sy, POND_BAND, 'pond_band', true);
      const k = chamfer(0);
      quad('floor', [[cx, cy, 0], [cx + sx * k, cy, 0], [cx, cy + sy * k, 0], [cx, cy + sy * k, 0]], [[0, 0], [0, 0], [0, 0], [0, 0]], true);
    } else if (!land[h] && !land[v] && !wet(dx, dy)) {
      corner(cx, cy, sx, sy, POND_BANK, 'pond_bank', false);
      corner(cx, cy, sx, sy, POND_BAND, 'pond_band', false);
    }
  }
  return out;
}
function bankUvs(pts, gx, gy) {
  const cx = pts.reduce((a, p) => a + p[0], 0) / pts.length, cy = pts.reduce((a, p) => a + p[1], 0) / pts.length;
  const side = [[cx, 'W'], [16 - cx, 'E'], [cy, 'S'], [16 - cy, 'N']].sort((a, b) => a[0] - b[0])[0][1];
  return pts.map(p => side === 'W' ? [p[0] / 8, (gy + p[1]) / 32] : side === 'E' ? [(16 - p[0]) / 8, (gy + p[1]) / 32]
    : side === 'S' ? [p[1] / 8, (gx + p[0]) / 32] : [(16 - p[1]) / 8, (gx + p[0]) / 32]);
}
const INSTALLED = __INSTALLED__;
const HSIZE = __HSIZE__;
const FLOORS = __FLOORS__;
const PROPS = __PROPS__;
const KIT = __KIT__;
const EDGES = __EDGES__;
const WATER_KIT = __WATER__;
const TEX_ALPHA = __ALPHA__;
const WALLS = __WALLS__;
const BGS = __BGS__;
const TERRAINS = __TERRAINS__;
const LIGHTING = __LIGHTING__;
const SPECIES = __SPECIES__;
const WORLD_SCALE = { magma: 0.8 };
const BATTLE = __BATTLE__;
const LIGHTINGS = {};
for (const [k, v] of Object.entries(LIGHTING)) if (k !== 'reference') LIGHTINGS[k] = v.label;
function currentLighting() { return extra.lighting || (WALLS[wallStyle()] || {}).lighting || 'lighting_set_001'; }
function lightAt(seg, n) {
  const out = [0, 0, 0];
  for (let ch = 0; ch < 3; ch++) {
    let c = seg.emission[ch] / 31;
    for (const l of seg.lights) {
      if (!l.enabled) continue;
      const lc = l.color[ch] / 31;
      const ndl = Math.max(0, -(l.direction[0] * n[0] + l.direction[1] * n[1] + l.direction[2] * n[2]));
      c += seg.ambient[ch] / 31 * lc + seg.diffuse[ch] / 31 * lc * ndl;
    }
    out[ch] = c;
  }
  return out;
}
function lightingTint() {
  const seg = LIGHTING[currentLighting()];
  if (!seg || !seg.fixed) return [1, 1, 1];
  const here = lightAt(seg, [0, 1, 0]), ref = lightAt(LIGHTING.reference, [0, 1, 0]);
  return here.map((v, k) => ref[k] > 0 ? Math.min(1, v / ref[k]) : 1);
}
function battleTime() {
  if (extra.battle_time) return extra.battle_time;
  const label = (LIGHTING[currentLighting()] || {}).label || '';
  if (/Night/.test(label)) return 'night';
  if (/Sunset|Dusk/.test(label)) return 'evening';
  return 'day';
}
const DEFAULT_TERRAIN = { grassland: 'TERRAIN_GRASS', riverbank: 'TERRAIN_GRASS', swampy: 'TERRAIN_GREAT_MARSH', icy: 'TERRAIN_ICE', whiteout: 'TERRAIN_SNOW', rocky: 'TERRAIN_SAND', sandsear: 'TERRAIN_SAND', volcanic: 'TERRAIN_MOUNTAIN', fountainspring: 'TERRAIN_PLAIN' };
function wallStyle() { return extra.walls || BIOMES[biome].walls; }
function brightness() { return extra.brightness === undefined ? 1 : +extra.brightness; }
const SYMMETRIES = [[1, 0, 0, 1], [0, -1, 1, 0], [-1, 0, 0, -1], [0, 1, -1, 0], [-1, 0, 0, 1], [1, 0, 0, -1], [0, 1, 1, 0], [0, -1, -1, 0]];
const EDGE_OF = {};
for (const [f, v] of Object.entries(EDGES.families)) if (!v.material) EDGE_OF[f] = v.edge;
const GRASSY = ['ngrass', 'hage', 'lgreen', 'rhana', 'nhana', 'shana', 'bf_ngrass', 't3_fl_b.1', 't3_fl_p.1', 't3_fl_r.1', 't3_fl_y.1'].concat(Object.values(EDGE_OF));
const SHORE = EDGES.families.shore || null;
const SHORE_LIQUIDS = ['sea_still'];
function shrinkCorners(corners) {
  const cu = corners.reduce((a, c) => a + c[0], 0) / corners.length, cv = corners.reduce((a, c) => a + c[1], 0) / corners.length, d = 0.6 / 32;
  const pull = (v, m) => v + Math.max(-d, Math.min(d, m - v));
  return corners.map(c => [pull(c[0], cu), pull(c[1], cv)]);
}
function nameOf(key) { if (!key) return null; return key[0] === '@' ? BIOMES[biome][key.slice(1)] : key; }
function canonMask(mask) {
  const m = mask.split('');
  for (const [d, a, b] of [[0, 1, 3], [2, 1, 4], [5, 3, 6], [7, 4, 6]]) if (m[a] === '1' || m[b] === '1') m[d] = '0';
  return m.join('');
}
function edgeFor(x, z, lv) {
  const level = lv.L[z][x];
  if (T[z][x] !== '.' || lv.slope[z][x] || EDGE_OF[nameOf(Pn[z][x])]) return null;
  let best = null;
  for (const fam of Object.keys(EDGE_OF)) {
    let mask = '', n = 0;
    for (const [dx, dy] of EDGES.neighbours) {
      const xx = x + dx, zz = z + dy;
      const on = inside(xx, zz) && lv.L[zz][xx] === level && !lv.slope[zz][xx] && T[zz][xx] === '.' && nameOf(Pn[zz][xx]) === fam;
      mask += on ? '1' : '0'; if (on) n++;
    }
    if (n && (!best || n > best[0])) best = [n, fam, mask];
  }
  if (!best) return null;
  const [, fam, mask] = best;
  const entry = EDGES.families[fam].masks[mask] || EDGES.canonical[canonMask(mask)];
  if (!entry) return { fill: fam };
  const corners = entry[(x % 2) + '' + (z % 2)] || Object.values(entry)[0];
  const family = EDGES.families[fam];
  if (family.overlay_edge && !GRASSY.includes(nameOf(Pn[z][x]))) return { sheet: 'decals/' + family.overlay_edge, corners: shrinkCorners(corners), under: Pn[z][x], sink: true };
  return { sheet: 'floors/' + EDGE_OF[fam], corners, overlay: !!family.overlay };
}
function rockyWall(x, z, level, lv) {
  if (!inside(x, z) || T[z][x] !== '#' || lv.L[z][x] <= level) return null;
  const seen = {};
  let grass = false;
  for (let dy = -1; dy <= 1; dy++) for (let dx = -1; dx <= 1; dx++) {
    const a = x + dx, b = z + dy;
    if ((!dx && !dy) || !inside(a, b) || lv.L[b][a] !== level || lv.slope[b][a] || T[b][a] !== '.') continue;
    const nm = nameOf(Pn[b][a]);
    if (EDGES.grass_rim && nm === EDGES.grass_rim.material) grass = true;
    if (Pn[b][a] && !GRASSY.includes(nm) && !EDGE_OF[nm]) seen[Pn[b][a]] = (seen[Pn[b][a]] || 0) + (dx === 0 || dy === 0 ? 2 : 1);
  }
  const keys = Object.keys(seen);
  if (!keys.length || !grass) return null;
  return keys.reduce((a, b) => seen[b] > seen[a] ? b : a);
}
function grassRim(x, z, lv) {
  const R = EDGES.grass_rim, level = lv.L[z][x];
  if (!R || T[z][x] !== '.' || lv.slope[z][x] || nameOf(Pn[z][x]) !== R.material) return null;
  let mask = '';
  const under = {};
  for (const [dx, dy] of EDGES.neighbours) {
    const xx = x + dx, zz = z + dy;
    const floor = inside(xx, zz) && lv.L[zz][xx] === level && !lv.slope[zz][xx] && T[zz][xx] === '.';
    const key = floor ? Pn[zz][xx] : rockyWall(xx, zz, level, lv);
    const nm = nameOf(key);
    const on = !!key && !GRASSY.includes(nm) && !EDGE_OF[nm];
    mask += on ? '1' : '0';
    if (on) under[key] = (under[key] || 0) + (dx === 0 || dy === 0 ? 2 : 1);
  }
  const keys = Object.keys(under);
  if (!keys.length) return null;
  const best = keys.reduce((a, b) => under[b] > under[a] ? b : a);
  const entry = EDGES.families[R.masks_from].masks[mask] || EDGES.canonical[canonMask(mask)];
  if (!entry) return { fill: best };
  const corners = entry[(x % 2) + '' + (z % 2)] || Object.values(entry)[0];
  return { sheet: 'decals/' + R.edge, corners: shrinkCorners(corners), under: best, sink: true };
}
function edgeUV(corners, px, py) {
  const s = px / 16, t = py / 16, [nw, ne, se, sw] = corners;
  const u = nw[0] * (1 - s) * t + ne[0] * s * t + se[0] * s * (1 - t) + sw[0] * (1 - s) * (1 - t);
  const v = nw[1] * (1 - s) * t + ne[1] * s * t + se[1] * s * (1 - t) + sw[1] * (1 - s) * (1 - t);
  return [u, v];
}
const STOREY = 16;
const WALL_TEXTURES = ['dun_wall_n', 'dun_wall_s', 'dun_wall_e', 'dun_wall_w', 'dun_wall_c', 'dun_floor', 'dun_floor2'];
const BASE_FLOORS = ['dun_floor', 'dun_floor3', 'dun_floor4'];
const TOP_FLOORS = ['dun_floor2', 'black'];
const NB = []; for (let dy = -1; dy <= 1; dy++) for (let dx = -1; dx <= 1; dx++) NB.push([dx, dy]);
const WEIGHTS = [1, 2, 1, 2, 0, 2, 1, 2, 1];
const FRONT_TO_DOOR = { '0,1': 'N', '0,-1': 'S', '1,0': 'W', '-1,0': 'E' };

let N = 32, S = 20, biome = 'grassland', extra = {};
let T = [], Hh = [], Pn = [], objects = [], SQ = new Set(), squareAdd = true;
let tool = '.', floorLevel = 0, rockHeight = 2, liquidLevel = 0, curTex = '@floor', curObj = null, curRot = 0;
let painting = false, rectStart = null, hover = null, before = null;
const undoStack = [], redoStack = [];
const cv = document.getElementById('grid');
const ctx = cv.getContext('2d');

function store(k, v) { try { localStorage.setItem(k, v); } catch (e) {} }
function load(k) { try { return localStorage.getItem(k); } catch (e) { return null; } }
function inside(x, z) { return x >= 0 && z >= 0 && x < N && z < N; }

function texPath(key) {
  const b = BIOMES[biome];
  if (!key) return null;
  if (key[0] === '@') return 'floors/' + b[key.slice(1)];
  if (key === 'rock') return 'walls_' + wallStyle() + '/dun_floor2';
  if (key === 'cave') return 'walls_' + wallStyle() + '/dun_floor';
  return 'floors/' + key;
}
function texLabel(key) {
  if (!key) return 'none';
  if (key[0] === '@') return { '@floor': 'Type floor', '@floor2': 'Type floor 2', '@path': 'Type path', '@liquid': 'Type liquid' }[key] + ' (' + BIOMES[biome][key.slice(1)] + ')';
  return key === 'rock' ? 'Rock top' : key === 'cave' ? 'Cave floor' : key;
}

const images = {};
function image(path) {
  if (!path) return null;
  if (images[path] === undefined) {
    images[path] = null;
    const img = new Image();
    img.onload = () => { images[path] = img; draw(); };
    img.src = HTEX[path];
  }
  return images[path];
}

function blank(n) {
  T = []; Hh = []; Pn = [];
  for (let z = 0; z < n; z++) {
    T.push([]); Hh.push([]); Pn.push([]);
    for (let x = 0; x < n; x++) {
      const floor = x >= 4 && x < n - 4 && z >= 5 && z < n - 5;
      T[z].push(floor ? '.' : '#'); Hh[z].push(floor ? 0 : 2); Pn[z].push(floor ? '@floor' : null);
    }
  }
  T[4][n / 2] = 'X';
  objects = [];
  SQ = new Set();
}

function fromFile(d) {
  const n = d.tiles.length;
  const b = BIOMES[d.biome] || BIOMES.grassland;
  const palette = d.palette || ['@floor', '@floor2', '@liquid'];
  T = []; Hh = []; Pn = [];
  for (let z = 0; z < n; z++) {
    T.push([]); Hh.push([]); Pn.push([]);
    for (let x = 0; x < n; x++) {
      let c = d.tiles[z][x];
      let p = null;
      const pv = d.paint ? d.paint[z][x] : null;
      if (pv && pv !== '-' && pv !== ' ') p = palette[parseInt(pv, 36)];
      if (c === ',') { c = '.'; if (!pv) p = '@floor2'; }
      if (!pv && c === '.') p = '@floor';
      if (!pv && c === '~') p = '@liquid';
      if (c === 'D') c = 'X';
      let h = 0;
      if (d.levels) h = +d.levels[z][x];
      else {
        const hv = d.heights ? d.heights[z][x] : null;
        if (c === '#' || c === 'X') h = hv && +hv > 0 ? +hv : 2;
        else if (c === '~') h = hv ? -hv : 0;
      }
      T[z].push(c); Hh[z].push(h); Pn[z].push(p);
    }
  }
  objects = (d.objects || []).map(o => { const [w, h] = footprint(o.key, o.rot || 0); return Object.assign({}, o, { w, h }); });
  SQ = new Set((d.square || []).map(q => q[0] + ',' + q[1]));
}

function toFile() {
  const palette = [];
  const idx = k => { let i = palette.indexOf(k); if (i < 0) { palette.push(k); i = palette.length - 1; } return i.toString(36); };
  const name = (document.getElementById('name').value || 'hideaway').replace(/[^A-Za-z0-9_-]/g, '_');
  const tiles = T.map(r => r.join(''));
  const levelRows = Hh.map(r => r.slice());
  const paint = Pn.map(r => r.map(p => p ? idx(p) : '-').join(''));
  const out = Object.assign({}, extra, { name, biome, palette, tiles, levels: levelRows, paint, objects: objects.map(o => Object.assign({}, o)) });
  if (SQ.size) out.square = [...SQ].map(k => k.split(',').map(Number)).sort((a, b) => a[1] - b[1] || a[0] - b[0]);
  return out;
}

function snapshot() { return JSON.stringify({ T, Hh, Pn, objects, N, extra, SQ: [...SQ] }); }
function restore(s) {
  const d = JSON.parse(s);
  T = d.T; Hh = d.Hh; Pn = d.Pn; objects = d.objects; extra = d.extra || {}; SQ = new Set(d.SQ || []);
  if (window.refreshSettings) refreshSettings();
  if (d.N !== N) { N = d.N; resizeGrid(); }
  draw();
}
function resizeGrid() {
  S = Math.floor(640 / N);
  cv.width = N * S; cv.height = N * S;
  document.getElementById('size').value = String(N);
  if (window.resetView3d) window.resetView3d();
}

function levels() {
  const L = Hh.map(r => r.slice());
  for (let iter = 0; iter < 4 * N + 8; iter++) {
    let changed = false;
    for (let z = 0; z < N; z++) for (let x = 0; x < N; x++) {
      const t = T[z][x];
      let v;
      if (t === '#' || t === 'X') {
        let low = Infinity;
        for (const [dx, dy] of NB) if ((dx || dy) && inside(x + dx, z + dy)) low = Math.min(low, L[z + dy][x + dx]);
        v = Math.min(Hh[z][x], (low === Infinity ? L[z][x] : low) + 1);
      } else if (t === '~') {
        let high = -Infinity;
        for (const [dx, dy] of NB) {
          if (!(dx || dy) || !inside(x + dx, z + dy)) continue;
          const nt = T[z + dy][x + dx];
          if (nt === '#' || nt === 'X') continue;
          high = Math.max(high, nt === '~' ? L[z + dy][x + dx] : L[z + dy][x + dx] + 1);
        }
        v = high === -Infinity ? Hh[z][x] : Math.max(Hh[z][x], high - 1);
      } else continue;
      if (v !== L[z][x]) { L[z][x] = v; changed = true; }
    }
    if (!changed) break;
  }
  const slope = [];
  for (let z = 0; z < N; z++) {
    slope.push([]);
    for (let x = 0; x < N; x++) {
      let s = false;
      for (const [dx, dy] of NB) if (inside(x + dx, z + dy) && L[z + dy][x + dx] < L[z][x]) s = true;
      slope[z].push(s);
    }
  }
  return { L, slope };
}

function exitFront(x, z) {
  const f = [[0, 1], [0, -1], [1, 0], [-1, 0]].filter(([dx, dz]) => inside(x + dx, z + dz) && T[z + dz][x + dx] === '.');
  return f.length === 1 ? f[0] : null;
}

function exitProblems(lv) {
  const bad = [];
  for (let z = 0; z < N; z++) for (let x = 0; x < N; x++) {
    if (T[z][x] !== 'X') continue;
    const f = exitFront(x, z);
    if (!f) { bad.push([x, z]); continue; }
    let ok = true;
    const base = lv.L[z + f[1]][x + f[0]];
    for (let a = -1; a <= 1; a++) for (let b = -1; b <= 1; b++) {
      const dx = f[0] === 0 ? a : b, dz = f[0] === 0 ? b : a;
      const depth = f[0] === 0 ? dz * f[1] : dx * f[0];
      const want = base + (depth > 0 ? 0 : (depth === 0 ? 1 : 2));
      if (!inside(x + dx, z + dz) || lv.L[z + dz][x + dx] !== want) ok = false;
    }
    if (!ok) bad.push([x, z]);
  }
  return bad;
}

function objectAt(x, z) {
  for (let i = objects.length - 1; i >= 0; i--) {
    const o = objects[i];
    if (x >= o.x && x < o.x + (o.w || 1) && z >= o.z && z < o.z + (o.h || 1)) return i;
  }
  return -1;
}

function footprint(id, rot) {
  const p = PROPS[id];
  const w = p ? p.w || 1 : 1, h = p ? p.h || 1 : 1;
  return rot % 2 ? [h, w] : [w, h];
}

const ROCK_SHADES = ['#3a281e', '#5a4130', '#4a3426', '#3a281e', '#2e1f17', '#24170f'];
function draw() {
  if (!T.length) return;
  const lv = levels();
  for (let z = 0; z < N; z++) for (let x = 0; x < N; x++) {
    const t = T[z][x], edge = edgeFor(x, z, lv);
    const path = edge && edge.fill ? texPath(edge.fill) : texPath(Pn[z][x]), img = path && t !== 'X' ? image(path) : null;
    const sheet = edge && edge.sheet ? image(edge.sheet) : null;
    if (sheet) {
      const w = sheet.width, h = sheet.height, [nw, ne, , sw] = edge.corners;
      const ax = nw[0] * w, ay = (1 - nw[1]) * h, bx = ne[0] * w, by = (1 - ne[1]) * h, cx = sw[0] * w, cy = (1 - sw[1]) * h;
      const det = (bx - ax) * (cy - ay) - (cx - ax) * (by - ay);
      if (Math.abs(det) > 1e-6) {
        const i00 = (cy - ay) / det, i01 = -(cx - ax) / det, i10 = -(by - ay) / det, i11 = (bx - ax) / det;
        const a = S * i00, c = S * i01, b = S * i10, d = S * i11;
        ctx.save();
        ctx.beginPath(); ctx.rect(x * S, z * S, S, S); ctx.clip();
        ctx.setTransform(a, b, c, d, x * S - a * ax - c * ay, z * S - b * ax - d * ay);
        ctx.drawImage(sheet, 0, 0);
        ctx.restore();
      }
    } else if (img) {
      const tw = img.width, th = img.height, sx = (x * 16) % tw, sy = (z * 16) % th;
      ctx.drawImage(img, sx, sy, Math.min(16, tw - sx), Math.min(16, th - sy), x * S, z * S, S, S);
    } else {
      ctx.fillStyle = t === 'X' ? '#000' : t === '~' ? '#4a7fc0' : t === '.' ? '#6fbf4a' : ROCK_SHADES[Math.max(0, Math.min(5, Hh[z][x]))];
      ctx.fillRect(x * S, z * S, S, S);
    }
    if (t === '#' && img) { ctx.fillStyle = 'rgba(30,18,10,0.35)'; ctx.fillRect(x * S, z * S, S, S); }
    if (t !== 'X') {
      if (lv.slope[z][x]) { ctx.fillStyle = t === '.' ? 'rgba(0,0,0,0.38)' : 'rgba(0,0,0,0.22)'; ctx.fillRect(x * S, z * S, S, S); }
      const unusual = (t === '#' && (Hh[z][x] !== 2 || Pn[z][x])) || (t !== '#' && Hh[z][x] !== 0);
      if (unusual && S >= 10) {
        ctx.fillStyle = 'rgba(255,255,255,0.85)';
        ctx.font = Math.max(8, Math.floor(S * 0.5)) + 'px system-ui';
        ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
        ctx.fillText(String(Hh[z][x]), x * S + S / 2, z * S + S / 2 + 1);
      }
    }
  }
  for (let z = 0; z < N; z++) for (let x = 0; x < N; x++) {
    if (T[z][x] !== 'X') continue;
    ctx.strokeStyle = '#e0a458'; ctx.lineWidth = 2;
    ctx.strokeRect(x * S + 2, z * S + 2, S - 4, S - 4);
    const f = exitFront(x, z);
    if (f) {
      ctx.fillStyle = '#e0a458';
      ctx.beginPath();
      const cx = x * S + S / 2, cz = z * S + S / 2;
      ctx.moveTo(cx + f[0] * S * 0.35, cz + f[1] * S * 0.35);
      ctx.lineTo(cx - f[1] * S * 0.25, cz + f[0] * S * 0.25);
      ctx.lineTo(cx + f[1] * S * 0.25, cz - f[0] * S * 0.25);
      ctx.fill();
    }
  }
  ctx.strokeStyle = '#ffffff'; ctx.lineWidth = Math.max(1.5, S / 8);
  for (const k of SQ) {
    const [x, z] = k.split(',').map(Number);
    if (!inside(x, z)) continue;
    const m = S * 0.2, l = S * 0.45;
    ctx.beginPath(); ctx.moveTo(x * S + m, z * S + m + l); ctx.lineTo(x * S + m, z * S + m); ctx.lineTo(x * S + m + l, z * S + m); ctx.stroke();
  }
  for (const o of objects) {
    const p = PROPS[o.key];
    const w = o.w || 1, h = o.h || 1;
    ctx.fillStyle = 'rgba(224,164,88,0.35)';
    ctx.fillRect(o.x * S, o.z * S, w * S, h * S);
    const icon = p && p.icon ? image('icon:' + o.key) : null;
    if (icon) ctx.drawImage(icon, o.x * S, o.z * S, w * S, h * S);
    ctx.strokeStyle = '#e0a458'; ctx.lineWidth = 1.5;
    ctx.strokeRect(o.x * S + 1, o.z * S + 1, w * S - 2, h * S - 2);
  }
  ctx.strokeStyle = 'rgba(255,255,255,0.10)'; ctx.lineWidth = 1;
  for (let i = 0; i <= N; i++) {
    ctx.beginPath(); ctx.moveTo(i * S + 0.5, 0); ctx.lineTo(i * S + 0.5, N * S); ctx.stroke();
    ctx.beginPath(); ctx.moveTo(0, i * S + 0.5); ctx.lineTo(N * S, i * S + 0.5); ctx.stroke();
  }
  for (let i = 0; i <= N; i += 8) {
    ctx.strokeStyle = i % 32 === 0 && i > 0 && i < N ? 'rgba(224,164,88,0.8)' : 'rgba(255,255,255,0.3)';
    ctx.beginPath(); ctx.moveTo(i * S + 0.5, 0); ctx.lineTo(i * S + 0.5, N * S); ctx.stroke();
    ctx.beginPath(); ctx.moveTo(0, i * S + 0.5); ctx.lineTo(N * S, i * S + 0.5); ctx.stroke();
  }
  const bad = exitProblems(lv);
  ctx.strokeStyle = '#e5484d'; ctx.lineWidth = 2;
  for (const [x, z] of bad) ctx.strokeRect(x * S + 1, z * S + 1, S - 2, S - 2);
  if (rectStart && hover) {
    const [x0, z0, x1, z1] = rectBounds(rectStart, hover);
    ctx.strokeStyle = '#e0a458'; ctx.lineWidth = 2;
    ctx.strokeRect(x0 * S + 1, z0 * S + 1, (x1 - x0 + 1) * S - 2, (z1 - z0 + 1) * S - 2);
  } else if (hover) {
    let [w, h] = tool === 'object' && curObj ? footprint(curObj, curRot) : [1, 1];
    ctx.strokeStyle = '#e0a458'; ctx.lineWidth = 2;
    ctx.strokeRect(hover[0] * S + 1, hover[1] * S + 1, w * S - 2, h * S - 2);
  }
  const counts = {};
  T.flat().forEach(c => counts[c] = (counts[c] || 0) + 1);
  const exits = counts['X'] || 0;
  let info = BIOMES[biome].label + ' &middot; ' + (counts['.'] || 0) + ' floor, ' + (counts['~'] || 0) + ' water, ' + objects.length + ' object(s), ' + exits + ' exit';
  if (hover) {
    const [hx, hz] = hover, t = T[hz][hx];
    const kind = { '.': 'floor', '#': 'rock', '~': 'water', 'X': 'exit' }[t];
    info += '<br>tile ' + hx + ', ' + hz + ': ' + kind + ' set to ' + Hh[hz][hx] + ' &middot; level ' + lv.L[hz][hx] + (lv.slope[hz][hx] ? ' (bank, not walkable)' : '') + ' &middot; ' + texLabel(Pn[hz][hx]);
  }
  document.getElementById('status').innerHTML = info;
  const warn = [];
  if (exits < 1) warn.push('A hideaway needs an exit.');
  if (bad.length) warn.push(bad.length + ' exit(s) need a straight wall two storeys above the floor in front, 3 tiles wide (marked red).');
  let cliffs = 0;
  for (let z = 0; z < N; z++) for (let x = 0; x < N; x++) if (T[z][x] === '.') for (const [dx, dy] of NB) if (inside(x + dx, z + dy) && T[z + dy][x + dx] === '.' && Hh[z + dy][x + dx] - Hh[z][x] > 1) { cliffs++; break; }
  if (cliffs) warn.push(cliffs + ' floor tile(s) sit next to floor two or more levels higher; leave a tile between level changes.');
  const missing = objects.filter(o => !PROPS[o.key]).length;
  if (missing) warn.push(missing + ' object(s) are not in the catalogue.');
  document.getElementById('warnings').textContent = warn.join(' ');
  store('ugHideawayEditor2', JSON.stringify(toFile()));
  if (window.schedule3d) window.schedule3d();
}

function rectBounds(a, b) { return [Math.min(a[0], b[0]), Math.min(a[1], b[1]), Math.max(a[0], b[0]), Math.max(a[1], b[1])]; }
function tileAt(e) {
  const r = cv.getBoundingClientRect();
  const x = Math.floor((e.clientX - r.left) / r.width * N), z = Math.floor((e.clientY - r.top) / r.height * N);
  return inside(x, z) ? [x, z] : null;
}

function apply(x, z) {
  const t = T[z][x];
  if (tool === '.') {
    if (t !== '.') Pn[z][x] = curTex && curTex !== 'rock' && curTex !== '@liquid' ? curTex : '@floor';
    T[z][x] = '.'; Hh[z][x] = floorLevel;
  } else if (tool === '#') {
    if (t !== '#') Pn[z][x] = null;
    T[z][x] = '#'; Hh[z][x] = rockHeight;
  } else if (tool === '~') {
    if (t !== '~') Pn[z][x] = '@liquid';
    T[z][x] = '~'; Hh[z][x] = liquidLevel;
  } else if (tool === 'X') {
    T[z][x] = 'X'; Hh[z][x] = 9; Pn[z][x] = null;
  } else if (tool === 'height') {
    if (t === '#') Hh[z][x] = rockHeight;
    else if (t === '~') Hh[z][x] = liquidLevel;
    else if (t === '.') Hh[z][x] = floorLevel;
  } else if (tool === 'paint') {
    if (t !== 'X') Pn[z][x] = curTex;
  } else if (tool === 'square') {
    if (squareAdd) SQ.add(x + ',' + z); else SQ.delete(x + ',' + z);
  } else if (tool === 'erase') {
    const i = objectAt(x, z);
    if (i >= 0) objects.splice(i, 1);
  }
}

function placeObject(x, z) {
  if (!curObj) return;
  const [w, h] = footprint(curObj, curRot);
  if (x + w > N || z + h > N) return;
  for (let k = objects.length - 1; k >= 0; k--) {
    const o = objects[k];
    if (o.x < x + w && o.x + (o.w || 1) > x && o.z < z + h && o.z + (o.h || 1) > z) objects.splice(k, 1);
  }
  objects.push({ key: curObj, x, z, w, h, rot: curRot });
}

function commit() {
  if (before && before !== snapshot()) { undoStack.push(before); redoStack.length = 0; }
  before = null;
}

cv.addEventListener('contextmenu', e => e.preventDefault());
cv.addEventListener('pointerdown', e => {
  const t = tileAt(e); if (!t) return;
  const [x, z] = t;
  if (e.button === 2) {
    const k = T[z][x];
    if (k === '#') rockHeight = Hh[z][x]; else if (k === '~') liquidLevel = Hh[z][x]; else if (k === '.') floorLevel = Hh[z][x];
    if (Pn[z][x]) curTex = Pn[z][x];
    setTool(k); refreshPanels(); return;
  }
  before = snapshot();
  cv.setPointerCapture(e.pointerId);
  if (tool === 'object') { placeObject(x, z); commit(); draw(); return; }
  squareAdd = !SQ.has(x + ',' + z);
  if (e.shiftKey) { rectStart = t; hover = t; draw(); return; }
  painting = t; apply(x, z); draw();
});
cv.addEventListener('pointermove', e => {
  const t = tileAt(e); hover = t;
  if (painting && t) {
    const [ax, az] = painting, steps = Math.max(Math.abs(t[0] - ax), Math.abs(t[1] - az), 1);
    for (let i = 0; i <= steps; i++) apply(Math.round(ax + (t[0] - ax) * i / steps), Math.round(az + (t[1] - az) * i / steps));
    painting = t;
  }
  draw();
});
cv.addEventListener('pointerup', () => {
  if (rectStart && hover) {
    const [x0, z0, x1, z1] = rectBounds(rectStart, hover);
    for (let z = z0; z <= z1; z++) for (let x = x0; x <= x1; x++) apply(x, z);
  }
  painting = false; rectStart = null; commit(); draw();
});
cv.addEventListener('pointerleave', () => { if (!painting && !rectStart) { hover = null; draw(); } });

function setTool(t) {
  tool = t;
  document.querySelectorAll('[data-tool]').forEach(b => b.classList.toggle('on', b.dataset.tool === t));
  refreshPanels();
}
document.querySelectorAll('[data-tool]').forEach(b => b.addEventListener('click', () => setTool(b.dataset.tool)));

function refreshPanels() {
  document.querySelectorAll('#floorLevels button').forEach(b => b.classList.toggle('on', +b.dataset.v === floorLevel));
  document.querySelectorAll('#rockHeights button').forEach(b => b.classList.toggle('on', +b.dataset.v === rockHeight));
  document.querySelectorAll('#liquidLevels button').forEach(b => b.classList.toggle('on', +b.dataset.v === liquidLevel));
  document.querySelectorAll('#texPalette button').forEach(b => b.classList.toggle('on', tool === 'paint' && (b.dataset.key || null) === (curTex || null) && b.dataset.key !== undefined));
  document.querySelectorAll('#objPalette button').forEach(b => b.classList.toggle('on', tool === 'object' && b.dataset.id === curObj));
}

function levelButtons(id, values, set, toolFor) {
  for (const v of values) {
    const b = document.createElement('button'); b.textContent = v; b.dataset.v = v;
    b.onclick = () => { set(v); if (tool !== toolFor && tool !== 'height') setTool(toolFor); refreshPanels(); };
    document.getElementById(id).appendChild(b);
  }
}
levelButtons('floorLevels', [-3, -2, -1, 0, 1, 2, 3], v => { floorLevel = v; }, '.');
levelButtons('rockHeights', [-1, 0, 1, 2, 3, 4, 5], v => { rockHeight = v; }, '#');
levelButtons('liquidLevels', [-3, -2, -1, 0, 1], v => { liquidLevel = v; }, '~');

function buildTexPalette() {
  const pal = document.getElementById('texPalette');
  pal.innerHTML = '';
  const typed = new Set(['floor', 'floor2', 'path', 'liquid'].map(s => BIOMES[biome][s]));
  const keys = [null, 'rock', 'cave', '@floor', '@floor2', '@path', '@liquid'].concat(FLOORS.filter(f => !typed.has(f)));
  for (const k of keys) {
    const b = document.createElement('button');
    if (k !== null) b.dataset.key = k; else b.dataset.key = '';
    const th = document.createElement('span'); th.className = 'thumb';
    const p = texPath(k);
    th.style.background = p ? 'url(' + HTEX[p] + ') 0 0 / 20px 20px' : '#000';
    const nm = document.createElement('span'); nm.className = 'name';
    nm.textContent = k === null ? 'None' : k === 'rock' ? 'Rock top' : k === 'cave' ? 'Cave floor' : k[0] === '@' ? { '@floor': 'Type 1', '@floor2': 'Type 2', '@path': 'Type path', '@liquid': 'Type liquid' }[k] : k;
    b.title = texLabel(k);
    b.append(th, nm);
    b.onclick = () => { curTex = k; setTool('paint'); };
    pal.appendChild(b);
  }
  document.querySelectorAll('#texPalette button').forEach(b => { if (b.dataset.key === '') b.dataset.key = ''; });
  refreshPanels();
}

function buildObjPalette() {
  const pal = document.getElementById('objPalette');
  pal.innerHTML = '';
  const ids = Object.keys(PROPS);
  if (!ids.length) { document.getElementById('objHint').textContent = 'No objects in the catalogue yet.'; return; }
  for (const id of ids) {
    const p = PROPS[id];
    if (p.icon && !HTEX['icon:' + id]) HTEX['icon:' + id] = p.icon;
    const b = document.createElement('button'); b.dataset.id = id;
    const th = document.createElement('span'); th.className = 'thumb icon';
    th.style.backgroundImage = p.icon ? 'url(' + p.icon + ')' : 'none';
    const nm = document.createElement('span'); nm.className = 'name'; nm.textContent = p.label;
    b.title = p.label + ' (' + (p.w || 1) + 'x' + (p.h || 1) + ' tiles)';
    b.append(th, nm);
    b.onclick = () => { curObj = id; setTool('object'); };
    pal.appendChild(b);
  }
}

document.getElementById('rotate').onclick = () => { curRot = (curRot + 1) % 4; draw(); };
document.addEventListener('keydown', e => {
  if (e.target.tagName === 'INPUT') return;
  const keys = { 1: '.', 2: '#', 3: '~', 4: 'X', 5: 'height', 6: 'paint', 7: 'object', 8: 'erase', 9: 'square' };
  if (keys[e.key]) { if (keys[e.key] === 'object' && !curObj) return; setTool(keys[e.key]); }
  if (e.key === 'r' || e.key === 'R') { curRot = (curRot + 1) % 4; draw(); }
  if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'z') { e.preventDefault(); e.shiftKey ? redo() : undo(); }
  if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'y') { e.preventDefault(); redo(); }
});
function undo() { if (!undoStack.length) return; redoStack.push(snapshot()); restore(undoStack.pop()); }
function redo() { if (!redoStack.length) return; undoStack.push(snapshot()); restore(redoStack.pop()); }
document.getElementById('undo').onclick = undo;
document.getElementById('redo').onclick = redo;

const biomeSel = document.getElementById('biome');
for (const [k, b] of Object.entries(BIOMES)) {
  const o = document.createElement('option'); o.value = k; o.textContent = b.label; biomeSel.appendChild(o);
}
function setBiome(b) { biome = b; biomeSel.value = b; buildTexPalette(); refreshSettings(); draw(); }
biomeSel.onchange = () => setBiome(biomeSel.value);

function fillSelect(id, entries) {
  const s = document.getElementById(id);
  for (const [v, label] of entries) { const o = document.createElement('option'); o.value = v; o.textContent = label; s.appendChild(o); }
}
const pretty = s => s.replace(/^(BACKGROUND|TERRAIN)_/, '').toLowerCase().replace(/_/g, ' ').replace(/^./, c => c.toUpperCase());
fillSelect('walls', [['', 'Type default']].concat(Object.entries(WALLS).map(([k, w]) => [k, w.label])));
fillSelect('lighting', [['', 'Default for the cave walls']].concat(Object.entries(LIGHTINGS)));
fillSelect('battleBg', BGS.map(b => [b, pretty(b)]));
fillSelect('battleTerrain', TERRAINS.map(t => [t, pretty(t)]));
fillSelect('waterBattleBg', BGS.map(b => [b, pretty(b)]));
fillSelect('weather', [['OVERWORLD_WEATHER_CLEAR', 'None'], ['OVERWORLD_WEATHER_COLD_MIST', 'Cold mist (Route 216, no snow)'], ['OVERWORLD_WEATHER_BLIZZARD', 'Cold mist and blizzard (Route 217)'],
  ['OVERWORLD_WEATHER_HEAVY_SNOW', 'Heavy snow'], ['OVERWORLD_WEATHER_SNOWING', 'Snowfall'], ['OVERWORLD_WEATHER_FOG', 'Fog'],
  ['OVERWORLD_WEATHER_29', 'Blue glow (Snowpoint Temple)'], ['OVERWORLD_WEATHER_28', 'Red glow (Stark Mountain)']]);
const previewImages = {};
function previewImage(src, then) {
  if (!src) return null;
  if (previewImages[src]) return previewImages[src].complete ? previewImages[src] : null;
  const img = new Image();
  img.onload = then;
  img.src = src;
  previewImages[src] = img;
  return null;
}
function drawPreviews() {
  const c = document.getElementById('battlePreview'), g = c.getContext('2d');
  g.imageSmoothingEnabled = false;
  g.fillStyle = '#000'; g.fillRect(0, 0, 256, 192);
  const time = battleTime();
  const bgName = extra.battle_bg || 'BACKGROUND_CAVE_3';
  const terrain = extra.battle_terrain || DEFAULT_TERRAIN[biome] || 'TERRAIN_CAVE';
  const bgs = BATTLE.backgrounds[bgName] || {};
  const bg = previewImage(bgs[time] || bgs.day, drawPreviews);
  if (bg) g.drawImage(bg, 0, 0);
  const t = BATTLE.terrains[terrain] || {};
  const groundTime = extra.battle_time ? time : 'day';
  const enemy = t.enemy ? previewImage(t.enemy[groundTime] || t.enemy.day, drawPreviews) : null;
  const player = t.player ? previewImage(t.player[groundTime] || t.player.day, drawPreviews) : null;
  if (enemy) g.drawImage(enemy, 184 - enemy.width / 2, 92 - enemy.height / 2);
  if (player) g.drawImage(player, 64 - player.width / 2, 132 - player.height / 2);
  const lc = document.getElementById('lightPreview'), l = lc.getContext('2d');
  const seg = LIGHTING[currentLighting()];
  const img = l.createImageData(96, 96);
  const refMax = Math.max(...lightAt(LIGHTING.reference, [0, 0.5, 0.866]));
  for (let y = 0; y < 96; y++) for (let x = 0; x < 96; x++) {
    const nx = (x - 48) / 40, ny = (48 - y) / 40, r2 = nx * nx + ny * ny, i = (y * 96 + x) * 4;
    if (r2 > 1 || !seg) { img.data[i + 3] = 255; continue; }
    const nz = Math.sqrt(1 - r2);
    const col = lightAt(seg, [nx, ny * 0.5 + nz * 0.5, ny * -0.5 + nz * 0.866]);
    for (let k = 0; k < 3; k++) img.data[i + k] = Math.min(255, Math.round(col[k] / refMax * 235));
    img.data[i + 3] = 255;
  }
  l.putImageData(img, 0, 0);
  const tint = lightingTint().map(v => Math.round(v * 100));
  document.getElementById('lightText').innerHTML = '<b>' + ((seg || {}).label || currentLighting()) + '</b><br>' +
    (seg && seg.fixed ? 'Map tint: ' + tint.join(' / ') + '% (red / green / blue)' : 'Map colours are left as they are; only characters are lit.') +
    '<br>Battle palette: ' + battleTime();
}

const ENC_SLOTS = 12, ENC_RATIO = [20, 20, 10, 10, 10, 10, 5, 5, 4, 4, 1, 1];
const SPECIES_BY_ID = {}, SPECIES_BY_NAME = {};
for (const s of SPECIES) { SPECIES_BY_ID[s.id] = s; SPECIES_BY_NAME[s.name.toLowerCase()] = s; }
document.getElementById('speciesList').innerHTML = SPECIES.map(s => '<option value="' + s.name.replace(/"/g, '&quot;') + '">').join('');
let encKind = 'land';
function encData() {
  const e = extra.encounters || {};
  const out = { land_rate: e.land_rate || 0, water_rate: e.water_rate || 0, land: [], water: [] };
  for (const k of ['land', 'water'])
    for (let i = 0; i < ENC_SLOTS; i++) {
      const s = (e[k] || [])[i] || {};
      out[k].push({ species: s.species || 'SPECIES_NONE', min: s.min || 1, max: s.max || s.min || 1 });
    }
  return out;
}
function setEnc(fn) {
  before = snapshot();
  const d = encData();
  fn(d);
  const empty = ['land', 'water'].every(k => !d[k + '_rate'] && d[k].every(s => s.species === 'SPECIES_NONE'));
  if (empty) delete extra.encounters; else extra.encounters = d;
  commit();
  store('ugHideawayEditor2', JSON.stringify(toFile()));
  refreshEncounters();
}
function refreshEncounters() {
  const d = encData(), rows = d[encKind];
  document.querySelectorAll('[data-enc]').forEach(b => b.classList.toggle('on', b.dataset.enc === encKind));
  document.getElementById('encRate').value = d[encKind + '_rate'];
  document.getElementById('encRateHint').textContent = d[encKind + '_rate'] ? '' : 'off';
  const body = document.getElementById('encRows');
  if (body.children.length !== ENC_SLOTS) {
    body.innerHTML = '';
    for (let i = 0; i < ENC_SLOTS; i++) {
      const tr = document.createElement('tr');
      tr.innerHTML = '<td class="num">' + (i + 1) + '</td><td><img class="mon" alt=""></td>' +
        '<td><input class="species" list="speciesList" placeholder="None"></td>' +
        '<td><input class="lv min" type="number" min="1" max="100"></td>' +
        '<td><input class="lv max" type="number" min="1" max="100"></td>' +
        '<td>' + ENC_RATIO[i] + '%</td><td>' + ENC_RATIO[i] + '</td>';
      const sp = tr.querySelector('.species'), mn = tr.querySelector('.min'), mx = tr.querySelector('.max');
      sp.onchange = () => {
        const v = sp.value.trim().toLowerCase();
        const s = v === '' ? null : SPECIES_BY_NAME[v];
        if (v !== '' && !s) { sp.classList.add('bad'); return; }
        setEnc(d => { d[encKind][i].species = s ? s.id : 'SPECIES_NONE'; });
      };
      const level = (el, key) => () => {
        const n = Math.max(1, Math.min(100, parseInt(el.value, 10) || 1));
        setEnc(d => {
          const slot = d[encKind][i];
          slot[key] = n;
          if (key === 'min' && slot.max < n) slot.max = n;
          if (key === 'max' && slot.min > n) slot.min = n;
        });
      };
      mn.onchange = level(mn, 'min'); mx.onchange = level(mx, 'max');
      body.appendChild(tr);
    }
  }
  rows.forEach((s, i) => {
    const tr = body.children[i], info = SPECIES_BY_ID[s.species];
    const sp = tr.querySelector('.species');
    sp.classList.remove('bad');
    if (document.activeElement !== sp) sp.value = info ? info.name : '';
    tr.querySelector('.min').value = s.min;
    tr.querySelector('.max').value = s.max;
    const img = tr.querySelector('.mon');
    if (info && info.icon) { img.src = info.icon; img.style.visibility = ''; } else { img.removeAttribute('src'); img.style.visibility = 'hidden'; }
  });
  const totals = {};
  rows.forEach((s, i) => { if (s.species !== 'SPECIES_NONE') totals[s.species] = (totals[s.species] || 0) + ENC_RATIO[i]; });
  document.getElementById('encSummary').innerHTML = Object.keys(totals).length ? '<b>Totals:</b> ' +
    Object.entries(totals).sort((a, b) => b[1] - a[1]).map(([k, v]) => (SPECIES_BY_ID[k] || { name: k }).name + ' ' + v + '%').join(', ') : '';
  const warn = [];
  for (const k of ['land', 'water'])
    if (d[k + '_rate'] && d[k].some(s => s.species === 'SPECIES_NONE'))
      warn.push((k === 'land' ? 'Land' : 'Water') + ' has empty slots, so its encounters will be turned off.');
  document.getElementById('encWarn').textContent = warn.join(' ');
}
document.querySelectorAll('[data-enc]').forEach(b => b.onclick = () => { encKind = b.dataset.enc; refreshEncounters(); });
document.getElementById('encRate').onchange = e => {
  const n = Math.max(0, Math.min(255, parseInt(e.target.value, 10) || 0));
  setEnc(d => { d[encKind + '_rate'] = n; });
};

function refreshSettings() {
  refreshEncounters();
  document.getElementById('walls').value = extra.walls || '';
  document.getElementById('lighting').value = extra.lighting || '';
  document.getElementById('brightness').value = Math.round(brightness() * 100);
  document.getElementById('brightnessValue').textContent = Math.round(brightness() * 100) + '%';
  document.getElementById('battleBg').value = extra.battle_bg || 'BACKGROUND_CAVE_3';
  document.getElementById('battleTerrain').value = extra.battle_terrain || DEFAULT_TERRAIN[biome] || 'TERRAIN_CAVE';
  document.getElementById('weather').value = extra.weather || 'OVERWORLD_WEATHER_CLEAR';
  document.getElementById('waterBattleBg').value = extra.water_battle_bg || 'BACKGROUND_WATER';
  document.getElementById('battleTime').value = extra.battle_time || '';
  document.getElementById('mapHeader').value = extra.header || '';
  document.getElementById('mapHeader').placeholder = autoHeader();
  drawPreviews();
}
function setting(key, value, dflt) {
  before = snapshot();
  if (value === '' || value === dflt) delete extra[key]; else extra[key] = value;
  commit();
  refreshSettings(); buildTexPalette(); draw();
}
document.getElementById('walls').onchange = e => setting('walls', e.target.value, '');
document.getElementById('lighting').onchange = e => setting('lighting', e.target.value, '');
document.getElementById('brightness').oninput = e => setting('brightness', +e.target.value / 100, 1);
document.getElementById('battleBg').onchange = e => setting('battle_bg', e.target.value, 'BACKGROUND_CAVE_3');
document.getElementById('battleTerrain').onchange = e => setting('battle_terrain', e.target.value, DEFAULT_TERRAIN[biome] || 'TERRAIN_CAVE');
document.getElementById('weather').onchange = e => setting('weather', e.target.value, 'OVERWORLD_WEATHER_CLEAR');
document.getElementById('waterBattleBg').onchange = e => setting('water_battle_bg', e.target.value, 'BACKGROUND_WATER');
document.getElementById('battleTime').onchange = e => setting('battle_time', e.target.value, '');
function autoHeader() {
  return 'MAP_HEADER_GRAND_UNDERGROUND_' + (document.getElementById('name').value || 'hideaway').toUpperCase().replace(/[^A-Z0-9]+/g, '_').replace(/^_+|_+$/g, '');
}
document.getElementById('mapHeader').onchange = e => {
  let v = e.target.value.trim().toUpperCase().replace(/[^A-Z0-9_]+/g, '_');
  if (v && !v.startsWith('MAP_HEADER_')) v = 'MAP_HEADER_GRAND_UNDERGROUND_' + v;
  setting('header', v, '');
};
document.getElementById('name').addEventListener('input', () => { document.getElementById('mapHeader').placeholder = autoHeader(); });

document.getElementById('size').onchange = e => {
  const n = parseInt(e.target.value, 10);
  if (n === N) return;
  if (n < N && !confirm('Shrinking to 32x32 keeps only the top-left quarter. Continue?')) { e.target.value = String(N); return; }
  before = snapshot();
  const nT = [], nH = [], nP = [];
  for (let z = 0; z < n; z++) {
    nT.push([]); nH.push([]); nP.push([]);
    for (let x = 0; x < n; x++) {
      const keep = z < N && x < N;
      nT[z].push(keep ? T[z][x] : '#'); nH[z].push(keep ? Hh[z][x] : 2); nP[z].push(keep ? Pn[z][x] : null);
    }
  }
  T = nT; Hh = nH; Pn = nP;
  objects = objects.filter(o => o.x + (o.w || 1) <= n && o.z + (o.h || 1) <= n);
  N = n; resizeGrid();
  undoStack.push(before); redoStack.length = 0; before = null;
  draw();
};

document.getElementById('new').onclick = () => {
  if (!confirm('Start a new hideaway? Unsaved changes are kept in Undo.')) return;
  before = snapshot();
  N = 32; blank(32); resizeGrid();
  document.getElementById('name').value = 'hideaway_' + biome;
  extra = {};
  undoStack.push(before); redoStack.length = 0; before = null;
  draw();
};

document.getElementById('name').addEventListener('input', draw);
document.getElementById('save').onclick = () => {
  const d = toFile();
  const blob = new Blob([JSON.stringify(d, null, 1)], { type: 'application/json' });
  const a = document.createElement('a');
  a.href = URL.createObjectURL(blob); a.download = d.name + '.json'; a.click();
  URL.revokeObjectURL(a.href);
};

let loadedName = null;
function openData(d, fallbackName) {
  const n = Array.isArray(d.tiles) ? d.tiles.length : 0;
  if ((n !== 32 && n !== 64) || d.tiles.some(r => r.length !== n)) { alert('Not a 32x32 or 64x64 hideaway file'); return false; }
  extra = Object.assign({}, d);
  for (const k of ['tiles', 'name', 'biome', 'palette', 'heights', 'levels', 'paint', 'objects', 'square']) delete extra[k];
  biome = BIOMES[d.biome] ? d.biome : 'grassland';
  biomeSel.value = biome;
  fromFile(d);
  N = n; resizeGrid();
  document.getElementById('name').value = d.name || fallbackName || 'hideaway';
  loadedName = document.getElementById('name').value;
  buildTexPalette();
  refreshSettings();
  draw();
  return true;
}

{
  const sel = document.getElementById('installed');
  for (const [name, h] of Object.entries(INSTALLED)) {
    const o = document.createElement('option');
    o.value = name;
    o.textContent = name + (h.header ? ' (' + h.header.replace(/^MAP_HEADER_/, '') + ')' : '');
    sel.appendChild(o);
  }
  sel.onchange = () => {
    const h = INSTALLED[sel.value];
    sel.value = '';
    if (!h) return;
    before = snapshot();
    if (openData(JSON.parse(JSON.stringify(h.data)), h.data.name)) { undoStack.push(before); redoStack.length = 0; }
    before = null;
  };
}

function idb(mode, fn) {
  return new Promise((resolve, reject) => {
    const req = indexedDB.open('ugHideawayEditor', 1);
    req.onupgradeneeded = () => req.result.createObjectStore('handles');
    req.onerror = () => reject(req.error);
    req.onsuccess = () => {
      const tx = req.result.transaction('handles', mode);
      const r = fn(tx.objectStore('handles'));
      tx.oncomplete = () => resolve(r && r.result);
      tx.onerror = () => reject(tx.error);
    };
  });
}
let repoDir = null;
async function hideawayFolder() {
  if (!repoDir) { try { repoDir = await idb('readonly', st => st.get('hideaways')); } catch (e) { repoDir = null; } }
  if (repoDir) {
    let perm = await repoDir.queryPermission({ mode: 'readwrite' });
    if (perm !== 'granted') perm = await repoDir.requestPermission({ mode: 'readwrite' });
    if (perm === 'granted') return repoDir;
  }
  alert('Choose the hideaways folder:\nsourplatinum/tools/underground_block_editor_assets/hideaways');
  const dir = await window.showDirectoryPicker({ id: 'ugHideaways', mode: 'readwrite' });
  if (dir.name !== 'hideaways' && !confirm('That folder is called "' + dir.name + '", not "hideaways". Save there anyway?')) return null;
  repoDir = dir;
  try { await idb('readwrite', st => st.put(dir, 'hideaways')); } catch (e) {}
  return dir;
}
document.getElementById('saveRepo').onclick = async () => {
  if (!window.showDirectoryPicker) { alert('Saving into a folder needs Chrome or Edge. Use "Download hideaway file" and copy it into the hideaways folder instead.'); return; }
  const d = toFile();
  const name = (d.name || '').trim();
  if (!/^[A-Za-z0-9_-]+$/.test(name)) { alert('Give the hideaway a name using only letters, numbers, _ and - first.'); return; }
  try {
    const dir = await hideawayFolder();
    if (!dir) return;
    let exists = false;
    try { await dir.getFileHandle(name + '.json'); exists = true; } catch (e) {}
    if (exists && name !== loadedName && !confirm(name + '.json already exists in the hideaways folder. Replace it?')) return;
    const fh = await dir.getFileHandle(name + '.json', { create: true });
    const w = await fh.createWritable();
    await w.write(JSON.stringify(d, null, 1));
    await w.close();
    loadedName = name;
    alert('Saved ' + name + '.json to the hideaways folder.\nRun install_hideaways.py to put it in the game.');
  } catch (e) {
    if (e && e.name === 'AbortError') return;
    alert('Could not save: ' + (e && e.message || e));
  }
};

document.getElementById('open').onchange = e => {
  const f = e.target.files[0]; if (!f) return;
  f.text().then(t => {
    before = snapshot();
    if (openData(JSON.parse(t), f.name.replace(/\.json$/, ''))) { undoStack.push(before); redoStack.length = 0; }
    before = null;
  });
  e.target.value = '';
};

buildObjPalette();
let start = null;
try { start = JSON.parse(load('ugHideawayEditor2') || 'null'); } catch (e) { start = null; }
if (!(start && openData(start))) {
  N = 32; blank(32); resizeGrid();
  document.getElementById('name').value = 'hideaway_grassland';
  buildTexPalette();
  draw();
}
setTool('.');
</script>
<script src="https://cdnjs.cloudflare.com/ajax/libs/three.js/r128/three.min.js"></script>
<script>
(function () {
  const view = document.getElementById('view');
  const canvas = document.getElementById('view3d');
  if (!window.THREE) {
    document.getElementById('viewHint').textContent = 'The 3D view needs an internet connection to load three.js.';
    return;
  }
  function Group() { return { pos: [], uv: [], col: [] }; }
  function push(g, p, uv, c) { g.pos.push(p[0], p[2], -p[1]); g.uv.push(uv[0], uv[1]); g.col.push(c[0], c[1], c[2]); }

  const fallback = {};
  function piece(sig) {
    if (KIT.pieces[sig]) return KIT.pieces[sig].tris;
    if (fallback[sig] === undefined) {
      let best = null;
      for (const cand of Object.keys(KIT.pieces)) {
        if (cand[4] !== sig[4]) continue;
        let score = 0;
        for (let i = 0; i < 9; i++) score += WEIGHTS[i] * Math.abs(+cand[i] - +sig[i]);
        if (!best || score < best[0]) best = [score, cand];
      }
      fallback[sig] = best ? best[1] : null;
    }
    return fallback[sig] ? KIT.pieces[fallback[sig]].tris : [];
  }
  const SQUARE_FACES = { N: '000111222', S: '222111000', W: '012012012', E: '210210210' };
  function clipHalf(tris, a, b, c) {
    const out = [];
    for (const t of tris) {
      const v = t.p.map((p, i) => [p, t.uv[i], t.c[i], a * p[0] + b * p[1] + c]);
      const poly = [];
      for (let i = 0; i < 3; i++) {
        const p = v[i], q = v[(i + 1) % 3];
        if (p[3] >= -1e-6) poly.push(p);
        if ((p[3] > 1e-6 && q[3] < -1e-6) || (p[3] < -1e-6 && q[3] > 1e-6)) {
          const s = p[3] / (p[3] - q[3]), mix = (u, w) => u.map((x, k) => x + (w[k] - x) * s);
          poly.push([mix(p[0], q[0]), mix(p[1], q[1]), mix(p[2], q[2]), 0]);
        }
      }
      for (let k = 1; k + 1 < poly.length; k++) {
        const tri = [poly[0], poly[k], poly[k + 1]];
        const area = (tri[1][0][0] - tri[0][0][0]) * (tri[2][0][1] - tri[0][0][1]) - (tri[2][0][0] - tri[0][0][0]) * (tri[1][0][1] - tri[0][0][1]);
        if (Math.abs(area) > 1e-6) out.push(Object.assign({}, t, { p: tri.map(q => q[0]), uv: tri.map(q => q[1]), c: tri.map(q => q[2]) }));
      }
    }
    return out;
  }
  function squarePiece(sig) {
    if (sig[4] !== '1' || Object.values(SQUARE_FACES).some(f => !KIT.pieces[f])) return null;
    const low = ['N', 'W', 'E', 'S'].filter((s, i) => sig[[1, 3, 5, 7][i]] === '0');
    const corners = [['N', 'W', 0], ['N', 'E', 2], ['S', 'W', 6], ['S', 'E', 8]].filter(k => sig[k[2]] === '0');
    let v, h, convex;
    if (low.length === 2 && low.filter(s => s === 'N' || s === 'S').length === 1) {
      v = low.find(s => s === 'N' || s === 'S'); h = low.find(s => s === 'W' || s === 'E'); convex = true;
    } else if (!low.length && corners.length === 1) {
      [v, h] = corners[0]; convex = false;
    } else return null;
    const dv = v === 'S' ? [0, 1, 0] : [0, -1, 16], dh = h === 'E' ? [-1, 0, 16] : [1, 0, 0];
    const diff = dv.map((x, k) => x - dh[k]), neg = diff.map(x => -x);
    return clipHalf(KIT.pieces[SQUARE_FACES[v]].tris, ...(convex ? neg : diff)).concat(clipHalf(KIT.pieces[SQUARE_FACES[h]].tris, ...(convex ? diff : neg)));
  }

  function transformedSig(sig, m) {
    const out = new Array(9);
    for (let i = 0; i < 9; i++) {
      const dx = i % 3 - 1, dy = Math.floor(i / 3) - 1;
      const tx = m[0] * dx + m[1] * dy, ty = m[2] * dx + m[3] * dy;
      out[(ty + 1) * 3 + tx + 1] = sig[i];
    }
    return out.join('');
  }
  function untransform(tris, m) {
    const det = m[0] * m[3] - m[1] * m[2];
    const ia = m[3] / det, ib = -m[1] / det, ic = -m[2] / det, id = m[0] / det;
    return tris.map(t => {
      let p = t.p.map(q => { const gx = q[0] - 8, gy = -(q[1] - 8); return [ia * gx + ib * gy + 8, -(ic * gx + id * gy) + 8, q[2]]; });
      let uv = t.uv, c = t.c;
      if (det < 0) { p = [p[0], p[2], p[1]]; uv = [uv[0], uv[2], uv[1]]; c = [c[0], c[2], c[1]]; }
      return { m: t.m, p, uv, c };
    });
  }
  const waterCache = {};
  function waterPiece(sig, kit) {
    const ck = kit + sig;
    if (waterCache[ck] !== undefined) return waterCache[ck];
    const pieces = WATER_KIT.kits[kit].pieces;
    let best = null;
    for (const m of SYMMETRIES) {
      const t = transformedSig(sig, m);
      if (pieces[t] && (!best || pieces[t].count > pieces[best[0]].count)) best = [t, m];
    }
    if (!best) {
      let score = null;
      for (const m of SYMMETRIES) {
        const t = transformedSig(sig, m);
        for (const cand of Object.keys(pieces)) {
          if (cand[4] !== t[4]) continue;
          let s = 0;
          for (let i = 0; i < 9; i++) if (cand[i] !== t[i]) s += WEIGHTS[i];
          s = s * 1e6 - pieces[cand].count;
          if (score === null || s < score) { score = s; best = [cand, m]; }
        }
      }
    }
    return (waterCache[ck] = best ? untransform(pieces[best[0]].tris, best[1]) : []);
  }

  function buildTerrain() {
    const lv = levels(), L = lv.L, SL = lv.slope;
    const isWater = (x, z, lvl) => inside(x, z) && T[z][x] === '~' && L[z][x] === lvl && !SL[z][x];
    function waterSig(x, z) {
      const lvl = L[z][x];
      if ((T[z][x] !== '.' && T[z][x] !== '~') || SL[z][x]) return null;
      let sig = '';
      for (let dy = -1; dy <= 1; dy++) for (let dx = -1; dx <= 1; dx++) {
        if (inside(x + dx, z + dy) && L[z + dy][x + dx] < lvl) return null;
        sig += isWater(x + dx, z + dy, lvl) ? 'w' : 'l';
      }
      return sig.includes('w') ? sig : null;
    }
    function nearestPaint(x, z, kind) {
      if (T[z][x] === kind && Pn[z][x]) return Pn[z][x];
      for (let k = 1; k < 5; k++) for (let dy = -k; dy <= k; dy++) for (let dx = -k; dx <= k; dx++) {
        if (Math.max(Math.abs(dx), Math.abs(dy)) !== k || !inside(x + dx, z + dy)) continue;
        if (T[z + dy][x + dx] === kind && Pn[z + dy][x + dx]) return Pn[z + dy][x + dx];
      }
      return kind === '~' ? '@liquid' : '@floor';
    }
    const shoreLand = (x, z, lvl) => inside(x, z) && L[z][x] === lvl && !SL[z][x] && T[z][x] === '.' && nameOf(Pn[z][x]) === SHORE.material;
    function shoreWater(x, z) {
      const lvl = L[z][x];
      if (!SHORE || T[z][x] !== '~' || !SHORE_LIQUIDS.includes(nameOf(nearestPaint(x, z, '~')))) return false;
      for (const [dx, dy] of NB) if (inside(x + dx, z + dy) && !isWater(x + dx, z + dy, lvl) && !shoreLand(x + dx, z + dy, lvl)) return false;
      return true;
    }
    function isShore(x, z) {
      if (T[z][x] === '~') return shoreWater(x, z);
      const lvl = L[z][x];
      if (!SHORE || !shoreLand(x, z, lvl)) return false;
      for (const [dx, dy] of NB) if (inside(x + dx, z + dy) && isWater(x + dx, z + dy, lvl) && !shoreWater(x + dx, z + dy)) return false;
      return true;
    }
    function shoreTris(x, z) {
      const lvl = L[z][x], base = lvl * STOREY;
      const land = (a, b) => inside(a, b) && !isWater(a, b, lvl);
      let mask = '';
      for (const [dx, dy] of EDGES.neighbours) mask += land(x + dx, z + dy) ? '1' : '0';
      const white = [1, 1, 1];
      if (mask === '00000000') {
        const q = [[0, 0], [16, 0], [16, 16], [0, 16]];
        return [[0, 1, 2], [0, 2, 3]].map(([a, b, d]) => ({ path: texPath(nearestPaint(x, z, '~')), p: [q[a], q[b], q[d]].map(([px, py]) => [px, py, base - 8]), uv: [[0, 0], [0, 0], [0, 0]], c: [white, white, white], w: true }));
      }
      const entry = SHORE.masks[mask] || SHORE.canonical[canonMask(mask)];
      if (!entry) return null;
      const corners = entry[(x % 2) + '' + (z % 2)] || Object.values(entry)[0];
      const high = (dx, dy) => land(x + dx, z) || land(x, z + dy) || land(x + dx, z + dy);
      const [nw, ne, se, sw] = [[0, 16, high(-1, -1)], [16, 16, high(1, -1)], [16, 0, high(1, 1)], [0, 0, high(-1, 1)]].map(([px, py, h]) => [px, py, h ? 0 : -8]);
      const tris = ne[2] !== sw[2] ? [[nw, se, ne], [nw, sw, se]] : [[nw, sw, ne], [ne, sw, se]];
      return tris.map(tri => ({ path: 'floors/hamabe', p: tri.map(p => [p[0], p[1], p[2] + base]), uv: tri.map(p => edgeUV(corners, p[0], p[1])), c: tri.map(p => p[2] === 0 ? [0.807, 0.807, 0.807] : white), w: false }));
    }
    function sunkFloor(x, z, o, under, cols) {
      const level = L[z][x];
      const reach = (dx, dy) => inside(x + dx, z + dy) && T[z + dy][x + dx] !== '~' && L[z + dy][x + dx] >= level ? 1 : 0;
      const x0 = -reach(-1, 0), x1 = 16 + reach(1, 0), y0 = -reach(0, 1), y1 = 16 + reach(0, -1), zz = o * STOREY - 0.4;
      const q = [[x0, y0], [x1, y0], [x1, y1], [x0, y1]];
      return [[0, 1, 2], [0, 2, 3]].map(([a, b, d]) => ({ path: texPath(under), p: [q[a], q[b], q[d]].map(([px, py]) => [px, py, zz]), uv: [[0, 0], [0, 0], [0, 0]], c: [cols[0], cols[0], cols[0]], w: true }));
    }
    const info = (x, z) => inside(x, z) ? [L[z][x], SL[z][x]] : null;
    const same = (a, b) => a && a[0] === b[0] && a[1] === b[1];
    function code(x, z) {
      const level = L[z][x], slope = SL[z][x];
      let centre, o;
      if (slope) {
        const base = level - 1;
        let lowFlat = false;
        for (const [dx, dy] of NB) if ((dx || dy) && same(info(x + dx, z + dy), [base, false])) lowFlat = true;
        [centre, o] = lowFlat ? [1, base] : [2, base - 1];
      } else { centre = 0; o = level; }
      let sig = '';
      for (const [dx, dy] of NB) {
        if (!dx && !dy) { sig += centre; continue; }
        const n = info(x + dx, z + dy);
        if (!n) { sig += '3'; continue; }
        const rel = n[0] - o;
        let v;
        if (n[1]) v = Math.max(0, Math.min(3, rel));
        else if (rel <= 0) v = 0;
        else if (rel === 1) v = centre !== 2 ? 2 : 1;
        else v = 3;
        sig += v;
      }
      return [sig, o];
    }
    function paintAt(x, z, level) {
      if (same(info(x, z), [level, false]) && Pn[z][x]) return Pn[z][x];
      for (let k = 1; k < 5; k++) for (let dy = -k; dy <= k; dy++) for (let dx = -k; dx <= k; dx++) {
        if (Math.max(Math.abs(dx), Math.abs(dy)) !== k) continue;
        if (same(info(x + dx, z + dy), [level, false]) && Pn[z + dy][x + dx]) return Pn[z + dy][x + dx];
      }
      return Pn[z][x] || '@floor';
    }
    function floorPaint(x, z, level, pts) {
      if (T[z][x] === '.' && same(info(x, z), [level, false]) && Pn[z][x]) return Pn[z][x];
      const rocky = rockyWall(x, z, level, lv);
      if (rocky) return rocky;
      const cx = pts.reduce((a, p) => a + p[0], 0) / pts.length, cy = pts.reduce((a, p) => a + p[1], 0) / pts.length;
      let best = null;
      for (const [dx, dy] of [[0, -1], [-1, 0], [1, 0], [0, 1], [-1, -1], [1, -1], [-1, 1], [1, 1]]) {
        const a = x + dx, b = z + dy;
        if (!same(info(a, b), [level, false]) || T[b][a] !== '.' || !Pn[b][a]) continue;
        const x0 = dx * 16, y0 = -dy * 16;
        const d = Math.hypot(Math.max(x0 - cx, 0, cx - x0 - 16), Math.max(y0 - cy, 0, cy - y0 - 16));
        if (!best || d < best[0] - 1e-6) best = [d, Pn[b][a]];
      }
      return best ? best[1] : paintAt(x, z, level);
    }
    const walls = 'walls_' + wallStyle() + '/';
    const matPath = m => WALL_TEXTURES.includes(m) ? walls + m : (m === 'dun_dhole' || m === 'dun_ent2') ? m : texPath(m);
    const tiles = [];
    for (let z = 0; z < N; z++) {
      tiles.push([]);
      for (let x = 0; x < N; x++) {
        const t = T[z][x], level = L[z][x], slope = SL[z][x];
        const out = [];
        const wsig = waterSig(x, z);
        const pondLiquid = wsig ? nameOf(nearestPaint(x, z, '~')) : null;
        const shore = wsig && !PONDS[pondLiquid] && isShore(x, z);
        const shoreOut = shore && t === '~' ? shoreTris(x, z) : null;
        if (shoreOut) {
          for (const tr of shoreOut) out.push(tr);
        } else if (wsig && PONDS[pondLiquid] && t === '~') {
          const liquid = nearestPaint(x, z, '~'), landPath = texPath(nearestPaint(x, z, '.'));
          for (const tr of pondTris(wsig, 16 * x, 16 * (N - z - 1))) {
            const path = tr.m === 'water' ? texPath(liquid) : tr.m === 'floor' ? landPath : PONDS[pondLiquid][tr.m];
            out.push({ path, p: tr.p.map(p => [p[0], p[1], p[2] + level * STOREY]), uv: tr.uv, c: tr.c, w: tr.w });
          }
        } else if (wsig && !PONDS[pondLiquid] && !(shore && t !== '~')) {
          const liquid = nearestPaint(x, z, '~'), lname = nameOf(liquid);
          const kit = WATER_KIT.kits[lname] ? lname : 'sea';
          const landPath = texPath(nearestPaint(x, z, '.'));
          const bankRim = BANK_RIM_FLOORS[landPath] || BANK_RIM_WALLS[wallStyle()] || null;
          for (const tr of waterPiece(wsig, kit)) {
            let path, world = false, uv = tr.uv;
            if (tr.m === 'floor') { path = landPath; world = true; }
            else if (tr.m === 'water') { path = texPath(liquid); world = true; }
            else if (tr.m === 'seaside3' && bankRim && HTEX[bankRim]) { path = bankRim; uv = bankUvs(tr.p, 16 * x, 16 * (N - z - 1)); }
            else { path = 'floors/' + tr.m; world = tr.m === 'puddle_b'; }
            const shade = (tr.m === 'water' || tr.m === 'puddle_b' || tr.m === 'lakep') ? 1 : 0.81;
            out.push({ path, p: tr.p.map(p => [p[0], p[1], p[2] + level * STOREY]), uv, c: tr.c.map(c => c.map(v => v * shade)), w: world });
          }
        } else if (!(!slope && (t === '#' || t === 'X') && !Pn[z][x])) {
          const [sig, o] = code(x, z);
          const topPaint = (t === '#' || t === 'X') ? Pn[z][x] : null;
          const edge = edgeFor(x, z, lv) || grassRim(x, z, lv);
          let sunk = false;
          for (const tr of (SQ.has(x + ',' + z) && squarePiece(sig)) || piece(sig)) {
            const zs = tr.p.map(p => p[2]);
            const flat = Math.max(...zs) - Math.min(...zs) < 0.01;
            let path, cols = tr.c, world = false;
            let uv = tr.uv;
            if (BASE_FLOORS.includes(tr.m) && Math.max(...zs) < 1 && edge && edge.fill) { path = texPath(edge.fill); world = true; }
            else if (BASE_FLOORS.includes(tr.m) && Math.max(...zs) < 1 && edge) {
              path = edge.sheet; uv = tr.p.map(p => edgeUV(edge.corners, p[0], p[1]));
              if (edge.sink && !sunk) {
                sunk = true;
                for (const s of sunkFloor(x, z, o, edge.under, cols)) out.push(s);
              } else if (edge.overlay) {
                out.push({ path: texPath(paintAt(x, z, o)), p: tr.p.map(p => [p[0], p[1], p[2] + o * STOREY]), uv: tr.uv, c: cols, w: true });
                out.push({ path, p: tr.p.map(p => [p[0], p[1], p[2] + o * STOREY + 0.4]), uv, c: cols, w: false });
                continue;
              }
            }
            else if (BASE_FLOORS.includes(tr.m) && Math.max(...zs) < 1) { path = slope && t === '#' && WALL_EDGES[wallStyle()] ? texPath(WALL_EDGES[wallStyle()]) : texPath(floorPaint(x, z, o, tr.p)); world = true; }
            else if (flat && (TOP_FLOORS.includes(tr.m) || BASE_FLOORS.includes(tr.m)) && topPaint && Math.abs(o * STOREY + zs[0] - level * STOREY) < 0.5) {
              path = texPath(topPaint); world = true; cols = [[0.81, 0.81, 0.81], [0.81, 0.81, 0.81], [0.81, 0.81, 0.81]];
            } else if (BASE_FLOORS.includes(tr.m)) path = walls + 'dun_floor';
            else if (tr.m === 'black') { path = walls + 'dun_floor2'; cols = [[0, 0, 0], [0, 0, 0], [0, 0, 0]]; }
            else path = matPath(tr.m);
            out.push({ path, p: tr.p.map(p => [p[0], p[1], p[2] + o * STOREY]), uv, c: cols, w: world });
          }
        }
        tiles[z].push(out);
      }
    }
    const stampedCells = new Set();
    for (let z = 0; z < N; z++) for (let x = 0; x < N; x++) {
      if (T[z][x] !== 'X') continue;
      const f = exitFront(x, z);
      if (!f) continue;
      const st = KIT.doors[FRONT_TO_DOOR[f[0] + ',' + f[1]]];
      const base = L[z + f[1]][x + f[0]];
      for (const cell of st.cells) {
        const xx = x + cell.dx, zz = z + cell.dy;
        if (!inside(xx, zz)) continue;
        const own = T[zz][xx] === '.' && L[zz][xx] === base && !stampedCells.has(xx + ',' + zz);
        const out = own ? tiles[zz][xx].filter(t => Math.max(...t.p.map(q => q[2])) < base * STOREY + 1) : [];
        stampedCells.add(xx + ',' + zz);
        for (const tr of cell.tris) {
          if (tr.m === 'black') continue;
          const p = tr.p.map(q => [q[0], q[1], q[2] + base * STOREY]);
          const ground = (BASE_FLOORS.includes(tr.m) || tr.m === 'dun_ent2') && Math.max(...tr.p.map(q => q[2])) < 1;
          if (ground && own) continue;
          if (ground) out.push({ path: texPath(paintAt(xx, zz, base)), p, uv: tr.uv, c: tr.c, w: true });
          else out.push({ path: matPath(tr.m), p, uv: tr.uv, c: tr.c, w: false });
        }
        tiles[zz][xx] = out;
      }
    }
    const RIM_FLOORS = {};
    const RIM_WIDTHS = {};
    const RIM_WALLS = {};
    const PATCH_EDGES = { seafoam_snow: 'decals/seafoam_snow_edge' };
    const PATCH_CORNERS = { seafoam_snow: 'decals/seafoam_snow_corner' };
    const PATCH_INNER = { seafoam_snow: 'decals/seafoam_snow_inner' };
    const wallPatch = WALL_EDGES[wallStyle()] || null;
    const higher = (x, z, lvl) => !inside(x, z) || (T[z][x] !== 'X' && (T[z][x] === '#' || L[z][x] > lvl));
    const flatAt = tiles.map(row => row.map(trs => {
      const zs = trs.flatMap(tr => tr.p.map(q => q[2]));
      return zs.length && Math.max(...zs) - Math.min(...zs) < 0.01 ? zs[0] : null;
    }));
    for (let z = 0; z < N; z++) for (let x = 0; x < N; x++) {
      const top = T[z][x] === '#' && !!wallPatch && flatAt[z][x] !== null && !!Pn[z][x];
      if ((T[z][x] !== '.' && !top) || (SL[z][x] && !top) || stampedCells.has(x + ',' + z) || !tiles[z][x].length) continue;
      const source = top
        ? (ax, az) => inside(ax, az) && T[az][ax] !== 'X' && !(flatAt[az][ax] !== null && Math.abs(flatAt[az][ax] - flatAt[z][x]) < 0.5)
        : (ax, az) => higher(ax, az, L[z][x]);
      let rim = null;
      for (const tr of tiles[z][x]) {
        const zs = tr.p.map(q => q[2]);
        if (Math.max(...zs) - Math.min(...zs) > 0.01) continue;
        if (RIM_FLOORS[tr.path]) { rim = RIM_FLOORS[tr.path]; break; }
        if (tr.path === walls + 'dun_floor' && RIM_WALLS[wallStyle()]) { rim = RIM_WALLS[wallStyle()]; break; }
      }
      if (top) rim = null;
      const fz = Math.min(...tiles[z][x].flatMap(tr => tr.p.map(q => q[2]))) + 0.4;
      const own = nameOf(Pn[z][x]);
      const col = tiles[z][x][0].c[0], gx = 16 * x, gy = 16 * (N - z - 1);
      const sides = {}, patchOf = {};
      for (const [dx, dz, side] of [[-1, 0, 'W'], [1, 0, 'E'], [0, -1, 'N'], [0, 1, 'S']]) {
        const nx = x + dx, nz = z + dz, ins = inside(nx, nz);
        if (rim && HTEX[rim] && !(ins && (T[nz][nx] === 'X' || (T[nz][nx] !== '#' && !(L[nz][nx] > L[z][x]))))) sides[side] = rim;
        else if (ins && T[nz][nx] === '.' && L[nz][nx] === L[z][x] && !SL[nz][nx] && PATCH_EDGES[nameOf(Pn[nz][nx])] && own !== nameOf(Pn[nz][nx])) {
          sides[side] = PATCH_EDGES[nameOf(Pn[nz][nx])];
          patchOf[side] = nameOf(Pn[nz][nx]);
        } else if (wallPatch && own !== wallPatch && source(nx, nz)) {
          sides[side] = PATCH_EDGES[wallPatch];
          patchOf[side] = wallPatch;
        }
      }
      const inner = [['W', 'S'], ['W', 'N'], ['E', 'S'], ['E', 'N']].filter(([a, b]) => patchOf[a] && patchOf[b] === patchOf[a] && PATCH_INNER[patchOf[a]] && HTEX[PATCH_INNER[patchOf[a]]]);
      const cut = (s, t) => inner.some(pr => pr.includes(s) && pr.includes(t));
      for (const [side, tex] of Object.entries(sides)) {
        if (!HTEX[tex]) continue;
        const W = RIM_WIDTHS[tex] || 8;
        let quad;
        if (side === 'W' || side === 'E') {
          const lo = cut(side, 'S') ? W : 0, hi = cut(side, 'N') ? 16 - W : 16;
          const [x0, x1] = side === 'W' ? [0, W] : [16 - W, 16];
          quad = [[x0, lo], [x1, lo], [x1, hi], [x0, hi]];
        } else {
          const lo = cut(side, 'W') ? W : 0, hi = cut(side, 'E') ? 16 - W : 16;
          const [y0, y1] = side === 'N' ? [16 - W, 16] : [0, W];
          quad = [[lo, y0], [hi, y0], [hi, y1], [lo, y1]];
        }
        const uvOf = ([px, py]) => side === 'W' ? [inset(px / W), (gy + py) / 32] : side === 'E' ? [inset((16 - px) / W), (gy + py) / 32]
          : side === 'N' ? [inset((16 - py) / W), (gx + px) / 32] : [inset(py / W), (gx + px) / 32];
        for (const [a, b, d] of [[0, 1, 2], [0, 2, 3]]) {
          const pts = [quad[a], quad[b], quad[d]];
          tiles[z][x].push({ path: tex, p: pts.map(q => [q[0], q[1], fz]), uv: pts.map(uvOf), c: [col, col, col], w: false });
        }
      }
      for (const [a, b] of inner) {
        const cx = a === 'W' ? 0 : 16, cy = b === 'S' ? 0 : 16;
        const xs = a === 'W' ? [0, 8] : [8, 16], ys = b === 'S' ? [0, 8] : [8, 16];
        const quad = [[xs[0], ys[0]], [xs[1], ys[0]], [xs[1], ys[1]], [xs[0], ys[1]]];
        const iuv = ([px, py]) => [inset(Math.abs(px - cx) / 8), inset(1 - Math.abs(py - cy) / 8)];
        for (const [i0, i1, i2] of [[0, 1, 2], [0, 2, 3]]) {
          const pts = [quad[i0], quad[i1], quad[i2]];
          tiles[z][x].push({ path: PATCH_INNER[patchOf[a]], p: pts.map(q => [q[0], q[1], fz]), uv: pts.map(iuv), c: [col, col, col], w: false });
        }
      }
      for (const [dx, dz] of [[1, 1], [-1, 1], [1, -1], [-1, -1]]) {
        const nx = x + dx, nz = z + dz;
        let patch;
        if (wallPatch && source(nx, nz)) patch = wallPatch;
        else if (!inside(nx, nz) || T[nz][nx] !== '.' || L[nz][nx] !== L[z][x] || SL[nz][nx]) continue;
        else patch = nameOf(Pn[nz][nx]);
        if (!PATCH_CORNERS[patch] || own === patch || !HTEX[PATCH_CORNERS[patch]]) continue;
        const has = (ax, az) => (inside(ax, az) && nameOf(Pn[az][ax]) === patch) || (patch === wallPatch && source(ax, az));
        if (has(nx, z) || has(x, nz)) continue;
        const xs = dx > 0 ? [8, 16] : [0, 8], ys = dz > 0 ? [0, 8] : [8, 16];
        const quad = [[xs[0], ys[0]], [xs[1], ys[0]], [xs[1], ys[1]], [xs[0], ys[1]]];
        const cuv = ([px, py]) => [inset((dx > 0 ? 16 - px : px) / 8), inset(1 - (dz > 0 ? py : 16 - py) / 8)];
        for (const [a, b, d] of [[0, 1, 2], [0, 2, 3]]) {
          const pts = [quad[a], quad[b], quad[d]];
          tiles[z][x].push({ path: PATCH_CORNERS[patch], p: pts.map(q => [q[0], q[1], fz]), uv: pts.map(cuv), c: [col, col, col], w: false });
        }
      }
    }
    const groups = {}, half = N * 8, tint = lightingTint(), bright = [0, 1, 2].map(k => brightness() * tint[k]);
    for (let z = 0; z < N; z++) for (let x = 0; x < N; x++) {
      const x0 = -half + 16 * x, y0 = half - 16 * (z + 1), gx0 = 16 * x, gy0 = 16 * (N - z - 1);
      for (const tr of tiles[z][x]) {
        const g = groups[tr.path] || (groups[tr.path] = Group());
        const scale = WORLD_SCALE[tr.path.split('/').pop()] || 1;
        const sz = (HSIZE[tr.path] || [16, 16]).map(v => v * scale);
        for (let k = 0; k < 3; k++) {
          const p = tr.p[k];
          const uv = tr.w ? [(gx0 + p[0]) / sz[0], (gy0 + p[1]) / sz[1]] : tr.uv[k];
          const wallShade = tr.path.includes('/dun_wall') ? ((WALLS[wallStyle()] || {}).shade ?? 1) : 1;
          push(g, [x0 + p[0], y0 + p[1], p[2]], uv, tr.c[k].map((v, j) => (tr.path === 'floors/magma' ? 1 : 1 - (1 - v) * wallShade) * bright[j]));
        }
      }
    }
    return { groups, L };
  }

  const renderer = new THREE.WebGLRenderer({ canvas, antialias: true });
  renderer.setPixelRatio(window.devicePixelRatio || 1);
  const scene = new THREE.Scene();
  scene.background = new THREE.Color(0x26232a);
  const camera = new THREE.PerspectiveCamera(30, 1, 10, 8000);
  const loader = new THREE.TextureLoader();
  const mats = {};
  function mat(src) {
    if (!mats[src]) {
      const t = loader.load(src, () => render());
      t.wrapS = t.wrapT = THREE.RepeatWrapping;
      t.magFilter = THREE.NearestFilter;
      t.minFilter = THREE.NearestFilter;
      const blend = src === HTEX['floors/' + WATER_KIT.bank];
      const see = TEX_ALPHA[src];
      if (see) t.format = THREE.RGBFormat;
      mats[src] = new THREE.MeshBasicMaterial({ map: t, vertexColors: true, side: THREE.DoubleSide, alphaTest: blend ? 0.02 : (see ? 0 : 0.1), transparent: blend || !!see, opacity: see || 1, depthWrite: !(blend || see) });
      const anim = ANIM_BY_SRC[src];
      if (anim) {
        const frames = anim.frames.map(f => {
          const ft = loader.load(f);
          ft.wrapS = ft.wrapT = THREE.RepeatWrapping;
          ft.magFilter = ft.minFilter = THREE.NearestFilter;
          if (see) ft.format = THREE.RGBFormat;
          return ft;
        });
        animated.push({ mat: mats[src], frames, steps: anim.steps, step: 0, count: 0 });
      }
    }
    return mats[src];
  }
  const ANIM_BY_SRC = {};
  for (const [k, a] of Object.entries(ANIM)) if (HTEX[k]) ANIM_BY_SRC[HTEX[k]] = a;
  const animated = [];
  setInterval(() => {
    let changed = false;
    for (const a of animated) {
      if (++a.count < a.steps[a.step][1]) continue;
      a.count = 0;
      a.step = (a.step + 1) % a.steps.length;
      const t = a.frames[a.steps[a.step][0]];
      if (a.mat.map !== t) { a.mat.map = t; changed = true; }
    }
    if (changed && !view.hidden && meshes.some(m => animated.some(a => a.mat === m.material))) render();
  }, 1000 / 30);
  const plain = new THREE.MeshBasicMaterial({ vertexColors: true, side: THREE.DoubleSide });
  let meshes = [];

  const cam = { theta: 0, phi: 0.95, dist: 1250, tx: 0, tz: 0 };
  function resetCam() { cam.theta = 0; cam.phi = 0.95; cam.dist = 1250 * N / 32; cam.tx = 0; cam.tz = 0; }
  window.resetView3d = () => { resetCam(); last = ''; window.schedule3d(); };
  function placeCamera() {
    const sp = Math.sin(cam.phi), cp = Math.cos(cam.phi);
    camera.position.set(cam.tx + cam.dist * sp * Math.sin(cam.theta), cam.dist * cp, cam.tz + cam.dist * sp * Math.cos(cam.theta));
    camera.lookAt(cam.tx, 0, cam.tz);
  }
  function resize() {
    const w = canvas.clientWidth || 640, h = canvas.clientHeight || 640;
    renderer.setSize(w, h, false);
    camera.aspect = w / h;
    camera.updateProjectionMatrix();
  }
  function render() { placeCamera(); renderer.render(scene, camera); }

  function addGroup(g, material, matrix) {
    const geo = new THREE.BufferGeometry();
    geo.setAttribute('position', new THREE.Float32BufferAttribute(g.pos, 3));
    geo.setAttribute('uv', new THREE.Float32BufferAttribute(g.uv, 2));
    geo.setAttribute('color', new THREE.Float32BufferAttribute(g.col, 3));
    const mesh = new THREE.Mesh(geo, material);
    if (matrix) mesh.applyMatrix4(matrix);
    scene.add(mesh);
    meshes.push(mesh);
  }

  function rebuild() {
    for (const m of meshes) { scene.remove(m); m.geometry.dispose(); }
    meshes = [];
    const built = buildTerrain();
    for (const [path, g] of Object.entries(built.groups)) addGroup(g, HTEX[path] ? mat(HTEX[path]) : plain);
    const half = N * 8;
    for (const o of objects) {
      const p = PROPS[o.key];
      const w = o.w || 1, h = o.h || 1;
      const cx = -half + 16 * (o.x + w / 2), cy = half - 16 * (o.z + h / 2), cz = built.L[o.z][o.x] * STOREY - (T[o.z][o.x] === '~' ? 8 : 0);
      const a = (o.rot || 0) * Math.PI / 2, ca = Math.round(Math.cos(a)), sa = Math.round(Math.sin(a));
      if (p && p.mesh) {
        for (const g of p.mesh) {
          const grp = Group();
          for (let i = 0, k = 0; i < g.pos.length; i += 3, k++) {
            const x = g.pos[i], y = g.pos[i + 1];
            push(grp, [cx + x * ca - y * sa, cy + x * sa + y * ca, cz + g.pos[i + 2]], [g.uv[2 * k], g.uv[2 * k + 1]], [0, 1, 2].map(j => g.col[3 * k + j] * brightness() * lightingTint()[j]));
          }
          addGroup(grp, g.img ? mat(g.img) : plain);
        }
      } else {
        const box = new THREE.Mesh(new THREE.BoxGeometry(16 * w - 2, 24, 16 * h - 2), new THREE.MeshBasicMaterial({ color: 0xe0a458, wireframe: true }));
        box.position.set(cx, cz + 12, -cy);
        scene.add(box); meshes.push(box);
      }
    }
    render();
  }

  let last = '', timer = null;
  window.schedule3d = () => {
    if (view.hidden || !T.length) return;
    const snap = biome + snapshot();
    if (snap === last) return;
    last = snap;
    clearTimeout(timer);
    timer = setTimeout(rebuild, 120);
  };

  let drag = null;
  canvas.addEventListener('contextmenu', e => e.preventDefault());
  canvas.addEventListener('pointerdown', e => { drag = { x: e.clientX, y: e.clientY, pan: e.button === 2 || e.shiftKey }; canvas.setPointerCapture(e.pointerId); });
  canvas.addEventListener('pointermove', e => {
    if (!drag) return;
    const dx = e.clientX - drag.x, dy = e.clientY - drag.y;
    drag.x = e.clientX; drag.y = e.clientY;
    if (drag.pan) {
      const k = cam.dist / 600, c = Math.cos(cam.theta), s = Math.sin(cam.theta);
      cam.tx -= (dx * c + dy * s) * k;
      cam.tz -= (-dx * s + dy * c) * k;
    } else {
      cam.theta -= dx * 0.008;
      cam.phi = Math.max(0.05, Math.min(1.5, cam.phi - dy * 0.008));
    }
    render();
  });
  canvas.addEventListener('pointerup', () => { drag = null; });
  canvas.addEventListener('wheel', e => { e.preventDefault(); cam.dist = Math.max(150, Math.min(6000, cam.dist * Math.exp(e.deltaY * 0.001))); render(); }, { passive: false });

  document.getElementById('resetView').onclick = () => { resetCam(); render(); };
  document.getElementById('toggle3d').onclick = function () {
    view.hidden = !view.hidden;
    this.classList.toggle('on', !view.hidden);
    try { localStorage.setItem('ugHideawayEditor3d', view.hidden ? '0' : '1'); } catch (e) {}
    if (!view.hidden) { resize(); last = ''; window.schedule3d(); }
  };
  let pref = null;
  try { pref = localStorage.getItem('ugHideawayEditor3d'); } catch (e) {}
  if (pref === '0') { view.hidden = true; document.getElementById('toggle3d').classList.remove('on'); }
  window.addEventListener('resize', () => { resize(); render(); });
  resize();
  resetCam();
  window.schedule3d();
})();
</script>
</body>
</html>
'''

out = (html.replace('__BIOMES__', json.dumps(biomes)).replace('__HTEX__', json.dumps(tex)).replace('__ANIM__', json.dumps(anims)).replace('__INSTALLED__', json.dumps(installed, separators=(',', ':'))).replace('__HSIZE__', json.dumps(sizes))
       .replace('__FLOORS__', json.dumps(floors)).replace('__PROPS__', json.dumps(props, separators=(',', ':')))
       .replace('__KIT__', json.dumps(kit, separators=(',', ':'))).replace('__EDGES__', json.dumps(edges, separators=(',', ':')))
       .replace('__WATER__', json.dumps(water_kit, separators=(',', ':'))).replace('__ALPHA__', json.dumps(alpha))
       .replace('__SPECIES__', json.dumps(species, separators=(',', ':')))
       .replace('__WALLS__', json.dumps(walls_info)).replace('__LIGHTING__', json.dumps(lighting_info)).replace('__BATTLE__', json.dumps(battle)).replace('__BGS__', json.dumps(backgrounds)).replace('__TERRAINS__', json.dumps(terrains)))
open(os.path.join(HERE, 'hideaway_editor.html'), 'w', encoding='utf-8').write(out)
print('wrote hideaway_editor.html with %d textures and %d objects' % (len(floors), len(props)))
