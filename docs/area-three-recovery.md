# Aquifer generation and area assets

`python3 tools/export-area-two-patterns.py --area 3` reads the pinned Steam
`data.win` through the UTMT 0.9.2.0 export. The ignored JSON records the
Windows input hash, bytecode and exporter versions, the UTMT manifest and
each assembly hash, and the script, code and string resource IDs. The DWBP
v5 pack contains both normalized rows and the original CR/LF and tabs.
The installer extracts those same strings from CODE/STRG. Neither runtime
needs UTMT or the generated JSON.

| Family ID | Script | Literals | Row width |
| --- | --- | ---: | ---: |
| 12 | `scrStartPat4Splash` | 1 | 9 |
| 13 | `scrStartPat4` | 4 | 9 |
| 14 | `scrLevelPat4` | 15 | 9 or 10 |
| 15 | `scrAquiferFiller` | 12 | 9 |
| 16 | `scrEndPat4` | 4 | 9 |
| 17 | `scrRightPat4` | 7 | 19 |
| 18 | `scrShopPat4` | 2 | 19 |

The 45 patterns have 656 normalized rows and 7,125 cells. The two start
scripts carry a trailing CR/LF/tab, so the literal interpreter publishes an
extra row boundary there. Normalized widths are useful for auditing but do
not determine the VM cursor or pillar position.

## Selection and creation

`scrLevelPat4` sets `extraColumn=4` and `levelLength=5+level` in normal
mode or `4+level` in hard. Only 3-1 starts at `genCount=-10` and uses the
splash pattern. The other starts begin at `-1`. Setup draws `choose(2)`
and `choose(0,1,1,1)`; `scrBuilderCreation` discards the latter's left-room
count. Pug membership still rolls the first right-room depth before setting
it to zero. Subsequent depths reject values within two segments of earlier
rooms, with the source retry cap. Once a room is chosen, shop selection
precedes layout selection. Shops face right; reward rooms retry duplicates
before the draw for mirroring.

`scrBuilder` tests `buildFiller` with GameMaker's numeric boolean conversion.
Signed `-1` is false in this runner. A main pattern sets the flag to 1.
Normal schedules one filler and hard schedules two, without incrementing
`genCount` or replacing the last main index. A side room takes precedence
over a filler at its depth. Main patterns reject the immediately previous
index. The singleton splash still executes `irandom(0)`. Positive
`genCount` appends `extraColumn+1` pillar rows, including after fillers and
the end pattern.

`rmMain` (11) places walls (60), the builder (65), player (35),
`objDitherAbove` (61) and `startTimeField` (371). The player creates the
depth controller, camera and entry dither. The Aquifer literals place these
families through `builderAquifer` and the common `scrBuilder` switch.

| Symbols or entry path | Objects and synchronous creation |
| --- | --- |
| `1`, `2`, `{`, `}`, newline and extra columns | Wall (60), including the probability draw for `2` and side-room masks 594/595 |
| `B`, `3`, `-` | Box (92) and thin platform (93). Area 3 boxes draw the gem chance and then clear it, bypassing the gem-frame choice |
| `@`, `O`, `_`, `v` | Gem chunk (293) or gun module (109), time field (82), side camera locker (62) and void ambience (376) |
| `$`, backslash | Shop (277) and sign (285). Shop Create places its table, glass cases, invisible wall, keeper, rising text and cased items |
| `=` | Exit line (306), which creates `goalTimeField`, then the clear flow and the next room |
| `A`, `T`, backtick | Coral (298), normal-only Clam (288), and four microbubbles (381). The builder consumes each coral's frame draw, the Clam singleton and type draws, and each bubble's position and synchronous Create draws |
| `~`, or builder Create in 3-2/3-3 | WaterLine (95). The 3-1 literal uses x=160 at its row; the other starts use (160,0) |
| First non-start segment | Spawner (78). Its Create calls `spawnerInit`, selecting `spawnerSet4` or `hardSet4`. They set up channels without drawing RNG |
| `G`, `J` | No creation in the Aquifer's area or common dispatch |
| `S`, `>` | GateSwitch and shooter branches with zero placements. Neither is authored in a room, appears in the Aquifer spawner tables or has another `instance_create` call in the export |

The compact world owns WaterLine, coral, Clam, bubbles and the depth spawner.

