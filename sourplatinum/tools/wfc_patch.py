import argparse


def patch(rom, domain, verbose=False):
    rom = bytearray(rom)
    old = b'nintendowifi.net'
    new = domain.encode('ascii')
    if len(new) > len(old):
        raise SystemExit('domain must be at most %d characters' % len(old))

    count = 0
    pos = 0
    while True:
        hit = rom.find(old, pos)
        if hit < 0:
            break
        start = hit
        while start > 0 and 0x20 <= rom[start - 1] < 0x7F:
            start -= 1
        end = rom.find(b'\0', hit)
        text = bytes(rom[start:end])
        fixed = text.replace(old, new)
        if fixed.startswith(b'https://'):
            fixed = b'http://' + fixed[8:]
        rom[start:end] = fixed + bytes(len(text) - len(fixed))
        count += 1
        if verbose:
            print('  %s -> %s' % (text.decode(), fixed.decode()))
        pos = start + len(fixed) + 1
    return rom, count


def main():
    ap = argparse.ArgumentParser(description='Point Nintendo WFC addresses at a replacement server')
    ap.add_argument('input')
    ap.add_argument('output')
    ap.add_argument('--domain', default='wiimmfi.de')
    ap.add_argument('-v', '--verbose', action='store_true')
    args = ap.parse_args()
    rom, count = patch(open(args.input, 'rb').read(), args.domain, args.verbose)
    open(args.output, 'wb').write(rom)
    print('patched %d strings to %s' % (count, args.domain))


if __name__ == '__main__':
    main()
