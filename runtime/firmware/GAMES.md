# Games — Pong, Breakout, Tetris, Snake, Prince of Persia and Pac-Man

Owned additions (OWNED-FIRMWARE-PLAN.md "Extras"); the stock firmware has no
games. All six are portable C in `components/fw_games`, drawn through
`FwSurface` on the 128×64 panel and advanced in fixed 20 ms ticks (Pong and
Breakout with positions in 1/256 px, Tetris and Snake in whole cells), so a
seed and an input sequence always replay the same game. None of them
allocates: the session state is one static struct (the Snake body, the
largest part, is under 1 KiB). The board has no buttons: a phone plays over
Wi-Fi by sending an `FwGamePlayer` per side — a held direction, a dragged
position (the paddle's centre in pixels), a discrete key press, plus an
action for serve / start again.

## Pong (`fw_pong.c`)

- Paddles 2×12 px, 3 px from each edge; ball 2×2; a dashed net (2 on, 2 off)
  in grey; scores at the top of each half; first to 11.
- Held direction 1.5 px/tick; dragged up to 3 px/tick. A side with no phone is
  played by the computer: 1.25 px/tick, follows the ball only while it comes
  its way and is past the net, else drifts to the middle — beatable.
- Serve after 2 s at the start and 1 s after a point (or at once on action),
  1 px/tick across towards the side that lost the point, random slope within
  ±0.75. Each paddle hit adds 1/16 px/tick (max 3); the slope follows where
  the ball met the paddle (edge = 3/4 of the speed).
- Game over shows `P1 WINS`, `P2 WINS` or `CPU WINS` until a player acts.
- **Two players:** the first phone is the left paddle, the second phone the
  right one, replacing the computer the moment it joins (and the computer
  takes the side back if it leaves). The dashboard's **Pong · 2nd player
  joins** button opens the controller with `?g=j`, which joins the game
  already on *without restarting it* — it only starts a game if the wall is
  idle, and never hijacks another game. Plain **Play Pong** (`?g=p`) starts
  a fresh game, against the computer until a second phone joins.

## Breakout (`fw_breakout.c`)

- Score and three lives (dots) above a ceiling line at y 7; six rows of eight
  bricks, 15×3 px, 1 px apart, from y 10 (red, orange, yellow, green, blue,
  purple; 7, 7, 4, 4, 1, 1 points); paddle 16×2 at y 61.
- Arcade rules: the ball speeds up after the 4th and 12th paddle hit and on
  first reaching the top two rows; the paddle shrinks to 10 px once the ball
  reaches the ceiling. Clearing the wall builds the next one, 20/256 px/tick
  faster (max 2 px/tick). The ball leaves the paddle mostly upwards, angled by
  where it landed, so it never stalls sideways.
- Collisions move one axis at a time in sub-steps of at most 1 px, so the ball
  never passes through a brick or the paddle.

## Tetris (`fw_tetris.c`)

- The classic 10×20 well, **rotated 90° in software** so the falling
  direction runs along the panel's long axis: pieces fall towards the right
  edge, logical columns run down the panel's height, 5 px a cell (a 100×50
  field). Tilt your head left and it reads upright. The strip left over on
  the right stays upright: next piece, score, lines, level.
- Seven coloured pieces from a 7-bag randomiser, wall kicks, a dim ghost
  piece where it will land, 500 ms lock delay (a move or turn while grounded
  buys more time, up to ten resets).
- Keys: left / right, rotate, soft drop (1 point a row), hard drop (2 points
  a row, locks at once; the Serve/Drop button does the same). Holding
  left/right/down on the phone repeats.
- 100/300/500/800 points for 1–4 lines, times the level; a level every ten
  lines; gravity from 800 ms a row at level 1 to a 60 ms floor. Game over
  when a piece locks above the well or the spawn is blocked; Restart starts
  again at once.

## Snake (`fw_snake.c`)

- Horizontal: 32×14 cells of 4 px under an 8 px score strip (score left,
  length right), filling the panel's width.
- Apples (red) grow the snake by one and score 10; the step quickens from
  180 ms to an 80 ms floor (20 ms quicker every three apples). Walls and the
  snake's own body end the game; the cell the tail is leaving is safe.
- Turns queue three deep and apply one a step, so two quick turns inside
  one step cannot fold the snake back on itself; reversing is ignored.

