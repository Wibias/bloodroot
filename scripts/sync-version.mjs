#!/usr/bin/env node
// Keep the Blood manifests (app and index extension), source version constant
// and package metadata in step.
import { readFileSync, writeFileSync } from "node:fs";

const root = new URL("../", import.meta.url);
const read = file => readFileSync(new URL(file, root), "utf8").replace(/\r\n/g, "\n");
const { version } = JSON.parse(read("package.json"));
if (!/^\d+\.\d+\.\d+$/.test(version)) throw new Error(`Invalid release version ${version}`);
const check = process.argv.includes("--check");

function update(file, pattern, replacement) {
  const text = updates.get(file) ?? read(file);
  if (!pattern.test(text)) throw new Error(`Cannot find ${pattern} in ${file}`);
  updates.set(file, text.replace(pattern, replacement));
}

// Validate all inputs before rewriting any file.
const updates = new Map();
update("package.blood", /^(\s*version: )"[^"]+"/m, `$1"${version}"`);
update("extensions/index/package.blood", /^(\s*version: )"[^"]+"/m, `$1"${version}"`);
update("src/version.blood", /^(pub const BLOODROOT_VERSION: str = )"[^"]+"/m, `$1"${version}"`);
update("extensions/index/src/ipc_proto.blood", /^(pub const SERVICE_VERSION: str = )"[^"]+"/m, `$1"${version}"`);

for (const [file, text] of updates) {
  if (text === read(file)) continue;
  if (check) throw new Error(`${file} is out of sync. Run node scripts/sync-version.mjs`);
  writeFileSync(new URL(file, root), text);
}
console.log(`${check ? "Verified" : "Synced"} Bloodroot ${version} in ${[...updates.keys()].join(", ")}`);
