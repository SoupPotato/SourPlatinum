import glob
import json
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
import build_hideaway as BH
from import_underground_layout import read_text, write_text, FIRST_ID, MANIFEST

ASSETS = os.path.join(HERE, 'underground_block_editor_assets')
HIDEAWAY_DIR = os.path.join(ASSETS, 'hideaways')
STATE = os.path.join(ASSETS, 'installed_hideaways.json')
WORK = os.path.join(REPO, 'build', 'hideaways')
FIELD = os.path.join(REPO, 'res', 'field')
MAP_DATA_DIR = os.path.join(FIELD, 'maps', 'data')
TEX_DIR = os.path.join(FIELD, 'maps', 'texture_sets')
AREA_DIR = os.path.join(FIELD, 'area_data')
MATRIX_DIR = os.path.join(FIELD, 'matrices')
MAPS_TXT = os.path.join(REPO, 'generated', 'maps.txt')
HEADERS = os.path.join(REPO, 'include', 'data', 'map_headers.h')
DOORS_H = os.path.join(REPO, 'include', 'data', 'underground_hideaway_doors.h')
WALLS = json.load(open(os.path.join(ASSETS, 'hideaway_walls.json')))
PROP_SET = 'prop_model_set_049'
TERRAIN_H = os.path.join(REPO, 'include', 'data', 'underground_hideaway_terrain.h')
ENCOUNTERS_H = os.path.join(REPO, 'include', 'data', 'underground_hideaway_encounters.h')
HIDEAWAYS_H = os.path.join(REPO, 'include', 'data', 'underground_hideaways.h')
SLOTS = 12
DEFAULT_BATTLE_BG = 'BACKGROUND_CAVE_3'
DEFAULT_TERRAIN = {'grassland': 'TERRAIN_GRASS', 'riverbank': 'TERRAIN_GRASS', 'swampy': 'TERRAIN_GREAT_MARSH',
                   'icy': 'TERRAIN_ICE', 'whiteout': 'TERRAIN_SNOW', 'rocky': 'TERRAIN_SAND', 'sandsear': 'TERRAIN_SAND',
                   'volcanic': 'TERRAIN_MOUNTAIN', 'fountainspring': 'TERRAIN_PLAIN'}


def set_list(order_path, meson_path, prefix, ext, first, ids):
    pat = re.compile(r'%s_(\d+)%s' % (prefix, re.escape(ext)))
    text, crlf = read_text(order_path)
    lines = []
    for l in text.split('\n'):
        m = re.fullmatch(r'%s_(\d+)(%s)?' % (prefix, re.escape(ext)), l.strip())
        if l and not (m and int(m.group(1)) >= first):
            lines.append(l)
    order_ext = ext if any(l.strip().endswith(ext) for l in lines) else ''
    lines += ['%s_%03d%s' % (prefix, i, order_ext) for i in ids]
    write_text(order_path, '\n'.join(lines) + '\n', crlf)
    text, crlf = read_text(meson_path)
    out, entries, at, indent = [], [], None, '    '
    for l in text.split('\n'):
        m = re.fullmatch(r"(\s*)'%s_(\d+)%s',?" % (prefix, re.escape(ext)), l)
        if m:
            if at is None:
                at = len(out)
                indent = m.group(1)
                out.append(None)
            if int(m.group(2)) < first:
                entries.append(int(m.group(2)))
            continue
        out.append(l)
    entries += ids
    out[at] = ',\n'.join("%s'%s_%03d%s'" % (indent, prefix, e, ext) for e in entries)
    write_text(meson_path, '\n'.join(out), crlf)


def next_free(order_path, prefix):
    text, _ = read_text(order_path)
    nums = [int(m.group(1)) for m in re.finditer(r'%s_(\d+)' % prefix, text)]
    return max(nums) + 1


