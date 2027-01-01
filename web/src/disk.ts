// The disk of your ChaOS. It lives in this browser and nowhere else: every piece
// that changes is put into IndexedDB a moment later.

const MEGABYTES = 24;
const PIECE = 65536;
const START = 64;

function database(): Promise<IDBDatabase | null> {
  return new Promise((done) => {
    try {
      const ask = indexedDB.open("chaos", 1);
      ask.onupgradeneeded = () => ask.result.createObjectStore("disk");
      ask.onsuccess = () => done(ask.result);
      ask.onerror = ask.onblocked = () => done(null);
    } catch {
      done(null);
    }
  });
}

export class Disk {
  readonly byteLength = MEGABYTES * 1048576;
  readonly bytes = new Uint8Array(this.byteLength);
  onwrite: (sector: number, count: number) => void = () => {};
  private changed = new Set<number>();
  private timer = 0;
  private db: IDBDatabase | null = null;

  static async open(): Promise<Disk> {
    const disk = new Disk();
    disk.blank();
    disk.db = await database();
    await disk.load_pieces();
    return disk;
  }

  // An empty disk with a part that carries the mark ChaOS looks for.
  private blank() {
    this.bytes.fill(0);
    const view = new DataView(this.bytes.buffer);
    this.bytes[450] = 0xda;
    view.setUint32(454, START, true);
    view.setUint32(458, MEGABYTES * 2048 - START, true);
    view.setUint16(510, 0xaa55, true);
    this.bytes.set(new TextEncoder().encode("This part of the disk belongs to ChaOS.\n"), (START + 2) * 512);
  }

  private load_pieces(): Promise<void> {
    return new Promise((done) => {
      if (!this.db) return done();
      const ask = this.db.transaction("disk").objectStore("disk").openCursor();
      ask.onerror = () => done();
      ask.onsuccess = () => {
        const at = ask.result;
        if (!at) return done();
        this.bytes.set(at.value as Uint8Array, (at.key as number) * PIECE);
        at.continue();
      };
    });
  }

  private put_away = () => {
    this.timer = 0;
    if (!this.db || !this.changed.size) return;
    try {
      const store = this.db.transaction("disk", "readwrite").objectStore("disk");
      for (const piece of this.changed) store.put(this.bytes.slice(piece * PIECE, (piece + 1) * PIECE), piece);
      this.changed.clear();
    } catch {
      this.db = null;
    }
  };

  async erase() {
    this.blank();
    this.changed.clear();
    await new Promise<void>((done) => {
      if (!this.db) return done();
      const ask = this.db.transaction("disk", "readwrite").objectStore("disk").clear();
      ask.onsuccess = ask.onerror = () => done();
    });
  }

  // What the emulator calls.
  load() {
    (this as unknown as { onload?: (e: object) => void }).onload?.({});
  }
  get(start: number, length: number, done: (data: Uint8Array) => void) {
    done(this.bytes.subarray(start, start + length));
  }
  get_and_cache(start: number, length: number, done: (data: Uint8Array) => void) {
    this.get(start, length, done);
  }
  get_from_cache(start: number, length: number) {
    return this.bytes.subarray(start, start + length);
  }
  set(start: number, data: Uint8Array, done: () => void) {
    this.bytes.set(data, start);
    for (let p = Math.floor(start / PIECE); p <= Math.floor((start + data.length - 1) / PIECE); p++) this.changed.add(p);
    if (!this.timer) this.timer = window.setTimeout(this.put_away, 120);
    this.onwrite(start / 512 - START, data.length / 512);
    done();
  }
  get_buffer(done: (buffer: ArrayBuffer) => void) {
    done(this.bytes.buffer as ArrayBuffer);
  }
  get_state() {
    return [];
  }
  set_state() {}
}
