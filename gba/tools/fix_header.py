"""Fills in the cartridge header that the GBA BIOS checks before starting a ROM."""
import sys

# The boot logo data every cartridge must carry; the BIOS refuses to start without it.
LOGO = bytes.fromhex(
    '24ffae51699aa2213d84820a84e409ad11248b98c0817f21a352be199309ce20'
    '10464a4af82731ec58c7e83382e3cebf85f4df94ce4b09c194568ac01372a7fc'
    '9f844d73a3ca9a615897a327fc039876231dc7610304ae56bf38840040a70efd'
    'ff52fe036f9530f197fbc08560d68025a963be03014e38e2f9a234ffbb3e0344'
    '780090cb88113a9465c07c6387f03cafd625e48b380aac7221d4f807')


def crc16(data):
    crc = 0xffff
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = crc >> 1 ^ (0xa001 if crc & 1 else 0)
    return crc


assert len(LOGO) == 156 and crc16(LOGO) == 0xcf56, 'logo data is damaged'
path = sys.argv[1]
rom = bytearray(open(path, 'rb').read())
rom[0x04:0xa0] = LOGO
rom[0xa0:0xac] = b'PINBALL'.ljust(12, b'\0')
rom[0xac:0xb0] = b'PBTE'
rom[0xb0:0xb2] = b'00'
rom[0xb2] = 0x96
rom[0xb3:0xbd] = bytes(10)
rom[0xbd] = -(sum(rom[0xa0:0xbd]) + 0x19) & 0xff
open(path, 'wb').write(rom)
print(f'{path}: {len(rom)} bytes')