def main():
    state = json.load(open(STATE)) if os.path.exists(STATE) else {}
    paths = sorted(glob.glob(os.path.join(HIDEAWAY_DIR, '*.json')))
    if not paths:
        print('no hideaways in %s' % HIDEAWAY_DIR)
        return 1
    manifest = json.load(open(MANIFEST)) if os.path.exists(MANIFEST) else {}
    first_map = max(manifest.get('ids', [FIRST_ID - 1])) + 1
    area_base = state.get('area_base') or next_free(os.path.join(AREA_DIR, 'area_data.order'), 'area_data')
    tex_base = state.get('tex_base') or next_free(os.path.join(TEX_DIR, 'map_texture_sets.order'), 'map_texture_set')
    matrix_base = state.get('matrix_base') or next_free(os.path.join(MATRIX_DIR, 'map_matrices.order'), 'map_matrix')

    built, skipped = [], []
    for path in paths:
        data = json.load(open(path))
        out_dir = os.path.join(WORK, data['name'])
        if BH.build(path, out_dir) != 0:
            skipped.append(data['name'])
            continue
        info = json.load(open(os.path.join(out_dir, data['name'] + '_info.json')))
        built.append((data, info, out_dir))
    if not built:
        print('stopping: no hideaway could be built')
        return 1

    for p in state.get('map_files', []):
        full = os.path.join(MAP_DATA_DIR, p)
        if os.path.exists(full):
            os.remove(full)

    next_map = first_map
    map_files = []
    new_state = {'area_base': area_base, 'tex_base': tex_base, 'matrix_base': matrix_base, 'hideaways': {}}
    conv = BH.B.find_converter()
    for k, (data, info, out_dir) in enumerate(built):
        shutil.copyfile(os.path.join(out_dir, info['texture_set']), os.path.join(TEX_DIR, 'map_texture_set_%03d.nsbtx' % (tex_base + k)))
        walls = data.get('walls') or BH.BIOMES[data['biome']]['walls']
        lighting = data.get('lighting') or WALLS.get(walls, {}).get('lighting', 'lighting_set_001')
        area = {'mapPropSet': PROP_SET, 'mapTextureSet': 'map_texture_set_%03d' % (tex_base + k), 'lightingSet': lighting, 'dummy': 0}
        text, crlf = read_text(os.path.join(AREA_DIR, 'area_data_000.json'))
        write_text(os.path.join(AREA_DIR, 'area_data_%03d.json' % (area_base + k)), json.dumps(area, indent=4) + '\n', crlf)

    for k, (data, info, out_dir) in enumerate(built):
        w, h = info['size']
        grid = [[None] * w for _ in range(h)]
        for m in info['maps']:
            mid = next_map
            next_map += 1
            fname = 'map_data_%d.bin' % mid
            shutil.copyfile(os.path.join(out_dir, m['file']), os.path.join(MAP_DATA_DIR, fname))
            map_files.append(fname)
            grid[m['y']][m['x']] = 'MAP_%d' % mid
        matrix_id = matrix_base + k
        text, crlf = read_text(os.path.join(MATRIX_DIR, 'map_matrix_062.json'))
        matrix = {'name': 'hideaway%02d' % k, 'headers': [], 'altitudes': [], 'maps': grid}
        write_text(os.path.join(MATRIX_DIR, 'map_matrix_%03d.json' % matrix_id), json.dumps(matrix, indent=4) + '\n', crlf)
        new_state['hideaways'][data['name']] = {'biome': data['biome'], 'matrix': 'map_matrix_%03d' % matrix_id,
                                                'area_data': 'area_data_%03d' % (area_base + k),
                                                'maps': [row[:] for row in grid], 'exits': info['exits'],
                                                'header': header_for(data),
                                                'battle_bg': data.get('battle_bg') or DEFAULT_BATTLE_BG,
                                                'weather': data.get('weather') or 'OVERWORLD_WEATHER_CLEAR',
                                                'battle_terrain': data.get('battle_terrain') or DEFAULT_TERRAIN.get(data['biome'], 'TERRAIN_CAVE'),
                                                'water_battle_bg': data.get('water_battle_bg') or 'BACKGROUND_WATER',
                                                'battle_time': data.get('battle_time') or '',
                                                'encounters': data.get('encounters') or {}}
    new_state['map_files'] = map_files
    map_ids = list(range(first_map, next_map))

    set_list(os.path.join(MAP_DATA_DIR, 'map_data.order'), os.path.join(MAP_DATA_DIR, 'meson.build'),
             'map_data', '.bin', first_map, map_ids)
    set_list(os.path.join(AREA_DIR, 'area_data.order'), os.path.join(AREA_DIR, 'meson.build'),
             'area_data', '.json', area_base, [area_base + k for k in range(len(built))])
    set_list(os.path.join(TEX_DIR, 'map_texture_sets.order'), os.path.join(TEX_DIR, 'meson.build'),
             'map_texture_set', '.nsbtx', tex_base, [tex_base + k for k in range(len(built))])
    set_list(os.path.join(MATRIX_DIR, 'map_matrices.order'), os.path.join(MATRIX_DIR, 'meson.build'),
             'map_matrix', '.json', matrix_base, [matrix_base + k for k in range(len(built))])
    for old in glob.glob(os.path.join(AREA_DIR, 'area_data_*.json')):
        n = int(re.search(r'(\d+)', os.path.basename(old)).group(1))
        if n >= area_base + len(built):
            os.remove(old)
    for old in glob.glob(os.path.join(TEX_DIR, 'map_texture_set_*.nsbtx')):
        n = int(re.search(r'(\d+)', os.path.basename(old)).group(1))
        if n >= tex_base + len(built):
            os.remove(old)
    for old in glob.glob(os.path.join(MATRIX_DIR, 'map_matrix_*.json')):
        n = int(re.search(r'(\d+)', os.path.basename(old)).group(1))
        if n >= matrix_base + len(built):
            os.remove(old)

    text, crlf = read_text(MAPS_TXT)
    keep = [l for l in text.split('\n') if l and not (re.fullmatch(r'MAP_(\d+)', l) and int(l[4:]) >= first_map)]
    at = next(i for i, l in enumerate(keep) if l.startswith('MAP_NONE'))
    keep[at:at] = ['MAP_%d' % m for m in map_ids]
    write_text(MAPS_TXT, '\n'.join(keep) + '\n', crlf)

    used = set(h['header'] for h in new_state['hideaways'].values())
    for old in (state.get('hideaways') or {}).values():
        if old.get('header') and old['header'] not in used:
            remove_header(old['header'])
    terrains = []
    encounters = []
    for name, h in new_state['hideaways'].items():
        if h['header']:
            apply_header(h)
            terrains.append((h['header'], h['battle_terrain'], h.get('water_battle_bg') or 'BACKGROUND_WATER',
                             BATTLE_TIMES.get(h.get('battle_time') or '', 'BATTLE_BG_TIME_CLOCK')))
            encounters.append((name, h['header'], h['encounters']))
    write_terrains(terrains)
    write_encounters(encounters)
    write_hideaway_list([t[0] for t in terrains])
    write_doors(new_state['hideaways'])
    json.dump(new_state, open(STATE, 'w'), indent=1)
    import subprocess
    subprocess.call([sys.executable, os.path.join(HERE, 'make_hideaway_editor.py')])
    layout_editor = os.path.join(HERE, 'make_underground_layout_editor.py')
    if os.name == 'nt':
        subprocess.call(['wsl', 'bash', '-c', 'cd "$(wslpath -a \'%s\')" && python3 make_underground_layout_editor.py' % HERE.replace('\\', '/')])
    else:
        subprocess.call(['python3', layout_editor])
    print('installed %d hideaway(s): maps %d-%d, area data %d-%d, texture sets %d-%d' % (
        len(built), first_map, next_map - 1, area_base, area_base + len(built) - 1, tex_base, tex_base + len(built) - 1))
    for name in skipped:
        print('NOT installed: %s could not be built (see the error above); fix it and run this again' % name)
    return 0


