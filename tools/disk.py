"""Makes an empty disk for ChaOS: a partition table, and a part that carries its mark."""
import struct
import sys

MARK = b"This part of the disk belongs to ChaOS.\n"


def blank(megabytes: int, start: int = 64) -> bytearray:
    sectors = megabytes * 2048
    disk = bytearray(sectors * 512)
    disk[446:462] = struct.pack("<B3sB3sII", 0, b"\xfe\xff\xff", 0xDA, b"\xfe\xff\xff", start, sectors - start)
    disk[510:512] = b"\x55\xaa"
    at = (start + 2) * 512
    disk[at:at + len(MARK)] = MARK
    return disk


if __name__ == "__main__":
    open(sys.argv[1], "wb").write(blank(int(sys.argv[2])))
