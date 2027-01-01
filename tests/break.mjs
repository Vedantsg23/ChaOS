// Breaks every program while somebody is writing, and looks whether the page
// survives and the program comes back.
import { ChaOS, sleep } from "./chaos.mjs";

const p = new ChaOS({ words: "w=640 h=480 tz=330 quick=1 calm=1" });
await p.until("canvas: ready");
p.tell("watch 1");
const programs = () => {
  const from = p.lines.findLastIndex((l) => l.startsWith("@m"));
  const upto = p.lines.slice(0, from).findLastIndex((l) => l.startsWith("@m"));
  return Object.fromEntries(p.lines.slice(upto + 1, from).filter((l) => l.startsWith("@p")).map((l) => l.split(" ")).map((q) => [q[2], { pid: +q[3], restarts: +q[8] }]));
};
const page = async () => {
  const from = p.lines.length;
  p.tell("read");
  while (!p.lines.slice(from).some((l) => /steps \d+/.test(l))) await sleep(10);
  return p.lines.slice(from).filter((l) => l.includes("canvas: ") && /text|note/.test(l)).map((l) => l.replace(/^\[[^\]]*\] /, "")).join("\n");
};
const must = (ok, what) => { if (!ok) { console.error("WRONG: " + what + "\n" + p.lines.slice(-25).join("\n")); process.exit(1); } console.log("ok   " + what); };

await sleep(500);
await p.type("7 * 6 =");
await sleep(600);
must((await page()).includes('"42"'), "a sum is answered");
for (const name of ["sums", "bell", "calendar", "shapes"]) {
  const old = programs()[name].pid;
  p.tell("crash " + name);
  await sleep(1500);
  must(programs()[name].pid !== old && programs()[name].restarts > 0, `${name} crashed and came back`);
}
await p.type("\n8 * 8 =");
await sleep(700);
must((await page()).includes('"64"'), "the new sums program answers");

p.tell("jam sums");
await sleep(300);
await p.type("\nstill writing");
await sleep(600);
must((await page()).includes("still writing"), "a helper that hangs doesn't stop the writing");
p.tell("crash sums");
await sleep(1500);
await p.type("\n9 * 9 =");
await sleep(900);
must((await page()).includes('"81"'), "and after a fresh start it counts again");

const before = await page(), old = programs().canvas.pid;
p.tell("crash canvas");
await sleep(400);
for (let i = 0; i < 200 && p.lines.filter((l) => l.includes("canvas: ready")).length < 2; i++) await sleep(25);
await sleep(500);
must(programs().canvas.pid !== old, "the canvas itself crashed and came back");
must((await page()) === before, "with everything that was on the page");
await p.off();
process.exit(0);
