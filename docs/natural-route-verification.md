# Natural route verification

## Full startup scene gate

`make verify-amiga-scenes` builds `SCENE_DESCENT_VERIFY=1`, starts at the
publisher sequence and drives garden, well entry and style selection. After
the first gameplay landing, `SceneDescentVerification.h` seeks room X=240
with a two-pixel dead band and the existing two-tap firing cadence. This is
test input, not game behavior. It does not edit terrain, move the player,
grant health or alter RNG. The older alternating movement tape remains in
other scene/capture fixtures so their checkpoints do not silently change.

The gate still requires 256 pixels of camera descent beyond the first landing
and an awake enemy, as well as splash intervals, style composition, Copper
patch consistency and the stack guard. It compares all three initial frame
hashes. The emulator deadline defaults to 180 seconds and the build is restored
on either success or failure. Progress markers identify a stalled stage;
reaching a stage does not substitute for the final assertions.

The SDL gameplay viewer (`make run`) replays the same route with
`DOWNWELL_INPUTS=<tape>` and saves update N with
`DOWNWELL_SCREENSHOT=N:<png>`. It runs the shipping world, so it is a
diagnostic view, not an independent oracle.

## Paired host gate

`make verify-natural-exit` runs both runtime adapters against decoded room,
object and builder packs. Seeds 99 and 4 must reach their generated first-level
exits alive, complete upgrade selection and enter cavern two. The seed-4 route
also approaches its generated shop, opens the menu, holds the opening input,
attempts an unfunded purchase, selects Leave and returns to the main shaft.

The controller uses ordinary left/right/fire inputs. It queries terrain every
16 updates and recovers from ledges when downward progress has not exceeded
eight pixels for 120 updates: alternate horizontal targets every 120 updates
and pulse fire every 12 updates. In cavern two, a nearby shop takes priority
over the descent target. Recovery resets at the start of each approach.
No position, health, currency, terrain, stock, exit or RNG is injected.

Compare supported player, actor, camera and field state each update. First-level
updates compare the complete RNG state; upgrade selection compares offers,
effects, inventory and RNG. Shop tests preserve actual stock/prices and verify
input filtering, insufficient funds and camera/control release.

`DOWNWELL_TRACE_SHOP_ROUTE=1` adds periodic approach diagnostics. A stalled
controller is a failed route, not a successful parity result. After source-backed
RNG corrections, inspect changed terrain and adjust only the test input policy;
do not restore an incorrect random stream to preserve old checkpoints.

## Native gate

`make verify-amiga-natural-route` first runs the paired host gate, then builds
`SKIP_TO_GAME=1 NATURAL_VERIFY=1`. Its seed-4 entry checkpoint is checked against
decoded startup, including every RNG word. Host checks independently reproduce
the native controller's inputs through exit, reentry, shop and return.

The debugger checks timing checkpoints, upgrade and exit-field pixels, retained
shop HUD composition, logic failure counters and the task-stack guard. Timing
assertions live in `amiga/verify_natural.gdb` and the paired test; update them
only after verifying the route. The emulator has a 360-second deadline and the
wrapper restores an ordinary build on success or failure.

## Seed sweep and evidence limits

`make verify-route-sweep` checks seeds 0–7, requiring each generated first-level
exit alive within 2,500 updates. It compares gameplay state and every RNG word;
death or budget exhaustion fails the gate. It does not test shop traversal.

These gates establish bounded adapter and native-renderer agreement, not original
Windows presentation fidelity, all generated layouts, naturally funded purchases
or the 20 ms frame budget. Remaining coverage belongs in [open work](open-work.md).
Record measured results and implementation history in commits, not this runbook.

The original `scrLevelPat1` VM assembly sets `shopMade=1` and `rightRoomAmt=2`
when area=1, level=1 and playStyle!=4. Therefore the usual-style shop route starts
in cavern two rather than forcing a shop into cavern one. Source: local UTMT
0.9.2.0 export, `Assembly/gml_GlobalScript_scrLevelPat1.asm`, branches 6–11.