### Depth spawner and turtles

The first ordinary builder segment creates Spawner (78) at `(x−100,y)`
before pattern selection. The legacy `objSpawner` (344) has no room
placement or creation call in the export. The VM's other immediate 344
references are sprite and sound IDs. The compact scheduler runs the tables
in `spawnerSet4` and `hardSet4`, including repeated object entries,
the 3-2 normal squid channel's zero-attempt roll, and hard's separate refill
interval of 128 in 3-1 and 112 in 3-2 and 3-3.
[Scheduler order and placement](spawner-source-contract.md)

Turtle (129), Red Jelly (130) and Squid (132) inherit from subparentEnemy
(83), as does Mohawk (128) through subparentGas (127). The bubble
objects (380 and 381) have no parent. The 20-enemy cap therefore counts
active enemies and excludes all bubbles. A mask of -1 from a child leaves
the Spawner using its own sprite 702 for the probe. Turtle and Red Jelly
publish 335 and Mohawk publishes 338. The scheduler tests walls, active
enemies and the depth-100 patch layer in source order, with solid compact
walls covering the source wall patches. On a successful placement, the
admitted child executes Create synchronously and waits for the player's next
region activation to reach its mask. Bubbles on that pending list neither
age nor animate and are excluded from the active microbubble census.
Squid also probes with sprite 702 and publishes sprite 324 on Create.
All four enemy families and both bubble channels have compact room owners.

Turtle Create snaps to the 16-pixel grid through subparentEnemy, chooses one
of six frames, draws a swim speed in [0.5, 1) and chooses its horizontal
direction. Step uses persistent mask 335 and the wall collision script,
with 0.95 horizontal and 0.9 vertical damping, wall reflection and a
horizontal push on animation frame 3. A shell impact consumes the bullet,
creates spark 112, chooses sound 30 or 31, and latches the hit. The following
unstopped Step sets downward velocity to 1 and arms Alarm 0 for five
steps. Contact compares private `yy` with frame-start `ply+2`: a stomp
deals 100 to the 50-HP turtle, while the other contact calls typical damage
with impulses (3, 2). Death runs in the next ordinary Step, with blood,
smoke, flash, four gems, corpse 337 and sound 123 on `waterEnemy`. Time
stop holds motion and animation, with the source's conditional alarm hold
and continued death check. End Step retires turtles more than 64 pixels
above or 640 pixels below the view top. Turtle art uses red, white and black
from the Aquifer palette.

### Red Jelly, Jellofish and Mohawk

`scrInitialize` calls `scrGlobalStuff`, which writes `easter=1` on
controller Create and ResetPlayer. Room transitions retain it. The camera's
Collision with sideCamLocker writes zero even when the camera is already
locked. The only other write is Red Jelly Create. It finishes the ordinary
animation, speed, direction and damping draws, changes 1 to 2, creates
Jellofish (131), then destroys itself. The spawner deactivates the original
child it got back. The Jellofish starts active at x=240 and retains the
snapped Y. Its Step observes the ordinary phase cutoff for births. With a
value of zero or two, the Red Jelly stays on the normal pending list.

The spawner probes Red Jelly placement with serialized mask 335. Its
Create replaces that mask with 343; Jellofish sets 345. Those masks survive
hit art and use the current X and Y scales. A Red Jelly uses random damping,
turns at animation frame 6 after frame 1 rearms its kick, and flips downward
when it rises eight pixels above the view. Jellofish re-aims at the enemy
target on the first update of animation frame 0 and decays from a two-pixel
kick. Its hit stops the kick. The Red Jelly hit damps both velocities
again. Each uses its own five-step hit alarm, holds motion and the
applicable alarm under time stop, and retains death and out-of-view checks.
Both award six gems and issue their own hit and death cues. Red Jelly
calls typical damage after the stomp script, so the same contact can hurt
the player and kill the jelly.

Mohawk (128) uses mask 338 for both placement and its live contacts. Its
Create counts the newborn in `instance_number(subparentGas)` and destroys
it above eight, then completes the velocity and overwritten heading draws.
The Create check counts active gas registrations only. Alarm 2 changes
rotation and reschedules from a 30–180 draw, with the ordinary truncating
alarm setter. It sets the heading to 90 below the player. Ordinary Step
rotates below the player and steers toward the enemy target above, using
the written wall reflection expressions and a 32-pixel vertical margin
for integration. A hit changes heading from bullet direction and the
player's side. Mohawks damage on player contact and deflect each other
outside stopped time. Death emits four moving particles, a flash and ten
gems. Its End Step uses the standard view retirement.

