import argparse
import struct


def crc16(data):
    crc = 0xFFFF
    for b in data:
        crc ^= b
        for _ in range(8):
            if crc & 1:
                crc = (crc >> 1) ^ 0xA001
            else:
                crc >>= 1
    return crc


MBK_GLOBAL = bytes.fromhex('8185898d8084888c9094989c8084888c9094989c')
MBK_ARM9 = bytes.fromhex('000000004037c00700374007')
MBK_ARM7 = bytes.fromhex('003040004037c00700374007')
MBK9 = bytes.fromhex('0f000003')

ARM9I_RAM = 0x02400000
ARM7I_RAM = 0x02E80000
SDMMC_LIST = 0x02FFDC00
BLOCK_SIZE = 0x400


def align(v, a):
    return (v + a - 1) & ~(a - 1)


def convert(rom, args):
    rom = bytearray(rom)
    if rom[0x12] & 2:
        raise SystemExit('ROM is already DSi-enhanced')
    if struct.unpack_from('<I', rom, 0x84)[0] != 0x4000:
        raise SystemExit('unexpected header size')

    used = struct.unpack_from('<I', rom, 0x80)[0]
    arm9i_off = align(used, 0x80000)
    arm7i_off = arm9i_off + BLOCK_SIZE
    end = arm7i_off + BLOCK_SIZE
    if end > len(rom):
        rom.extend(b'\xFF' * (align(end, 0x100000) - len(rom)))
    rom[arm9i_off:arm9i_off + BLOCK_SIZE] = bytes(BLOCK_SIZE)
    rom[arm7i_off:arm7i_off + BLOCK_SIZE] = bytes(BLOCK_SIZE)

    rom[0x12] = 2
    rom[0x1C] = 0x01
    rom[0x180:0x194] = MBK_GLOBAL
    rom[0x194:0x1A0] = MBK_ARM9
    rom[0x1A0:0x1AC] = MBK_ARM7
    rom[0x1AC:0x1B0] = MBK9
    struct.pack_into('<III', rom, 0x1B0, 0xFFFFFFFF, args.access, args.scfg7)
    rom[0x1BC:0x1BF] = bytes(3)
    rom[0x1BF] = (rom[0x1BF] & ~0x01) | (0x01 if args.twl_touch else 0x00)
    struct.pack_into('<IIII', rom, 0x1C0, arm9i_off, 0, ARM9I_RAM, BLOCK_SIZE)
    struct.pack_into('<IIII', rom, 0x1D0, arm7i_off, SDMMC_LIST, ARM7I_RAM, BLOCK_SIZE)
    rom[0x1E0:0x208] = bytes(0x28)
    banner_ver = struct.unpack_from('<H', rom, struct.unpack_from('<I', rom, 0x68)[0])[0]
    banner_size = {1: 0x840, 2: 0x940, 3: 0xA40, 0x103: 0x23C0}.get(banner_ver, 0x840)
    struct.pack_into('<II', rom, 0x208, banner_size, 0)
    struct.pack_into('<I', rom, 0x210, end)
    rom[0x214:0x230] = bytes(0x1C)
    gamecode = bytes(rom[0x0C:0x10])
    struct.pack_into('<II', rom, 0x230, int.from_bytes(gamecode, 'big'), 0x00030000)
    struct.pack_into('<II', rom, 0x238, 0, 0)
    rom[0x2F0:0x300] = b'\x80' * 0x10

    struct.pack_into('<H', rom, 0x15E, crc16(rom[0:0x15E]))
    return rom


def main():
    ap = argparse.ArgumentParser(description='Turn an NTR ROM into a DSi-enhanced ROM')
    ap.add_argument('input')
    ap.add_argument('output')
    ap.add_argument('--access', type=lambda s: int(s, 0), default=0x00000138)
    ap.add_argument('--scfg7', type=lambda s: int(s, 0), default=0x80040407)
    ap.add_argument('--twl-touch', action='store_true')
    args = ap.parse_args()
    rom = open(args.input, 'rb').read()
    out = convert(rom, args)
    open(args.output, 'wb').write(out)
    print('wrote %s (%d bytes), unitcode 2, arm9i @ 0x%X, arm7i @ 0x%X' % (
        args.output, len(out), struct.unpack_from('<I', out, 0x1C0)[0], struct.unpack_from('<I', out, 0x1D0)[0]))


if __name__ == '__main__':
    main()
