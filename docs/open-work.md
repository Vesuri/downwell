# Remaining work

This is the single work queue for the Downwell port. Keep only unfinished work
here; remove items when completed. Completed changes belong in the git log.
Linked technical documents explain source behavior and implementation constraints,
not separate priority queues.

Both SDL and Amiga must behave like the original Windows Steam game. VM assembly,
serialized resources and original-runner evidence are the authority; port-to-port
agreement alone is insufficient. Let gameplay run slower on PAL; do not add
60 Hz catch-up.

**Target machine (set 2026-11-21, replacing the A500):** an Amiga 1200
with 4 MB Fast RAM (68EC020 at 14 MHz, AGA, 2 MB Chip, 4 MB Fast;
`MACHINE=a1200-4m`, the gates' default). The unexpanded A1200 was the
first choice the same day, but the game needs about 3.4 MB. The game is
built for the 68020 (`AMIGA_CPU=68020`, since 2026-11-24; AmigaStart.c stays
68000 code and refuses a 68000 or 68010). The game must start on any Amiga
with a 68020 or later, enough Chip memory for its DMA data and enough public
memory (Chip or Fast) for everything else, and refuse with a clear message
otherwise.

## Priority and scope

The next goal is a **world 3 vertical slice** in the normal Amiga executable.
Play from boot through the Caverns, Catacombs and Aquifer in normal and hard
mode. After the 3-3 clear and upgrade choice, show the `LIMBO-1` end-of-slice
screen. Use [release 0.5](release.md#05) as the baseline for worlds 1 and 2.
Work through gameplay and visuals (A1), sound effects (A2), performance parity
with world 1 for worlds 2 and 3 (A3), then verify a release candidate (A4).
Music, Limbo gameplay and the rest of the game stay parked.

Keep the stripped executable limited to code reachable in worlds 1–3. Fit
code, state and assets on the target using the scene and area dependencies
in section 7. Keep later-world code available to owner builds and host tests.
Sections 3 and 5–8 apply where they touch the slice. Sections 1, 2 and 4 are
parked.

## W. World 3 vertical slice on the Amiga

The Aquifer is area 3. In the pinned Steam VM, `scrBuilderCreation` calls
`scrLevelPat4` and `scrBuilder` dispatches its symbols to `builderAquifer`.
`spawnerInit` selects `spawnerSet4` and `hardSet4` for this area and the tables
numbered 3 for Limbo. The Aquifer tables admit `enmMohawkmon` (128), `enmTurtle`
(129), `enmRedJelly` (130), `enmSquid` (132) and the two bubble families
(380–381). Trace their child objects and conditional replacements as part of
admitting each family.
[Aquifer generation and area assets](area-three-recovery.md)

### How to work W

- **Bar:** behaviour matches the original game (VM assembly, serialized
  resources and the source audits in `docs/`), checked by deterministic
  input-only routes and native state or pixel checks. The existing compact
  Amiga implementations (`GameplayWorld`, `ShopWorld`, `RunSession` and
  friends) are acceptable for this slice. Use original-runner evidence to
  resolve ambiguities and keep the SDL build compiling with its tests passing.
- **Visible.** Close each gameplay item with a natural input route in the
  normal Amiga build. Record the seed, input, flags and native check in the
  commit. Use the host route search and ownership comparison to build tapes.
  `COLLISION_OWNER=1` supplies the owned Amiga reference. Replay the same
  inputs on the normal build with `tools/verify-world-one-native.py` and use
  `DOWNWELL_DENSE_CHECK=from,to` to check a window tick by tick.
- **One item at a time,** in the listed order unless a dependency forces
  otherwise. Attach newly discovered prerequisites to the item that needs them.
- **Guard worlds 1 and 2.** Keep the ownership, sound, front-end and native
  route checks passing for both shipped worlds. Compare the 0.5 route
  witnesses through the final 2-3 upgrade, then update the endpoint witness
  to verify entry to 3-1. Keep world 3 loads and actor dispatch out of the
  earlier gameplay loops. Re-run the affected earlier-world census when
  changing shared gameplay or presentation code. [Catacomb routes](natural-route-verification.md#catacomb-routes)
- **Performance during A1 and A2.** Keep normal startup, target memory fit and
  the 164-field `quiet-fall` witness passing. Record substantial new costs for
  A3 and apply section 5's 20 ms gameplay target when profiling the integrated
  slice.
- **Restructuring** must preserve behaviour and pass the existing gates.
  Put native verifier code in the relevant `DownwellAmiga*Verify.inc` fragment.

### A2. Sound effects

Preserve sound request order and its RNG effects while implementing A1.
Audit live Aquifer VM sound calls and update the source reachability inventory,
including its area 3/4 spawner labels. Admit water entry/exit (307 and 1),
breathing and low oxygen (306 and 310), water footsteps (313–314), bubble,
clam, enemy, and shop/side-room effects. Preserve pitch, gain, overlap tags,
priorities, RNG, breath alarms and voice stops at water and time-stop
transitions. Verify the Aquifer-specific clear sound selection. The 0.5 run
bank is 474,926 bytes against a 476,160-byte resident budget. Measure actual
overlap and choose area-specific residency if needed, retaining shared samples
and earlier-world audio quality. Close with matching build and installer bank
bytes, expected sound IDs and Paula voice starts on both Aquifer routes, and
passing prior-world sound routes. [Amiga sound effects](amiga-audio.md)

### A3. Performance parity with world 1, then memory

Worlds 2 and 3 run slower on the target than world 1. A3 brings both to
world 1's level in normal and hard mode, one measured owner at a time. It
then measures memory and handoffs for the release. World 1 itself still
misses section 5's 20 ms target. Parity is measured against world 1 as it
is today, and world 1's own remaining owners stay in section 5.

**Parity bar.** Build `FPSCOUNT=1 CENSUS=1 CENSUS_PARTS=1 COLLISION_OWNER=0
STRIP=0` and replay `world-three` and `world-three-hard` with the census
([recipe](amiga-profiling.md#all-three-worlds-on-one-tape-a3)).
`tools/amiga-census-parity.py` compares worlds 2 and 3 with world 1 on the
same tape. Parity holds when every check below passes in both modes:

- gameplay mean, median and worst update no higher than world 1's;
- share of gameplay updates within 20 ms no lower than world 1's;
- side-room camera mean no higher than world 1's;
- each level re-entry no slower than world 1's slowest;
- each area entry no slower than the 1-1 entry.

Baseline at `51e18196` (19.12.2026,
[evidence](amiga-frame-cost.md#worlds-2-and-3-against-world-1-a3)):

| Measure | Normal 1 | Normal 2 | Normal 3 | Hard 1 | Hard 2 | Hard 3 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Gameplay mean / median ms | 35.7 / 34.2 | 39.5 / 38.1 | 88.4 / 87.3 | 33.7 / 32.5 | 57.0 / 54.9 | 76.0 / 73.8 |
| Within 20 ms | 9% | 7% | 0% | 19% | 0% | 0% |
| Worst ms | 130.8 | 131.3 | 299.6 | 141.5 | 217.2 | 216.5 |
| Side-room camera mean ms | 44.9 | 44.9 | 101.4 | 40.7 | 76.5 | 103.3 |
| Level re-entry ms | 632–664 | 976–984 | 1,179–1,180 | 644–652 | 992–994 | 1,173–1,186 |
| Area entry ms | 805 (1-1) | 1,395 | 1,644 | 805 (1-1) | 1,415 | 1,773 |

**Rules.**

- Section 5's working rules apply: state the removed work and the expected
  saving in the commit; compare the same deterministic workload, worst
  update included; keep a replaced path only as a `REFERENCE_*` oracle; two
  rejected attempts end a step.
- Section 5's 1 ms and 3 ms owner limits are counted in world 2 and 3
  updates.
- Accept a step when the stage it targets falls in its world and world 1,
  on the same replays, stays within section 5's tolerances.
- The census replays check the route witnesses. Keep the 164-field quiet
  fall and target memory fit.
- Iterate on a single-world change with a `START_AREA=2` or `3` build;
  accept it on the census replays.
- Both tapes carry Laser Sight (the hard tape from the Caverns, the normal
  one in world 3). Its cost counts toward parity.

The savings expected below add up to about 8 ms in normal world 2 and
18 ms in hard world 2, which is enough there. World 3 gains about
35–50 ms, against a gap of 53 ms in normal and 42 ms in hard; A3.9 covers
the rest.

1. **A3.1 Fill the Catacomb gas puffs as spans (world 2).**
   - Today, the gas fliers (objects 122 and 123) draw each puff and their
     own body as filled circles, twice (outline pen, then fill pen). The
     draw list emits one `gameplayCircleMarker` per circle, and
     `AmigaGameplayActors::draw` drains the blitter, then fills each circle
     row by row: one `amigaRendererFillRect` call per row, through its byte
     loop with a blue-plane test per byte. Normal 2-2 and 2-3 updates make
     125–143 calls (7.1 and 8.1 ms), hard 2-1 makes 244 (13.3 ms). The
     world-two tape draws 24 circles per frame where any are on screen,
     of radius 3 pixels on average and 8 at most.
   - Change: precompute each sixteenth-radius's row spans (the radius is
     at most 8 pixels), and write a circle's rows into the planes with word
     masks in one call. Drain the blitter once for all circles in a run of
     markers, and damage their rows once.
   - Expected saving: 6–7 ms per normal world-2 update, 11–12 ms per hard.
   - Verify: the published PF1 bytes match the current path at Catacomb
     checkpoints (C3's method), with gas fliers on screen.
2. **A3.2 Draw three-plane BOBs on the blitter (world 3).**
   - Today, with the blue plane, `drawsBluePlane` switches off the masked
     blitter in `AmigaRenderer.c` and the prepared frames of sprites with a
     blue accent, so the CPU composes every Aquifer BOB. The BOB stage
     averages 37.1 ms, against 6.0 in world 1 (21.6 against 4.9 in hard
     mode). Traced updates take 23–41 ms, and the side-room camera update
     22470 takes 54 ms.
   - Two further costs on top of that: blue-accent sprites draw a second
     time for the blue frame (`amigaRendererDrawAssetPen`, 5–9 ms), and
     flipped frames without a pre-flipped `62000+` record go pixel by
     pixel (`setPixel`, 6.1 ms at 22470).
   - Change: give the masked blit a third plane, sourced from the blue
     frame, or a mask-only clear for sprites without blue. Let blue-accent
     sprites take the prepared and blitter paths. Pre-flip the Aquifer's
     flipped frames at installation.
   - Expected saving: 20–28 ms per update.
   - Verify: the Aquifer DMA banks against the converter, Chip and Fast fit
     at the 3-1 overlap, and the BOB pixel oracle on Aquifer frames.
3. **A3.3 Use the blitter for the third plane in effects, fields and fills
   (world 3).**
   - Today, `AmigaEffectSurface::publish` only blits two-plane displays,
     so the Aquifer publishes effect words on the CPU (`publishWord`). The
     effect stage averages 3.5 ms, against 0.6 (5.5 against 0.7 in hard
     mode), and reaches 10.8 ms at 22470.
   - The time-stop field draws its blue plane word by word
     (`amigaFieldWords`, 15.3 ms at 25332).
   - Game-ring rectangles are filled byte by byte. The damage spark's
     opaque 320×568 backing in water makes world 3's worst updates: 68.7 ms
     at 25332 and 68.5 ms at hard 21331.
   - Change: clear the blue plane by blitter in the effect publish, give
     the field's blue plane the prepared field path, and fill game-ring
     rectangles by blitter in every plane.
   - Expected saving: about 3 ms per update, and about 65 ms off each spark
     update.
4. **A3.4 Let the row restore overlap composition with Laser Sight shown
   (worlds 2 and 3).**
   - Today, while a ray or field is visible, the row restore is not queued
     before composition, so `syncGameRows` restores and drains afterwards.
     That costs 7.4–10.6 ms in world 3 (3–5 ms of it waiting for the
     blitter) and 2.6–2.9 ms in hard world 2, against an overlapped 1.3 ms
     in world 1.
   - The sight's trace costs 3.6–3.8 ms of collection per update and its
     line 1.6–2.4 ms.
   - Change: queue the restore with a ray as without one, holding back
     only the rows the ray prepare reads. Reuse the trace's terrain walk
     while its origin and the cells it crosses are unchanged, and still
     test actors every update. This takes over W3.14's Laser Sight part.
   - Expected saving: 6–9 ms per world-3 update and 3–4 ms per hard
     world-2 update.
5. **A3.5 Extend the terrain batch to three planes (world 3).**
   - Today, `AmigaTerrainPainter::paint` switches the terrain batch off with
     the blue plane, so new rows paint tile by tile through
     `amigaRendererDrawAsset`. Scroll averages 1.64 ms, against 0.76 (2.15
     against 0.67 in hard mode). Row-painting updates spend 4.9–12.9 ms in
     `drawMainWorldSpan`.
   - Change: extend the batch and its blitter flush to the third plane.
   - Expected saving: about 1 ms per update, plus the row-painting spikes.
6. **A3.6 Prepare the Catacomb and Aquifer initial terrain (handoffs).**
   - Today, world 1 starts every level from the host-composed initial
     raster (`AmigaInitialTerrain`, the `TINI` table: area 1's room 11).
     Worlds 2 and 3 paint theirs during the handoff: 347 ms of world 2's
     890 ms re-entry, and 573–574 ms of world 3's re-entry and entry (paint
     260, three-plane transfer 152, ring clear waiting 138).
   - Change: compose each area's start rooms at installation, with wall
     tile, scenery and the third plane, in the retained raster's layout,
     and borrow them as area 1 does. Where pieces vary per level, compose
     the invariant rows and paint only the rest.
   - Expected saving: about 300 ms off each world-2 handoff and about
     500 ms off each world-3 handoff.
   - Verify: the converter generates and audits the tables like the other
     banks. Account for their Fast residency per area.
7. **A3.7 Draw Catacomb scenery through the batch (world 2).**
   - Today, `drawCatacombScenery` draws each decoration through
     `amigaRendererDrawAsset`: 34.6 ms of hard update 11308 (167 ms traced,
     its scroll stage saturated), beside the batch flush waiting for the
     blitter (11.9 ms) and the raster transfer (12.1 ms). Scroll averages
     1.42 ms against 0.76 (3.95 against 0.67 in hard mode).
   - Constraint: the sparse repaint is closed after C3's two rejections.
     Keep the bounding-span repair and cut the cost per decoration instead.
   - Change: emit scenery into the terrain batch or as prepared rows.
   - Expected saving: 25–30 ms at 11308, and 1–3 ms of the hard scroll
     mean.
8. **A3.8 Speed up the Aquifer's simulation (world 3).**
   - Today, the step averages 21.9 ms, against 15.2 (23.0 against 14.0 in
     hard mode):
     - `stepAquiferBubbles`: 4.5–6.0 ms on typical updates and 12.2 ms at
       25332, nearly all in each bubble's `solidMeetingQ16` box query;
     - `AquiferInk::step`: 2.6–9.4 ms, mostly `FixedTrig::lengthdir`;
     - the turtles' swim: 1.2–2.4 ms;
     - the ink animation: 1.3–4.2 ms.
   - Change: answer a bubble's meeting from the solid grid for the cells
     its box enters. Take the ink's direction vector from its setters where
     the VM keeps the direction between them. Keep RNG draws and event
     order.
   - Expected saving: 4–8 ms per update.
   - Verify: the Aquifer witnesses, whose focus windows include bubbles,
     ink and turtles.
9. **A3.9 Take the remaining gameplay owners.**
   - Re-census after A3.1–A3.8, then take the remaining owners in census
     order until the gameplay checks pass. Trace any update still above
     world 1's worst.
   - Known now:
     - the world-3 ammo gauge redraw (`redrawAmmo` 38.1 ms at 25332 and
       29.7 ms at hard 21331, of which `amigaRendererApplyHudColumns`
       12.7 ms);
     - the side-room camera updates (101 ms mean against 45);
     - smoke composition (6.0 ms at 19570);
     - the world-2 step (jumpy-skull meetings 2.2 ms, fliers 1.6 ms), if
       world 2 still misses.
10. **A3.10 Shorten the remaining handoff work.**
    - Trace the handoffs again after A3.5 and A3.6.
    - Known now: the 2-3 to 3-1 entry prepares a cold actor-frame table
      (233 ms) and validates the plane bank (70 ms). 1-3 to 2-1 does the
      same kinds of work after C3's saving.
    - Each re-entry also reloads a bank (68 ms), as world 1's does.
    - Change: remove the work that world 1's 1-1 entry does not do, until
      the handoff checks pass.
11. **A3.11 Run the parity census, then measure memory.**
    - Re-run both census replays. Every parity check must pass, world 1
      must stay within section 5's tolerances of the baseline, and the
      quiet fall must stay at 164 fields.
    - Then measure, in the stripped build: peak Chip, public and stack use
      at the 2-3 to 3-1 overlap; same-bank re-entry; and the return to an
      earlier run after death.
    - Record the parity tables in the frame-cost audit. Report any gameplay
      still over 20 ms in the release notes.
    - [Profiling procedure](amiga-profiling.md#per-update-work-census) ·
      [Memory budget](amiga-memory.md#target-budget)

### A4. Release candidate

Build the stripped package from a clean source snapshot. Audit that the
installer converter generates every required Aquifer and shared data file
byte for byte against the development build. Exercise fresh installation,
an upgrade from a genuine 0.5 drawer with staged regeneration, save and icon
preservation, reuse, replacement, removal and rejection of invalid input with
the installed drawer intact. Check runtime refusal for missing or stale banks,
both Workbench and Shell starts, and boot-to-`LIMBO-1` from the installed layout
on the target. Confirm the independently extracted archive contains only the
allowlisted port files. Document measured installation space and known
performance limits. [Release checks](release.md)

## 1. Source-exact registered owners (parked)

The 18-task plan (1.01–1.18) to run the registered, source-exact owners in
both the SDL and Amiga executables, with one source ID allocator, ordered
dispatch, mixed phase and painter publication, and a natural skeleton
encounter on them. The world slices do not need it: their bar accepts the
compact Amiga implementations (How to work W). Its full text, with each
task's scope, dependencies and done-when, is in `docs/open-work.md` at
`b4dcd107`; take it up again only for SDL parity or source-exact
ownership. The 1.01 collision-enabled candidate
(`scene_collision_candidate.mk`, 927 fields for the 164-update fall) is
recorded in the [frame-cost audit](amiga-frame-cost.md).

- 1.01 Install a production encounter session
- 1.02 Complete the source creation stream and persistent ownership
- 1.03 Finish a naturally encountered Shop end-to-end
- 1.04 Admit the real spawner and its children
- 1.05 Publish terrain and actor identity to live queries
- 1.06 Replace projectile approximations at their live setters
- 1.07 Install the single ordered encounter dispatch boundary
- 1.08 Finish mixed phase and painter publication
- 1.09 Connect time-stop, fields and shards
- 1.10 Connect actual player damage and knockback
- 1.11 Complete natural destruction and reward creation
- 1.12 Finish blood, corpse, blast and flash lifecycles
- 1.13 Connect death bookkeeping, first-land and controller HUD
- 1.14 Complete Result handoff and Retry
- 1.15 Enable the registered skeleton and bone route
- 1.16 Add and run end-to-end encounter verification
- 1.17 Close original-runner evidence gaps
- 1.18 Validate the integrated workload and memory on the target

## 2. Music (WM, deferred)

Recompose the Ogg Vorbis songs as tracker modules, including the area music,
`bgmOverworld` (193), the shop radio and the void-room ambience variant
`bgmSecret` (200). The slice preserves the music calls and state, including
`bgmDuck`, pause and resume around `pTimeStop`, the level-begin music start
and the BGM option. Keep the mixer able to reserve voices for a module
player later. [Amiga sound effects](amiga-audio.md)

## 3. Close original-game fidelity gaps

- Audit remaining random-choice call sites and full RNG state through creation,
  effects and rewards. Rebuild checkpoints after source-backed corrections.
- Audit remaining event ordering, fractional collisions, activation boundaries,
  time-stop/feedback, special camera modes and overlapping camera lockers.
  Finish remaining phase-aware published-view reads, including camera dirty
  setters, initial room publication and native time-effect queries; see
  [runner camera view](runner-camera-view.md).
- Replace approximate live animation where original float/sequence behavior
  changes observable frames or event timing. Cover relevant sprite/index writes;
  a legacy animation helper is not the selected GMS2 sequence path.
  For currency, integrate registered active-room membership, pending activation
  semantics and time-stop speed writes; see the currency animation audit.
  The standalone pre-Step animation pass does not close these ownership gaps.
- The native room-entry checkpoint (`nativeEntryCheckpoint` in
  `AmigaSceneRuntimeTest`) covers seeds 2, 4 and 87 only. The deleted host
  reference supplied the others, so `ENCOUNTER_SEEDS` sweeps, route seed
  99 and the `ROUTE_SWEEP` seeds 0-7 are unavailable until the builder
  can produce any seed's checkpoint natively.
- Complete side-room reward objects and omitted title/particle effects.
- Verify fractional raster positions, draw order, effect surfaces, shaders and
  alternate palettes against original-game captures.
- Verify Laser Sight's original collision-line rounding, mask behavior and GPU
  rasterization; host/native agreement alone does not establish these.
- Fill resource/manifest gaps needed by new features: masks, glyph/kerning data,
  room layers and extension dependencies. Preserve IDs and input/tool hashes;
  check decompiled code against VM instructions.

References: [behavior audit](original-behavior-audit.md),
[random choice](runner-choose.md), [activation](activation-fidelity.md),
[side cameras](side-camera-lockers.md).

## 4. Complete remaining game content

**Parked during the Aquifer slice.** The content needed through 3-3 is in W.

- Remaining areas, enemies, hazards, bosses and ending flow.
- Remaining weapons, styles, upgrades and their interactions; hard-mode rules.
- Complete shared projectile state and lifecycle before dependent upgrades:
  damage, direction, speed, range, penetration, artwork, creation RNG and
  collision order. Use it for Popping Gems, Gunpowder Blocks, Drone, Hot Casing
  and weapon-specific Laser Sight behavior rather than backend-specific rules.
- Complete blast/corpse lifecycles for Blast Module, Rocket Jump, Rest in Pieces
  and Knife and Fork; gun-module hit/reshuffle behavior for Reverse Engineering;
  companion/time-field lifecycles for Heart Balloon, Drone and Timeout; and
  Safety Jetpack input, fuel, reset and thrust.
- Complete upgrade pickup/grant/HUD effects and validate each upgrade through
  a live deterministic encounter, original-game evidence and bounded native
  execution. Inventory or offer support alone does not close an upgrade.
- Music and sound on both platforms, including Amiga conversion, mixing,
  timing and memory residency.
- Persistence, unlocks, achievements where applicable, settings and complete
  restart/continue behavior.

Implement shared behavior and connect both backends. A feature absent from both
ports does not count as parity with the original.

Reference: [upgrade IDs and source entry points](upgrade-coverage.md).

## 5. Meet the Amiga frame budget

The target: every gameplay update within 20 ms of work on the A1200 with
4 MB Fast RAM (`MACHINE=a1200-4m`). Code, BSS and CPU-side data run from
Fast. Only DMA data shares the Chip bus with display, blitter and audio
DMA, so CPU writes into Chip (row painting, HUD and plane publication) gain
far less from the faster CPU than computation does. Scene handoffs are
judged by overall transition latency and visible stalls, not a per-update
limit. The updates the original slows on purpose are transitions, not frame
cost: `fxTimeChange` (two fields per update at room speed 30, plus a 30 ms
sleep), `momentDelay` (30 for one update) and player damage (40 for 40
updates). The [frame-cost audit](amiga-frame-cost.md) holds the evidence;
its A500 sections are relative evidence only.

**World 1 at the close of W3 (4.12.2026, `31723491`).** W3 stopped short
of the target by decision (3.12.2026): the remaining owners are small, and
world 2 changes much of the code they sit in. The normal run's census
(`CENSUS=1 CENSUS_PARTS=1 CENSUS_UPDATES=8192 ROUTE=world-one
ROUTE_END_TICK=8100 bash amiga/profile.sh route`, the
[census](amiga-profiling.md#per-update-work-census) of the host route
`world-one`: boot, the garden, normal mode 1-1 to 1-3 with shops, side
rooms, time-stop and the clear and upgrade screens):

| Updates | Count | Work mean ms | Worst ms (frame) | Over 20 ms |
| --- | ---: | ---: | ---: | ---: |
| Gameplay 1-1 | 2,115 | 25.8 | 83.0 (712) | 1,363 |
| Gameplay 1-2 | 1,919 | 34.2 | 126.7 (4562) | 1,690 |
| Gameplay 1-3 | 2,243 | 34.6 | 135.5 (6778) | 2,006 |
| Side-room camera | 1,051 | 44.4 | 110.6 (6170) | 987 |
| Room speed below 60 | 347 | 41.4 | 97.6 (7279) | 328 |
| Clear and upgrade overlays | 424 | 8.7 | 145.9 (2561) | 10 |

All gameplay: 6,277 updates, mean 31.5 ms, median 31.6 ms, 19% within
20 ms. Handoffs: style select to 1-1 805 ms latency (774 ms of work), 1-1
to 1-2 651 ms, 1-2 to 1-3 632 ms. The initial fall (updates 1–164, no
input) presents in 164 fields with no missed field; quiet updates cost
5–6 ms, the row-painting updates about 11 ms. `profile.sh quiet-fall`
fails on any more than 164 fields; judge smaller changes by work cycles
from `profile.sh quiet-window` (`--work-summary`, baseline
`docs/amiga-quiet-work-baseline-a1200-4m.json`), with `quiet-state`
(`docs/amiga-quiet-states.txt`) guarding behaviour.

**Working rules**

- Before writing code, state the removed work and the expected saving from
  the profile, in the commit message.
- Compare the same deterministic workload on the target, including its worst
  update. Trace only the affected updates, starting a capture one update
  early, and re-check a surprising number with a short capture before
  quoting it. Use the shortest workload that shows the owner.
- No tuning of code under 1 ms in the updates it runs in (loop rewrites,
  types, unrolling, inline assembly, compiler flags, helper substitutions).
  Take an owner only with at least 3 ms in a budget update. Both limits
  hold until the algorithmic items are done; hand tuning of the hot spots
  is then the hand-tuning item below (approved 27.11.2026).
- Accept when the targeted cost falls, no worst update gets slower by more
  than 0.5 ms and no mean the change runs in gets worse; another update may
  rise by about 1 ms when the change saves several times that elsewhere
  (report it). Untouched updates move by up to 0.5 ms between builds.
- An accepted change is the default in its commit, with the replaced path
  kept only as a `REFERENCE_*` oracle. No experiment flags, mode numbers or
  parallel candidates in the tree.
- Two rejected attempts end an item: one row each in the audit's
  [rejected approaches](amiga-frame-cost.md#rejected-approaches) table, the
  removed code as a patch in `docs/rejected/`. Closed approaches stay closed
  (below).
- Verify with the full RNG state, instance IDs, creation and event order,
  positions and draw order on deterministic replays (`make
  verify-cross-replay`, `make verify-terrain-ownership`, `make
  test-world-one-ownership`), plus the native pixel oracles when
  presentation changes.
- Delete your own traces once their numbers are in a commit (a 100-field
  capture is about 500 MB).

**Owners left by world 1** (numbered as in W3; take them when a world-2
census shows them, after the algorithmic work there):

12. **W3.12 Gameplay owners in census order.** Where an update's time goes
    now (spray route, the first side room and 690–699):
    - `GameplayWorld::step`, 16.1 ms at spray 690–699, spread thin: the
      per-enemy step 2.0 ms (bat, snail and crawler behaviour), jelly
      steering 2.0, debris 1.2, the ranged bullet 1.1, casings 0.9, alarms
      0.9, corpses 0.8, smoke against walls 0.7, the player 0.7, steering
      contacts 0.6. Debris, jelly and corpse steps are mostly their terrain
      queries.
    - Effect composition: designed and worked through in W3.28 (closed
      3.12.2026, [evidence](amiga-frame-cost.md#effect-composition-w328));
      what is left of it is in W3.22 and W3.14.
    - Actor drawing, about 9 ms in the side room (CPU-drawn assets 5.1 ms,
      bordered glyphs 1.6 ms), the time-field overlay about 3 ms, terrain
      rows 2.4 ms, collection 1.7 ms.
    - Laser shot updates: 54-102 ms on world-one after the column scan
      (3.12.2026, [evidence](amiga-frame-cost.md#laser-column-scan-w312)),
      96 shots, the worst gameplay update (128.9 ms at 6778) and most of
      the 11 non-handoff updates over 100 ms. The rest of the shot is not
      yet traced: `ROUTE_TRACE=N` gives update N the previous update's
      input, so a single-update fire press is not captured; with
      `ROUTE_TRACE=N+1` the shot is the partial first frame and
      `--partial-frame=N` attributes only its drawing (3582: the ammo HUD
      redraw 11.0 ms, BOBs 8.6, the streak 3.7). The census puts the step
      part at 35.4 ms over the shot updates (about 15 ms otherwise). The
      bounds of the actors near the column computed once per step were
      rejected (one attempt; [rejected approaches](amiga-frame-cost.md#rejected-approaches)).
    - The ammo gauge's refill animation: about 250 world-one redraws
      while the rows animate, which the factored path refuses (it needs
      each segment's rows uniform) and the generic compositor paints at
      about 12 ms ([evidence](amiga-frame-cost.md#ammo-hud-two-digit-sides-w312)).
    - The work W1 added, to measure when its workload is profiled: Hot
      Casing against every active enemy; Heart Balloon's string climb (up to
      21 point tests, five binary64 divisions) and enemy test; the blast and
      drone steps and the unowned enemy step order's insertion pass; the
      laser's up to 96 trail BOBs; every shot's RNG draws; the
      eyefish's wall tests and the neon ball's enemy test; gem high's
      afterimages, streak block, `currencyText` and the Timer's HUD rows;
      up to 16 corpses with their `TimeStopBound` and wall queries; the 1-HP
      flicker; shop speech glyphs.
13. **W3.13 Scene handoffs,** judged by total latency through the first
    interactive frame and by visible stalls. Level transitions are done at
    576 ms of work and 624 ms latency (decided 4.12.2026: no further work,
    [evidence](amiga-frame-cost.md#retained-actor-frames-w313)). Left, not
    needed for 0.4: gameplay entry (778 ms of work, 805 ms latency on
    3.12.2026), shop re-entry, the clear and upgrade screens, results and
    Retry. Measure the last style frame and the first gameplay frame
    together (`profile.sh entry`); the remaining synchronous work includes
    the initial terrain raster and backing and HUD setup. Move immutable
    preparation out of confirmation without moving RNG draws or
    source-visible Create effects ahead of it. Level re-entry: reduce the
    mutable room-layer reset and publication (`PROBES=1 bash
    amiga/profile.sh shop`), keeping `REFERENCE_ROOM_PREPARE=1` as the
    oracle. `profile.sh transition` is stale (its probes build never
    reaches the bounded profile); trace the handoff update from the route
    instead. Relocated copy work is not eliminated work.
14. **W3.14 The other workloads,** each a separate census once the normal
    run meets its target:
    - hard mode (`ROUTE=hard-mode-death`, to its death in 1-3 and the
      results): on 1.12.2026, gameplay 6,582 updates at a mean of 37.3 ms
      (5,770 over 20 ms), the side-room camera 1,090 at 46.9 ms. Its up to
      16 corpses at about 6,000 cycles each (W3.28) can own about 7 ms:
      there the retained corpse layer (approved 27.11.2026) may pay;
    - the upgrade routes that add per-update work (`UPGRADE_ROUTES`: Hot
      Casing `upgrade-8-v166`, Heart Balloon `upgrade-15-v40`, Gunpowder and
      Drone `upgrade-5-9-v113`, Rocket Jump `upgrade-0-18-v196`, the laser
      `upgrade-12-v32`). `upgrade-12-v32` never gets Laser Sight (it is
      not offered); `upgrade-12-v17` takes it at the first clear, but has
      no pinned sound summary yet. After its candidate filter (4.12.2026,
      [evidence](amiga-frame-cost.md#laser-sight-candidates-w314)) the
      sight still costs about 3.3 ms of collect and 1.8 ms of line draw
      an update (worlds 2 and 3 carry it: A3.4);
    - side rooms: the spray route reaches the first side room's time-stop
      field (875–1009); still to cover are a torch room and gem high with a
      `gemChunk`'s gems on screen. Room speed 30 makes 25 updates per second
      correct there. The effect surface keeps one word span per row, so
      torches on both walls at one height publish and clear the full width
      between them; measure that before proposing two spans per row;
    - the garden gun (`tools/verify-garden-native.py`): after W1.16 four
      active updates still miss 20 ms (around frame 117, shooting with
      "EMPTY!" and casings on screen: BOBs, player, casings and the
      grass records lead);
    - a dense-encounter tape, the contact tape (`profile.sh fps`) and the
      shop tape (`profile.sh shop`). Without the deleted host reference
      both run natively and stop later: `verify-contact-profile` runs the
      whole tape but misses its pinned 132-terrain-birth burst at update
      1689 (the native peak is 113 walls at 735; review and re-pin), and
      `verify-natural-exit` (which `generate-shop-profile` needs) reaches
      level 2 on seed 4 and fails "ordinary input reaches the generated
      second-level shop" at update 1499. Check the overflow witness too.
16. **W3.16 AGA fetch mode, as an optional fast path.** The game must keep
    working on ECS, so this is a second display setup chosen at start when
    the chipset is AGA (`GfxBase` `ChipRevBits0`), with today's FMODE 0
    display the default and the fallback. The framework's `setPlayfield`
    has an FMODE 3 branch, but `AmigaHardware::hasAGAChipSet` is never set
    and the game drives its own copper lists, so nothing uses it. The
    blitter is busy only 4.3 ms per gameplay update ([W3.28](amiga-frame-cost.md#effect-composition-w328)), so the gain to
    look for is the CPU's Chip access (BOB, HUD and row writes): 64-bit
    bitplane fetches use a quarter of the bus slots and leave the rest to
    the CPU and blitter. Keep 16-pixel sprites (FMODE bits 2–3 zero) so the
    offline sprite streams stay valid. Bitplane pointers and modulos must be
    64-bit aligned, so the 352-pixel fetch with its two-byte inset becomes a
    384-pixel fetch cropped by DIW; the 48-byte rows keep the PF1 ring
    aligned. First question: can a fetch window that meets FMODE 3's DDF
    rounding keep all eight sprite channels (today DDFSTRT `$38` keeps
    channel 7)? Work it out from the AGA documentation, then show every
    channel at both display edges in the emulator; if a channel is lost,
    stop. Then check that the profiling emulator times AGA DMA
    cycle-exactly, and compare constant fire and the normal run (mean,
    fields, worst update, blitter waits). Keep it only if it is faster and
    the ECS path still passes the display checks on an ECS machine preset.
22. **W3.22 Hand tuning (approved 27.11.2026),** once the algorithmic
    items are done: every hot spot, the working rules' 1 ms and 3 ms limits
    lifted. First the BOB word compositor (`drawAssetNormal`, about 3,100
    cycles a BOB, 6.3 ms at the pooled over-budget updates). Once a gem BOB
    costs clearly less than its one-blit stamp (about 4,700 cycles), retry
    W3.28's gems below the controller surface from its rejected patch; a
    second rejection closes it. Also the effect blit issue path
    (`processBlitterQueue` 2.8–3.1 ms per heavy update, about 1,800 cycles a
    blit with its queue copy and interrupt) and the core stamp's per-row
    bounds. And the shop menu's cursor-wobble updates, 80-91 ms
    (world-one 4608-4622, 4714-4719, 4767-4774, 6824-6831, 6923-6928,
    6976-6990; W3.12 closed them after two rejected attempts): on update
    4719 the box asset 14.7 ms, the scratch copies 14.2, the outlined text
    9.1, the price digits 3.9.
    And the time shards leaving a side room (world-one 1481-1484, 19
    shards; W3.27 folded here 3.12.2026, every candidate under 1 ms): the
    shard Step 4.05 ms an update (the particle's arithmetic 1.7, the
    meeting and region lambdas 1.98 of which `solidContact` 1.15 for 18 box
    queries and the mask bounds 0.48, the slot loop 0.27), the alarms 0.52,
    the collection (`drawCompactRoomEffects`) 1.17 and the draw
    (`amigaRendererDrawWordRows`, 1,139 cycles a shard) 1.52. Candidates:
    the mask edges inline in the box and meeting (about 0.4 ms), one
    world-owned Step pass without the callback lambdas (about 0.5 ms), the
    extra-contact list skipped when the box's rows hold no record (about
    0.15 ms) and the collection emitting straight from the shard store
    with the frame prepared once (about 0.6 ms). The other owners of these
    updates are the gem-high streak (`redrawStreak` 3.3 ms), its
    afterimages (`drawCompactAfterImages` 1.86 ms, 1.76 of it RNG) and the
    doorway field's outlines.
    And the RNG's empty-ring path: over-budget updates never reach the
    overlapped wait that prepares `GameMakerRandom`'s lookahead, so every
    draw takes `nextU32Unprepared`, a one-word `refill` and
    `consumeLookahead`, about 975 cycles a draw of which the WELL512 step is
    about 240. RNG self time is 2.9 ms an update at world-one 5995-5997
    (about 42 draws) and 1.7 ms at 1481-1484; refilling a batch when the
    ring is empty (the same stream, since the ring only runs ahead) would
    leave about a third.
18. **W3.18 Re-audit and lock in,** once a world meets the target: repeat
    its census with every active-gameplay update within 20 ms, commit the
    results to the audit, and turn the cadences into regression ceilings
    (the quiet fall at 164 fields, a ceiling for each world's route).
    Check that the shipping footprint still fits the target.

**Each later area**

- **Keep native ownership sufficient.** Native ownership rejects every
  collision query and wall End Step. When an original query or wall event
  enters native gameplay, answer it from native state (the grid for terrain
  selectors, family records for actors) with the same first-hit identity
  and order, verified against the registered reference. Do not re-enable
  per-instance spatial publication for it. Actors at the wall depth (100)
  are rejected, because an inactive wall ends that layer's Draw; supporting
  one needs the layer's wall-order cutoff.
- **Q16 in core (W3.23, deferred 4.12.2026).** Image phases and speeds
  still narrow through `RunnerImageValue` (binary32) to match the VM;
  converting them to Q16 counters was planned as speed before exactness,
  with animation boundaries allowed to land one update from the VM's.
  A trace of world-one updates 3379-3384 (a1200-4m, 40 ms each) puts
  binary32 at about 0.3 ms per update and binary64 at none, so the
  conversion is deferred until an owner shows up in a census. When taken:
  the host and native route tapes (world-one, hard mode, the upgrade
  routes) must still reach the same outcomes, deaths, clears and Retry;
  re-pin the cross-replay and state oracles with the divergence explained.
  The compact time shards' animation is Q16 since 3.12.2026
  (`TimeShardAnimation` stays their oracle). Numeric inventory
  (29.11.2026): binary64 (`MotionBinary64`) remains in 342 files, 183 in
  `src/core`, as `...Reference` oracles and non-shipping owners;
  `RunnerImageValue` in 299; `HudReal` in 32; `Fixed16` in 80 and
  `AudioLevel` in 55. Positions and speeds otherwise travel as raw `int`
  whose unit is only in the name: Q8 in 29 source files, Q12 (view and
  camera) in 10, and fifths of Q8 (1/1280 px: `FixedCollisionMath`,
  `PixelFraction`, `FractionalMotion`) in 10. Optional: typed Q8/Q12
  wrappers, a pure refactor checked by an identical census and no slower
  68020 code. Whether 1/1280 can become Q16 depends on the VM rounding in
  `FixedCollisionRoundingVerification.h`. `IntegerReal` (`SmokeTrig.h`)
  wraps binary64 for one oracle.
- **Coverage.** Each later area needs a dense-encounter tape and its own
  census before claiming the budget. Measure particle-heavy updates on live
  routes that exercise the area's destruction and effect integration.

**Closed approaches (do not retry)**

Measured and rejected; the evidence is in the audit, `docs/rejected/` and
the git log.

- Terrain: shared intrusive room and lifetime descriptors, accessor tuning,
  another room-animation skip projection; the sparse-change room owner,
  room-state packing and sparse lists; initial-state, recipe-cache,
  cross-row grouping and observed-room reconstruction; the persistent
  multi-row identity replacement; hoisted metadata or layer admission
  caches; standalone registration-owner replacements and registry
  encodings; fresh-cell default preinitialisation and copy loops;
  immutable-row and copy-on-write spatial encodings. The source-record
  owner replaced the per-span structures behind one record per segment; do
  not reintroduce per-span terrain structures on the generated path.
- Row painting: the prepared pattern rows and paint-ahead (former section 0
  C) and the fixed-frame-work candidate (former D) were retired on
  26.11.2026: the target already met their goals, and on the routes the
  rows candidate saved about 1% of fields while making 27–48 updates
  1–3 ms worse.
- Effect composition: deferring per-stamp row extents into merged bands;
  the two rejected effect layouts (a new proposal must remove their
  exact-query or CPU source/mask-extraction cost); the delta-register stamp
  batch; offline shifted CPU stamps into the retained raster; both
  row-debt representations (disjoint ranges, shared word coverage with
  cached footprints); small sprite assignment and gem-position helpers.
- Quiet frames: enemy alarm-order variants, roster insertion, pinning,
  snapshot caching, merge loops, negative counter dispatch, the borrowed
  Step snapshot and generic temporary alarm-array layouts.
- HUD: the gem-high streak block's cached base with a delta publish and
  its direct per-word publish (W3.7, two attempts; the accepted third,
  since 3.12.2026, recomposes only the boxes of the pieces that change).
- Drawing: converting to fixed point only at the drawFx placement
  boundary (cost as much as it saved); the two-word asset path (0.07 ms).
- The ammo gauge's runtime classifiers; bounded clean-style raster
  preparation and row-budget, scheduling, gather-loop or encoding sweeps
  for the gameplay entry; mutation-owned occupancy row extents for level
  re-entry.

Reference: [profiling procedure](amiga-profiling.md).

## 6. Finish scene and backend separation

- Move remaining cache-refresh/display coordination and transition orchestration
  out of `DownwellAmiga.cpp` into scene/backend classes. Consolidate SDL startup
  orchestration too.
- Keep publisher, credits, controls, garden, style selection, gameplay and upgrade
  selection independently owned; share style/upgrade presentation where useful.
  Keep game rules in `src/core`, not duplicated in platform backends.
- Consolidate remaining world scheduling and state adapters so both platforms
  invoke the same simulation. Remove replaced rule branches rather than
  retaining alternative platform-specific implementations.

Reference: [scene architecture](scene-architecture.md).

## 7. Establish memory fit and failure handling

- Measure the task stack and peak transition usage (the gameplay footprint
  and the startup requirement are in `docs/amiga-memory.md`);
  expanded-emulator runs do not prove stock-machine fit. Size the shop speech overlap reserve against repeated
  messages within the nested parent Step, not just one replacement per parent.
- Chip residency: the route driver checks peak Chip and public use against
  the declared startup requirements (`downwellChipRequirement`, about 1 MB
  of Chip and 2.5 MB of further memory). The A500-era free-Chip budgets in
  `docs/amiga-memory.md` no longer apply. Reconcile gameplay-family
  residency before admitting more encounter artwork, and keep the 68020
  target; do not raise emulator memory to make a check pass.
- Enforce scene- and level-local residency before adding content: replace
  the remaining resident gameplay tables, room catalogues and SDL collision
  masks with explicit scene and level dependencies (reachable spawns,
  persistent objects, nested Create and Draw dependencies, transition
  overlap), and fail on an undeclared resource rather than falling back to
  all assets. Prove peak memory and unload and re-entry.
- Dispatch phases from live, eligible family membership, not the catalogue
  of implemented families, keeping event and RNG order. Keep empty per-update
  scans of later families out of earlier worlds. Add fixtures with unrelated
  resources and families that show unchanged residency and work counts.
- Reduce executable and static memory at their owning structures (linked
  query machinery, embedded banks, full-height terrain caches), accounting
  Hunk code, data and relocations, BSS and Chip allocations separately.
  Moving resident bytes into startup allocations is not a saving.
- The effect stamps are still linked into the
  executable, so ordinary memory holds them beside any Chip copy. Give them
  scene/level dependency contracts and bounded file residency; merely moving
  every bank to a permanently loaded sidecar does not reduce memory.
- Exercise allocation/capacity failures and scene teardown/re-entry. Preserve
  meaningful nonzero exit codes for startup failures.
- Propagate terminal failures through the remaining direct actor, reward and
  collision loops: stop later work in the same frame without rolling back
  completed effects. Checked event dispatch alone does not cover these loops.
- Maintain reproducible offline assets and instruction/helper checks
  (68000 for AmigaStart.c, 68020 elsewhere) across supported build
  configurations.

## 8. Broaden end-to-end verification

- Restore `make verify-amiga-gameplay-bobs` (the blitter-against-CPU effect
  pixel oracle and overflow actors). At 5bbe39a5 it builds and reaches its
  checks on `MACHINE=a1200-fast`: the DMA stamp (285) and Chip mirror
  fixtures pass, but its publication check fails with 0 full-ring
  comparisons, because no update before the frame-100 breakpoint composes
  effects. It needs a controller producer in that window or a later
  breakpoint.
- Restore `verify_gameplay_camera.gdb`: at 2711c5b4 it never reaches
  `downwellGameplayLongRunReady` (120 s and 900 s budgets), like the BOB
  verify above. Its script now sets `remotetimeout`.
- Restore the front-end frame checks (`verify-amiga-splash-frame`,
  `-controls-frame`, `-credits-frame`, `-style-frame`, `-locked-style-frame`,
  `-selected-style-frame`, `verify-amiga-clear-scene`). At f20bce79 the
  `SCENE_VERIFY=1` build exits at once with result 10 and prints nothing
  (`VERIFY_SHELL_LOG=1`), so no ready breakpoint is reached. These are the
  only checks of the splash and style caches. `verify-amiga-menu-title` and
  `-menu-entry` pass on `a1200-fast` (now their default): the
  `SCENE_VERIFY=1` build outgrows 4 MB Fast; try the others there first.
  On `a1200-fast` (2.12.2026) `verify-amiga-splash-frame` passes and
  `-controls-frame` reaches its frame but fails the copper's static
  fetch/window check (`Invalid static controls fetch/window setup: 31`).
  `verify_startup.sh` now sets gdb's `remotetimeout` to 90 s; before that
  the connection itself timed out on a loaded host.
- Repair `make verify-amiga-natural-route`. Its native driver
  (`AmigaNaturalRouteVerification::input`) holds fire through the level
  clear, but production confirms an upgrade on the press edge (the encounter
  session's `confirm`, `global.dUp`), so the upgrade room never ends (2,400+
  clear frames, cursor 1). The host gate confirms on held fire and passes.
  Pulse fire there, in both drivers, then re-pin `verify_natural.gdb`'s exit
  tick (2198; the host now exits at 2278) and update counts.
- Isolate the unexplained native main-replay digest mismatch seen without
  per-frame tracing. Spatial/effect subtests matched; adding per-frame capture
  made two subsequent builds pass. Passing traced builds do not establish the
  cause or prove the mismatch fixed. Preserve a failing executable and symbols
  before restoration, then distinguish build-sensitive behavior from fixture
  or execution-state differences.
- Cover naturally funded purchases, all shop/side-room layouts and camera
  transitions, dense combat, uncommon upgrade combinations and repeated runs.
- Compare new behavior through deterministic host/native replays, including
  complete RNG and owned-instance state.
- Compare fresh terrain/HUD composition with retained buffers on natural routes;
  synthetic geometry alone does not establish rendering fidelity.
- Compare original Windows behavior/captures with both ports through startup,
  selection, gameplay, death, upgrades and later-area progression.
- Run all relevant regression gates before claiming parity. Component tests,
  CPU replays and screenshots each prove only their respective scope.
- Release compatibility: 0.1 was tested on an emulated A1200 with 4 MB Fast
  and a real A1200 with a 68040. Test an ECS machine with a 68020 and Fast
  RAM, and the minimum memory, before claiming them in the ReadMe.

## Closing work

Remove an item only when its shared behavior, both backend integrations and
relevant verification are complete; W items follow their own bar (Amiga
first, see How to work W). Record implementation and test results in
the cohesive commit, not a second status document or a completed-items section.
Keep format specifications, source audits and reproducible test instructions in
the linked technical references; keep priorities and remaining work here.

Use `SKIP_TO_GAME=1` for gameplay, `SKIP_LEVEL=1` for completion and `SKIP_INTRO=1`
for style tests. Test full startup when scene/display ownership changes.
Time-limit emulator runs, stop owned sessions and restore normal builds.
Never modify `data/` or commit copyrighted exports/generated payloads.
