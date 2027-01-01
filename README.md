# ChaOS

**An operating system for people who have never used a computer.** It has its own kernel, and it starts right in your browser: **[trychaos.vercel.app](https://trychaos.vercel.app)**

![Sparks swirl around and become the word ChaOS. Then somebody writes sums and a shopping list, the answers appear by themselves, a shaky circle becomes a neat one, and pulling the sun back rewinds it all](docs/film.webp)

There are no files, no folders, no windows, no icons, no double-click and no Save. You get a page and write on it, anywhere. Small helper programs read along: write `450 + 380 =` and one of them answers, write `call Anil at 5:30 pm` and another offers to ring a bell. Warm light is you, cool light is the computer.

| On other computers | In ChaOS |
| --- | --- |
| Save | Everything is on the disk less than a quarter of a second after you do it |
| Shut down | You switch it off, whenever you like |
| Undo | You pull the sun back, and your work goes back in time, all the way to the empty page |
| Files and folders | Your pages float behind you, day by day. Type a word and the page that has it comes forward |
| Delete | The page's own key is destroyed, so nobody can read it again |
| Apps | Helpers that answer when you write something they understand |

## Try it

- **In the browser:** open [trychaos.vercel.app](https://trychaos.vercel.app). It isn't a picture of an operating system. The page contains a PC emulator ([v86](https://github.com/copy/v86)), and the real kernel runs on it.
- **On your computer:** download [chaos.zip](https://trychaos.vercel.app/chaos.zip), unpack it, and run `qemu-system-i386 -m 128 -drive file=chaos.img,format=raw`
- **On a real PC:** write `chaos.img` to an empty pen drive and start from it. It starts the classic BIOS way ("legacy boot").

## How it works

```
 canvas      the program you see: writing, drawing, time travel, all pages        its own memory
 sums  bell  calendar  shapes      helpers: they get a line or a stroke and answer    each its own memory
 ─────────────────────────────── 15 system calls ───────────────────────────────
 kernel      memory and paging · turns with four levels · messages · interrupts
             keyboard, mouse, screen, disk, clock, serial line
 log         everything you ever did, in the order you did it
 loader      512 bytes, then 8 KB, then the kernel
```

**The log instead of a file system.** ChaOS keeps one long list of everything you did and only ever adds to the end. A sector that was written is never written again, so a power cut can only lose what was on its way. Every sector carries its number and a checksum; after a power cut the kernel reads up to the first sector that isn't right, and that's where you were. Showing a page means doing its steps again, which is why you can go back to any moment of it. When half of the disk is nearly full, everything still alive is copied to the other half, and one sector says "the other one, now".

**Throwing away really throws away.** Every page is encrypted with its own key (ChaCha20). Throwing it away means overwriting the key.

**Programs can't hurt each other.** Each runs in its own address space without rights to the hardware. If a helper crashes or hangs, the rest carries on and the kernel starts a new one. Even the canvas, the program that draws the screen, can crash: it comes back in about half a second with your page on it. You can try this on the website.

**No picture is stored anywhere.** The sky, the planet, the light and the sparks are worked out by the processor. The typeface is a table of pen strokes in [`letters.c`](programs/canvas/letters.c), because here letters are written with light, one stroke after the other. The swarm at the start follows the equations of Edward Lorenz, the first picture of chaos.

Kernel, programs and loader together are about 210 KB. There is no library in it that I didn't write, and no Linux.

## Build it

You need clang, lld, llvm and python3. For the website also Node 22.

```sh
make            # the kernel with its programs: out/chaos.elf
make run        # a disk image, started in QEMU
make site       # puts both where the website finds them
cd web && npm install && npm run dev
```

| Folder | What's in it |
| --- | --- |
| [`boot`](boot) | the boot sector and the loader |
| [`kernel`](kernel) | memory, processes, time, devices, disk, log |
| [`lib`](lib) | the system calls and what programs share |
| [`programs`](programs) | the canvas and the four helpers |
| [`tests`](tests) | tests that start the whole system and use it |
| [`web`](web) | the website: the emulator, and the slab it runs on |

## Tests

They start the real system in an emulator, type and draw, and look at what happens.

```sh
node tests/plug.mjs 100    # pulls the plug 100 times, while somebody types or draws
node tests/break.mjs       # crashes and hangs every program
node tests/use.mjs         # uses everything a person can use
python3 tests/helpers.py   # asks the helpers hundreds of questions
python3 tests/start.py     # starts the disk image the way a PC does
```

On 1 January 2027 the plug was pulled 100 times while somebody typed or drew, 35 times in the middle of a sector. Of 1,913 letters, only those typed in the last 0.06 seconds before a cut were ever missing, and of 20 lines only the last 0.17 seconds. There were 1,158 questions to the helpers and no wrong answers, every program crashed and came back, and the disk image started and found its page again.

## Why it's like this

I read up on where beginners get stuck before I wrote a line.

- In the Indian government's survey of 2020-21, nearly 60% of people aged 15 to 29 couldn't copy or move a file ([Business Standard](https://www.business-standard.com/technology/tech-news/digital-india-s-two-realities-a-yawning-gap-between-tech-use-tech-skills-123051200285_1.html)). So there are no files.
- Older people had more trouble with double-clicking than younger ones ([Hollinworth, University of Reading](https://centaur.reading.ac.uk/1118/1/sse_nic_hollinworth.doc)). So one press always does it.
- People with little schooling had trouble with menus inside menus and with scroll bars ([Medhi and others, Microsoft Research India](https://microsoft.com/en-us/research/wp-content/uploads/2016/10/medhi-design-june18.pdf)). So there are two places, your page and all pages, and nothing scrolls.
- The laptops of One Laptop per Child did without files as well, and children couldn't find their work again ([notes from Mongolia](https://lists.sugarlabs.org/archive/sugar-devel/2008-October/009031.html)). So pages are pictures you can see, ordered by day, and you can search them.
- Saving everything by itself, and being able to undo everything, are ideas of [Jef Raskin](https://www.raskincenter.org/rchi/core-principles), who started the Macintosh project.

## What it can't do

- It can't go online or print.
- I haven't watched real beginners use it yet. That's the next test, and the most important one.
- I've started it in two emulators (QEMU and v86), not yet on many real PCs. It needs the classic BIOS way of starting, and a USB mouse only works if the BIOS translates it for old systems.
- A disk holds up to 1,023 pages at a time.

## Thanks

[v86](https://github.com/copy/v86) by Fabian Hemmer and others (BSD licence) is the PC inside the web page, and [three.js](https://threejs.org) draws the slab.

Made by [Vedant Gadage](https://vedant-gadage.vercel.app). MIT licence.
