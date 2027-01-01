"""Packs the programs behind the kernel: a name, a level, a size, the program."""
import pathlib
import struct
import sys

out = pathlib.Path(sys.argv[1])
data = b""
for name in sys.argv[2:]:
    image = (out / f"{name}.elf").read_bytes()
    canvas = name == "canvas"
    data += struct.pack("<12sBBHI", name.encode(), 1 if canvas else 2, canvas, 0, len(image)) + image + bytes(-len(image) % 4)
(out / "bundle.bin").write_bytes(data)
(out / "bundle.S").write_text(
    f'.section .rodata\n.balign 4\n.global bundle, bundle_end\nbundle:\n.incbin "{out}/bundle.bin"\nbundle_end:\n')
