#!/usr/bin/env python3
"""Finishes a GBA ROM image: writes the boot logo and the header checksum.

    gbafix.py rom.gba
"""
import sys

# The 156-byte boot logo every cartridge must carry for the BIOS to start it.
LOGO = bytes.fromhex(
    "24ffae51699aa2213d84820a84e409ad11248b98c0817f21a352be199309ce20"
    "10464a4af82731ec58c7e83382e3cebf85f4df94ce4b09c194568ac01372a7fc"
    "9f844d73a3ca9a615897a327fc039876231dc7610304ae56bf38840040a70efd"
    "ff52fe036f9530f197fbc08560d68025a963be03014e38e2f9a234ffbb3e0344"
    "780090cb88113a9465c07c6387f03cafd625e48b380aac7221d4f807")

path = sys.argv[1]
rom = bytearray(open(path, 'rb').read())
assert len(LOGO) == 156 and len(rom) >= 0xC0
rom[0x04:0xA0] = LOGO
rom[0xBD] = (-(sum(rom[0xA0:0xBD]) + 0x19)) & 0xFF
while len(rom) % 4:
    rom.append(0)
open(path, 'wb').write(rom)
print('gbafix: %s, %d bytes, header checksum %02x' % (path, len(rom), rom[0xBD]))
