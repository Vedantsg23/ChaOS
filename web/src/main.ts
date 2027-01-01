import { Disk } from "./disk";
import { Machine, type Program } from "./machine";
import { Scene, type Pose } from "./scene";

const $ = <T extends HTMLElement = HTMLElement>(q: string) => document.querySelector<T>(q)!;
const view = $<HTMLCanvasElement>("#view");
const hidden = $<HTMLTextAreaElement>("#hidden");
const calm = matchMedia("(prefers-reduced-motion: reduce)").matches;
const touch = matchMedia("(pointer: coarse)").matches;
const sleep = (ms: number) => new Promise((done) => setTimeout(done, ms));
const mix = (a: number, b: number, t: number) => a + (b - a) * t;
const smooth = (t: number) => ((t = Math.min(1, Math.max(0, t))), t * t * (3 - 2 * t));

const disk = await Disk.open();
const machine = new Machine(disk, calm, touch);

// ---- the picture: 3D if the browser can, flat if it can't

let scene: Scene | null = null;
let flat: CanvasRenderingContext2D | null = null;
try {
  scene = new Scene(view);
} catch {
  flat = view.getContext("2d");
}

// How many points the system draws. Enough to be sharp, not so many that a phone gets hot.
function size_for(): [number, number] {
  const ratio = Math.min(devicePixelRatio, 2), w = innerWidth, h = innerHeight;
  const most = touch ? 760_000 : 1_440_000;
  const k = Math.min(ratio, Math.sqrt(most / (w * h)));
  return [Math.max(360, Math.round((w * k) / 8) * 8), Math.max(360, Math.round(h * k))];
}

function resize() {
  scene?.resize(innerWidth, innerHeight, Math.min(devicePixelRatio, touch ? 1.75 : 2));
  place_sections();
}

let shape = innerWidth / innerHeight;
let resize_timer = 0;
addEventListener("resize", () => {
  resize();
  clearTimeout(resize_timer);
  if (touch && document.activeElement === hidden) return; // that's only the keyboard coming up
  // A different window needs a different picture, and starting again takes no time.
  resize_timer = window.setTimeout(() => {
    const now = innerWidth / innerHeight;
    if (!machine.on || Math.abs(now / shape - 1) < 0.06) return;
    shape = now;
    machine.cut();
    void machine.start(...size_for(), true);
  }, 350);
});

// ---- where the slab stands while you read

const sections = [...document.querySelectorAll("section")];
const ids = sections.map((s) => s.id);
let tops: number[] = [];
function place_sections() {
  tops = sections.map((s) => s.getBoundingClientRect().top + scrollY + s.offsetHeight / 2 - innerHeight / 2);
}

function pose_for(id: string): Pose {
  if (id === "top") return Scene.near();
  const wide = innerWidth > 860;
  const side = $("#" + id).classList.contains("right") ? -1 : 1;
  if (!wide) return { x: 0, y: 0.95, z: 1.2, rx: -0.04, ry: side * -0.16, open: 0, plug: id === "plug" ? 1 : 0 }; // too narrow to take it apart
  // The slab gets the part of the window that the words leave free.
  const pad = Math.min(110, Math.max(20, innerWidth * 0.06)), free = innerWidth - pad - 440 - 36;
  const inside = id === "inside", tan = Math.tan((16 * Math.PI) / 180);
  const deep = Math.max(3.9, innerWidth / (free * (inside ? 0.84 : 0.91) * tan), inside ? 3.9 / 2 / tan / 0.9 : 0), half = deep * tan * (innerWidth / innerHeight);
  const middle = side < 0 ? free / 2 + 8 : innerWidth - free / 2 - 8;
  return { x: ((middle / innerWidth) * 2 - 1) * half, y: inside ? 0.16 : 0.08, z: 10 - deep, rx: inside ? 0.1 : -0.04, ry: side * (inside ? -0.3 : -0.3), open: inside ? 1 : 0, plug: id === "plug" ? 1 : 0 };
}

