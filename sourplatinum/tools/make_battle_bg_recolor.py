import base64
import json
import os

import make_battle_previews as M

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'battle_bg_recolor.html')
BASES = [(12, 'Aaron'), (13, 'Bertha'), (14, 'Flint'), (15, 'Lucian')]
TIMES = ['day', 'evening', 'night']


def raw_palette(data):
    s = M.section(data, b'TTLP')
    size = M.struct.unpack_from('<I', data, s + 0x10)[0]
    raw = data[s + 0x18:s + 0x18 + size]
    return [M.struct.unpack_from('<H', raw, i)[0] & 0x7FFF for i in range(0, len(raw) - 1, 2)]


def index_map(tiles, w, entries, crop=(256, 192)):
    out = bytearray(crop[0] * crop[1])
    for i, e in enumerate(entries):
        block, k = divmod(i, 1024)
        tx, ty = (block % max(1, w // 256)) * 256 + (k % 32) * 8, (block // max(1, w // 256)) * 256 + (k // 32) * 8
        if tx >= crop[0] or ty >= crop[1]:
            continue
        idx, hf, vf = e & 0x3FF, (e >> 10) & 1, (e >> 11) & 1
        t = tiles[idx]
        for y in range(8):
            for x in range(8):
                out[(ty + y) * crop[0] + tx + x] = t[(7 - y if vf else y) * 8 + (7 - x if hf else x)]
    return out


def main():
    files = [M.lz(f) for f in M.narc_files(open(M.NARC, 'rb').read())]
    w, h, entries = M.nscr(files[2])
    tiles, bpp = M.ncgr(files[3 + BASES[0][0]])
    pixels = index_map(tiles, w, entries)
    bases = {}
    for b, name in BASES:
        bases[name] = {t: raw_palette(files[172 + b * 3 + k]) for k, t in enumerate(TIMES)}
    sub_tiles, sub_bpp = M.ncgr(files[28])
    base_pal = raw_palette(files[242])
    sw, sh, idle = M.nscr(files[0x31])
    idle_pixels = index_map(sub_tiles, sw, idle)
    mw, mh, menu = M.nscr(files[0x2A])
    overlay = []
    for i, e in enumerate(menu):
        block, k = divmod(i, 1024)
        tx, ty = (k % 32) * 8, (k // 32) * 8
        if block or ty >= 192:
            continue
        idx, hf, vf, pb = e & 0x3FF, (e >> 10) & 1, (e >> 11) & 1, e >> 12
        t = sub_tiles[idx]
        for y in range(8):
            for x in range(8):
                v = t[(7 - y if vf else y) * 8 + (7 - x if hf else x)]
                if v:
                    overlay.append([tx + x, ty + y, base_pal[pb * 16 + v]])
    menu_rgba = bytearray(256 * 192 * 4)
    for x, y, c in overlay:
        o = (y * 256 + x) * 4
        menu_rgba[o:o + 4] = bytes([(c & 31) * 255 // 31, ((c >> 5) & 31) * 255 // 31, ((c >> 10) & 31) * 255 // 31, 255])
    bottom = {name: raw_palette(files[0xF3 + b])[:16] for b, name in BASES}
    data = {'pixels': base64.b64encode(bytes(pixels)).decode(), 'bases': bases, 'times': TIMES,
            'bottomPixels': base64.b64encode(bytes(idle_pixels)).decode(), 'bottomMenu': base64.b64encode(bytes(menu_rgba)).decode(),
            'bottomBases': bottom}
    open(OUT, 'w', encoding='utf-8').write(HTML.replace('__DATA__', json.dumps(data, separators=(',', ':'))))
    print('wrote', OUT)


HTML = r'''<!doctype html>
<html><head><meta charset="utf-8"><title>Battle Background Recolour</title>
<style>
:root { color-scheme: dark; }
body { background:#1d1b20; color:#e6e1e5; font:14px system-ui, sans-serif; margin:16px; }
h1 { font-size:18px; margin:0 0 12px; }
.row { display:flex; gap:16px; flex-wrap:wrap; align-items:flex-start; }
.panel { background:#2a2730; border-radius:8px; padding:12px; }
canvas { image-rendering:pixelated; display:block; border-radius:4px; }
#view { width:512px; height:384px; cursor:crosshair; }
label { display:inline-flex; gap:6px; align-items:center; margin-right:12px; }
select, button, input[type=number] { background:#3a3640; color:#e6e1e5; border:1px solid #555; border-radius:4px; padding:4px 8px; }
button { cursor:pointer; }
.group { border:2px solid transparent; border-radius:8px; padding:8px; margin-bottom:8px; background:#322e38; }
.group.sel { border-color:#d0bcff; }
.group h3 { margin:0 0 6px; font-size:14px; display:flex; justify-content:space-between; align-items:center; }
.slider { display:grid; grid-template-columns:80px 1fr 48px; gap:6px; align-items:center; margin:2px 0; }
.slider input[type=range] { width:100%; }
#swatches { display:grid; grid-template-columns:repeat(17, 28px); gap:2px; }
.sw { width:28px; height:28px; border-radius:3px; cursor:pointer; position:relative; box-sizing:border-box; }
.sw.sel { outline:2px solid #fff; }
.sw.ov::after { content:''; position:absolute; right:1px; top:1px; width:5px; height:5px; border-radius:50%; background:#fff; }
#strip { width:100%; height:28px; }
.muted { color:#a59fae; font-size:12px; }
#entry { margin-top:8px; display:flex; gap:8px; align-items:center; flex-wrap:wrap; background:#322e38; border-radius:8px; padding:8px; min-height:30px; }
#entry input[type=color] { width:56px; height:32px; padding:0; border:1px solid #555; border-radius:4px; background:none; cursor:pointer; }
#bottomView { width:384px; height:288px; }
#bottomSw { display:grid; grid-template-columns:repeat(8, 32px); gap:3px; margin-top:8px; }
#bottomSw .sw { width:32px; height:32px; }
#bottomEntry { margin-top:8px; display:flex; gap:8px; align-items:center; flex-wrap:wrap; min-height:30px; }
#bottomEntry input[type=color] { width:56px; height:32px; padding:0; border:1px solid #555; border-radius:4px; background:none; cursor:pointer; }
#loupe { position:fixed; pointer-events:none; width:132px; height:132px; border-radius:50%; border:2px solid #fff; box-shadow:0 2px 10px rgba(0,0,0,.6); display:none; z-index:10; }
</style></head><body>
<h1>Battle Background Recolour</h1>
<div class="row">
  <div class="panel">
    <div style="margin-bottom:8px">
      <label>Start from <select id="base"></select></label>
      <label>Time <select id="time"></select></label>
      <label><input type="checkbox" id="compare"> Show original</label>
    </div>
    <canvas id="view" width="256" height="192"></canvas>
    <div class="muted" style="margin-top:6px">Click the picture to pick that colour's band and palette entry.</div>
    <div style="margin-top:10px"><b>Palette</b></div>
    <div class="muted" style="margin:2px 0 6px">Click a colour to select it and set it by hand below. A dot marks a hand-set colour.</div>
    <div id="swatches"></div>
    <div id="entry"></div>
    <div style="margin-top:10px; display:flex; gap:8px; flex-wrap:wrap">
      <button id="savePal">Download palettes (.pal x3)</button>
      <button id="savePng">Download preview PNG</button>
      <button id="saveRecipe">Download recipe</button>
      <button id="loadRecipe">Open recipe</button>
      <button id="reset">Reset all</button>
      <input type="file" id="recipeFile" accept=".json" hidden>
    </div>
  </div>
  <div style="display:flex; flex-direction:column; gap:16px; min-width:380px; flex:1; max-width:520px">
  <div class="panel">
    <div style="display:flex; justify-content:space-between; align-items:center; margin-bottom:6px">
      <b>Colour bands</b>
      <span><button id="addGroup">Add band</button> <button id="delGroup">Remove band</button></span>
    </div>
    <canvas id="strip" width="360" height="28"></canvas>
    <div class="muted" style="margin:4px 0 8px">Bands split the palette by its original shade (Aaron's hue). Drag the split points below to move colours between bands.</div>
    <div id="splits"></div>
    <div id="groups"></div>
  </div>
  <div class="panel" style="max-width:420px">
    <b>Bottom screen</b>
    <div class="muted" style="margin:2px 0 8px">The battle touch screen's background colours (16 colours, the same at every time of day). The menu buttons keep their own colours.</div>
    <label><input type="checkbox" id="bottomMenuOn" checked> Show menu buttons</label>
    <canvas id="bottomView" width="256" height="192" style="margin-top:8px"></canvas>
    <div id="bottomSliders" style="margin-top:8px"></div>
    <div id="bottomSw"></div>
    <div id="bottomEntry"></div>
    <div style="margin-top:8px; display:flex; gap:8px; flex-wrap:wrap">
      <button id="saveBottom">Download bottom screen palette (.pal)</button>
      <button id="resetBottom">Reset bottom screen</button>
    </div>
  </div>
</div>
<canvas id="loupe" width="132" height="132"></canvas>
<script>
const DATA = __DATA__;
const PIX = Uint8Array.from(atob(DATA.pixels), c => c.charCodeAt(0));
const BASE_NAMES = Object.keys(DATA.bases);
const used = [...new Set(PIX)].filter(i => i !== 0).sort((a, b) => a - b);
const counts = {}; for (const p of PIX) counts[p] = (counts[p] || 0) + 1;
const to8 = v => [(v & 31) * 255 / 31, ((v >> 5) & 31) * 255 / 31, ((v >> 10) & 31) * 255 / 31].map(Math.round);
const to15 = c => (Math.round(c[0] * 31 / 255)) | (Math.round(c[1] * 31 / 255) << 5) | (Math.round(c[2] * 31 / 255) << 10);
function rgb2hsv([r, g, b]) {
  r /= 255; g /= 255; b /= 255;
  const mx = Math.max(r, g, b), mn = Math.min(r, g, b), d = mx - mn;
  let h = 0;
  if (d) h = mx === r ? ((g - b) / d) % 6 : mx === g ? (b - r) / d + 2 : (r - g) / d + 4;
  h = (h * 60 + 360) % 360;
  return [h, mx ? d / mx : 0, mx];
}
function hsv2rgb([h, s, v]) {
  h = ((h % 360) + 360) % 360; s = Math.max(0, Math.min(1, s)); v = Math.max(0, Math.min(1, v));
  const c = v * s, x = c * (1 - Math.abs((h / 60) % 2 - 1)), m = v - c;
  const [r, g, b] = h < 60 ? [c, x, 0] : h < 120 ? [x, c, 0] : h < 180 ? [0, c, x] : h < 240 ? [0, x, c] : h < 300 ? [x, 0, c] : [c, 0, x];
  return [r + m, g + m, b + m].map(v => Math.round(v * 255));
}
const keyHue = {};
for (const i of used) keyHue[i] = rgb2hsv(to8(DATA.bases.Aaron.day[i]))[0];
const hueMin = Math.floor(Math.min(...used.map(i => keyHue[i]))), hueMax = Math.ceil(Math.max(...used.map(i => keyHue[i])));
const freshBottom = () => ({ hue: 0, sat: 100, val: 100, overrides: {} });
const fresh = () => ({ base: 'Aaron', splits: [100, 125], groups: [0, 1, 2].map(() => ({ hue: 0, sat: 100, val: 100 })), overrides: {}, bottom: freshBottom() });
let state = fresh(), time = 'day', selGroup = 0, selEntry = null;
try { const s = JSON.parse(localStorage.getItem('battleBgRecolor') || 'null'); if (s && s.groups) state = Object.assign(fresh(), s); } catch (e) {}
const save = () => { try { localStorage.setItem('battleBgRecolor', JSON.stringify(state)); } catch (e) {} };
const groupOf = i => { let g = 0; for (const s of state.splits) if (keyHue[i] >= s) g++; return g; };
function palette(t, original) {
  const src = DATA.bases[state.base][t];
  return src.map((v, i) => {
    const c = to8(v);
    if (original || i === 0 || !used.includes(i)) return c;
    const ov = state.overrides[i] && state.overrides[i][t];
    if (ov) return to8(to15(ov));
    const g = state.groups[groupOf(i)], [h, s, vv] = rgb2hsv(c);
    return to8(to15(hsv2rgb([h + g.hue, s * g.sat / 100, vv * g.val / 100])));
  });
}
const view = document.getElementById('view'), vg = view.getContext('2d');
function draw(keepEntry) {
  const pal = palette(time, document.getElementById('compare').checked);
  const img = vg.createImageData(256, 192);
  for (let k = 0; k < PIX.length; k++) {
    const c = pal[PIX[k]] || [0, 0, 0];
    img.data[k * 4] = c[0]; img.data[k * 4 + 1] = c[1]; img.data[k * 4 + 2] = c[2]; img.data[k * 4 + 3] = 255;
    if (selEntry !== null && PIX[k] === selEntry && ((k % 256) + (k >> 8)) % 4 === 0) { img.data[k * 4] = 255; img.data[k * 4 + 1] = 255; img.data[k * 4 + 2] = 255; }
  }
  vg.putImageData(img, 0, 0);
  if (typeof drawLoupe === 'function' && loupeAt) drawLoupe();
  drawStrip(pal); drawSwatches(pal);
  if (!keepEntry) drawEntry(pal);
}
function drawStrip(pal) {
  const c = document.getElementById('strip'), g = c.getContext('2d'), W = c.width;
  g.clearRect(0, 0, W, 28);
  const x = hue => (hue - hueMin) / (hueMax - hueMin) * (W - 4) + 2;
  for (const i of used) { const p = pal[i]; g.fillStyle = `rgb(${p})`; g.fillRect(x(keyHue[i]) - 2, 2, 4, 16); }
  g.fillStyle = '#fff';
  for (const s of state.splits) g.fillRect(x(s) - 1, 0, 2, 28);
  const edges = [hueMin, ...state.splits, hueMax];
  g.font = '11px system-ui'; g.textAlign = 'center';
  for (let k = 0; k + 1 < edges.length; k++) { g.fillStyle = k === selGroup ? '#d0bcff' : '#a59fae'; g.fillText(String(k + 1), (x(edges[k]) + x(edges[k + 1])) / 2, 27); }
}
function drawSplits() {
  const box = document.getElementById('splits');
  box.innerHTML = '';
  state.splits.forEach((s, k) => {
    const row = document.createElement('div'); row.className = 'slider';
    row.innerHTML = `<span>Split ${k + 1}|${k + 2}</span><input type="range" min="${hueMin}" max="${hueMax}" step="1" value="${s}"><span>${s}</span>`;
    const inp = row.querySelector('input');
    inp.oninput = () => {
      let v = +inp.value;
      const lo = k ? state.splits[k - 1] + 1 : hueMin, hi = k + 1 < state.splits.length ? state.splits[k + 1] - 1 : hueMax;
      v = Math.max(lo, Math.min(hi, v)); inp.value = v; state.splits[k] = v; row.lastChild.textContent = v; save(); draw();
    };
    box.appendChild(row);
  });
}
function drawGroups() {
  const box = document.getElementById('groups');
  box.innerHTML = '';
  state.groups.forEach((g, k) => {
    const d = document.createElement('div'); d.className = 'group' + (k === selGroup ? ' sel' : '');
    d.innerHTML = `<h3><span>Band ${k + 1}</span><button>Reset</button></h3>`;
    for (const [key, label, min, max] of [['hue', 'Hue', -180, 180], ['sat', 'Saturation', 0, 200], ['val', 'Brightness', 0, 200]]) {
      const row = document.createElement('div'); row.className = 'slider';
      row.innerHTML = `<span>${label}</span><input type="range" min="${min}" max="${max}" value="${g[key]}"><input type="number" min="${min}" max="${max}" value="${g[key]}" style="width:48px;padding:2px">`;
      const [r, n] = row.querySelectorAll('input');
      const set = v => { g[key] = Math.max(min, Math.min(max, +v || 0)); r.value = n.value = g[key]; save(); draw(); };
      r.oninput = () => set(r.value); n.onchange = () => set(n.value);
      d.appendChild(row);
    }
    d.querySelector('button').onclick = e => { e.stopPropagation(); Object.assign(g, { hue: 0, sat: 100, val: 100 }); save(); drawGroups(); draw(); };
    d.onclick = () => { if (selGroup !== k) { selGroup = k; drawGroups(); draw(); } };
    box.appendChild(d);
  });
}
function drawSwatches(pal) {
  const box = document.getElementById('swatches');
  box.innerHTML = '';
  for (const i of used) {
    const s = document.createElement('div');
    s.className = 'sw' + (i === selEntry ? ' sel' : '') + (state.overrides[i] ? ' ov' : '');
    s.style.background = `rgb(${pal[i]})`;
    s.title = `#${i}  band ${groupOf(i) + 1}  ${counts[i]} px`;
    s.onclick = () => { selEntry = i; selGroup = groupOf(i); drawGroups(); draw(); };
    box.appendChild(s);
  }
}
const hex = c => '#' + c.map(v => v.toString(16).padStart(2, '0')).join('');
function drawEntry(pal) {
  const box = document.getElementById('entry');
  if (selEntry === null) { box.innerHTML = '<span class="muted">No colour selected.</span>'; return; }
  const ov = state.overrides[selEntry];
  box.innerHTML = `<span>Colour #${selEntry} (band ${groupOf(selEntry) + 1}, ${time})</span><input type="color" value="${hex(pal[selEntry])}">` +
    `<label><input type="checkbox" ${ov && ov.all ? 'checked' : ''}> same for all times</label><button>Use band colour</button><button>Deselect</button>`;
  const [pick, all] = box.querySelectorAll('input'), [clear, desel] = box.querySelectorAll('button');
  const setPicked = () => {
    const c = [1, 3, 5].map(k => parseInt(pick.value.slice(k, k + 2), 16));
    const o = state.overrides[selEntry] || (state.overrides[selEntry] = {});
    if (all.checked) { for (const t of DATA.times) o[t] = c; o.all = true; } else { o[time] = c; o.all = false; }
  };
  pick.oninput = () => { setPicked(); draw(true); };
  pick.onchange = () => { setPicked(); save(); draw(true); };
  all.onchange = () => { const o = state.overrides[selEntry]; if (o && all.checked && o[time]) { for (const t of DATA.times) o[t] = o[time]; } if (o) o.all = all.checked; save(); draw(); };
  clear.onclick = () => { delete state.overrides[selEntry]; save(); draw(); };
  desel.onclick = () => { selEntry = null; draw(); };
}
const loupe = document.getElementById('loupe'), lg = loupe.getContext('2d');
let loupeAt = null;
function drawLoupe() {
  if (!loupeAt) { loupe.style.display = 'none'; return; }
  const [px, py, cx, cy] = loupeAt, R = 11, Z = loupe.width / R;
  lg.imageSmoothingEnabled = false;
  lg.fillStyle = '#000'; lg.fillRect(0, 0, loupe.width, loupe.height);
  lg.drawImage(view, px - (R >> 1), py - (R >> 1), R, R, 0, 0, loupe.width, loupe.height);
  lg.strokeStyle = '#fff'; lg.lineWidth = 2;
  lg.strokeRect((R >> 1) * Z, (R >> 1) * Z, Z, Z);
  lg.strokeStyle = '#000'; lg.lineWidth = 1;
  lg.strokeRect((R >> 1) * Z - 1.5, (R >> 1) * Z - 1.5, Z + 3, Z + 3);
  const gap = 24, w = 136;
  let x = cx + gap, y = cy + gap;
  if (x + w > innerWidth) x = cx - gap - w;
  if (y + w > innerHeight) y = cy - gap - w;
  loupe.style.left = x + 'px'; loupe.style.top = y + 'px'; loupe.style.display = 'block';
}
view.onmousemove = e => {
  const r = view.getBoundingClientRect();
  const x = Math.max(0, Math.min(255, Math.floor((e.clientX - r.left) / r.width * 256)));
  const y = Math.max(0, Math.min(191, Math.floor((e.clientY - r.top) / r.height * 192)));
  loupeAt = [x, y, e.clientX, e.clientY];
  drawLoupe();
};
view.onmouseleave = () => { loupeAt = null; drawLoupe(); };
view.onclick = e => {
  const r = view.getBoundingClientRect();
  const x = Math.floor((e.clientX - r.left) / r.width * 256), y = Math.floor((e.clientY - r.top) / r.height * 192);
  const i = PIX[y * 256 + x];
  if (!i) return;
  selEntry = i; selGroup = groupOf(i); drawGroups(); draw();
};
function fill(id, items, val, on) {
  const s = document.getElementById(id);
  for (const v of items) { const o = document.createElement('option'); o.value = o.textContent = v; s.appendChild(o); }
  s.value = val; s.onchange = () => on(s.value);
}
fill('base', BASE_NAMES, state.base, v => { state.base = v; save(); draw(); if (typeof drawBottom === 'function') drawBottom(); });
fill('time', DATA.times, time, v => { time = v; draw(); });
document.getElementById('compare').onchange = () => { draw(); drawBottom(); };
document.getElementById('addGroup').onclick = () => {
  if (state.groups.length >= 6) return;
  const edges = [hueMin, ...state.splits, hueMax];
  let best = 0; for (let k = 1; k + 1 < edges.length; k++) if (edges[k + 1] - edges[k] > edges[best + 1] - edges[best]) best = k;
  state.splits.splice(best, 0, Math.round((edges[best] + edges[best + 1]) / 2));
  state.groups.splice(best + 1, 0, Object.assign({}, state.groups[best]));
  save(); drawSplits(); drawGroups(); draw();
};
document.getElementById('delGroup').onclick = () => {
  if (state.groups.length <= 1) return;
  const k = Math.min(selGroup, state.groups.length - 1);
  state.groups.splice(k, 1); state.splits.splice(Math.max(0, k - 1), 1);
  selGroup = Math.max(0, k - 1); save(); drawSplits(); drawGroups(); draw();
};
document.getElementById('reset').onclick = () => { if (!confirm('Reset all bands and hand-set colours?')) return; const b = state.base; state = fresh(); state.base = b; selEntry = null; save(); drawSplits(); drawGroups(); draw(); drawBottomSliders(); drawBottom(); };
function download(name, blob) { const a = document.createElement('a'); a.href = URL.createObjectURL(blob); a.download = name; a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 1000); }
document.getElementById('savePal').onclick = () => {
  DATA.times.forEach((t, k) => setTimeout(() => {
    const pal = palette(t, false);
    download(`battle_bg_${t}.pal`, new Blob(['JASC-PAL\r\n0100\r\n256\r\n' + pal.map(c => c.join(' ')).join('\r\n') + '\r\n'], { type: 'text/plain' }));
  }, k * 300));
};
document.getElementById('savePng').onclick = () => view.toBlob(b => download(`battle_bg_${time}.png`, b));
document.getElementById('saveRecipe').onclick = () => download('battle_bg_recipe.json', new Blob([JSON.stringify(state, null, 1)], { type: 'application/json' }));
document.getElementById('loadRecipe').onclick = () => document.getElementById('recipeFile').click();
document.getElementById('recipeFile').onchange = async e => {
  const f = e.target.files[0]; if (!f) return;
  try { const s = JSON.parse(await f.text()); if (!s.groups || !s.splits) throw 0; state = Object.assign(fresh(), s); document.getElementById('base').value = state.base; selGroup = 0; selEntry = null; save(); drawSplits(); drawGroups(); draw(); drawBottomSliders(); drawBottom(); }
  catch (err) { alert('That file is not a recipe from this tool.'); }
  e.target.value = '';
};

const BOTTOM_PIX = Uint8Array.from(atob(DATA.bottomPixels), c => c.charCodeAt(0));
const BOTTOM_MENU = Uint8Array.from(atob(DATA.bottomMenu), c => c.charCodeAt(0));
let bottomSel = null;
function bottomPalette(original) {
  const b = state.bottom || (state.bottom = freshBottom());
  return DATA.bottomBases[state.base].map((v, i) => {
    const c = to8(v);
    if (original) return c;
    if (b.overrides[i]) return to8(to15(b.overrides[i]));
    const [h, s, vv] = rgb2hsv(c);
    return to8(to15(hsv2rgb([h + b.hue, s * b.sat / 100, vv * b.val / 100])));
  });
}
const bv = document.getElementById('bottomView'), bg2 = bv.getContext('2d');
function drawBottom(keepEntry) {
  const pal = bottomPalette(document.getElementById('compare').checked);
  const img = bg2.createImageData(256, 192), menu = document.getElementById('bottomMenuOn').checked;
  for (let k = 0; k < BOTTOM_PIX.length; k++) {
    let c = pal[BOTTOM_PIX[k]] || [0, 0, 0];
    if (menu && BOTTOM_MENU[k * 4 + 3]) c = [BOTTOM_MENU[k * 4], BOTTOM_MENU[k * 4 + 1], BOTTOM_MENU[k * 4 + 2]];
    img.data.set([c[0], c[1], c[2], 255], k * 4);
  }
  bg2.putImageData(img, 0, 0);
  const box = document.getElementById('bottomSw');
  box.innerHTML = '';
  pal.forEach((c, i) => {
    const d = document.createElement('div');
    d.className = 'sw' + (i === bottomSel ? ' sel' : '') + (state.bottom.overrides[i] ? ' ov' : '');
    d.style.background = `rgb(${c})`;
    d.title = '#' + i;
    d.onclick = () => { bottomSel = i; drawBottom(); };
    box.appendChild(d);
  });
  if (!keepEntry) drawBottomEntry(pal);
}
function drawBottomEntry(pal) {
  const box = document.getElementById('bottomEntry');
  if (bottomSel === null) { box.innerHTML = '<span class="muted">Click a colour to set it by hand.</span>'; return; }
  box.innerHTML = `<span>Colour #${bottomSel}</span><input type="color" value="${hex(pal[bottomSel])}"><button>Use slider colour</button><button>Deselect</button>`;
  const pick = box.querySelector('input'), [clear, desel] = box.querySelectorAll('button');
  const setPicked = () => { state.bottom.overrides[bottomSel] = [1, 3, 5].map(k => parseInt(pick.value.slice(k, k + 2), 16)); };
  pick.oninput = () => { setPicked(); drawBottom(true); };
  pick.onchange = () => { setPicked(); save(); drawBottom(true); };
  clear.onclick = () => { delete state.bottom.overrides[bottomSel]; save(); drawBottom(); };
  desel.onclick = () => { bottomSel = null; drawBottom(); };
}
function drawBottomSliders() {
  const box = document.getElementById('bottomSliders');
  box.innerHTML = '';
  const b = state.bottom || (state.bottom = freshBottom());
  for (const [key, label, min, max] of [['hue', 'Hue', -180, 180], ['sat', 'Saturation', 0, 200], ['val', 'Brightness', 0, 200]]) {
    const row = document.createElement('div'); row.className = 'slider';
    row.innerHTML = `<span>${label}</span><input type="range" min="${min}" max="${max}" value="${b[key]}"><input type="number" min="${min}" max="${max}" value="${b[key]}" style="width:48px;padding:2px">`;
    const [r, n] = row.querySelectorAll('input');
    const set = v => { b[key] = Math.max(min, Math.min(max, +v || 0)); r.value = n.value = b[key]; save(); drawBottom(); };
    r.oninput = () => set(r.value); n.onchange = () => set(n.value);
    box.appendChild(row);
  }
}
document.getElementById('bottomMenuOn').onchange = () => drawBottom();
document.getElementById('resetBottom').onclick = () => { state.bottom = freshBottom(); bottomSel = null; save(); drawBottomSliders(); drawBottom(); };
document.getElementById('saveBottom').onclick = () => {
  const pal = bottomPalette(false);
  download('battle_bg_bottom.pal', new Blob(['JASC-PAL\r\n0100\r\n16\r\n' + pal.map(c => c.join(' ')).join('\r\n') + '\r\n'], { type: 'text/plain' }));
};
drawSplits(); drawGroups(); draw(); drawBottomSliders(); drawBottom();
</script></body></html>
'''

if __name__ == '__main__':
    main()