BATTLE_TIMES = {'day': 'BATTLE_BG_TIME_DAY', 'evening': 'BATTLE_BG_TIME_EVENING', 'night': 'BATTLE_BG_TIME_NIGHT'}


def write_terrains(terrains):
    rows = ''.join('    { %s, %s, %s, %s },\n' % t for t in terrains) or '    { MAP_HEADER_INVALID, TERRAIN_MAX, BACKGROUND_WATER, BATTLE_BG_TIME_CLOCK },\n'
    text = ('#ifndef POKEPLATINUM_DATA_UNDERGROUND_HIDEAWAY_TERRAIN_H\n#define POKEPLATINUM_DATA_UNDERGROUND_HIDEAWAY_TERRAIN_H\n\n'
            'static const HideawayTerrain sHideawayTerrains[] = {\n' + rows + '};\n\n#endif\n')
    write_text(TERRAIN_H, text, False)


def write_hideaway_list(headers):
    rows = ''.join('    %s,\n' % h for h in headers) or '    MAP_HEADER_INVALID,\n'
    text = ('#ifndef POKEPLATINUM_DATA_UNDERGROUND_HIDEAWAYS_H\n#define POKEPLATINUM_DATA_UNDERGROUND_HIDEAWAYS_H\n\n'
            'static const u16 sUndergroundHideaways[] = {\n' + rows + '};\n\n#endif\n')
    write_text(HIDEAWAYS_H, text, False)


