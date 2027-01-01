// Which key makes which letter, as a PC keyboard would say it.

const plain: Record<number, string> = { 0x02: "1234567890-=", 0x10: "qwertyuiop[]", 0x1e: "asdfghjkl;'`", 0x2b: "\\zxcvbnm,./" };
const shifted: Record<number, string> = { 0x02: "!@#$%^&*()_+", 0x10: "QWERTYUIOP{}", 0x1e: 'ASDFGHJKL:"~', 0x2b: "|ZXCVBNM<>?" };
const letters = new Map<string, [number, boolean]>([["\n", [0x1c, false]], [" ", [0x39, false]], ["\b", [0x0e, false]]]);
for (const [table, shift] of [[plain, false], [shifted, true]] as const)
  for (const [from, row] of Object.entries(table)) [...row].forEach((c, i) => letters.set(c, [Number(from) + i, shift]));
letters.set("’", letters.get("'")!).set("‘", letters.get("'")!).set("“", letters.get('"')!).set("”", letters.get('"')!).set("–", letters.get("-")!).set("×", letters.get("*")!).set("÷", letters.get("/")!);

const others: Record<string, number[]> = {
  Enter: [0x1c], Backspace: [0x0e], Tab: [0x0f], Escape: [0x01], F1: [0x3b],
  ArrowUp: [0xe0, 0x48], ArrowDown: [0xe0, 0x50], ArrowLeft: [0xe0, 0x4b], ArrowRight: [0xe0, 0x4d], Delete: [0xe0, 0x53],
};

const release = (codes: number[]) => [...codes.slice(0, -1), codes.at(-1)! | 0x80];

export function codes_for(letter: string): number[] {
  const known = letters.get(letter);
  if (!known) return [];
  const [code, shift] = known;
  return shift ? [0x2a, code, code | 0x80, 0xaa] : [code, code | 0x80];
}

export function codes_for_key(e: KeyboardEvent): number[] {
  if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === "z") return [0x1d, 0x2c, 0xac, 0x9d];
  if (e.ctrlKey || e.metaKey || e.altKey) return [];
  const other = others[e.key];
  if (other) return [...other, ...release(other)];
  return e.key.length === 1 ? codes_for(e.key) : [];
}
