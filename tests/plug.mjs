// Pulls the plug, again and again, at a moment nobody chose, and looks whether
// anything is missing. If a sector was just on its way to the disk, it sometimes
// arrives only in part, as it does on a real disk when the power goes.
//
//   node tests/plug.mjs 100
import { ChaOS, blankDisk, sleep } from "./chaos.mjs";

const rounds = Number(process.argv[2] ?? 40), words = "w=640 h=480 tz=330 quick=1 calm=1";
const letters = "abcdefghijklmnopqrstuvwxyz     ";
const disk = blankDisk(24), bytes = new Uint8Array(disk);
const SOON = 250; // milliseconds in which a letter may still be on its way
let typed = [], lost = 0, most = 0, torn = 0, cut_at = 0, all = 0;

async function read(p) {
  p.tell("read");
  await p.until(/steps \d+/, 20000);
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
  if (round === rounds) { await p.off(); break; }
  p.tell("end");
  await sleep(40);

  let last = null; // the newest write: when, where, and what was there before
  const buffer = p.vm.v86.cpu.devices.ide.primary.master.buffer, set = buffer.set.bind(buffer);
  buffer.set = (start, data, done) => {
    last = [performance.now(), start, bytes.slice(start, start + data.length)];
    set(start, data, done);
  };
  const stop = performance.now() + 60 + Math.random() * 1200;
  while (performance.now() < stop) {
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
console.log(`Of ${all} letters typed, ${lost} were lost. The oldest of them was ${Math.round(most)} ms old.`);
process.exit(0);