## Prince of Persia (`fw_masmorra.c`)

A run-jump-climb-and-sword platformer in the classic mould, named and
drawn after the original at the owner's request for his own wall: the
prince in a white turban and baggy white trousers with a red sash,
guards in blue tunics and turbans, grey stone rooms with arched
recesses and flickering torches, steel spikes, a lattice gate, and a
HUD of red life triangles, `LEVEL n` and an hourglass clock. The
sprites and rooms are drawn/written for this project — no original
game assets, code or level layouts are copied. The internal names
(`fw_masmorra`, game id `masmorra`, protocol `G m`) are kept from the
prototype so nothing on the wire changes.

- Four rooms of 16x7 tiles (8 px) under an 8 px HUD strip (life
  triangles, level, time) fill the panel. Rooms join sideways: run off
  an edge to enter the next at the same height. 5 life triangles, 3:00
  on the clock; the gate in the last room rises, spilling warm light,
  once its guard is down.
- Run 1.125 px/tick; jump ~19 px up (a ledge three tiles up needs a
  **grab + climb**: hold towards the face while falling, then up to climb,
  down to drop). Spikes and long falls cost a life triangle (with 1 s of
  invulnerability); falling into the pit costs one and puts you back at
  the room's entry.
- One guard a room (rooms 2-4): he advances when you are near, raises his
  sword for 320 ms — **block** (blade up, facing him) to take no damage —
  then strikes. Your sword reaches 13 px with a 400 ms cooldown; a guard
  that is not winding up sometimes parries. Three hits down him.
- Controls are held buttons, sent as a mask (`B <0..63>`, `FW_HELD_*`):
  left, right, up (jump/climb), down (drop), attack, block. Big buttons
  on the phone page; arrow keys + X/C on a keyboard.
- No allocation, per frame or otherwise: the state is one 192-byte struct
  and the rooms are string constants in flash.

## Pac-Man (`fw_pacman.c`)

The classic maze chase, named and drawn after the original at the
owner's request for his own wall; the maze and sprites are drawn for
this project — no original game assets or level layout are copied.

- A 32×14 maze of 4 px cells under an 8 px HUD strip (score, level,
  lives as little Pac-Men) fills the panel: 178 dots, four blinking
  power pellets in the corners, a side tunnel (ghosts crawl through
  it), and a ghost house with a pink door in the middle. Walls are
  dark blue blocks with bright edges where they meet a corridor.
- The four ghosts keep their classic personalities — the red chaser
  heads straight at Pac-Man, the pink ambusher aims four cells ahead
  of him, the cyan flanker mirrors the chaser through the point two
  cells ahead, and the orange shy one chases from afar but peels off
  to its corner up close — with scatter/chase waves (they reverse on
  each change; frightened time pauses the waves) and the chaser
  quickening, and ignoring scatter, when 20 dots are left. They leave
  the house staggered (ambusher at once, flanker after 2 s, shy after
  5 s, sooner on later levels) and never reverse except on a wave
  change or a power pellet.
- A power pellet scores 50 and turns the ghosts blue for 7 s (less on
  later levels, flashing white at the end): eating them scores
  200/400/800/1600 in a chain, and their eyes find the shortest way
  home — a 448-byte distance table in flash, so no search or scratch
  buffer at run time — then they revive and come back out.
- Dots score 10; a bonus fruit appears below the house at 70 and 140
  dots for 9 s, worth 100×level (max 1000). Three lives, an extra at
  10000; death keeps the dots eaten. Clearing the maze starts the
  next level: Pac-Man and the ghosts quicken a little each level (the
  ghosts stay a shade slower) and the frightened time shrinks.
- Controls are a big held D-pad on the phone page (the held-button
  mask, like Prince): the direction is buffered and taken at the next
  junction that allows it, reversing is instant, and arrow keys work
  too. State is one 208-byte struct; nothing allocates.
## Space Invaders (`fw_invaders.c`)

Space Invaders for the owner's own wall, named after the original at his
request; the sprites are drawn for this project — no original game assets
or code are copied.

- The classic formation on the wide panel: 11×5 invaders (7×5 px sprites,
  three kinds, two marching frames, a colour a row) under an 8 px HUD
  (score, level, spare cannons). The formation steps 2 px sideways,
  drops 2 px and reverses at the edges, and quickens as it thins — a step
  every 500 ms at full strength, every 60 ms for the last invader — and
  each level starts 2 px lower (to a cap) and a little faster.
