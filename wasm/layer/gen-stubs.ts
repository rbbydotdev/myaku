// Writes a C stub for every call of the surface list that the layer does not define.
// Usage: node gen-stubs.ts SURFACE.txt LAYER.c... > stubs.c
// SURFACE.txt holds one "__blood_linux_NAME (i32,i64)->i32" per line (build/c-surface.ts prints it).
// A stub sets ENOSYS, names itself once on stderr and answers -1.
import { readFileSync } from "node:fs";

const [surfaceFile, ...layerFiles] = process.argv.slice(2);
const layer = layerFiles.map((file) => readFileSync(file, "utf8")).join("\n");
const C: Record<string, string> = { i32: "int", i64: "long long", f32: "float", f64: "double", void: "void" };
const out = ["// Made by gen-stubs.ts: the calls the layer does not answer yet.", "void __blood_linux_unanswered(const char *name, int *flag);"];
let stubs = 0;
for (const line of readFileSync(surfaceFile, "utf8").split("\n")) {
  const parts = line.trim().split(/\s+/);
  if (parts.length !== 2 || !parts[0].startsWith("__blood_linux_")) continue;
  const name = parts[0].slice("__blood_linux_".length);
  if (layer.includes(`BL(${name})(`)) continue;
  const [params, result] = parts[1].split("->");
  const types = params.slice(1, -1).split(",").filter(Boolean);
  for (const t of [...types, result]) if (!C[t]) throw new Error(`${name}: no C type for ${t}`);
  const args = types.map((t, i) => `${C[t]} a${i}`).join(", ") || "void";
  const answer = result === "void" ? "" : " return -1;";
  out.push(`${C[result]} __blood_linux_${name}(${args}) { static int said; __blood_linux_unanswered("${name}", &said);${answer} }`);
  stubs++;
}
out.push(`// ${stubs} stubs`);
console.log(out.join("\n"));
