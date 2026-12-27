"""Saving from the dashboard must send every key its controls can change.

Regression: the quiet checkboxes wrote owned_config.quiet_* into the
working copy, but EDITABLE.owned_config did not list those keys, so
edits() never sent them. Changing only the quiet rotation (reported:
only Matrix on, everything else off) left the "Unsaved changes" bar up
forever, and saving anything else silently reverted the quiet choice.
auto_update had the same hole. This exercises edits() in node with
exactly the reported combination: only Matrix on, the rest off, then
the wall's answer applied back, after which nothing is left dirty.

    py runtime/firmware/tests/test_dashboard_edits.py
"""
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
HTML = HERE.parent / 'main' / 'dashboard.html'

JS = r"""
const fs = require('fs');
const html = fs.readFileSync(process.argv[1], 'utf8');
let fails = 0;
function check(cond, what) { if (!cond) { fails++; console.error('FAIL:', what); } }

// clone/same helpers, then the whole save-trimming block (KEYS..edits).
const helpers = html.match(/function clone\(o\)[^\n]*\nfunction same\(a,b\)[^\n]*/);
const block = html.match(/var KEYS=\{[\s\S]*?(?=\nfunction aliasProblems)/);
check(helpers && block, 'dashboard save helpers present');
if (helpers && block) {
  eval(helpers[0]);
  var st = {base: null, work: null};
  eval(block[0]);

  // Every quiet checkbox key, the quiet message and auto_update must be
  // sendable, or their controls can never be saved.
  ['quiet_ha','quiet_youtube','quiet_matrix','quiet_clock','quiet_weather',
   'quiet_show_text','quiet_dots','quiet_text','auto_update']
    .forEach(k => check(EDITABLE.owned_config.includes(k),
                        'EDITABLE.owned_config lists ' + k));

  // Reported case: no quiet keys stored yet (defaults HA + YouTube),
  // the user ticks only Matrix. The first tick stores the whole set.
  st.base = {display_config: {}, request_config: {},
             owned_config: {progress_bar: true}};
  st.work = clone(st.base);
  Object.assign(st.work.owned_config, {
    quiet_ha: false, quiet_youtube: false, quiet_matrix: true,
    quiet_clock: false, quiet_weather: false, quiet_show_text: false,
    quiet_dots: false});
  check(!same(st.work, st.base), 'only-Matrix change is dirty before save');
  const e = edits();
  check(e.owned_config && e.owned_config.quiet_matrix === true &&
        e.owned_config.quiet_ha === false &&
        e.owned_config.quiet_youtube === false &&
        e.owned_config.quiet_clock === false &&
        e.owned_config.quiet_weather === false &&
        e.owned_config.quiet_show_text === false &&
        e.owned_config.quiet_dots === false,
        'edits() sends the whole only-Matrix quiet set: ' + JSON.stringify(e));

  // The wall stores the edit and answers with the full document; the
  // dashboard reloads base/work from it, so nothing stays dirty and
  // re-reading shows only Matrix on.
  const stored = clone(st.base);
  Object.assign(stored.owned_config, e.owned_config);
  st.base = clone(stored); st.work = clone(stored);
  check(same(st.work, st.base), 'dirty clears after save and reload');
  check(st.work.owned_config.quiet_matrix === true &&
        st.work.owned_config.quiet_ha === false &&
        st.work.owned_config.progress_bar === true,
        'only Matrix persists, other settings kept');

  // The quiet message and auto_update travel the same way.
  st.work.owned_config.quiet_show_text = true;
  st.work.owned_config.quiet_text = 'Volto ja';
  st.work.owned_config.auto_update = true;
  const e2 = edits();
  check(e2.owned_config && e2.owned_config.quiet_text === 'Volto ja' &&
        e2.owned_config.auto_update === true,
        'edits() sends quiet_text and auto_update: ' + JSON.stringify(e2));
}
console.log(fails ? fails + ' FAILURES' : 'test_dashboard_edits: PASS');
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