- The cannon (11×5, green) under four shields (12×6): shields are eaten
  away pixel by pixel by shots from either side, and invaders marching
  through them eat what they touch. One cannon shot at a time (2.5
  px/tick); hold FIRE to shoot again the moment it lands. The invaders
  answer from their bottom row — two shots at a time at level 1, more and
  oftener as levels rise, a third of them aimed near the cannon — as
  zigzag bolts; opposing shots cancel each other out.
- 30/20/20/10/10 points a row, top to bottom; a red mystery ship crosses
  the top every 20 s or so for 50–300 bonus points; three lives and an
  extra cannon every 1500 points. Clearing the wave rebuilds the shields
  and starts the next level; the game ends when the lives run out or the
  formation reaches the cannon.
- Controls are held buttons, sent as a mask (`B <0..63>`, `FW_HELD_*`):
  big ◀ ▶ and FIRE buttons on the phone page; arrow keys and space on a
  keyboard. A dragged position or held direction also steers the cannon.
- No allocation, per frame or otherwise: the state is one 228-byte struct
  and the sprites are constants in flash.

## Phone controller

- **Finding it.** The controller is at `http://<board address>:8080/play`.
  The owned dashboard (`:8080/`, DASHBOARD.md) has Play buttons for all six
  games (plus Pong's 2nd-player join) that open it with the game started, a
  "Show QR on the
  wall (30 s)" button, and a switch (off by default) that shows the
  "Scan to play" QR (`fw_screen_play`, drawn like the setup QR) for 15 s every
  2 minutes with live flights, or as a 15 s turn among the demo screens. Once a phone has the page it can be added to its home
  screen.
- **The page** (`main/games_page.html`, embedded in the firmware, no
  external files): pick a game; drag on the big pad (up/down for Pong,
  left/right for Breakout) or use the big key buttons (Tetris: ◀ ⟳ ▶, ▼ soft
  drop, Drop; Snake and Pac-Man: a big D-pad; arrow keys and space work too), Serve / Drop /
  drop, Drop; Snake: a D-pad; Prince: ◀ ▶ ▲ ▼, Attack, Block; Invaders:
  big ◀ ▶ and FIRE; arrow keys and space work too), Serve / Drop /
  Restart, hold buttons as an alternative for the paddle games, End game.
  The score, phase and your side update live; the phone buzzes on a score
  change where supported. It reconnects by itself.