The Mohawk's Draw sets the sprite and X scale from nine direction intervals.
The interval from 359 degrees through the wrap retains the last pose.
The bank includes those directional sprites and the white shaderHit
variants. Red Jelly has both vertical facings, and Jellofish uses PF1's
blue accent for its source blue pixels.

### Squid and ink

Squid (132) snaps to the 16-pixel grid and draws `irandom(image_number)`
from the six-frame normal sprite. Alarm 2 runs every two steps and starts
emitting once the Squid turns to descend. Ordinary Step
kicks upward at rounded animation frame 4, with a latch until the frame
changes. A Squid above view top minus eight flips vertically, clears its
velocity and arms Alarm 1 for five steps. Alarm 1 starts its downward
velocity and faster animation and emits the vertical flash (119).
Descending kicks keep that velocity. Each kick emits a microbubble and
sets the gain on its swim cue from the source's view-distance expression.
Ascending Animation End resets the image and pauses the swim rate until
vertical speed recovers. The descending Step retires below view bottom
plus 160; End Step uses the standard `scrOutofview` bounds.

Bullets latch a five-step hit flash and preserve normal mask 324. Player
contact uses `typStompable` and the private `yy`, including when flipped.
Time-stop holds Step motion and animation, with `alarmStop(2)` compensating
positive alarms outside a field. Death still runs while stopped, spawns
corpse 326 and ten gems, and emits four ink children after the corpse.
The VM draws each death child's speed before its direction and runs the
child's two Create draws synchronously.

Ink (133) has an empty player Collision event. It uses scaled mask 598 for
`TimeStopBound`, drifts in its creation direction with 0.95 speed decay
and retires on the eighth frame's Animation End. Alarm births can Step that
update, while death births wait for the next Step cutoff. The Amiga uses
eleven nearest-sampled draw sizes of sprite 88 around its original anchor.
The mask query retains the separately drawn scale. The Aquifer bank contains
both Squid facings, hit sprites, the corpse, ink sizes and the vertical flash.

### Water contact

`WaterLine` uses sprite 720's inclusive rectangle, x=-8…472 and
y=surface−9…surface+29976. The player tests mask 31 at its private position
after gravity and before movement. Entry finds the first dry height above
the player, emits 24 splash particles there, then clamps downward speed to
0.5. Exit emits its splash at the current height. Gravity uses the prior wet
state. The new state controls the current movement, jumps and sound scripts.
Free currency applies water drag from a point query at its published position.
Corpses use their existing area-3 movement branch. The admitted projectile
events have no water contact branch and use the run's wet state for sound.

### Oxygen

`scrPlayerInit` starts Alarm 8 at 60 steps and Alarm 9 at 13 in normal mode
or 7 in hard. Alarm 8 creates four microbubbles per breath cycle, five steps
apart. Its fourth event requests sound 306 above
40 oxygen, or 310 at 40 and below. Above 40 the next cycle starts after
120 steps and the pitch draw follows the sound request. At 21–40 it starts
after 60, and at 20 and below it starts after 40 with pitch 1.2. The compact
port creates each microbubble with the five source RNG draws.

Alarm 9 restores air to 100 on its first dry expiry. Underwater it subtracts
one when time-stop and damage immunity allow it. The existing Begin Step
time-stop floor is 10. At zero or below, drowning takes one HP, starts the
damage slowdown and 240-step immunity, and applies `scrFjump(0, 0.5)`.
The ordinary health publication and death sequence take over on zero HP.
`gainOxygen` clamps at 100 and resets the depletion and breath alarms to
30 and 5. Seven visible ring Draws use the white refill sprite.

The player-relative ring uses sprites 725 and 726. The view-relative
readout uses sprite 722 and font 2. Normal's warning animates below 40
(faster below 20), and hard's animates below 100. The ring and readout
preserve the blue source pixels on PF1's third plane. The converter crops
the damage spark (114) around its original anchor and the renderer fills
the opaque backing of its first two frames. Oxygen and drowning art use
the CPU pack.

