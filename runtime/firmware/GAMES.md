# Games — Pong, Breakout, Tetris, Snake, Prince of Persia and Pac-Man

Owned additions (OWNED-FIRMWARE-PLAN.md "Extras"); the stock firmware has no
games. All six are portable C in `components/fw_games`, drawn through

Owned additions (OWNED-FIRMWARE-PLAN.md "Extras"); the stock firmware has no
games. All seven are portable C in `components/fw_games`, drawn through

Owned additions (OWNED-FIRMWARE-PLAN.md "Extras"); the stock firmware has no
games. All six are portable C in `components/fw_games`, drawn through

Owned additions (OWNED-FIRMWARE-PLAN.md "Extras"); the stock firmware has no
games. All six are portable C in `components/fw_games`, drawn through

Owned additions (OWNED-FIRMWARE-PLAN.md "Extras"); the stock firmware has no

Owned additions (OWNED-FIRMWARE-PLAN.md "Extras"); the stock firmware has no
games. All seven are portable C in `components/fw_games`, drawn through
`FwSurface` on the 128×64 panel and advanced in fixed 20 ms ticks (Pong and
Breakout with positions in 1/256 px, Tetris and Snake in whole cells), so a
seed and an input sequence always replay the same game. None of them
allocates: the session state is one static struct (the Snake body, the
largest part, is under 1 KiB). The board has no buttons: a phone plays over
Wi-Fi by sending an `FwGamePlayer` per side — a held direction, a dragged
position (the paddle's centre in pixels), a discrete key press, a
crosshair position (Missile Command), held buttons, plus an action for
serve / start again.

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

## Minesweeper (`fw_minesweeper.c`)

- 18x8 cells of 7 px under an 8 px HUD (mines left, difficulty, clock):
  a number is the 5x7 font glyph inside its cell, in the classic colours
  brightened for the panel, so it reads from across the room. Covered
  cells are raised blue-grey, flags red, the cursor a blinking yellow
  outline.
- Three difficulties — Easy 12, Medium 20, Hard 28 mines — cycled from
  the phone. Mines are placed on the first reveal, never on or next to
  it, so the first click always opens an area and cannot lose.
- Phone: a D-pad moves the cursor (holding repeats), big Reveal and Flag
  buttons, Difficulty and New board; keyboard arrows + space / X / E / N.
  Revealing a number whose flags already match it chords the rest open.
  Winning auto-flags the mines; losing shows them all, the one that went
  off in red.
- No allocation: the flood fill marks queued cells in place and uses a
  fixed board-sized stack; the state is 204 bytes.

## Boulder Dash (`fw_boulder.c`)

- Caves of 24x12 tiles of 8 px seen through a 16x7 window under an 8 px
  HUD (diamonds/quota, level, score, lives, clock) that follows the
  miner. Three caves, written for this project, quotas 5/7/8 of 9/9/10
  diamonds, 2:30 on the clock, three lives.
- One cave step every 120 ms. Dig dirt, push rocks sideways into empty
  space, collect diamonds (10 points, 25 past the quota), and reach the
  exit once it opens; clearing a cave banks the seconds left as a bonus.
- Rocks and diamonds fall into empty space and roll off round things
  (rock, diamond, brick). A falling one kills the miner under it — a
  resting one on his head is safe — and kills enemies too: a butterfly
  blows up into diamonds, a firefly into empty space, steel and the exit
  survive, and the miner inside the blast dies.
- Fireflies keep a wall on their left, butterflies on their right;
  touching one is death. Death retries the cave with the score kept.
- Phone: a big held D-pad (the mask protocol, like Prince) plus Restart;
  a tap shorter than a cave step is latched, not lost. Keyboard arrows.
- No allocation: the cave is a 288-byte tile grid in a 392-byte state,
  the maps are string constants in flash.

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
## Frogger (`fw_frogger.c`)

Frogger in the classic mould, named at the owner's request for his own
wall; the sprites are drawn for this project (no original assets). The
panel is an 8 px HUD (score, level, spare frogs), thirteen 4 px rows
and a timer bar: five home bays in a hedge, a river of logs and diving
turtles (three-turtle and two-turtle groups; even groups sink on a
6.4 s cycle and stop supporting the frog while submerged), a median,
five road lanes (trucks at both ends, cars between, the middle one
fast) and the start bank.

- The frog hops on an 8x4 grid: tap the big D-pad on the phone for one
  hop, hold to repeat every 140 ms; arrow keys and queued key presses
  work too. On the river it is carried in 1/256 px by its log or
  turtles. Water, traffic, the hedge, an already-filled bay, being
  carried off the edge or the 30 s clock cost a life (three frogs,
  an extra every 5000 points).
- 10 points a new row forward, 50 a home plus 10 a second left on the
  clock, 200 for the bonus fly that visits an empty bay now and then,
  1000 and a level for filling all five bays. Each level's lanes run
  12% faster (to a cap) with tighter gaps. Game over restarts at once
  from Start or a hop.
- No allocation: the state is one small struct, lanes are a flash
  table plus a phase each, and objects repeat every period px, so a
  seed and an input sequence replay the same game.
## Asteroids (`fw_asteroids.c`)

Vector Asteroids for the owner's wall, drawn as line polygons (no original
assets): a ship that rotates, thrusts, fires and hyperspaces on a field that
wraps on both axes under an 8 px HUD (score, level, reserve ships, a dot
when hyperspace is ready), over a fixed starfield.

