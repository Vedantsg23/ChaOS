// Starts ChaOS inside a PC emulator, in Node, and gives it hands and eyes.
import { readFileSync, writeFileSync } from "node:fs";
import { createRequire } from "node:module";
import { fileURLToPath } from "node:url";
import { scancodes } from "./keys.mjs";

const here = (p) => fileURLToPath(new URL(p, import.meta.url));
const need = createRequire(here("../web/package.json"));
const { V86 } = await import(here("../web/node_modules/v86/build/libv86.mjs"));
const { PNG } = need("pngjs");

export function blankDisk(megabytes = 24, start = 64) {
  const disk = new Uint8Array(megabytes * 1048576);
  const view = new DataView(disk.buffer);
  disk[450] = 0xda;
  view.setUint32(454, start, true);
  view.setUint32(458, megabytes * 2048 - start, true);
  disk[510] = 0x55;
  disk[511] = 0xaa;
  disk.set(new TextEncoder().encode("This part of the disk belongs to ChaOS.\n"), (start + 2) * 512);
  return disk.buffer;
}

export const sleep = (ms) => new Promise((done) => setTimeout(done, ms));

export class ChaOS {
  lines = [];
  constructor({ words = "w=1024 h=768 tz=330", disk = blankDisk(), memory = 96, log = false, kernel = here("../out/chaos.elf") } = {}) {
    this.disk = disk;
    const file = readFileSync(kernel);
    this.vm = new V86({
      wasm_path: here("../web/node_modules/v86/build/v86.wasm"),
      memory_size: memory * 1048576,
      vga_memory_size: 16 * 1048576,
      multiboot: { buffer: file.buffer.slice(file.byteOffset, file.byteOffset + file.length) },
      cmdline: words,
      hda: disk ? { buffer: disk } : undefined,
      autostart: true,
      disable_speaker: true,
    });
    let line = "";
    this.vm.add_listener("serial0-output-byte", (b) => {
      if (b !== 10) return void (line += String.fromCharCode(b));
      this.lines.push(line);
      if (log && !line.startsWith("@")) console.log(line);
      line = "";
    });
  }
  async until(test, ms = 15000) {
    const end = Date.now() + ms;
    while (Date.now() < end) {
      const hit = this.lines.findLast((l) => (typeof test === "string" ? l.includes(test) : test.test(l)));
      if (hit) return hit;
      await sleep(5);
    }
    throw new Error(`nothing like ${test} in\n${this.lines.slice(-20).join("\n")}`);
  }
  get size() {
    const { svga_width, svga_height } = this.vm.v86.cpu.devices.vga;
    return [svga_width, svga_height];
  }
  point(x, y, down = null) {
    const [w, h] = this.size;
    this.vm.bus.send("mouse-absolute", [x, y, w, h]);
    if (down !== null) this.vm.bus.send("mouse-click", [down, false, false]);
  }
  async press(x, y) {
    this.point(x, y, false);
    await sleep(40);
    this.point(x, y, true);
    await sleep(60);
    this.point(x, y, false);
    await sleep(60);
  }
  async draw(points, step = 12) {
    this.point(...points[0], false);
    await sleep(30);
    this.point(...points[0], true);
    for (const p of points.slice(1)) {
      await sleep(step);
      this.point(...p);
    }
    await sleep(step);
    this.point(...points.at(-1), false);
    await sleep(40);
  }
  async type(text, gap = 30) {
    for (const letter of text) {
      this.vm.keyboard_send_scancodes(scancodes(letter));
      await sleep(gap);
    }
  }
  key(...codes) {
    this.vm.keyboard_send_scancodes(codes.flatMap((c) => (Array.isArray(c) ? c : [c, c | 0x80])));
  }
  tell(line) {
    this.vm.serial0_send(line + "\n");
  }
  picture(file) {
    const [w, h] = this.size;
    const memory = this.vm.v86.cpu.devices.vga.svga_memory;
    const png = new PNG({ width: w, height: h });
    for (let i = 0; i < w * h * 4; i += 4) {
      png.data[i] = memory[i + 2];
      png.data[i + 1] = memory[i + 1];
      png.data[i + 2] = memory[i];
      png.data[i + 3] = 255;
    }
    if (file) writeFileSync(file, PNG.sync.write(png));
    return png;
  }
  async off() {
    await this.vm.destroy();
  }
}
