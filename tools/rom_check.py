"""usage: python tools/rom_check.py ROM      prints "1.0 A27F1C7A" or "1.1 C0FA0464" (exit 0); for any other file "unknown <crc>" (exit 1)
"""
import sys, zlib

VERSIONS = {0xA27F1C7A: '1.0', 0xC0FA0464: '1.1'}
if __name__ == '__main__':
    if len(sys.argv) != 2: sys.exit(__doc__)
    with open(sys.argv[1], 'rb') as f: crc = zlib.crc32(f.read())
    print('%s %08X' % (VERSIONS.get(crc, 'unknown'), crc))
    sys.exit(0 if crc in VERSIONS else 1)