- Rocks split large -> medium -> small (20/50/100 points), tumbling as they
  drift; four large rocks on level 1, one more a level up to six, a little
  faster each level. 24 rock slots is exactly the worst case of six large
  rocks splitting all the way down. Clearing the field starts the next
  level; three ships, an extra one every 10000.
- A saucer crosses now and then, zigzagging and shooting: the big one
  (200 points) fires at random, the small pink one (1000, from level 2)
  aims at the ship with an error that shrinks as levels rise. Its shots
  break rocks (no score) and kill the ship; ramming it kills both.
- Controls are held buttons, sent as a mask (`B <0..63>`, `FW_HELD_*`):
  left/right rotate, up thrusts (with a flickering flame), attack fires
  (hold for auto, six shots at a time), hyperspace jumps to a random spot
  with a short grace to see where you landed — a rock still there when it
  runs out kills you, and it needs 2 s to recharge. Big buttons on the
  phone page; arrow keys + space/X fire, C or down hyperspace on a
  keyboard. The ship returns to the centre once it is clear, blinking
  while untouchable.
- No allocation, per frame or otherwise: the state is one 832-byte struct.
## Bomberman (`fw_bomberman.c`)

A two-player bomb arena in the classic mould, drawn/written for this
project (no original assets): a 16×7 grid of 8 px cells under an 8 px
HUD strip (P1 score, the round clock, P2/CPU score) fills the panel.

- Solid pillars on the even/even cells and a solid border; destructible
  brick blocks fill ~62% of the other cells each round (both spawn
  corners and their two exits stay clear). Nine blocks hide a power-up,
  three of each: longer flames (range 2→5), more bombs at once (1→4)
  and quicker feet (four speed levels). Power-ups are kept between
  rounds and reset with the match; a revealed one burns if caught in a
  later explosion.
- A bomb waits 2 s, then burns 0.5 s in a cross: pillars stop the flame,
  a block burns and stops it, and a bomb caught in the flame chains
  almost at once. You can walk off your own bomb, after which it is
  solid. Standing in fire ends your round; both players down (or the
  90 s clock running out) is a draw and the round replays. First to
  3 rounds takes the match.
- **Two players, like Pong:** the first phone is P1 (top-left, white)
  and a side with no phone is played by the computer — a simple
  opponent that paths to blocks and to the other player, bombs only
  when it has a way out of its own blast, and runs from flames. A
  second phone takes P2 (bottom-right, pink) over mid-round without
  restarting (the dashboard's **Bomberman · 2nd player joins** button,
  `?g=k`), and the computer takes the side back if it leaves.
- Controls are held buttons, sent as a mask (`B <0..63>`, `FW_HELD_*`):
  a big D-pad plus a wide **💣 BOMB** button on the phone page; arrow
  keys + space/X on a keyboard. Movement eases onto lane centres, so
  turns into side corridors do not snag.
