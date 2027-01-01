"""Starts the disk image in QEMU, the way a real PC would: BIOS, boot sector,
loader, kernel. Gives back what it said, and a picture of the screen."""
import json
import pathlib
import socket
import subprocess
import tempfile
import time

ROOT = pathlib.Path(__file__).parent.parent


class PC:
    def __init__(self, image, *extra, memory=256):
        self.dir = pathlib.Path(tempfile.mkdtemp())
        self.diary = self.dir / "serial.txt"
        self.process = subprocess.Popen(
            ["qemu-system-x86_64", "-m", str(memory), "-drive", f"file={image},format=raw", "-display", "none", "-no-reboot",
             "-serial", f"file:{self.diary}", "-qmp", f"unix:{self.dir}/qmp,server,nowait", *extra])
        for _ in range(100):
            time.sleep(0.1)
            try:
                self.socket = socket.socket(socket.AF_UNIX)
                self.socket.connect(str(self.dir / "qmp"))
                break
            except OSError:
                continue
        self.file = self.socket.makefile("rw")
        self.file.readline()
        self.command("qmp_capabilities")

    def command(self, name, **args):
        self.file.write(json.dumps({"execute": name, "arguments": args}) + "\n")
        self.file.flush()
        while True:
            answer = json.loads(self.file.readline())
            if "event" not in answer:
                return answer

    def said(self):
        return self.diary.read_text(errors="replace") if self.diary.exists() else ""

    def until(self, text, seconds=60):
        end = time.time() + seconds
        while time.time() < end:
            if text in self.said():
                return True
            time.sleep(0.1)
        raise TimeoutError(f"never said {text!r}:\n{self.said()}")

    def type(self, text):
        names = {" ": "spc", "\n": "ret", "+": "shift-equal", "=": "equal", ".": "dot", ":": "shift-semicolon"}
        for c in text:
            keys = names.get(c, c if c.islower() or c.isdigit() else f"shift-{c.lower()}").split("-")
            self.command("send-key", keys=[{"type": "qcode", "data": k} for k in keys])
            time.sleep(0.12)

    def picture(self, path):
        self.command("screendump", filename=str(path), format="png")
        time.sleep(0.3)

    def off(self):
        self.process.kill()
        self.process.wait()
