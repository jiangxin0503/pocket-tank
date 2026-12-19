#!/usr/bin/env python3
"""make_c6_stage.py - wrap a raw ESP32-C6 app image with the 64-byte PTC2 stage
header (firmware/main/c6_stage.h) so the P4's `radio c6 update` will accept it.

stage_read(&h, verify=true, relay_only=false) checks:
  magic=PTC2, hdr_ver=2, hdr_len=64, C6_STAGE_MIN<=size<=C6_STAGE_MAX,
  head[0]==0xE9, chip_id(bytes 12-13)==13 (ESP32-C6),
  app-desc magic at bytes 32-35==0xABCD5432, then CRC32 and SHA-256 of the image.

relay_only=false => project name / "relay-vN" are NOT checked, so a plain
esp-hosted CP firmware can be staged (the bench path, not auto handover).

Usage: make_c6_stage.py <c6_app.bin> <out_stage.bin> [relay_version]
"""
import sys, struct, zlib, hashlib

MAGIC = 0x32435450          # "PTC2"
HDR_VER, HDR_LEN = 2, 64
MIN_SZ, MAX_SZ = 0x10000, 0x180000
CHIP_ID_C6 = 13
APP_DESC_MAGIC = 0xABCD5432

def main():
    if len(sys.argv) < 3:
        print(__doc__); sys.exit(2)
    src, dst = sys.argv[1], sys.argv[2]
    rv = int(sys.argv[3]) if len(sys.argv) > 3 else 1
    img = open(src, "rb").read()
    assert MIN_SZ <= len(img) <= MAX_SZ, f"size 0x{len(img):x} out of stage range"
    assert img[0] == 0xE9, "not an ESP image (no 0xE9 magic)"
    chip = img[12] | (img[13] << 8)
    assert chip == CHIP_ID_C6, f"chip id {chip} != 13 (ESP32-C6)"
    desc = struct.unpack_from("<I", img, 32)[0]
    assert desc == APP_DESC_MAGIC, f"app desc magic 0x{desc:08x} != 0x{APP_DESC_MAGIC:08x} (image must have an app description at the first segment)"
    crc = zlib.crc32(img) & 0xFFFFFFFF
    sha = hashlib.sha256(img).digest()
    # packed: magic(I) hdr_ver(H) hdr_len(H) size(I) crc32(I) relay_version(I) relay_build(I) sha256(32) reserved(8)
    hdr = struct.pack("<IHHIIII", MAGIC, HDR_VER, HDR_LEN, len(img), crc, rv, 0) + sha + b"\x00" * 8
    assert len(hdr) == 64, len(hdr)
    open(dst, "wb").write(hdr + img)
    print(f"staged {src} ({len(img)} B) -> {dst} ({len(hdr)+len(img)} B)")
    print(f"  chip={chip} desc=0x{desc:08x} crc32=0x{crc:08x} sha256={sha[:8].hex()}... relay_version={rv}")

if __name__ == "__main__":
    main()