def encounter_table(name, kind, enc):
    rate = int(enc.get(kind + '_rate', 0) or 0)
    slots = list(enc.get(kind, []))[:SLOTS]
    slots += [{}] * (SLOTS - len(slots))
    rows = []
    for s in slots:
        species = s.get('species') or 'SPECIES_NONE'
        lo = max(1, min(100, int(s.get('min', 1) or 1)))
        hi = max(1, min(100, int(s.get('max', lo) or lo)))
        rows.append((species, min(lo, hi), max(lo, hi)))
    if rate and any(r[0] == 'SPECIES_NONE' for r in rows):
        print('warning: %s %s encounters have empty slots, so they are turned off' % (name, kind))
        rate = 0
    return rate, rows


def write_encounters(entries):
    body = []
    for name, header, enc in entries:
        land_rate, land = encounter_table(name, 'land', enc)
        water_rate, water = encounter_table(name, 'water', enc)
        fmt = lambda rows: ',\n'.join('            { %s, %d, %d }' % r for r in rows)
        body.append('    {\n        %s,\n        %d,\n        %d,\n        {\n%s,\n        },\n        {\n%s,\n        },\n    },\n'
                    % (header, land_rate, water_rate, fmt(land), fmt(water)))
    if not body:
        empty = ',\n'.join(['            { SPECIES_NONE, 1, 1 }'] * SLOTS)
        body.append('    {\n        MAP_HEADER_INVALID,\n        0,\n        0,\n        {\n%s,\n        },\n        {\n%s,\n        },\n    },\n' % (empty, empty))
    text = ('#ifndef POKEPLATINUM_DATA_UNDERGROUND_HIDEAWAY_ENCOUNTERS_H\n#define POKEPLATINUM_DATA_UNDERGROUND_HIDEAWAY_ENCOUNTERS_H\n\n'
            'static const HideawayEncounters sHideawayEncounters[] = {\n' + ''.join(body) + '};\n\n#endif\n')
    write_text(ENCOUNTERS_H, text, False)


def camel(stem):
    return ''.join(part.capitalize() for part in stem.split('_'))


