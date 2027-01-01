"""Starts the disk image the way a PC does, writes something, switches off in the
middle of it, starts again, and looks whether it's still there."""
import pathlib
import shutil
import sys
import tempfile
import time

from pc import PC

ROOT = pathlib.Path(__file__).parent.parent
image = pathlib.Path(tempfile.mkdtemp()) / "chaos.img"
shutil.copy(ROOT / "out/chaos.img", image)

pc = PC(image)
pc.until("canvas: ready")
time.sleep(5)
pc.type("hello 12 + 5 =")
time.sleep(2)
pc.picture(ROOT / "out/first.png")
pc.off()
assert "log: a new disk" in pc.said(), pc.said()

pc = PC(image)
pc.until("canvas: ready: 1 pages")
time.sleep(5)
pc.picture(ROOT / "out/second.png")
pc.off()
used = [line for line in pc.said().splitlines() if "sectors used" in line][0]
assert int(used.split("log: ")[1].split(" ")[0]) >= 10, used
print("It starts from a disk, keeps what was written, and finds it again:", used.split("] ")[1])
sys.exit(0)
