// Which keys make which letters, on the keyboard most computers in India have.
const rows = { 0x02: "1234567890-=", 0x10: "qwertyuiop[]", 0x1e: "asdfghjkl;'`", 0x2b: "\\zxcvbnm,./" };
const upper = { 0x02: "!@#$%^&*()_+", 0x10: "QWERTYUIOP{}", 0x1e: 'ASDFGHJKL:"~', 0x2b: "|ZXCVBNM<>?" };
const codes = new Map([["\n", [0x1c, 0]], [" ", [0x39, 0]], ["\b", [0x0e, 0]], ["\t", [0x0f, 0]]]);
for (const [table, shift] of [[rows, 0], [upper, 1]])
  for (const [from, letters] of Object.entries(table)) [...letters].forEach((c, i) => codes.set(c, [Number(from) + i, shift]));

export function scancodes(letter) {
  const [code, shift] = codes.get(letter) ?? [];
  if (code === undefined) return [];
  return shift ? [0x2a, code, code | 0x80, 0xaa] : [code, code | 0x80];
}