def write_exit_scripts(header, exits):
    stem = header[len('MAP_HEADER_'):].lower()
    name = camel(stem)
    facings = []
    for ex in exits:
        if ex['facing'] not in facings:
            facings.append(ex['facing'])
    words = {'N': 'North', 'S': 'South', 'E': 'East', 'W': 'West'}
    lines = ['#include "macros/scrcmd.inc"', '#include "res/text/bank/%s.h"' % stem, '#include "res/field/events/events_%s.h"' % stem, '', '']
    for f in facings:
        lines.append('    ScriptEntry %s_Exit%s' % (name, words[f]))
    lines += ['    ScriptEntryEnd', '']
    for f in facings:
        lines += ['%s_Exit%s:' % (name, words[f]),
                  '    LockAll',
                  '    ReturnToUnderground %s' % DIRS[f],
                  '    End',
                  '']
    lines.append('    .balign 4, 0')
    script_path = os.path.join(FIELD, 'scripts', 'scripts_%s.s' % stem)
    text, crlf = read_text(script_path)
    write_text(script_path, '\n'.join(lines), crlf)
    events_path = os.path.join(FIELD, 'events', 'events_%s.json' % stem)
    text, crlf = read_text(events_path)
    events = json.loads(text)
    events['object_events'] = []
    events['coord_events'] = [{'script': facings.index(ex['facing']) + 1, 'x': ex['tile'][0], 'z': ex['tile'][1], 'y': 0,
                               'width': 1, 'length': 1, 'var': 'VAR_MAP_LOCAL_0x00', 'value': 0} for ex in exits]
    write_text(events_path, json.dumps(events, indent=4) + '\n', crlf)


HEADER_PREFIX = 'MAP_HEADER_GRAND_UNDERGROUND_'
MAP_HEADERS_TXT = os.path.join(REPO, 'generated', 'map_headers.txt')
TEXT_BANKS_TXT = os.path.join(REPO, 'generated', 'text_banks.txt')
HEADER_TEMPLATE = '''    [%(header)s] = {
        .areaDataArchiveID = area_data_000,
        .preloadedMapObjectsArchiveID = 0xF,
        .mapMatrixID = map_matrix_000,
        .scriptsArchiveID = scripts_%(stem)s,
        .initScriptsArchiveID = scripts_init_%(stem)s,
        .msgArchiveID = TEXT_BANK_%(upper)s,
        .dayMusicID = SEQ_TANKOU_sseq,
        .nightMusicID = SEQ_TANKOU_sseq,
        .wildEncountersArchiveID = ENCOUNTERS_NONE,
        .eventsArchiveID = events_%(stem)s,
        .mapLabelTextID = LocationNames_Text_MysteryZone,
        .mapLabelWindowID = MAP_LABEL_WINDOW_CAVE,
        .weather = OVERWORLD_WEATHER_CLEAR,
        .cameraType = CAMERA_TYPE_DEFAULT,
        .mapType = MAP_TYPE_CAVE,
        .battleBG = BACKGROUND_CAVE_3,
        .isBikeAllowed = FALSE,
        .isRunningAllowed = TRUE,
        .isEscapeRopeAllowed = FALSE,
        .isFlyAllowed = FALSE,
    },
'''


def header_for(data):
    header = (data.get('header') or '').strip().upper()
    if not header:
        header = re.sub(r'[^A-Z0-9]+', '_', data['name'].upper()).strip('_')
    if not header.startswith('MAP_HEADER_'):
        header = HEADER_PREFIX + header
    if not re.fullmatch(r'MAP_HEADER_[A-Z0-9_]+', header):
        raise SystemExit('bad map header name %r for %s' % (header, data['name']))
    return header


def add_line(path, line, before=None, after=None):
    text, crlf = read_text(path)
    lines = text.split('\n')
    if line in (l.strip() for l in lines):
        return
    if before is not None:
        at = next(i for i, l in enumerate(lines) if l.strip() == before)
    elif after is not None:
        at = max(i for i, l in enumerate(lines) if re.fullmatch(after, l.strip())) + 1
    else:
        while lines and lines[-1] == '':
            lines.pop()
        at = len(lines)
        lines.append('')
    indent = re.match(r'\s*', lines[at - 1] if at else '').group(0) if after is not None else ''
    lines.insert(at, indent + line)
    write_text(path, '\n'.join(lines), crlf)


