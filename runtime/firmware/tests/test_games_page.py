"""The /play controller and dashboard Games card, checked as text.

Regression (2026-12-27, Carlos on the phone): parallel game branches merged
into games_page.html left three copies of the drag pad and of the Tetris/
Snake key blocks, so repeated bars showed in games that need no bar;
Minesweeper and Space Invaders shared id="keys-i", so Invaders had no
buttons at all; the Boulder Dash button also started Missile Command; the
dashboard's Play 2048 (?g=2) never autostarted; controls sat below the
18-game picker. In the dashboard, empty .btns rows repeated and the memory
line could read NaN. On the server, 42 URI handlers were registered into a
table of 40, silently dropping /api/mqtt.

    py runtime/firmware/tests/test_games_page.py
"""
import re
import sys
from collections import Counter
from pathlib import Path

HERE = Path(__file__).resolve().parent
MAIN = HERE.parent / 'main'
fails = 0


def check(cond, what):
    global fails
    if not cond:
        fails += 1
        print('FAIL:', what)


page = (MAIN / 'games_page.html').read_text()
dash = (MAIN / 'dashboard.html').read_text()
server = (MAIN / 'games_server.c').read_text()
api = (MAIN / 'dashboard_api.c').read_text()

ids = re.findall(r'id="([^"]+)"', page)
dupes = [i for i, n in Counter(ids).items() if n > 1]
check(not dupes, f'no duplicate ids on /play (got {dupes})')
check(page.count('id="pad"') == 1, 'exactly one drag pad')

# Every game: a picker button, a start listener, and its own controls.
games = {  # picker id: (start code, controls id or 'pad')
    'gp': ('p', 'pad'), 'gb': ('b', 'pad'), 'gt': ('t', 'keys-t'),
    'gs': ('s', 'keys-s'), 'gm': ('m', 'keys-m'), 'gc': ('c', 'keys-p'),
    'gi': ('i', 'keys-i'), 'gf': ('f', 'keys-f'), 'ga': ('a', 'keys-a'),
    'go': ('o', 'keys-o'), 'gk': ('k', 'keys-k'), 'g2': ('2', 'keys-2'),
    'gl': ('l', 'keys-l'), 'ge': ('e', 'keys-e'), 'gw': ('w', 'keys-w'),
    'gd': ('d', 'keys-d'), 'gr': ('r', 'pad'), 'gg': ('g', 'pad'),
}
for gid, (code, controls) in games.items():
    check(f'id="{gid}"' in page, f'{gid} picker button')
    check(page.count(f"send('G {code}')") == 1, f'{gid} starts G {code} exactly once')
    check(f'id="{controls}"' in page, f'{gid} controls {controls}')
    check(f'href="/play?g={code}"' in dash, f'dashboard Play button for {gid}')
check('g=([pbtsjmcifaok2ledwnrg])' in page, 'autostart accepts every game code incl. 2')

# The drag bar only for the games that steer with it; controls above picker.
check("pad.style.display=padGame?'':'none'" in page, 'pad hidden without a pad game')
check('.games{order:6' in page and '#pad,.keys,#swipe{order:3}' in page,
      'controls above the game picker')

# Dashboard: no empty button rows, memory line cannot print NaN.
check('<div class="btns fill"></div>' not in dash, 'no empty .btns rows')
check('isFinite(m.free)' in dash, 'memory line guards non-finite values')

# URI handler table fits every registered route, and failures are logged.
routes = server.count('.uri = ') + api.count('.uri = ')
cap = int(re.search(r'max_uri_handlers = (\d+)', server).group(1))
check(cap >= routes, f'max_uri_handlers {cap} >= {routes} routes')
check('uri_handlers_failed' in server and 'uri_handlers_failed' in api,
      'registration failures are reported, not silent')

print(f'{fails} FAILURES' if fails else 'test_games_page: PASS')
sys.exit(1 if fails else 0)
