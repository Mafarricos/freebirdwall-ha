"""The Update Wi-Fi tab finds a public build's empty owner descriptor
in the browser and sends its offset; the wall validates the bytes.
This exercises that finder (dashboard.html emptyDescriptorAt) in node:
exactly one empty descriptor is found, a keyed image and a duplicated
descriptor are refused (-1, upload as-is), truncation is safe.

    py runtime/firmware/tests/test_ota_descriptor.py
"""
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
HTML = HERE.parent / 'main' / 'dashboard.html'

JS = r"""
const fs = require('fs');
const html = fs.readFileSync(process.argv[1], 'utf8');
const m = html.match(/function emptyDescriptorAt[\s\S]*?(?=\nfunction otaWire)/);
if (!m) { console.error('emptyDescriptorAt not found'); process.exit(1); }
eval(m[0]);
let fails = 0;
function check(cond, what) { if (!cond) { fails++; console.error('FAIL:', what); } }
function image(at, size, fill) {
  const b = new Uint8Array(size).fill(0xaa);
  const magic = [70, 87, 79, 84, 65, 49, 0, 0];
  b.set(magic, at);
  for (let i = 8; i < 44; i++) b[at + i] = fill ? fill(i) : 0;
  return b.buffer;
}
check(emptyDescriptorAt(image(100, 4096)) === 100, 'finds the empty descriptor');
check(emptyDescriptorAt(image(0, 44)) === 0, 'descriptor at the very start');
check(emptyDescriptorAt(image(4052, 4096)) === 4052, 'descriptor at the very end');
check(emptyDescriptorAt(image(100, 4096, () => 1)) === -1, 'keyed image: no empty descriptor');
check(emptyDescriptorAt(image(100, 4096, i => i === 8 ? 1 : 0)) === -1, 'version 1 is not empty');
const two = new Uint8Array(image(100, 4096));
two.set(new Uint8Array(image(500, 4096)).subarray(500, 544), 500);
check(emptyDescriptorAt(two.buffer) === -1, 'two empty descriptors: refuse');
check(emptyDescriptorAt(new Uint8Array(10).buffer) === -1, 'truncated image: refuse');
check(emptyDescriptorAt(new ArrayBuffer(0)) === -1, 'empty file: refuse');
console.log(fails ? fails + ' FAILURES' : 'test_ota_descriptor: PASS');
process.exit(fails ? 1 : 0);
"""


def main():
    node = shutil.which('node')
    if not node:
        print('SKIP: node not found')
        return 0
    r = subprocess.run([node, '-e', JS, str(HTML)], capture_output=True, text=True)
    sys.stdout.write(r.stdout)
    sys.stderr.write(r.stderr)
    return r.returncode


if __name__ == '__main__':
    sys.exit(main())