def ensure_header(header):
    stem = header[len('MAP_HEADER_'):].lower()
    upper = stem.upper()
    if header in read_text(MAP_HEADERS_TXT)[0].split('\n'):
        return False
    add_line(MAP_HEADERS_TXT, header, before='MAP_HEADER_COUNT')
    text, crlf = read_text(HEADERS)
    if '[%s]' % header not in text:
        end = text.rindex('};')
        text = text[:end] + HEADER_TEMPLATE % {'header': header, 'stem': stem, 'upper': upper} + text[end:]
        write_text(HEADERS, text, crlf)
    add_line(TEXT_BANKS_TXT, 'TEXT_BANK_' + upper)
    text_path = os.path.join(REPO, 'res', 'text', stem + '.json')
    if not os.path.exists(text_path):
        key = (sum(ord(c) * (i + 7) for i, c in enumerate(stem)) * 2654435761) & 0xFFFF
        msg = {'key': key, 'messages': [{'id': '%s_Text_ReturnToTheUnderground' % camel(stem),
                                         'en_US': ['Would you like to return to the\n', 'Underground?']}]}
        write_text(text_path, json.dumps(msg, indent=2) + '\n', False)
    events = os.path.join(FIELD, 'events', 'events_%s.json' % stem)
    if not os.path.exists(events):
        write_text(events, json.dumps({'bg_events': [], 'object_events': [], 'warp_events': [], 'coord_events': []}, indent=4) + '\n', False)
    add_line(os.path.join(FIELD, 'events', 'meson.build'), "'events_%s.json'," % stem, after=r"'events_\w+\.json',")
    add_line(os.path.join(FIELD, 'events', 'zone_event.order'), 'events_' + stem)
    scripts = os.path.join(FIELD, 'scripts')
    init = os.path.join(scripts, 'scripts_init_%s.s' % stem)
    if not os.path.exists(init):
        write_text(init, '#include "macros/scrcmd.inc"\n\n\n    InitScriptEntryEnd\n\n    InitScriptEnd\n', False)
    main_script = os.path.join(scripts, 'scripts_%s.s' % stem)
    if not os.path.exists(main_script):
        write_text(main_script, '#include "macros/scrcmd.inc"\n\n    ScriptEntryEnd\n', False)
    add_line(os.path.join(scripts, 'meson.build'), "'scripts_init_%s.s'," % stem, after=r"'scripts_init_\w+\.s',")
    add_line(os.path.join(scripts, 'meson.build'), "'scripts_%s.s'," % stem, after=r"'scripts_\w+\.s',")
    add_line(os.path.join(scripts, 'scripts.order'), 'scripts_' + stem)
    add_line(os.path.join(scripts, 'scripts.order'), 'scripts_init_' + stem)
    return True


def drop_line(path, line):
    text, crlf = read_text(path)
    lines = text.split('\n')
    kept = [l for l in lines if l.strip() != line]
    if len(kept) != len(lines):
        write_text(path, '\n'.join(kept), crlf)


def remove_header(header):
    stem = header[len('MAP_HEADER_'):].lower()
    drop_line(MAP_HEADERS_TXT, header)
    text, crlf = read_text(HEADERS)
    m = re.search(r'\n    \[%s\] = \{.*?\n    \},' % re.escape(header), text, re.S)
    if m:
        write_text(HEADERS, text[:m.start()] + text[m.end():], crlf)
    drop_line(TEXT_BANKS_TXT, 'TEXT_BANK_' + stem.upper())
    drop_line(os.path.join(FIELD, 'events', 'meson.build'), "'events_%s.json'," % stem)
    drop_line(os.path.join(FIELD, 'events', 'zone_event.order'), 'events_' + stem)
    for name in ('scripts_' + stem, 'scripts_init_' + stem):
        drop_line(os.path.join(FIELD, 'scripts', 'meson.build'), "'%s.s'," % name)
        drop_line(os.path.join(FIELD, 'scripts', 'scripts.order'), name)
    for path in (os.path.join(REPO, 'res', 'text', stem + '.json'), os.path.join(FIELD, 'events', 'events_%s.json' % stem),
                 os.path.join(FIELD, 'scripts', 'scripts_%s.s' % stem), os.path.join(FIELD, 'scripts', 'scripts_init_%s.s' % stem)):
        if os.path.exists(path):
            os.remove(path)
    print('removed map header %s (its room is no longer installed)' % header)