- No allocation, per frame or otherwise: the state is one 872-byte
  struct (the computer's pathfinding scratch included).
## Sokoban (`fw_sokoban.c`)

- Push every crate onto a green target ring. Six hand-made levels (written
  for this project, 2–5 crates, at most 14×8 cells of 7 px under an 8 px
  HUD with level, crates on target and moves), centred on the panel.
  Crates on target turn green; a crate wedged in a corner off target turns
  red — it can never move again.
- Swipe on the phone pad or tap/hold the D-pad to step (holding repeats);
  **Undo** takes back up to 256 moves (pushes included), **Restart**
  resets the level, **Next** skips it. Clearing a level banners for 1.5 s
  and moves on; clearing the last shows `YOU WIN!` with the total moves.
  Arrow keys step, Z undoes, N restarts on a keyboard.
- No allocation: walls and targets are bit rows, the undo history is a
  fixed 256-byte ring in the 376-byte state struct.

## 2048 (`fw_2048.c`)

- The 4×4 board fills the left 64×64 (16 px tiles, the value in a tiny
  3×5 font — `2048` fits, `32K` stands in past 8192); score, session best
  and biggest tile on the right. Merged and spawned tiles flash an outline.
- Swipe or D-pad slides; equal tiles merge once per move and score their
  new value; a 2 (90%) or 4 (10%) spawns after every move that changed
  the board, and a slide that changes nothing spawns nothing.
- Making 2048 banners `2048!` for 2 s and play carries on for a bigger
  tile; no slide left is game over. **Restart** (or N) starts again and
  keeps the session best, which also survives leaving and re-entering the
  game while the board stays up. 64-byte state, no allocation.
## Lode Runner (`fw_lode.c`)

Run, climb and dig in the classic mould, at the owner's request for his
own wall: a runner in green, guards in red, brick floors, ladders, ropes
and gold bars. The levels and sprites are written for this project — no
original game assets, code or level layouts are copied.

- Five levels of 32×14 cells (4 px) under an 8 px HUD strip (score, level,
  gold left, lives) fill the panel. Actors move a cell at a time — the
  player every 100 ms, guards every 160 ms on level 1 down to 120 ms on
  level 5 — and are drawn gliding between cells. Falling is quicker.
- Take every gold bar (100 points) and the escape ladder at the top lights
  up green (a dim dotted hint until then); climb out of the top for the
  next level (+500 and an extra life). Clearing level 5 wins. Three lives
  to start; being caught, or a hole refilling on you, costs one and
  restarts the level with the score kept.
- **Digging:** while standing on a brick floor, dig the brick diagonally
  below-left or below-right (the cell above it must be empty). The hole
  refills after 6 s, blinking for the last second. You fall through your
  own holes; a guard who falls in is stuck for about 1.4 s — run over his
  head — then climbs out. If it refills on him he dies (+75) and respawns
  at the top a couple of seconds later. Solid (`=`) floors cannot be dug.
- **Guards** (2–4 a level) chase by breadth-first search over the same
  movement rules — they climb ladders, cross ropes and drop down — except
  that chasing you along their own level they do not look down: they walk
  straight over a dug hole and fall in. That is what the digging is for.
- Controls are held buttons, sent as a mask (`B <0..63>`, `FW_HELD_*`):
  a D-pad plus **Dig** left/right (the Prince's attack/block bits). Big
  buttons on the phone page; arrow keys + Z/X on a keyboard.
- No allocation, per frame or otherwise: the state is one 1956-byte struct,
  most of it the guard pathfinding scratch and the level copy; the levels
  themselves are string constants in flash.
## Centipede (`fw_centipede.c`)

- Snake's 32×14 grid of 4 px cells under an 8 px HUD strip (score, lives,
  level); the player roams the bottom four rows (dashed line) and fires up,
  holding FIRE for a stream of up to four bullets.
- A 12-segment centipede enters along the top and winds down through ~36
  mushrooms (4 hit points each, caps recolouring each level), reversing and
  dropping a row at every mushroom or wall, and bouncing inside the player's
  zone once it gets there. Shooting a segment turns it into a mushroom and
  splits the chain — the segment behind the gap becomes a new head. The step
  quickens from 120 ms a cell as levels rise and the chain thins (40 ms
  floor); later levels trade body length for staggered lone heads.
- The visitors: a **spider** zigzags through the player's zone eating
  mushrooms (300/600/900 points by how close it is when shot), a **flea**
  drops from the top leaving mushrooms behind when the player's zone runs
  low (two hits, 200), and from level 2 a **scorpion** crosses the field
  poisoning mushrooms (1000) — a segment that touches a poisoned mushroom
  dives straight down at the player.
- Classic scoring: mushroom 1, body segment 10, head 100, extra life every
  10000; damaged mushrooms grow back whole for 5 points each between lives
  and levels. Touching anything that moves costs a life; three lives.
- Controls are held buttons (`B <0..63>`, `FW_HELD_*`): a big D-pad plus a
  full-width FIRE button on the phone; arrow keys + space/X on a keyboard.
  Protocol `G e`, game id `centipede`. No allocation: the state is one
  544-byte struct (mushrooms pack two to a byte).
## Missile Command (`fw_missile.c`, protocol `G r` — `m` is the Prince's)

- Six cities and three missile bases (left, centre, right) along the
  ground; enemy missiles rain down leaving red trails, each aimed at a
  standing city or a live base. Ten interceptors per base per wave; the
  centre base's fly faster, as in the arcade game.
- The phone drags a crosshair over the sky (the pad sends `P <x> <y>`;
  lifting the finger fires, and holding Fire auto-fires). Arrow keys /
  the held D-pad move the crosshair too. An interceptor bursts at the
  crosshair point it was fired at; the fireball grows to 10 px, hangs,
  shrinks — and chains: an enemy missile whose head enters a fireball
  bursts too (25 points × the wave multiplier, capped at ×4) and its
  own fireball can catch the next.
- Waves bring more and faster missiles; from wave 2 some split in
  flight. Between waves, surviving cities pay 100 and unused
  interceptors 5 (× multiplier), bases are rebuilt and restocked,
  cities are not — except one rebuilt every 10 000 points. Losing
  every city ends the game (`THE END`).

## Galaga (`fw_galaga.c`)

- A ship along the bottom (drag, hold buttons, or arrow keys; Fire /
  space shoots, two shots in flight at most) against a swaying 4×8
  formation: bosses on top (two hits, they turn purple when wounded),
  butterflies, bees. Enemies swoop in to their slots when a wave
  starts, over a scrolling starfield.
- Divers loop down at the ship with a weave, fire once on the way down
  and rejoin from the top; the formation itself shoots back, more on
  later waves, and dives come oftener and faster. A diver is worth
  double (a diving boss 400; formation 150/80/50).
- Three ships, brief invulnerability after a respawn, an extra ship
  every 20 000; clearing the formation starts the next wave.

## Phone controller

- **Finding it.** The controller is at `http://<board address>:8080/play`.
  The owned dashboard (`:8080/`, DASHBOARD.md) has Play buttons for all six
  The owned dashboard (`:8080/`, DASHBOARD.md) has Play buttons for all seven
  The owned dashboard (`:8080/`, DASHBOARD.md) has Play buttons for all
  games (plus Pong's 2nd-player join) that open it with the game started, a
  games (plus Pong's and Bomberman's 2nd-player joins) that open it with the game started, a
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
  drop, Drop; Snake and Frogger: a D-pad, Frogger's extra large;
  arrow keys and space work too), Serve / Drop /
  drop, Drop; Snake: a D-pad; Prince: ◀ ▶ ▲ ▼, attack, block; Bomberman: a
  D-pad plus 💣 BOMB; arrow keys and space work too), Serve / Drop /
  drop, Drop; Snake: a D-pad; Sokoban: a D-pad plus Undo / Restart / Next
  and a swipe pad; 2048: a D-pad and a swipe pad; arrow keys and space
  work too), Serve / Drop /
  drop, Drop; Snake: a D-pad; Prince and Lode Runner: held buttons;
  arrow keys and space work too), Serve / Drop /
  drop, Drop; Snake: a D-pad; Prince: run/jump/attack/block; Centipede: a
  D-pad plus FIRE; arrow keys and space work too), Serve / Drop /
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
  `G t` / `G s` / `G m` / `G f` start Pong / Breakout / Tetris / Snake /
  Prince of Persia / Frogger, `X` end, `B <0..63>` the held-button mask
  (Prince, and Frogger's D-pad), `T <px>`
  `G t` / `G s` / `G m` start Pong / Breakout / Tetris / Snake /
  Prince of Persia, `G a` Asteroids, `X` end, `B <0..63>` the held-button
  mask (Prince; Asteroids: left/right/up=thrust, attack=fire,
  block/down=hyperspace), `T <px>`
  `G t` / `G s` / `G m` / `G o` start Pong / Breakout / Tetris / Snake /
  Prince of Persia / Bomberman, `X` end, `B <0..63>` the held-button mask
  (Prince and Bomberman), `T <px>`
  `G t` / `G s` / `G m` / `G k` / `G 2` start Pong / Breakout / Tetris /
  Snake / Prince of Persia / Sokoban / 2048, `X` end, `B <0..63>` the
  held-button mask (Prince), `T <px>`
  `G t` / `G s` / `G m` / `G l` start Pong / Breakout / Tetris / Snake /
  Prince of Persia / Lode Runner, `X` end, `B <0..63>` the held-button
  mask (Prince, Lode Runner), `T <px>`
  `G t` / `G s` / `G m` / `G e` start Pong / Breakout / Tetris / Snake /
  Prince of Persia / Centipede, `X` end, `B <0..63>` the held-button mask
  (Prince/Centipede), `T <px>`
  left/right for Breakout and Galaga, anywhere to aim the Missile
  Command crosshair — lifting the finger fires) or use the big key
  buttons (Tetris: ◀ ⟳ ▶, ▼ soft drop, Drop; Snake: a D-pad; Prince:
  run/jump/attack/block; arrow keys and space work too), Serve / Drop /
  Fire (hold to auto-fire in Missile Command and Galaga) / Restart,
  hold buttons as an alternative for the paddle games, End game.
  The score, phase and your side update live; the phone buzzes on a score
  change where supported. It reconnects by itself.
