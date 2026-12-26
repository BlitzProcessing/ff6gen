import sys
rom = bytearray(open(sys.argv[1], 'rb').read())
rom += bytes(-len(rom) % 0x20000)

s = sum(int.from_bytes(rom[i:i + 2], 'big') for i in range(0x200, len(rom), 2)) & 0xffff
rom[0x18e:0x190] = s.to_bytes(2, 'big')
rom[0x1a4:0x1a8] = (len(rom) - 1).to_bytes(4, 'big')
open(sys.argv[1], 'wb').write(rom)
print('%s: %d bytes, checksum %04X' % (sys.argv[1], len(rom), s))
