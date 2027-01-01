// Uses ChaOS the way a person does, with a mouse and a keyboard, and looks
// whether the right things happen.
import { ChaOS, blankDisk, sleep } from "./chaos.mjs";

const words = "w=1024 h=768 tz=330 quick=1 calm=1", disk = blankDisk();
let p = new ChaOS({ disk, words });
const must = (ok, what) => { if (!ok) { console.error("WRONG: " + what + "\n" + p.lines.slice(-20).join("\n")); process.exit(1); } console.log("ok   " + what); };
async function page() {
  const from = p.lines.length;
  p.tell("read");
  while (!p.lines.slice(from).some((l) => /steps \d+/.test(l))) await sleep(10);
  const lines = p.lines.slice(from).join("\n"), [, steps, shown, ink, pages] = /steps (\d+) shown (\d+) ink (\w+) pages (\d+)/.exec(lines);
  return {
    text: [...lines.matchAll(/text \d+\.\d+ "(.*)"/g)].map((m) => m[1]).join("\n"), notes: [...lines.matchAll(/note \d+ at \d+ "(.*)"/g)].map((m) => m[1]),
    offers: [...lines.matchAll(/offer at (\d+) (\d+) "(.*)"/g)].map((m) => ({ x: +m[1], y: +m[2], text: m[3] })),
    ringing: /ringing "(.*)"/.exec(lines)?.[1], steps: +steps, shown: +shown, ink, pages: +pages,
  };
}
const sun = (at) => p.tell("sun " + Math.round(at * 1000));

await p.until("canvas: ready");
await sleep(600);

// writing
await p.type("Hello World! 3 + 4 =");
await sleep(600);
let now = await page();
must(now.text === "Hello World! 3 + 4 =" && now.notes[0] === "7", "writing, and a sum is answered");
await p.type("\b\b\b5 =");
await sleep(700);
now = await page();
must(now.text === "Hello World! 3 + 5 =" && now.notes[0] === "8", "changing a number changes the answer");
p.key([0xe0, 0x4b], [0xe0, 0x4b], [0xe0, 0x4b]);
await p.type("0");
await sleep(700);
must((await page()).notes[0] === "53" || (await page()).text.includes("3 + 05"), "the arrow keys move the writing place");

// rubbing out
await p.press(48, 534);
await p.draw([[122, 165], [150, 165], [184, 165]], 30);
await sleep(600);
now = await page();
must(/^_____ World! 3 \+ 05 =$/.test(now.text), "rubbing out letters leaves their place empty");
await p.press(48, 178);

// drawing, and going back to every moment of it
const moments = [[now.steps, now.ink]];
for (let i = 0; i < 30; i++) {
  await p.draw(Array.from({ length: 14 }, (_, k) => [200 + ((i * 97) % 600) + k * 9, 330 + ((i * 61) % 230) + 26 * Math.sin(k * 0.7 + i)]), 6);
  await sleep(60);
  now = await page();
  moments.push([now.steps, now.ink]);
}
const last = now.steps;
let same = 0;
for (const [steps, ink] of [...moments].sort(() => Math.random() - 0.5)) {
  sun(steps / last);
  await sleep(120);
  const then = await page();
  if (then.shown === steps && then.ink === ink) same++;
  else console.log("  different at", steps, then.shown, ink, then.ink);
}
must(same === moments.length, `${same} moments shown again, each exactly as it was`);

// doing something in the past doesn't lose the future
sun(moments[10][0] / last);
await sleep(200);
await p.draw([[300, 560], [420, 590], [560, 560]], 20);
await sleep(200);
now = await page();
must(now.steps === last + 2 && now.shown === now.steps, "a new line in the past goes to the end of the log");
sun(last / now.steps);
await sleep(200);
must((await page()).ink === moments.at(-1)[1], "and what came after is still there");
sun(1);
await sleep(200);

// neat shapes
p.tell("new");
await sleep(500);
await p.draw(Array.from({ length: 50 }, (_, i) => [500 + 120 * Math.cos(i / 7.8) + 5 * Math.sin(i), 350 + 116 * Math.sin(i / 7.8)]), 8);
await sleep(700);
now = await page();
must(now.offers[0]?.text === "Make it a neat circle", "a shaky circle is recognised");
const shaky = now.ink;
await p.press(now.offers[0].x, now.offers[0].y);
await sleep(400);
now = await page();
must(now.ink !== shaky && !now.offers.length, "and made neat");

// a bell
p.tell("new");
await sleep(500);
let sounded = 0;
p.vm.v86.cpu.io && p.vm.add_listener("pcspeaker-enable", () => sounded++);
await p.type("tea in 4 seconds");
await sleep(700);
now = await page();
must(now.offers[0]?.text.startsWith("Ring a bell at"), "a time is recognised");
await p.press(now.offers[0].x, now.offers[0].y);
await sleep(5200);
now = await page();
must(now.ringing === "tea in 4 seconds" && sounded > 0, "the bell rings");
p.key(0x1c);
await sleep(300);
must(!(await page()).ringing, "and stops");

// a page for a moment: whoever made it knows its number and when that was
const heard = p.lines.length;
p.tell("new");
await sleep(400);
const borrowed = /canvas: page (\d+ \d+)/.exec(p.lines.slice(heard).join("\n"))[1];
p.tell("new");
await sleep(300);
await p.type("only for a moment");
await sleep(300);
p.tell(`throw ${borrowed.split(" ")[0]} 12345`);
p.tell("throw 1 1");
await sleep(500);
must((await page()).pages === 4, "a page isn't thrown away by mistake");
p.tell(`throw ${borrowed}`);
await sleep(700);
now = await page();
must(now.pages === 3 && now.text.startsWith("tea"), "a borrowed page is given back, and the one before it returns");

// pages
p.tell("pages");
await sleep(1500);
await p.type("world");
await sleep(600);
p.key(0x01);
await sleep(600);
p.tell("pages");
await sleep(1200);
// the newest page is on the right of its row; its bin is in the corner
const w = 206, gap = 26, x = 512 + w + gap, y = 0.6 * 768, h = w * 0.75;
p.point(x, y, false);
await sleep(200);
await p.press(x + w / 2 - 17, y - h / 2 + 17);
await sleep(300);
p.picture(new URL("../out/throw.png", import.meta.url).pathname);
await p.press(430, 380);
await sleep(900);
now = await page();
must(now.pages === 2, "a page thrown away is gone");
await sleep(300);
await p.off();

p = new ChaOS({ disk, words });
await p.until("canvas: ready: 2 pages");
must(true, "and it's still gone after a new start, the others aren't");
await p.off();

const text = new TextDecoder("latin1").decode(disk);
must(!text.includes("World") && !text.includes("seconds"), "nothing on the disk can be read without the keys");
process.exit(0);
