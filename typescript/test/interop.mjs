import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { buildSample, checkSample } from "./fixture.mjs";

const helper = process.argv[2] ?? process.env.RAPIDBUF_INTEROP;
if (!helper) {
    throw new Error("usage: node test/interop.mjs /absolute/path/to/interop");
}

const directory = mkdtempSync(join(tmpdir(), "rapidbuf-interop-"));
try {
    const tsPath = join(directory, "typescript.rbf");
    const cppPath = join(directory, "cpp.rbf");
    writeFileSync(tsPath, buildSample(true));
    execFileSync(helper, ["check", tsPath], { stdio: "inherit" });
    execFileSync(helper, ["write", cppPath], { stdio: "inherit" });
    checkSample(new Uint8Array(readFileSync(cppPath)), true);
    console.log("Native FlatBuffers TypeScript -> C++ and C++ -> TypeScript interop passed");
} finally {
    rmSync(directory, { recursive: true, force: true });
}