- **Protocol** (one WebSocket text frame each, `/ws`): `G p` / `G b` /
  `G t` / `G s` / `G m` / `G c` start Pong / Breakout / Tetris / Snake /
  Prince of Persia / Pac-Man, `X` end, `B <0..63>` the held-button mask
  (Prince, and Pac-Man's D-pad), `T <px>`
  `G t` / `G s` / `G m` / `G i` start Pong / Breakout / Tetris / Snake /
  Prince of Persia / Space Invaders, `X` end, `B <0..63>` the held-button
  mask (Prince, Invaders), `T <px>`
  drag target (paddle centre in panel pixels, `-1` none), `D <-1|0|1>` held
  direction, `A` serve / start again, `K <l|r|u|d|o|f>` a key press for the
  cell games (left/right/up/down, rotate, hard drop), queued in order and
  fed one a tick. Any joined phone may send keys, so a second phone can join
  in or take over a one-player game.
  The first drag position goes out at once, then at most one every 30 ms (the
  last always goes); lifting the finger sends nothing, so the paddle finishes
  its move. The board answers with status JSON whenever the score, phase or
  players change, and once a second.
- **Session** (`components/fw_games/fw_arcade.c`, portable): two player slots
  (the first phone is the left Pong paddle and the one-player games' player;
  a third and fourth phone can watch), fixed 20 ms ticks with bounded
  catch-up, a one-tick serve action, a 16-deep key queue, and the game ends
  after 60 s without input or 15 s with no phone connected — back to the
  normal screens / idle rotation. One phone plays Pong against the computer;
  a second phone takes the right paddle.
- **On the panel** (`main/display.cpp`, `main/games_server.c`): while a game
  is on it replaces the normal screens (Wi-Fi problems still take over). The
  panel task advances the session every 20 ms and draws it into an offscreen
  RGB565 canvas (`fw_canvas`, 2 × 16 KiB, only while playing); only changed
  pixels reach the panel, so the single-buffered panel does not flicker.
- **Who can play.** Anyone on the home network can open the page; the server
  carries only the page and game input — no settings, credentials or storage.

## Verification

`tests/test_games.c` (run by `tests/run_host_tests.py`): Tetris movement,
rotation and kicks, gravity, soft/hard drop scoring, lock delay, line clears
and levels, the 7-bag, spawn-blocked game over, rotated drawing, and a
200 000-tick random soak; Snake steps, queued turns, apple growth, wall /
self / tail-cell collisions, speed steps, drawing and a 200 000-tick soak
(body always unique, apple never on the snake); plus the original Pong and
Breakout checks: serve timing, paddle
movement and clamping, hit angles and the speed cap, walls, scoring and game
over, the computer player, exact brick/paddle/ceiling behaviour, lives and
levels, pixel checks of both screens, a replay check, ~700 000 ticks of
random play with invariants (ball inside the court and never inside a brick,
counts consistent), and an automatic player that clears two walls without
losing a ball. `tests/test_masmorra.c`: room tiles, running and the outer wall, jump
height and soft landing, spikes, ledge grab + climb + drop (unit and in
play), fall damage, room transitions both ways, the pit, guard hits /
blocked hits / being killed (parries included), the locked then open
door, timeout, death, a 20 000-tick determinism soak, drawing every room,
the arcade wiring (`G m`, `B` mask and its rejects, status JSON), and a
scripted player that finishes the whole dungeon. `tests/test_pacman.c`:
maze symmetry, dot count, every dot reachable with no dead ends,
movement, buffered turns, instant reverse, walls and the tunnel wrap,
power pellets (frightened, ghosts turn tail, the 200/400 chain),
death keeping the dots, game over and restart, staggered house
release, each ghost's personality and scatter corner staged at an
intersection, wave changes reversing the ghosts and pausing while
frightened, eyes finding home from every corner and the tunnel, level
clear, fruit at 70 dots, the extra life, drawing (frightened, eyes,
fruit, dying, game over), a 30 000-tick random soak with invariants
(nobody inside a wall, dot count consistent) replayed deterministically,
and the arcade wiring (`G c`, D-pad mask, key queue, status JSON).
`tests/test_arcade.c`: slots, every message form and its
scripted player that finishes the whole dungeon. `tests/test_invaders.c`: formation geometry and the march (step, edge
drop and reversal, quickening as it thins and per level), cannon
movement (held, drag, direction, clamping) and one-shot-at-a-time
fire with held refire, kills and row points, the extra cannon at 1500,
shield erosion by both sides' shots and by marching invaders, enemy
fire, death / respawn / last-life game over / restart, the mystery
ship's crossing and bonus, clearing a wave into a lower next level,
landing as game over, drawing, a 200 000-tick random soak with
invariants, a 20 000-tick determinism replay, and the arcade wiring
(`G i`, the `B` mask moving and firing, status JSON). A scripted
dodging player was also simulated offline: games of 1.5–3 minutes
reaching levels 2–5 before the formation lands. `tests/test_arcade.c`: slots, every message form and its
rejects (including `K …` and `G t` / `G s`), tick timing and catch-up, the
one-shot serve, Pong two players (second phone takes the right paddle from
the computer mid-game, moves it, and the computer takes it back when it
leaves), the key queue feeding one press a tick in order, input routing for
Breakout and Snake from the second phone alone, status JSON for all four
games, both timeouts, and the canvas (full first flush, change-only flushes,
runs, invalidation). The page was exercised in a browser against a stand-in
server speaking the same protocol.

## On the board — 2026-10-19

`owned-skeleton-v1-5bdf3f03ffec` (pending into app0, rolled back to
`fb336e55529a…` in app1 afterwards). The games server was up 5.8 s after
boot; the controller page answered from the desk (200, 7 050 bytes). The
owner played from a phone on the home network: a phone joined at 111 s, the
game started at 115 s (canvas allocated, 83 796 bytes free), Pong and then
Breakout were played, the session ended at 206 s and the phone left at 246 s.
Owner's verdict: both games work, the paddle feels smooth, no flicker. No
crash in 570 s; heap low-water mark 59 496 bytes (during the start-up network
probe, before any game); panel task stack margin 2 432. Stock came back
confirmed on the same IP with firmware status, aliases and settings
unchanged.