let here = "top";
function pose_now(): Pose {
  let i = 0;
  while (i < tops.length - 2 && scrollY > tops[i + 1]) i++;
  const t = smooth(((scrollY - tops[i]) / Math.max(1, tops[i + 1] - tops[i]) - 0.12) / 0.7);
  const a = pose_for(ids[i]), b = pose_for(ids[i + 1]), out = {} as Pose;
  for (const k of Object.keys(a) as (keyof Pose)[]) out[k] = mix(a[k], b[k], t);
  const now = ids[t > 0.55 ? i + 1 : i];
  if (now !== here) arrive((here = now));
  return out;
}

// ---- hands: the pointer and the keys go straight into the machine

const in_front = () => scrollY < innerHeight * 0.12;
let down = false;

view.addEventListener("pointerdown", (e) => {
  if (!in_front()) {
    if (scene?.plug_hit(e.clientX / innerWidth, e.clientY / innerHeight)) void switch_power();
    return;
  }
  machine.stop_writing();
  view.setPointerCapture(e.pointerId);
  down = true;
  machine.point(e.clientX / innerWidth, e.clientY / innerHeight, false);
  machine.point(e.clientX / innerWidth, e.clientY / innerHeight, true);
  if (!touch) hidden.focus({ preventScroll: true });
});
view.addEventListener("pointermove", (e) => {
  if (!in_front()) {
    view.classList.toggle("press", !!scene?.plug_hit(e.clientX / innerWidth, e.clientY / innerHeight));
    return;
  }
  for (const q of e.getCoalescedEvents?.().slice(-6) ?? [e]) machine.point(q.clientX / innerWidth, q.clientY / innerHeight, down);
});
const release = (e: PointerEvent) => {
  if (!down) return;
  down = false;
  machine.point(e.clientX / innerWidth, e.clientY / innerHeight, false);
};
view.addEventListener("pointerup", release);
view.addEventListener("pointercancel", release);

addEventListener("keydown", (e) => {
  if (!in_front() || e.isComposing || e.key === "Process" || e.key === "Unidentified") return; // those arrive as text, below
  if (e.key === "Tab" || ((e.target as HTMLElement).closest?.("button, a") && (e.key === "Enter" || e.key === " "))) return;
  machine.stop_writing();
  if (machine.key(e)) e.preventDefault();
});

// A phone has no keys of its own until something asks for them.
$("#keyboard").addEventListener("click", () => {
  hidden.style.pointerEvents = "auto";
  hidden.focus({ preventScroll: true });
});
const filler = "  ";
hidden.value = filler;
hidden.addEventListener("input", (e) => {
  if ((e as InputEvent).isComposing) return; // it isn't a finished letter yet
  const v = hidden.value;
  machine.stop_writing();
  let same = 0;
  while (same < v.length && same < filler.length && v[same] === filler[same]) same++;
  for (let i = same; i < filler.length; i++) machine.letter("\b");
  for (const c of v.slice(same)) machine.letter(c);
  hidden.value = filler;
  hidden.setSelectionRange(filler.length, filler.length);
});
hidden.addEventListener("compositionend", () => hidden.dispatchEvent(new Event("input")));
hidden.addEventListener("blur", () => (hidden.style.pointerEvents = "none"));

// ---- the plug

const power = $<HTMLButtonElement>("#power");
const power_note = $("#power-note");
let switching = false;
async function plug_to(to: number, ms: number) {
  if (!scene) return;
  const from = scene.plugged, began = performance.now();
  for (let t = 0; t < 1; ) {
    t = Math.min(1, (performance.now() - began) / ms);
    scene.plugged = mix(from, to, to ? smooth(t) : t);
    await new Promise(requestAnimationFrame);
  }
}
let written = "";
async function switch_power() {
  if (switching) return;
  switching = true;
  if (machine.on) {
    const pulling = plug_to(0, calm ? 1 : 520);
    await sleep(calm ? 0 : 60);
    machine.cut();
    light = 0;
    power.textContent = "Plug it in again";
    power_note.textContent = "No power. It had no time to say goodbye.";
    await pulling;
  } else {
    await plug_to(1, calm ? 1 : 380);
    const began = performance.now();
    await machine.start(...size_for(), true);
    await machine.until_ready();
    light = 1;
    power.textContent = "Pull the plug";
    power_note.textContent = `Back after ${((performance.now() - began) / 1000).toFixed(1)} seconds${written ? ", with everything you saw on the page" : ""}.`;
    if (here === "inside") machine.tell("watch 1");
  }
  switching = false;
}
power.addEventListener("click", () => void switch_power());
async function make_sure_it_runs() {
  if (machine.on) return machine.until_ready();
  while (switching) await sleep(50);
  if (!machine.on) await switch_power();
  return machine.until_ready();
}