## Catacomb routes

`make test-world-two-ownership` builds the two host replays from the seed-2
entry checkpoint after 330 WELL draws. `world-two` continues the caverns'
`upgrade-0-18-v196` route with the recorded catacomb inputs. `world-two-hard`
starts in hard mode and carries Youth, Drone and Laser Sight into 2-1. Both
tapes clear 2-3 and select the final upgrade at the 3-1 boundary. The
other `UPGRADE_ROUTES` play 780 more updates in 2-1 with their selected
upgrades. The host gate compares both ownership modes' state, sound requests
and draw lists and checks the promoted currency against the raster
composition. Inputs, state witnesses, entry upgrades and endpoints are
pinned in the [route manifest](../tests/data/world-two/routes.json).

Build the normal Amiga executable with `START_AREA=1` and `COLLISION_OWNER=0`,
then run `tools/verify-world-two-native.sh` or
`tools/verify-world-two-native.sh world-two-hard`. The launcher uses the
host tapes and witnesses under `tmp/world-two-routes`. It boots from the
menus, drives joystick inputs and checks the Paula banks, voice starts and
handoff on `MACHINE=a1200-4m`. After checking the pinned 0.5 endpoint,
the verifier releases the joystick and continues into 3-1. It checks the
resident Aquifer banks, carryover, entry wipe and title and captures the live
room. The currency check accounts for a carried combo's gem reward at the
first landing.
The hard replay seeds only the hard-mode unlock and option in its save.
The launcher prints its private evidence directory with the debugger log
and the final screenshot. `DOWNWELL_AMIGA_OUT` selects the build to replay
and `DEBUG_PORT` selects a free localhost port.

## Aquifer routes

`make test-world-three-ownership` runs the Catacomb gate and extends its
pinned normal and hard inputs through the three Aquifer clears to Limbo.
Both full routes start with WELL seed 2 and retain the 0.5 prefix inputs and
witnesses. The focused Timeout route branches during 2-3 to earn the upgrade
through the clear. The normal shop and drowning tapes also use the pinned
prefix. The hard reward-room tape starts directly at generated 3-1 with seed
2. The [route manifest](../tests/data/world-three/routes.json) pins input
hashes, entry, clear and end checkpoints, and the Aquifer witness stream.

The paired host gate compares every input tick's player, oxygen, water,
spawn and collision state including all 16 WELL words and the index. It
compares the draw lists and sound requests, including voices that have no
resident Paula sample. The shop tape buys a heart and checks the keeper's
oxygen refill and return to the shaft. The reward tape crosses the side room,
takes the gun module and returns. The hard full tape exercises the carried
machine gun and Laser Sight. The Timeout tape checks the creation of its
underwater field and the first stopped update.

After preparing the host witnesses, run these commands from the repository
root. The native drivers start in the menus and send joystick events. For
the two hard routes the launcher seeds the hard unlock and option in a
private save.

```sh
. amiga/env.sh
make -C amiga -j4 START_AREA=1 COLLISION_OWNER=0 STRIP=1
tools/verify-world-three-native.sh world-three
tools/verify-world-three-native.sh world-three-hard
tools/verify-world-three-native.sh aquifer-drown
tools/verify-world-three-native.sh aquifer-shop
tools/verify-world-three-native.sh aquifer-timeout
make -C amiga -j4 START_AREA=3 COLLISION_OWNER=0 STRIP=0
tools/verify-world-three-native.sh aquifer-reward
```

The default target is PAL A1200 with 2 MB Chip and 4 MB Fast. The driver
checks the 3-1 handoff, level titles and Aquifer bank residency. It samples
every eighth gameplay tick and densely around water contact, refills,
damage, room entry and clears. Both full tapes check the bank release and
saved records at Limbo. After normal drowning, the driver uses the Results
menu to Retry and checks the clean 1-1 state and reopened cavern banks. The
launcher prints the private directory containing its debugger log and
screenshots. `DOWNWELL_AMIGA_OUT` can select a previously built copy.
