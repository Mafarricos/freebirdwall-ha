"""Saving from the dashboard must send every key its controls can change.

Regression: the quiet checkboxes wrote owned_config.quiet_* into the
working copy, but EDITABLE.owned_config did not list those keys, so
edits() never sent them. Changing only the quiet rotation (reported:
only Matrix on, everything else off) left the "Unsaved changes" bar up
forever, and saving anything else silently reverted the quiet choice.
auto_update had the same hole. The hole hit every quiet combination,
not just the reported one, so this exercises edits() in node with all
256 combinations of the eight quiet checkboxes (none on = Blank,
only Matrix on, all on, and everything between), each saved and read
back with the wall's answer applied, after which nothing is dirty.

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
  ['quiet_ha','quiet_youtube','quiet_matrix','quiet_rickroll','quiet_clock',
   'quiet_weather','quiet_show_text','quiet_dots','quiet_text','auto_update']
    .forEach(k => check(EDITABLE.owned_config.includes(k),
                        'EDITABLE.owned_config lists ' + k));

  // Every combination of the eight quiet checkboxes, starting each
  // time from no quiet keys stored yet (defaults HA + YouTube): the
  // first tick stores the whole set. Covers none on (Blank), the
  // reported only-Matrix case, each one alone, all on, and every
  // mixture between. Each combination must be dirty before save,
  // edits() must send the whole set, and after the wall stores it
  // and answers with the full document, reloading base/work from
  // that answer must clear dirty and show the same combination,
  // with unrelated settings kept.
  const QUIET = ['quiet_ha', 'quiet_youtube', 'quiet_matrix', 'quiet_rickroll',
                 'quiet_clock', 'quiet_weather', 'quiet_show_text', 'quiet_dots'];
  for (let mask = 0; mask < 256; mask++) {
    const combo = {};
    QUIET.forEach((k, i) => { combo[k] = !!(mask & (1 << i)); });
    const label = 'quiet mask ' + mask + ' (' +
      QUIET.filter(k => combo[k]).join('+') + ')';
    st.base = {display_config: {}, request_config: {},
               owned_config: {progress_bar: true}};
    st.work = clone(st.base);
    Object.assign(st.work.owned_config, combo);
    check(!same(st.work, st.base), label + ': dirty before save');
    const e = edits();
    check(e.owned_config &&
          QUIET.every(k => e.owned_config[k] === combo[k]),
          label + ': edits() sends the whole quiet set: ' +
          JSON.stringify(e));
    const stored = clone(st.base);
    Object.assign(stored.owned_config, e.owned_config);
    st.base = clone(stored); st.work = clone(stored);
    check(same(st.work, st.base), label + ': dirty clears after save');
    check(QUIET.every(k => st.work.owned_config[k] === combo[k]) &&
          st.work.owned_config.progress_bar === true,
          label + ': combination persists, other settings kept');
  }

  // The quiet message and auto_update travel the same way.
  st.work.owned_config.quiet_show_text = true;
  st.work.owned_config.quiet_text = 'Volto ja';
  st.work.owned_config.auto_update = true;
  const e2 = edits();
  check(e2.owned_config && e2.owned_config.quiet_text === 'Volto ja' &&
        e2.owned_config.auto_update === true,
        'edits() sends quiet_text and auto_update: ' + JSON.stringify(e2));
}

// Firmware Check now: poll long enough for a slow HTTPS check (~60s),
// and never claim 'newest' after a failed check.
check(html.includes('fwLoad(30)'), 'Check now polls up to ~60s');
const fw = html.match(/function fwText\(f\)\{[\s\S]*?\n\}/);
check(!!fw, 'fwText present');
if (fw) {
  eval('function fwDay(b){return b?b.slice(0,10):""}');
  const fwNameFn = html.match(/function fwName\(id,ver,built\)\{[^\n]*/);
  check(!!fwNameFn, 'fwName present');
  if (fwNameFn) eval(fwNameFn[0]);
  eval(fw[0]);
  const base = {build_id:'2026.12.27-1020.abc', running:'1', keyed:true, checked:1};
  check(fwText({...base, state:'failed', newer:false, error:'timeout'})
          .indexOf('newest') < 0, 'failed check does not claim newest');
  check(fwText({...base, state:'idle', newer:false})
          .includes('newest'), 'idle checked claims newest');
  check(fwText({...base, state:'checking', newer:false})
          .includes('Checking'), 'checking state shown');
  const empty = fwText({});
  check(!empty.includes('undefined') && !empty.includes('USB installer'),
        'empty firmware response never shows undefined/USB: ' + empty);
  check(fwText({...base, keyed:false}).includes('USB installer'),
        'explicit keyed:false still shows USB installer');
}
// Stats chart: g must be initialised (was 'g is not defined' on the wall).
const escFn = html.match(/function esc\(s\)[^\n]*/);
const chartFn = html.match(/function chart\(bars,every\)\{[\s\S]*?\n\}/);
check(!!(escFn && chartFn), 'stats chart present');
if (escFn && chartFn) {
  eval(escFn[0]); eval(chartFn[0]);
  const out = chart([{label:'00',value:3,watched:1},{label:'01',value:null,watched:0}], 1);
  check(out.startsWith('<svg') && out.includes('</svg>') && out.includes('3 flights'),
        'stats chart renders: ' + out.slice(0, 80));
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
