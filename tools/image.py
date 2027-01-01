"""Puts everything together: a disk image that starts on a PC.

  sector 0          the first 512 bytes, with the partition table
  sectors 1-16      the loader
  sector 64 on      the kernel, with the programs packed behind it
  from 2 MB         the part that ChaOS writes on
"""
import pathlib
import struct
import sys

from disk import blank

out, size = pathlib.Path(sys.argv[1]), int(sys.argv[2])
image = blank(size, 4096)
first = (out / "first.bin").read_bytes()
loader = bytearray((out / "loader.bin").read_bytes())
kernel = (out / "chaos.bin").read_bytes()
assert len(first) == 512 and len(loader) == 8192 and len(kernel) <= (4096 - 64) * 512
table = image[446:510]
image[0:512] = first
image[446:510] = table
image[446] = 0x80                                        # some PCs only start from a part that is marked
loader[8188:8192] = struct.pack("<I", (len(kernel) + 511) // 512)
image[512:512 + len(loader)] = loader
image[64 * 512:64 * 512 + len(kernel)] = kernel
(out / "chaos.img").write_bytes(image)
print(f"chaos.img: {size} MB, the kernel and its programs take {len(kernel) // 1024} KB")
