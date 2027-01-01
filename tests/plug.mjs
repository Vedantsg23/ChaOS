// Pulls the plug, again and again, at a moment nobody chose, and looks whether
// anything is missing. If a sector was just on its way to the disk, it sometimes
// arrives only in part, as it does on a real disk when the power goes.
//
//   node tests/plug.mjs 100
//
// Most of the time somebody is typing when it happens, and sometimes drawing.
import { ChaOS, blankDisk, sleep } from "./chaos.mjs";

const rounds = Number(process.argv[2] ?? 40), words = "w=640 h=480 tz=330 quick=1 calm=1";
const letters = "abcdefghijklmnopqrstuvwxyz     ";
const disk = blankDisk(24), bytes = new Uint8Array(disk);
const SOON = 250; // milliseconds in which a letter may still be on its way
let empty = true, typed = [], drawn = [], pages = 1, lines = 0, most_drawn = 0, lost = 0, most = 0, torn = 0, cut_at = 0, all = 0;

async function read(p) {
  p.tell("read");
  const end = await p.until(/steps \d+/, 20000), there = Number(/pages (\d+)/.exec(end)[1]);
  if (there !== pages) throw new Error(`there are ${there} pages instead of ${pages}`);
  empty = / steps 0 /.test(end);
  return p.lines.filter((l) => / text 0\.\d+ "/.test(l)).map((l) => [Number(/ text 0\.(\d+)/.exec(l)[1]), /"(.*)"$/.exec(l)[1]])
    .sort((a, b) => a[0] - b[0]).map((q) => q[1]).join("");
}

for (let round = 0; round <= rounds; round++) {
  const p = new ChaOS({ disk, words });
  await p.until("canvas: ready");
  const text = await read(p), wanted = typed.map((t) => t.c).join("");
  if (!wanted.startsWith(text)) throw new Error(`round ${round}: different text came back\n  typed ${wanted.slice(-60)}\n  read  ${text.slice(-60)}`);
  const missing = typed.slice(text.length);
  for (const t of missing) if (cut_at - t.at > SOON) throw new Error(`round ${round}: "${t.c}" was typed ${Math.round(cut_at - t.at)} ms before the cut and is gone`);
  lost += missing.length;
  most = Math.max(most, ...missing.map((t) => cut_at - t.at));
  typed = typed.slice(0, text.length);
  if (drawn.length) { // is the line there, up to the last moment?
    await sleep(1000);
    const { data } = p.picture(), light = (x, y) => Math.max(...[-1, 0, 1].flatMap((i) => [-1, 0, 1].map((k) => data[((y + k) * 640 + x + i) * 4])));
    const there = drawn.map((q) => light(q.x, q.y) > 150), end = there.lastIndexOf(true);
    if (end > 0 && there.slice(0, end).includes(false)) throw new Error(`round ${round}: the line has a hole`);
    for (const q of drawn.slice(end < 0 ? 0 : end + 2)) { // the pen stops halfway to the newest point it knows
      const age = cut_at - q.at;
      if (age > SOON) throw new Error(`round ${round}: a part of the line is gone that was drawn ${Math.round(age)} ms before the cut`);
      most_drawn = Math.max(most_drawn, age);
    }
  }
  if (round === rounds) { await p.off(); break; }
  const drawing = round % 5 === 4;
  if (drawing || drawn.length || typed.length > 200) { // for a line, after a line, or because the page is nearly full
    p.tell("new");
    typed = [], drawn = [];
    if (!empty) pages++; // an empty page is new already
    await sleep(2 * SOON);
  }
  p.tell("end");
  await sleep(1000); // an emulator is slow until it has seen the code a few times

  let last = null; // the newest write: when, where, and what was there before
  const buffer = p.vm.v86.cpu.devices.ide.primary.master.buffer, set = buffer.set.bind(buffer);
  buffer.set = (start, data, done) => {
    last = [performance.now(), start, bytes.slice(start, start + data.length)];
    set(start, data, done);
  };
  const stop = performance.now() + 60 + Math.random() * 1200;
  for (let i = 0; drawing && (performance.now() < stop || i < 4); i++) {
    const x = 120 + i * 5, y = Math.round(250 + 60 * Math.sin(i / 7));
    p.point(x, y, i > 0 ? null : true);
    drawn.push({ x, y, at: performance.now() });
    await sleep(16);
  }
  lines += drawing;
  while (!drawing && performance.now() < stop) {
    const c = letters[Math.floor(Math.random() * letters.length)];
    typed.push({ c, at: performance.now() });
    all++;
    await p.type(c, Math.random() * 60);
  }
  if (Math.random() < 0.4) await sleep(Math.random() * 300);
  cut_at = performance.now();
  p.vm.stop();
  if (last && cut_at - last[0] < 30) {
    const [, start, old] = last, arrived = Math.floor(Math.random() * old.length);
    bytes.set(old.subarray(arrived), start + arrived);
    torn++;
  }
  await p.off();
}
console.log(`The plug was pulled ${rounds} times, ${torn} times in the middle of a sector.`);
console.log(`Of ${all} letters typed on ${pages} pages, ${lost} were lost. The oldest of them was ${Math.round(most)} ms old.`);
console.log(`Of ${lines} lines that were being drawn, nothing older than ${Math.round(most_drawn)} ms was lost.`);
process.exit(0);
