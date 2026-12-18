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

The compact world owns WaterLine. Coral, Clam, bubble and spawner ownership
is deferred to A1.4 and A1.5. The builder and wet jumps consume the source
Create draws for the deferred bubbles.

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
port consumes the five RNG draws per microbubble Create.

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

## Bank lifetime

The Amiga loads `Downwell.aquiferpatterns`, `Downwell.aquifer` and
`Downwell.aquiferplanes` at entry to 3-1. The CPU pack includes tile 72,
rock debris and the shared objects and effects reachable in the shaft,
plus the F and Q glyphs for `AQUIFER-1`. Tile 72, the normal surface and
blue splash frames carry a companion coverage record. The gameplay
renderer combines this with the two base planes to select palette pen 6,
the shader's `colorS`. BPL5 follows the PF1 ring and horizontal scroll.
The entry and exit masks cover the picture using BPL6 on PF2. The clear
room border continues to use its two-plane art.

The old room retires before the builder pack is replaced. Aquifer patterns,
CPU art and DMA planes stay resident through the clears for 3-2 and 3-3.
The 3-3 clear reuses the clear-screen storage to show `LIMBO-1`.
