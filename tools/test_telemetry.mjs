// Run the standalone HTML codecs without requiring WebSerial hardware.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { execFileSync } from "node:child_process";
import { fileURLToPath } from "node:url";

function script(path) {
  const html = readFileSync(new URL(path, import.meta.url), "utf8");
  const source = html.split("<script>")[1].split("</script>")[0];
  new Function(source); // Check the whole script for syntax errors.
  return source;
}

const dashboard = script("webserial/index.html");
const selfTest = new Function(dashboard.slice(dashboard.indexOf("const MODE_B_MAGIC"),
  dashboard.indexOf("const RING_CAP")) + "\nreturn runProtocolSelfTest();")();
assert.ok(selfTest.ok, selfTest.msg);

const source = script("configurator.html");
const render = [];
const decode = new Function("renderTelemetry",
  source.match(/const EXPECTED_FRAME_LEN = .*?;/)[0] +
  source.slice(source.indexOf("function cobsEncode"), source.indexOf("function formatMidi")) +
  "return tryDecodeTelemetry;")((...args) => render.push(args));

const wire = execFileSync("python3", ["-c", `
from virtual_clarinet import encode_telemetry_frame
import sys
for note in (255, 67):
    sys.stdout.buffer.write(encode_telemetry_frame(0x0a0a, 500, [0.25]*26, note, -1234))
`], { cwd: fileURLToPath(new URL("sim/", import.meta.url)) });
for (let offset = 0; offset < wire.length; offset += 120) {
  const frame = wire.subarray(offset, offset + 119);
  assert.ok(decode(frame));
  frame[50] ^= 1;
  assert.equal(decode(frame), false);
}
assert.deepEqual(render.map(([note, bend, ch]) => [note, bend, ch[25]]),
  [[255, 6958, 0.25], [67, 6958, 0.25]]);
console.log(selfTest.msg, "and Python/configurator interoperability passed");