// ---- watching it work

// Pages that this website writes are only borrowed. They're gone when you come back to the top.
let borrowed: string[] = [];
try { borrowed = JSON.parse(localStorage.getItem("borrowed") ?? "[]"); } catch { /* no memory here, then */ }
function borrow(...pages: string[]) {
  borrowed.push(...pages);
  try { localStorage.setItem("borrowed", JSON.stringify(borrowed)); } catch { /* the same */ }
}
function give_back() {
  for (const page of borrowed.splice(0)) machine.tell(`throw ${page}`);
  borrow();
}
machine.onpage = (page) => (borrow(page), here === "top" && give_back());
machine.onready = () => here === "top" && give_back();

let demo = 0;
async function fresh_page(hue = 0) {
  const mine = ++demo;
  machine.stop_writing();
  if (!(await make_sure_it_runs())) return 0;
  machine.tell("skip");
  await sleep(150);
  give_back();
  machine.tell("new");
  machine.tell(`hue ${hue}`);
  machine.tell("size 1");
  await sleep(650);
  return mine === demo ? mine : 0;
}
const width_units = () => (machine.height > machine.width ? 600 : machine.width / Math.min(machine.width / 1024, machine.height / 768));
const height_units = () => (machine.height > machine.width ? (machine.height / machine.width) * 600 : machine.height / Math.min(machine.width / 1024, machine.height / 768));

// Presses the first thing the computer offers, a little to the right of where the line ends.
async function press_at(x: number, y: number) {
  const u = x / width_units(), v = y / height_units();
  for (let i = 0; i <= 12; i++) {
    machine.point(mix(0.62, u, i / 12), mix(0.75, v, i / 12), false);
    await sleep(22);
  }
  await sleep(250);
  machine.point(u, v, true);
  await sleep(90);
  machine.point(u, v, false);
}

const demos: Record<string, () => Promise<void>> = {
  async sum() {
    if (await fresh_page()) await machine.write("450 + 380 =\n18% of 2500 =\n(12 + 5) * 3 =");
  },
  async list() {
    if (await fresh_page(2)) await machine.write("rice 140\nmilk 62\neggs 84.50\ntotal");
  },
  async bell() {
    if (await fresh_page(1)) await machine.write("call Anil in 10 minutes");
  },
  async month() {
    if (!(await fresh_page(3)) || !(await machine.write("calendar"))) return;
    await sleep(900);
    const narrow = machine.height > machine.width;
    await press_at(narrow ? 34 + 4.0 * 44 + 60 : 112 + 4.2 * 44 + 90, narrow ? 156 : 163);
  },
  async circle() {
    if (!(await fresh_page(0))) return;
    const w = width_units(), h = height_units(), cx = w * 0.42, cy = h * 0.42, r = Math.min(150, w * 0.26);
    const points: [number, number][] = [];
    for (let i = 0; i <= 56; i++) {
      const a = (i / 56) * Math.PI * 2 - 1.3, q = r + Math.sin(i * 0.55) * r * 0.05;
      points.push([(cx + Math.cos(a) * q) / w, (cy + Math.sin(a) * q * 0.97) / h]);
    }
    await machine.draw(points, 16);
    await sleep(900);
    await press_at(Math.min(w - 90, cx + r + 110), cy + 4);
  },
};
for (const b of document.querySelectorAll<HTMLButtonElement>("[data-demo]")) b.addEventListener("click", () => void demos[b.dataset.demo!]());

const long_story =
  "This is being written right now, on the real thing. Pull the plug whenever you like, even in the middle of a word. Nobody has pressed Save, because there is no Save. When the power comes back, so does every letter.";

