// The emulator's own files go next to the page, under the names it looks for.
import { copyFileSync } from "node:fs";

for (const name of ["v86.wasm", "v86-fallback.wasm"]) copyFileSync(`node_modules/v86/build/${name}`, `public/${name}`);