- **Protocol** (one WebSocket text frame each, `/ws`): `G p` / `G b` /
  `G t` / `G s` / `G m` / `G r` / `G g` start Pong / Breakout / Tetris /
  Snake / Prince of Persia / Missile Command / Galaga, `X` end,
  `B <0..63>` the held-button mask (Prince, and the D-pad / fire button
  in Missile Command and Galaga), `P <x> <y>` the Missile Command
  crosshair in panel pixels, `T <px>`
  drag target (paddle centre in panel pixels, `-1` none), `D <-1|0|1>` held
  direction, `A` serve / start again, `K <l|r|u|d|o|f|z|n>` a key press for
  the cell games (left/right/up/down, rotate — Sokoban: next level —, hard
  drop, undo, restart), queued in order and
  drop, Drop; Snake and Minesweeper: a D-pad, Minesweeper with Reveal /
  Flag / Difficulty / New board; Boulder Dash: a held D-pad; arrow keys
  and space work too), Serve / Drop / Reveal / Restart, hold buttons as an alternative for the paddle games, End game.
  The score, phase and your side update live; the phone buzzes on a score
  change where supported. It reconnects by itself.
- **Protocol** (one WebSocket text frame each, `/ws`): `G p` / `G b` /
  `G t` / `G s` / `G m` / `G i` / `G d` start Pong / Breakout / Tetris /
  Snake / Prince of Persia / Minesweeper / Boulder Dash, `X` end,
  `B <0..63>` the held-button mask (Prince, Boulder Dash), `T <px>`
  drag target (paddle centre in panel pixels, `-1` none), `D <-1|0|1>` held
  direction, `A` serve / start again, `K <l|r|u|d|o|f|z|n|e>` a key press
  for the cell games (left/right/up/down, rotate, hard drop / reveal,
  flag, new game, difficulty), queued in order and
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
  normal screens / idle rotation. One phone plays Pong and Bomberman against the computer;
  a second phone takes the right paddle / P2, mid-game, without a restart.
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
losing a ball. `tests/test_mines_boulder.c`: Minesweeper first-click safety and exact
mine counts over 200 seeds, adjacency, cursor clamping, flagging,
difficulty cycling, losing (all mines shown), winning by revealing
every safe cell, chording (and not chording unsatisfied), determinism
and a 20 000-press random soak; Boulder Dash map shape (steel border,
one miner/exit, diamond slack over every quota), digging, collecting,
the shut and open exit, pushing (and not into a wall), falling and
rolling rocks, a resting vs falling rock on the miner's head, enemy
touch, butterfly/firefly explosions, timeout, last-life game over,
clearing the last cave, drawing both games and a 30 000-tick random
soak; plus the arcade wiring (`G i` / `G d`, `K z` / `K f` / `K e` /
`K n`, the held mask, status JSON, rejects). `tests/test_masmorra.c`: room tiles, running and the outer wall, jump
losing a ball. `tests/test_missile_galaga.c`: crosshair aim/D-pad/clamp, firing from
the nearest base, the burst at the aim point, chain kills and scoring,
city/base ground hits, the wave bonus and refill, game over and
restart, formation swoop-in, ship drag/hold/clamp, shooting a bee and a
two-hit diving boss, a dive and rejoin, losing ships and respawning,
wave clear, 30 000-tick automatic-player soaks of both games with
invariants, determinism replays, drawing (cities, trails, ground;
bosses, bees, ship), and the arcade wiring (`G r` / `G g`, `P` and its
rejects, status JSON). `tests/test_masmorra.c`: room tiles, running and the outer wall, jump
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
scripted player that finishes the whole dungeon. `tests/test_frogger.c`:
lane directions, speeds and level scaling, grid hops and their queue,
D-pad tap/hold repeat, traffic death and respawn, log carrying, open
water, carried off the edge, diving turtles, home scoring with the time
bonus and the fly, filled-bay and hedge deaths, level clear, the extra
life, timeout, game over and restart, drawing, a 100 000-tick random
soak with invariants and a deterministic replay, and the arcade wiring
(`G f`, `B` mask, `K` keys, status JSON). `tests/test_arcade.c`: slots, every message form and its
scripted player that finishes the whole dungeon. `tests/test_asteroids.c`:
spawn safety, rotate/thrust/speed cap/wrap, fire cooldown and shot limit,
splitting and scoring down the sizes, ship death, respawn, game over and
restart, level clear, the 10000 extra ship, hyperspace and its cooldown,
the saucer arriving, being shot, aiming, killing and leaving, drawing
(HUD, ship, banner), the arcade wiring (`G a`, `B` mask and its rejects,
status JSON), and two 200 000-tick random soaks that must replay
identically with every rock and the ship inside the field. `tests/test_arcade.c`: slots, every message form and its
scripted player that finishes the whole dungeon. `tests/test_bomberman.c`:
arena shape and spawn corners, seeded determinism, movement and cornering,
bomb capacity / walk-off solidity / cross range, blocks revealing (and
shielding) power-ups, revealed power-ups burning, pillars stopping flame,
chain reactions, power-up caps, round scoring / draws / timeout / match
win and restart, the computer hunting a block, bombing it and fleeing its
own and others' bombs, a second phone taking P2 over mid-round and handing
it back, drawing, the arcade wiring (`G o`, status JSON, live join), and a
200 000-tick computer-vs-computer soak with invariants. `tests/test_arcade.c`: slots, every message form and its
scripted player that finishes the whole dungeon. `tests/test_puzzles.c`:
Sokoban level shape (one target per crate, nothing stuck at the start), a
scripted solution replayed through all six levels, wall bumps, push and
undo (including undo with empty history), restart by key and action, level
skip and its end stop, corner-stuck detection, the clear banner advancing,
drawing every level; 2048 spawn and determinism from a seed, merge-once
(`2 2 2 2` → `4 4`, no chain merges), slides packing to all four edges, a
no-change slide spawning and scoring nothing, making 2048 and playing on,
full-board game over, restart keeping the session best, drawing, and a
20 000-move random soak (best never goes backwards, game over only when no
slide is left); plus the arcade wiring for both (`G k` / `G 2`, `K z` undo,
status JSON, the 2048 best surviving a restart through the arcade, rejects). `tests/test_arcade.c`: slots, every message form and its
scripted player that finishes the whole dungeon. `tests/test_lode.c`: every level well formed and finishable
without digging (a reachability search over the movement rules reaches
every gold bar, the escape ladder top and every guard spawn), walking,
falling, ladders, ropes and dropping, gold, digging left/right and its
refusals (solid floor, gold above the brick), holes refilling on the
player and on a guard (death, score, respawn at the top), a guard
chasing along a floor into a dug hole, being run over and climbing out,
guard ladder-chasing, being caught, game over and restart, the hidden
then lit escape ladder, level advance and winning, a 20 000-tick
determinism soak with invariants, drawing, and the arcade wiring
(`G l`, dig bits, status JSON). `tests/test_arcade.c`: slots, every message form and its
scripted player that finishes the whole dungeon. `tests/test_centipede.c`:
mushroom packing, the drop-and-reverse rule at mushrooms and walls, the
player-zone bounce, poison dives, player clamping, mushroom damage, chain
splits and head/body scoring, spider/flea/scorpion behaviour and scoring,
death, game over and restart, level clear with mushroom restore and the
extra life, a 30 000-tick determinism soak with invariants, a scripted
gunner that reaches level 4, drawing, and the arcade wiring (`G e`, status
JSON, second-phone held buttons). `tests/test_arcade.c`: slots, every message form and its
rejects (including `K …` and `G t` / `G s`), tick timing and catch-up, the
one-shot serve, Pong two players (second phone takes the right paddle from
the computer mid-game, moves it, and the computer takes it back when it
leaves), the key queue feeding one press a tick in order, input routing for
Breakout and Snake from the second phone alone, status JSON for the games, both timeouts, and the canvas (full first flush, change-only flushes,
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