def apply_header(h):
    header = h['header']
    if ensure_header(header):
        print('created map header %s' % header)
    text, crlf = read_text(HEADERS)
    m = re.search(r'(\[%s\]\s*=\s*\{)(.*?)(\n    \})' % header, text, re.S)
    body = re.sub(r'\.areaDataArchiveID = \w+', '.areaDataArchiveID = %s' % h['area_data'], m.group(2))
    body = re.sub(r'\.mapMatrixID = \w+', '.mapMatrixID = %s' % h['matrix'], body)
    body = re.sub(r'\.battleBG = \w+', '.battleBG = %s' % h['battle_bg'], body)
    body = re.sub(r'\.weather = \w+', '.weather = %s' % h.get('weather', 'OVERWORLD_WEATHER_CLEAR'), body)
    write_text(HEADERS, text[:m.start(2)] + body + text[m.end(2):], crlf)
    if not h['exits']:
        return
    write_exit_scripts(header, h['exits'])


DIRS = {'N': 'DIR_NORTH', 'S': 'DIR_SOUTH', 'W': 'DIR_WEST', 'E': 'DIR_EAST'}
OPPOSITE = {'N': 'S', 'S': 'N', 'W': 'E', 'E': 'W'}


def write_doors(hideaways):
    manifest = json.load(open(MANIFEST)) if os.path.exists(MANIFEST) else {}
    links = (manifest.get('layout') or {}).get('hideaway_links', {})
    rows, unlinked = [], 0
    for door in manifest.get('doors', []):
        r, c = door['cell']
        link = links.get('%d,%d' % (r, c)) or {}
        room = hideaways.get(link.get('room') or '')
        if not room or not room.get('header') or not room['exits']:
            unlinked += 1
            continue
        key = '%s%d' % (door['side'], door['lane'])
        want = (link.get('doors') or {}).get(key) or door['side']
        ex = next((e for e in room['exits'] if e['facing'] == want), None)
        if ex is None:
            ex = room['exits'][0]
            print('warning: %s has no %s exit; the door at row %d column %d (%s) uses its %s exit instead'
                  % (link['room'], want, r, c, key, ex['facing']))
        rows.append('    { %d, %d, %s, %d, %d, %s, %d, %s, %s },' % (
            door['x'], door['z'], room['header'], ex['arrive'][0], ex['arrive'][1], DIRS[OPPOSITE[ex['facing']]],
            r * 15 + c, DIRS[ex['facing']], DIRS[door['side']]))
    if not rows:
        rows.append('    { 0xFFFF, 0xFFFF, MAP_HEADER_INVALID, 0, 0, DIR_SOUTH, 0xFF, DIR_NORTH, DIR_NORTH },')
    if unlinked:
        print('%d Underground door(s) have no hideaway linked yet and stay shut' % unlinked)
    text = ('#ifndef POKEPLATINUM_DATA_UNDERGROUND_HIDEAWAY_DOORS_H\n#define POKEPLATINUM_DATA_UNDERGROUND_HIDEAWAY_DOORS_H\n\n'
            'static const HideawayEntrance sHideawayEntrances[] = {\n' + '\n'.join(rows) + '\n};\n\n#endif\n')
    write_text(DOORS_H, text, False)


if __name__ == '__main__':
    sys.exit(main())
