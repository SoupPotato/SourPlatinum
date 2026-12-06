import json
import os
import shutil
import struct
import sys

import make_battle_previews as M
import make_tile_animations as TA

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
STORE = os.path.join(HERE, 'custom_battle_backgrounds')
REGISTRY = os.path.join(STORE, 'backgrounds.json')
BACKGROUNDS_TXT = os.path.join(ROOT, 'generated', 'battle_backgrounds.txt')
HEADER = os.path.join(ROOT, 'include', 'data', 'custom_battle_backgrounds.h')
VANILLA_MEMBERS = 342
VANILLA_LAST = 'BACKGROUND_BATTLE_HALL'
TIMES = ['day', 'evening', 'night']
MEMBERS_PER_CUSTOM = 4
SUBSCREEN_PALETTES = [0xF3 + i for i in range(17)] + [0x11C]


def read_pal(path):
    lines = [l.strip() for l in open(path) if l.strip()]
    if lines[0] != 'JASC-PAL':
        raise SystemExit('%s is not a JASC palette' % path)
    count = int(lines[2])
    cols = [tuple(int(v) for v in lines[3 + i].split()[:3]) for i in range(count)]
    return (cols + [(0, 0, 0)] * 256)[:256]


def nclr_with(template, cols):
    s = M.section(template, b'TTLP')
    size = struct.unpack_from('<I', template, s + 0x10)[0]
    data = b''.join(struct.pack('<H', (round(r * 31 / 255)) | (round(g * 31 / 255) << 5) | (round(b * 31 / 255) << 10)) for r, g, b in cols)
    data = (data + b'\0' * size)[:size]
    return template[:s + 0x18] + data + template[s + 0x18 + size:]


def load_registry():
    return json.load(open(REGISTRY)) if os.path.exists(REGISTRY) else []


def write_backgrounds_txt(customs):
    lines = [l.strip() for l in open(BACKGROUNDS_TXT) if l.strip()]
    vanilla = lines[:lines.index(VANILLA_LAST) + 1]
    out = vanilla + ['BACKGROUND_' + c['name'] for c in customs] + ['BACKGROUND_MAX']
    open(BACKGROUNDS_TXT, 'w', newline='\n').write('\n'.join(out) + '\n')


def write_header(customs):
    lines = ['#ifndef POKEPLATINUM_DATA_CUSTOM_BATTLE_BACKGROUNDS_H', '#define POKEPLATINUM_DATA_CUSTOM_BATTLE_BACKGROUNDS_H', '',
             '#include "generated/battle_backgrounds.h"', '',
             '#define CUSTOM_BATTLE_BACKGROUND_FIRST    (%s + 1)' % VANILLA_LAST,
             '#define CUSTOM_BATTLE_BACKGROUND_PALETTES %d' % VANILLA_MEMBERS, '',
             'static inline enum BattleBackground BattleBackground_Source(enum BattleBackground background)', '{',
             '    switch (background) {']
    for c in customs:
        lines += ['    case BACKGROUND_%s:' % c['name'], '        return BACKGROUND_%s;' % c['source']]
    lines += ['    default:', '        return background;', '    }', '}', '',
              'static inline int BattleBackground_TilesNarcIndex(enum BattleBackground background)', '{',
              '    return 3 + BattleBackground_Source(background);', '}', '',
              'static inline int BattleBackground_PaletteNarcIndex(enum BattleBackground background, int timeOffset)', '{',
              '    if (background >= CUSTOM_BATTLE_BACKGROUND_FIRST) {',
              '        return CUSTOM_BATTLE_BACKGROUND_PALETTES + (background - CUSTOM_BATTLE_BACKGROUND_FIRST) * %d + timeOffset;' % MEMBERS_PER_CUSTOM,
              '    }', '', '    return 172 + background * 3 + timeOffset;', '}', '',
              'static inline int BattleBackground_SubscreenPaletteNarcIndex(enum BattleBackground background, int vanillaIndex)', '{',
              '    if (background >= CUSTOM_BATTLE_BACKGROUND_FIRST) {',
              '        return CUSTOM_BATTLE_BACKGROUND_PALETTES + (background - CUSTOM_BATTLE_BACKGROUND_FIRST) * %d + 3;' % MEMBERS_PER_CUSTOM,
              '    }', '', '    return vanillaIndex;', '}', '',
              '#endif // POKEPLATINUM_DATA_CUSTOM_BATTLE_BACKGROUNDS_H', '']
    open(HEADER, 'w', newline='\n').write('\n'.join(lines))


def write_narc(customs):
    members = TA.read_narc(M.NARC)[:VANILLA_MEMBERS]
    vanilla = [l.strip() for l in open(BACKGROUNDS_TXT) if l.strip()]
    for c in customs:
        src = vanilla.index('BACKGROUND_' + c['source'])
        template = members[172 + src * 3]
        for t in TIMES:
            members.append(nclr_with(template, read_pal(os.path.join(STORE, c['name'].lower(), t + '.pal'))))
        sub_template = members[SUBSCREEN_PALETTES[src]] if src < len(SUBSCREEN_PALETTES) else members[SUBSCREEN_PALETTES[0]]
        bottom = os.path.join(STORE, c['name'].lower(), 'bottom.pal')
        if os.path.exists(bottom):
            cols = M.nclr(sub_template)
            cols[:16] = read_pal(bottom)[:16]
            members.append(nclr_with(sub_template, cols))
        else:
            members.append(sub_template)
    TA.write_narc(M.NARC, members)


def main(argv):
    customs = load_registry()
    if argv:
        if len(argv) not in (5, 6):
            raise SystemExit('usage: add_battle_backgrounds.py NAME SOURCE day.pal evening.pal night.pal [bottom.pal]\n'
                             '       add_battle_backgrounds.py   (rebuild from custom_battle_backgrounds/)')
        name, source = argv[0].upper().replace('BACKGROUND_', ''), argv[1].upper().replace('BACKGROUND_', '')
        vanilla = [l.strip() for l in open(BACKGROUNDS_TXT) if l.strip()]
        if 'BACKGROUND_' + source not in vanilla[:vanilla.index(VANILLA_LAST) + 1]:
            raise SystemExit('unknown source background %s' % source)
        os.makedirs(os.path.join(STORE, name.lower()), exist_ok=True)
        for t, path in zip(TIMES + ['bottom'], argv[2:]):
            read_pal(path)
            shutil.copyfile(path, os.path.join(STORE, name.lower(), t + '.pal'))
        customs = [c for c in customs if c['name'] != name] + [{'name': name, 'source': source}]
        os.makedirs(STORE, exist_ok=True)
        json.dump(customs, open(REGISTRY, 'w'), indent=1)
    write_backgrounds_txt(customs)
    write_header(customs)
    write_narc(customs)
    print('custom battle backgrounds: %s' % (', '.join('%s (tiles from %s)' % (c['name'], c['source']) for c in customs) or 'none'))


if __name__ == '__main__':
    main(sys.argv[1:])