### Coral, breakables and bubbles

Coral (298) chooses one of five frames with `irandom(4)`. It has a fixed
sprite-547 rectangle and calls `scrTypicalDamage(1, 0, 2)`. A hit keeps
horizontal velocity and applies the two-pixel upward jump, shake and
ordinary damage effects. `objWall_n` uses material `foliage` with Aquifer
tile 72. The gem chunk still uses `rock`. Boxes keep `breakable` and sounds
171–174. Their gem roll is consumed before it is overwritten, and their
destruction creates the area-3 rock debris (115).

`T` spawns Clam (288) only in normal mode. Its Create selects one of four
normal/hit sprite pairs (539–546), preserves the normal rectangle while
flashing, and mirrors at x > 240. Clam starts at 30 HP. A player collision
sets it to zero from either side and uses the style-dependent bounce.
Projectile hits set the hit latch and the ordinary Step handles the flash
and rupture. Rupture creates three microbubbles, the smoke and flash
effects, the two-gem reward, and two or three refill bubbles. The refill
count always draws `choose(2,2,3)` and draws again below 50 oxygen. Below
30 it then forces three. All child Creates consume RNG synchronously.

`airBubbleS` (380) rises, finds a playable position if born in a wall,
and becomes collectible after ten steps. Its pickup radius ranges from
8 to 16 pixels with oxygen. Collection adds 10 via `gainOxygen`, plays
the pickup effect and schedules the next breathing interval at the new
oxygen level. Small bubbles push apart on contact, with the younger
bubble moving right at equal x. `airBubbleMicro` (381) is decorative and
its self-collision event is empty. It drifts under time-stop, expires at
the top of the view, and uses the source's one-in-three retirement while
its population exceeds 48. Both check WaterLine bounds. Backticks create
four microbubbles each, and wet jumps and breathing produce the same
actor through their own Create calls.

Standalone Bottle (290), bubbleDome (291), airPocket (362) and airBubble
(364) have no authored room instances or reachable Aquifer Create call.
Bottle-shaped Clams use object 288. The boss builder can create airTank
(368), and the area-4 builder can create WaterLineBottom (96).

## Shops and reward rooms

The two shop literals place the camera locker and doorway field before
the counter. Reward literals mirror the doorway, field, locker and reward
together. The `@` selector chooses a Gem Chunk or gun module on the first
roll and alternates thereafter, with the source's low-health reroll and
Arm Spin override. The field stops the oxygen drain while the player is
inside it. Both shop and reward rooms lie within the WaterLine mask, so
returning to the shaft keeps the player wet. The oxygen number is hidden
while the shop holds control and returns when control is released.

Shopkeeper (280) adds sprite 725 frame 0 at `(x,y−6)` after drawing
itself. The Aquifer already banks this blue mask for the player's oxygen
ring. The keeper uses its current sprite rectangle for contact with the
player's mask 31, including thanks, goodbye and confused frames. Its
Collision event adds one oxygen per overlapping update below 100 and
caps the result at 100. It leaves the breath and depletion alarms and
the refill flash alone. Keeper Step halves the animation rate in area 3.

## Bank lifetime

The Amiga loads `Downwell.aquiferpatterns`, `Downwell.aquifer` and
`Downwell.aquiferplanes` at entry to 3-1. The CPU pack includes tile 72,
rock debris, coral, Clams, bubbles, the shared art used in the shaft and
the F and Q glyphs for `AQUIFER-1`. Frames that use blue carry a companion
coverage record. The gameplay renderer combines this with the two base
planes to select palette pen 6, the shader's `colorS`. BPL5 follows the
PF1 ring and horizontal scroll.
The entry and exit masks cover the picture using BPL6 on PF2. The clear
room border continues to use its two-plane art.

The old room retires before the builder pack is replaced. Aquifer patterns,
CPU art and DMA planes stay resident through the clears for 3-2 and 3-3.
Room retirement clears the water contact and oxygen HUD along with the
terrain, spawner and enemies. The 3-3 clear releases the Aquifer CPU art and
DMA planes on entry. After the final choice, Result Alarm 1 advances the
stage to 4-1. The port releases the pattern and audio banks, saves the run
records and reuses the clear-screen storage to show `LIMBO-1`.