let arrived = 0;
function arrive(id: string) {
  const mine = ++arrived;
  machine.tell(id === "inside" ? "watch 1" : "watch 0");
  if (id === "top") {
    demo++;
    machine.stop_writing();
    void make_sure_it_runs().then(() => {
      if (mine !== arrived) return;
      give_back();
      machine.tell("hue 0");
    });
    return;
  }
  window.setTimeout(async () => {
    if (mine !== arrived) return;
    if (id === "what" || id === "pc" || id === "why") return;
    if (id === "helpers") await demos.sum();
    if (id === "plug" && machine.on && (await fresh_page())) {
      written = long_story;
      await machine.write(long_story, 75);
    }
    if (id === "inside") {
      await make_sure_it_runs();
      machine.tell("watch 1");
      if (await fresh_page(2)) for (let n = 7; mine === arrived && n < 400; n += 13) {
        if (!(await machine.write(`${n} + ${n * 3} =\n`, 90))) break;
        await sleep(900);
        if (n % 5 === 0) await fresh_page(2);
      }
    }
  }, 450);
}

// ---- inside

const nice: Record<string, string> = { nobody: "idle", log: "log", canvas: "canvas", sums: "sums", bell: "bell", calendar: "calendar", shapes: "shapes" };
let busy: Record<string, number> = {};
let before: { ms: number; micros: Record<string, number>; restarts: Record<string, number>; changed: Record<string, number> } | null = null;

function look_inside() {
  const q = machine.inside;
  if (!q?.programs.length) return;
  const micros = Object.fromEntries(q.programs.map((p) => [p.name, p.micros]));
  const restarts = Object.fromEntries(q.programs.map((p) => [p.name, p.restarts]));
  if (before && q.ms - before.ms < 450 && q.ms >= before.ms) return;
  const changed = before?.changed ?? {};
  if (before && q.ms > before.ms) {
    for (const p of q.programs) {
      busy[p.name] = Math.max(0, Math.min(100, ((p.micros - (before.micros[p.name] ?? p.micros)) / 10 / (q.ms - before.ms))));
      if (p.restarts !== (before.restarts[p.name] ?? p.restarts)) changed[p.name] = performance.now();
    }
  }
  before = { ms: q.ms, micros, restarts, changed };
  const rows = q.programs.filter((p) => p.name !== "nobody");
  $("#programs").replaceChildren(...rows.map((p) => {
    const tr = document.createElement("tr");
    if (performance.now() - (changed[p.name] ?? -1e9) < 3000) tr.className = "new";
    for (const t of [nice[p.name] ?? p.name, `${(busy[p.name] ?? 0).toFixed(p.name === "canvas" ? 0 : 1)}%`, p.pages > 256 ? `${(p.pages / 256).toFixed(1)} MB` : `${p.pages * 4} KB`, String(p.messages), String(p.restarts)]) {
      const td = document.createElement("td");
      td.textContent = t;
      tr.append(td);
    }
    return tr;
  }));
  $("#machine").textContent = `${q.interrupts.toLocaleString("en")} interrupts, ${q.switches.toLocaleString("en")} turns given, ${q.writes.toLocaleString("en")} sectors written since it started.`;
  paint_layers(q.programs, q);
}

