// A whole PC inside this page, with ChaOS running on it. The emulator is v86 by
// Fabian Hemmer and others; everything that runs on it is ChaOS.
import { V86 } from "v86";
import { Disk } from "./disk";
import { codes_for, codes_for_key } from "./keys";

export interface Program { name: string; pid: number; state: number; micros: number; pages: number; messages: number; restarts: number; }
export interface Inside {
  ms: number; pages: number; free: number; calls: number; switches: number; interrupts: number;
  reads: number; writes: number; used: number; size: number; kept: number; programs: Program[];
}

const sleep = (ms: number) => new Promise((done) => setTimeout(done, ms));

export class Machine {
  width = 1024;
  height = 768;
  on = false;
  ready = false;
  inside: Inside | null = null;
  onready: () => void = () => {};
  onpage: (page: string) => void = () => {}; // the page that "new" made: its number, and when that was
  private vm: any = null;
  private line = "";
  private programs: Program[] = [];
  private kernel: ArrayBuffer | null = null;
  private typing = 0;
  private held = false;

  constructor(readonly disk: Disk, private calm: boolean, private touch: boolean) {}

  async start(width: number, height: number, quick = false) {
    this.width = width & ~7;
    this.height = height;
    this.kernel ??= await (await fetch("./chaos.elf")).arrayBuffer();
    const words = `w=${this.width} h=${this.height} tz=${-new Date().getTimezoneOffset()} calm=${+this.calm} touch=${+this.touch} quick=${+quick}`;
    this.ready = false;
    this.on = true;
    const vm = new V86({
      wasm_path: "./v86.wasm",
      memory_size: 96 * 1048576,
      vga_memory_size: 16 * 1048576,
      multiboot: { buffer: this.kernel.slice(0) },
      cmdline: words,
      hda: this.disk,
      autostart: true,
      disable_keyboard: true,
      disable_mouse: true,
    } as any) as any;
    this.vm = vm;
    vm.add_listener("serial0-output-byte", (b: number) => {
      if (b !== 10) return void (this.line += String.fromCharCode(b));
      const line = this.line;
      this.line = "";
      if (vm === this.vm) this.heard(line);
    });
  }

  private heard(line: string) {
    if (line.startsWith("@m")) {
      const [ms, pages, free, calls, switches, interrupts, reads, writes, used, size, kept] = line.slice(3).split(" ").map(Number);
      if (this.inside) this.inside.programs = this.programs;
      this.inside = { ms, pages, free, calls, switches, interrupts, reads, writes, used, size, kept, programs: this.programs };
      this.programs = [];
    } else if (line.startsWith("@p")) {
      const [, , name, pid, state, micros, pages, messages, restarts] = line.split(" ");
      this.programs.push({ name, pid: +pid, state: +state, micros: +micros, pages: +pages, messages: +messages, restarts: +restarts });
      if (this.inside) this.inside.programs = this.programs.length >= this.inside.programs.length ? this.programs : this.inside.programs;
    } else {
      if (line.includes("canvas: ready")) {
        this.ready = true;
        this.onready();
      }
      const made = /canvas: page (\d+ \d+)/.exec(line);
      if (made) this.onpage(made[1]);
      if (!line.startsWith("[") || line.includes("PANIC")) console.info(line);
    }
  }

  // The power is gone, at once, whatever it was doing.
  cut() {
    const vm = this.vm;
    this.vm = null;
    this.on = this.ready = false;
    this.inside = null;
    this.programs = [];
    this.line = "";
    this.typing++;
    void vm?.destroy();
  }

  // The memory of its graphics card: blue, green, red, nothing, for every point.
  screen(): { data: Uint8Array; width: number; height: number } | null {
    const vga = this.vm?.v86?.cpu?.devices?.vga;
    if (!vga?.svga_memory || !vga.svga_width || vga.svga_width !== this.width) return null;
    return { data: vga.svga_memory.subarray(0, this.width * this.height * 4), width: this.width, height: this.height };
  }

  point(x: number, y: number, down: boolean) {
    if (!this.vm?.bus) return;
    this.vm.bus.send("mouse-absolute", [x * 1000, y * 1000, 1000, 1000]);
    if (down !== this.held) this.vm.bus.send("mouse-click", [(this.held = down), false, false]);
  }
  key(e: KeyboardEvent): boolean {
    const codes = codes_for_key(e);
    if (codes.length) this.vm?.keyboard_send_scancodes(codes);
    return codes.length > 0;
  }
  letter(c: string) {
    this.vm?.keyboard_send_scancodes(codes_for(c));
  }
  tell(line: string) {
    this.vm?.serial0_send(line + "\n");
  }

  // Writes like somebody at the keyboard. Stops when something else is written.
  async write(text: string, gap = 55): Promise<boolean> {
    const mine = ++this.typing;
    for (const c of text) {
      if (mine !== this.typing || !this.ready) return false;
      this.letter(c);
      await sleep(c === "\n" ? gap * 3 : gap * (0.6 + Math.random() * 0.8));
    }
    return true;
  }
  stop_writing() {
    this.typing++;
  }
  async draw(points: [number, number][], gap = 14) {
    const mine = ++this.typing;
    this.point(...points[0], false);
    await sleep(60);
    for (const p of points) {
      if (mine !== this.typing) break;
      this.point(...p, true);
      await sleep(gap);
    }
    this.point(...points.at(-1)!, false);
  }
  async until_ready(ms = 8000) {
    for (const end = Date.now() + ms; !this.ready && Date.now() < end; ) await sleep(30);
    return this.ready;
  }
}