function paint_layers(programs: Program[], q: NonNullable<Machine["inside"]>) {
  if (!scene || scene.pose.open < 0.1) return;
  const by = Object.fromEntries(programs.map((p) => [p.name, p]));
  const facts: Record<string, [string, string, string]> = {
    canvas: ["canvas", "draws what you see", by.canvas ? `${(by.canvas.pages / 256).toFixed(1)} MB` : ""],
    sums: ["sums", "", ""], bell: ["bell", "", ""], calendar: ["calendar", "", ""], shapes: ["shapes", "", ""],
    kernel: ["kernel", "memory, turns, messages", `${q.calls.toLocaleString("en")} calls`],
    log: ["log", "everything you did, in order", `${q.used} of ${q.size} sectors`],
  };
  for (const [name, [title, text, fact]] of Object.entries(facts)) {
    const l = scene.layer_canvas(name)!, g = l.canvas.getContext("2d")!, { width: w, height: h } = l.canvas;
    const p = by[name], load = name === "kernel" ? 6 : (busy[name] ?? 0), fresh = performance.now() - (before?.changed[name] ?? -1e9) < 1600;
    const gone = name !== "kernel" && !p;
    g.clearRect(0, 0, w, h);
    g.fillStyle = gone ? "rgb(60 16 20 / 0.5)" : fresh ? "rgb(90 62 18 / 0.62)" : "rgb(9 20 42 / 0.66)";
    g.strokeStyle = gone ? "#ff6a6a" : fresh ? "#ffcf7a" : "#4aa8f0";
    g.lineWidth = 3;
    g.beginPath();
    g.roundRect(4, 4, w - 8, h - 8, 26);
    g.fill();
    g.stroke();
    g.shadowColor = "#48b2ff";
    g.shadowBlur = 16;
    g.fillStyle = "#e6f5ff";
    g.font = "400 62px ChaOS";
    g.fillText(title, 34, 84);
    g.shadowBlur = 0;
    g.fillStyle = "#a9cbe9";
    g.font = "400 34px ChaOS";
    if (text) g.fillText(text, 34, 138);
    if (fact) g.fillText(fact, 34, h - 92);
    else if (p) g.fillText(`${p.pages * 4} KB`, 34, h - 92);
    if (gone) g.fillText("starting again", 34, 138);
    if (name === "log") {
      const used = Math.max(0.004, q.used / q.size);
      g.fillStyle = "#1a3a63";
      g.fillRect(34, h - 56, w - 68, 20);
      g.fillStyle = "#ffcf7a";
      g.fillRect(34, h - 56, (w - 68) * used, 20);
    } else {
      const many = Math.floor((w - 68) / 16), lit = Math.ceil((Math.min(100, load * (name === "canvas" ? 1 : 12)) / 100) * many);
      for (let i = 0; i < many; i++) {
        g.fillStyle = i < lit ? "#7fd0ff" : "#15304f";
        g.fillRect(34 + i * 16, h - 56, 10, 22);
      }
    }
    l.texture.needsUpdate = true;
  }
}

for (const b of document.querySelectorAll<HTMLButtonElement>("[data-break]")) b.addEventListener("click", async () => {
  await make_sure_it_runs();
  machine.tell(b.dataset.break!);
});

$("#erase").addEventListener("click", async (e) => {
  const b = e.currentTarget as HTMLButtonElement;
  if (b.dataset.sure !== "1") {
    b.dataset.sure = "1";
    b.textContent = "Press again to erase them all";
    window.setTimeout(() => ((b.dataset.sure = ""), (b.textContent = "Erase my pages")), 4000);
    return;
  }
  machine.cut();
  await disk.erase();
  await machine.start(...size_for(), true);
  b.dataset.sure = "";
  b.textContent = "Erased";
});

// ---- every picture

let light = 1, lit = 1;
function draw(ms: number) {
  requestAnimationFrame(draw);
  const story = !in_front();
  if (story !== document.body.classList.contains("story")) {
    document.body.classList.toggle("story", story);
    if (story) hidden.blur();
    else if (!touch) hidden.focus({ preventScroll: true });
  }
  const frame = machine.ready || !in_front() ? machine.screen() : null;
  if (!frame && machine.on && in_front()) return; // it's starting; leave it all the time there is
  if (scene) {
    scene.pose = pose_now();
    lit = light > lit ? Math.min(light, lit + 0.08) : light;
    if (frame) scene.show(frame);
    scene.power(frame ? lit : 0);
    scene.draw(calm ? 0 : ms / 1000);
  } else if (flat && frame) {
    pose_now();
    if (view.width !== frame.width || view.height !== frame.height) (view.width = frame.width), (view.height = frame.height);
    const image = flat.createImageData(frame.width, frame.height), d = image.data, s = frame.data;
    for (let i = 0; i < d.length; i += 4) (d[i] = s[i + 2]), (d[i + 1] = s[i + 1]), (d[i + 2] = s[i]), (d[i + 3] = 255);
    flat.putImageData(image, 0, 0);
  }
  if (here === "inside") look_inside();
}

resize();
addEventListener("load", place_sections);
void document.fonts?.ready.then(place_sections);
void machine.start(...size_for(), new URLSearchParams(location.search).has("quick"));
requestAnimationFrame(draw);
if (!touch && in_front()) hidden.focus({ preventScroll: true });
Object.assign(window, { chaos: { machine, scene, disk } });
