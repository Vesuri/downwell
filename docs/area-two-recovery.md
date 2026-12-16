# Area-two data recovery

Run `make verify-area-two-patterns` to export and verify the catacomb tables.
The ignored outputs are `generated/downwell-area-two-patterns.json` and
`generated/downwell-area-two-patterns.dwbp`: an auditable intermediate
representation and its shared-runtime literal pack. Neither enables playable
area two. The existing area-one pack is unchanged.

The exporter reads UTMT 0.9.2.0 VM assembly from the pinned Windows build
(`c07daf5fbe940ae0a19503b5ba5137a56ee492753b1cea34b276a5cf7545fdb8`, bytecode 17).
It accepts only literal array assignments with a zero initial index, exact
unit increments and the source's final `[100]` maximum-index store. Computed
indices, extra array writes, unexpected string operations and unknown escapes
are rejected. It does not evaluate recovered GML.

Each family retains its original script/code IDs. Each record retains its
source index, original string resource ID, decoded
raw text (including CR/LF/tabs), normalized row view and every row's width.
The manifest records the original input hash, extraction tool version/commit,
manifest hash, each input assembly hash and exporter version/hash. Generated
payloads stay ignored; neither source game files nor bulk recovered patterns
are committed.

| Source array | Patterns | Row width |
| --- | ---: | ---: |
| `partStart` | 4 | 9 |
| `partMain` | 29 | 9 |
| `partEnd` | 5 | 9 |
| `partLeft` | 2 | 19 |
| `partRight` | 7 | 19 |
| `partShopR` | 3 | 19 |

Total: **50 patterns, 722 rows, 8,078 cells**. The two left-room tables are
preserved even though `scrLevelPat2` and common builder setup set
`leftRoomAmt=0`; exported data presence is not a claim that it is selected.

Tests include synthetic malformed instructions, exact raw-text/string-ID
preservation, irregular row widths and CRLF assembly files. All real VM
literals are also compared against the independently decoded GML view;
disagreement fails verification instead of changing the VM export. Repeated
generation followed by `--check` verifies deterministic output.

The C++ `BuilderPatternPack` reader accepts the catacomb pack as DWBP version 5.
It retains the version-4 header/record/row layout, with family identifiers 6--11
in the table order above. After normalized cells, a DWTX extension stores
`patternCount + 1` little-endian 32-bit offsets followed by the original VM
strings. Offsets start at zero, increase strictly and end at the string payload
size; strings are length-delimited, not NUL-terminated. `literalData(id)` exposes
these immutable bytes including tabs and CR/LF. There is no DWPR extension.
Version 4 remains restricted to cavern families 1--5 and requires
its existing prepared programs. The two versions cannot be substituted.
`preparedRow` and `preparedPillars` return null for literal packs: cavern
fixed-segment RNG and terrain rules must never run on catacomb symbols.
The JSON records the binary pack's format, size and hash alongside the input
provenance. Tests compare every row read by the C++ reader with the VM export,
check original strings byte-for-byte, all truncations and malformed
family/index/version/offset/string data, and retain
the existing cavern prepared-program regression test.

The original strings are essential for execution. In `scrBuilder` VM blocks
74--84, tabs and the initial CR/LF bypass symbol dispatch; the return value of
`string_delete` is discarded. Blocks 174--189 process subsequent CR/LF pairs,
emit the two pillars (when enabled), and increment `y` by 16. Two start patterns
and one main pattern have a trailing CR/LF/tab, so their final newline performs
real work even though it adds no printable row. Normalized rows are inspection
and cell-lookup views, not an equivalent character traversal representation.

## Builder integration contract

`scrBuilderCreation` selects `scrLevelPat2` for area 2. VM setup gives
`extraColumn=3`, `levelLength=13+global.level`, `genCount=-10`, and
`rightRoomAmt=choose(2,2)` (overridden to 3 on level 3). That apparently
redundant choice still consumes RNG. The per-character builder dispatches
to `builderCatacomb`, not `builderCavern`; its symbol/RNG/object rules must
be implemented before reusing the common pattern traversal.

`src/core/CatacombBuilderSymbols.h` now implements the area-specific symbol
dispatch for levels 1--3, transcribed from VM blocks 17--61. It keeps every
`choose` argument list, the overwritten `%` `irandom(level)` call, the
hard-mode override order and synchronous right-then-left paired skull Create
calls. Common terrain/reward symbols remain the common builder's responsibility.
An emission or `spawnChance` publication failure stops immediately; unsupported
levels fail before any operation. Coordinates are supplied after the common
traversal computes them. The `%` branch publishes the overwritten `irandom`
result, the level choice, and the conditional hard-mode override to the builder
instance in that order, before synchronous child Create. The retained VM input
`gml_GlobalScript_builderCatacomb.asm` has SHA-256
`b61ecaf8e7c9297d85aababecc672910a5441edfea35c2731ea525684d716c32`.

`make verify-catacomb-symbols` checks operation-trace cases: every choice
index (including duplicate values), all three levels, both hard-mode states,
both random-threshold outcomes, object IDs/coordinates, emission failures and
each rejected `spawnChance` write.

Since C1.1 the live builder (`AreaOneBuilder` with `Setup::area` 2) walks
each catacomb pattern's source string through `BuilderStringTraversal` and
this dispatch, on the Amiga from the installed `Downwell.catacombpatterns`
(DWBP v5). Creates of families the compact world does not run yet are
counted (`deferredCreates`), not created; their RNG is not drawn until their
own items land. `CatacombBuilderDispatch` supplies the concrete WELL operations and retained
`spawnChance` state. `choose` consumes one word modulo the list size, including
singleton and duplicate lists, following [runner evidence](runner-choose.md).
`random(5)` uses the binary64 multiply and VM epsilon comparison; it is not an
integer bucket test. Child Create runs synchronously against the same RNG before
later choices. Failure latches the dispatcher and retains completed writes and
random draws. Tests compare emitted objects, full WELL state and draw counts
against an independent host arithmetic/call-order transcription, including
child RNG and terminal failure.

`CatacombBuilderDispatch::pattern` connects the packed original strings to
`BuilderStringTraversal`, the shared character-loop executor. It runs the area
dispatch before the common symbol callback; newline pillars are synchronous,
and post-pattern pillars do not call the area script. The caller passes zero
extra rows when `genCount <= 0`, or `extraColumn + 1` otherwise (four for area 2).
The traversal publishes its index, column, build X and Y as it proceeds;
callback failures retain the completed prefix and latch failure. Reentry is
rejected. Integer coordinates, an immutable string of at most 65,535 bytes,
and integer padding counts up to 65,535 define this executor's admitted domain.
All pinned catacomb literals lie inside it.

Every newline and extra-row Y increment calls `publishY(nextY)` before
committing the traversal cursor or creating the following row. The complete
`build` entry point requires its owner to provide `publishBuilderY`; the
geometry-only overload has no external publication. The stored builder owner
publishes through its live lifecycle handle before updating the controller's
integer/precise coordinates. A failed setter retains earlier children and the
previous Y, latches failure, and cannot be retried. This preserves the same
row-boundary contract as cavern generation; it does not enable area selection
or admit unsupported catacomb actors.

The verification target compares 800 geometry traces against an independent
line-based oracle using the original strings: all 50 patterns, both mirror and
wrap states, pillars enabled/disabled, and zero/four extra rows. Separate checks
exercise failure prefixes, reentry, and 300 pattern/level/hard-mode dispatches
with child RNG consumption against scalar cell dispatch. These are traversal
and dispatch checks, not a complete encounter replay. Live selection, concrete
owner adapters for post-Create writes, actor creation and scheduler
binding still need integration on both backends. The freestanding compiler check
is `make -C amiga verify-builder-traversal-compile` after sourcing `amiga/env.sh`.

`CatacombBuilderDispatch::build` supplies the common symbol and pillar callbacks
using `BuilderCommonDispatch`. Common choices consume the same explicitly passed
WELL stream as area choices; an owner cannot accidentally supply a second RNG
for those choices. The owner must execute each child Create synchronously and
then invoke the supplied post-Create continuation on its actual owner handle.
The common switch retains these distinct operations:

| Source path | After synchronous Create |
| --- | --- |
| `1`, selected `2` | Write child `deactivate=1` (not engine deactivation) |
| `B`, selected `3` | Engine-deactivate the child |
| `{`, `}` | Write `mask_index=594/595`, `i=15`, `image_index=15`, `checked=1`, in order |
| Newline/padding pillar | Read child's post-Create X; write `isPillar=1` to the right of room midpoint, otherwise `-1` |

Boundary-wall X is `-16` to the left of the room midpoint, otherwise
`room_width-144`, using the builder's integral build X for selection. The
builder retains `sideroomRightmost` before Create. Reward `@` retains
`chunkOrCrate` before its child; `?` keeps the singleton `choose(Crate)` draw.
Failures retain completed writes and stop dispatch. Tests check these operation
traces separately, including every boundary-write failure, and then compare
combined pattern dispatch with ordered scalar area/common calls and full WELL
state. Dummy child RNG in these tests exercises interleaving; it does not model
the still-unimplemented live catacomb actor Create events.

`StartupRuntime::builderPublication()` supplies `StoredBuilderPublication` for
the post-Create half of a stored-world owner. It resolves generation-safe
handles and routes mask/image writes through the installed lifecycle before
changing the record. The wall's dynamic `i` field is distinct from published
`image_index`; box engine deactivation uses `InstanceStore::requestActivation`
and leaves membership reconciliation at its existing room-phase boundary.
Failures latch the world's effects status, retaining earlier writes. Pillar
comparison uses the child's published binary32 X and the runner epsilon against
half the room width, and rejects a precise/integer position mismatch. Authored
room records initialize both views before lifetime publication and PreCreate;
generated children likewise initialize both views. This adapter does not allocate children or bypass their
registered family Create handlers. Live collision tests check mask publication
against source resource bounds through the real `StoredWorldCollision` owner;
unit tests cover write/activation failures and retired-handle reuse.

`StartupRuntime::builderOwner(skeletonRegistration)` connects creation to that
publication adapter. Object 120 is allocated by the registered skeleton owner,
including inherited grid snapping, before returning its world handle. Walls
and thin platforms, plus boxes, use `spawnBuilderPrimitive`, a local one-command transaction
through resource PreCreate/Create and the same global numeric-ID allocator.
The ordinary stored cavern builder also uses this terrain entry point. Caller
continuations run only after successful Create and retain their actual child
handle, not an inferred `nextId-1`. Unsupported families fail before allocation; they are not
admitted as generic actors. A failed continuation retains its already-created
child and stops the world. The owner borrows its world and skeleton registration;
those must stay at fixed addresses, and registered skeletons must be scheduled
through the existing shared-world event binding and cleared before room teardown.

Real-owner tests cover mixed terrain/skeleton/platform ID ordering, no-RNG
Create constants, post-Create state, registered skeleton scheduling on the next
world tick, unsupported-family rejection and failed-continuation prefixes. This
is a creation/scheduling-boundary check, not natural catacomb progression or a
full skeleton Step/death replay.

`BoxCreateScript` implements object-92 Create (1085) with ordered property
publication and random consumption. Area 2 chooses break sounds 175--178; area 4
uses 179--182, areas 1/3 use 171--174, and other areas retain 171 without a draw.
Glitch sprite choice follows the initial wall-tile publication. Initial frame
choice precedes health/drilled initialization and `irandom(50)`. Area 3 and
`groundRoom` suppress gems only after that draw; the ground-room helper retains
its caller-local result for rooms 20--24. A gem box publishes frame 18/19 before
setting `haveGem=2` and finally frame 22. A failed setter stops before later
random draws or writes. The shared implementation accepts explicit tile, area,
room and glitch context; the current stored runtime supplies its normal-mode
tile and the instance's destination room.

Raw stored box commands now execute this script through their resource Create
event before the builder's engine-deactivation continuation. Existing cavern
commands with a nonzero packed sound/gem payload remain adopted: their emitter
has already consumed Create RNG. Tests compare both paths' final frame, sound,
gems and complete WELL state for 4,096 seeds. Ordered/failure tests cover all six
areas, both glitch states and ground-room boundaries, while real collision-owner
tests exercise raw creation followed by deactivation. Full box destruction and
the native raw-creation adapter are separate integration work.

## Spider reachability

`builderCatacomb` VM blocks 13 and 43 map lowercase `i` to `instance_create`
with object 204 (`enmSpider`). All 50 literal patterns, including shops and
both side-room tables, contain zero `i` cells. The room manifests have no
authored instances of object 204. The normal spawner table `spawnerSet2`
uses object IDs 116, 121, 123 and 124. `hardSet2` adds 122 (`gasChaser`).
The `204` operands in `FINALBOSS` Alarm 6 are arguments to `soundPlayOL`.
With the shipped Steam data there is no natural spider encounter in the
catacombs. The symbol dispatcher preserves the bytecode's `i` branch for
synthetic inputs. The spider's Create event queries terrain in order to place
and shorten its web. `make verify-area-two-patterns` checks the symbol branch,
all VM literals, the room instances and both spawner tables against the pinned
export.

## Catacomb spawner and children

`scrBuilder` creates object 78 on the first main pattern at `(x - 100, y)`.
`spawnerInit` selects `spawnerSet2` or `hardSet2`. Both initialize channels
from constants. `SpawnerFixedStep` subtracts the player's change in fall depth
from each channel countdown, retaining list order, duplicate targets and the
2-1 normal channel whose spawn count is 0–1. A successful placement executes
the child's Create before it is deactivated. Player Begin Step activates it
as the activation frontier catches up. The same Q8 Step and placement queries
serve both worlds.

The compact steering pool runs objects 121–124. Obake's Create clears both
`myBaby` slots, and the catacomb spawn path never fills them. `enmObake`
therefore uses its ascent, smoke, pursuit, hit and death branches without a
baby spawn. The two gas enemies are children of `subparentEnemy` (83). Their
Draw events paint nine circles that shrink as they age, a circle at the
enemy's position, and the eyes. Death clears their mask and lets the existing
particles expire.
Wander Skull switches from its wandering turn alarm and white trail to
pursuit and a faster red trail when hit. Its angry-voice handle starts at -1
and the admitted events never assign a live voice to it. Sound requests use
the source IDs. [Catacomb sound bank](amiga-audio.md#catacomb-sound-bank)

The live port uses Q16 steering and particle coordinates, thousandth-pixel
speed increments and the existing compact collision bounds. Amiga gas circles
quantize radii to sixteenths of a pixel. Moving splash effects use the same
four planar angle pages as the cavern's red splash.

## Shops and side rooms

`scrBuilder` chooses `partShopR` by `irandom(partShopR[100])` and holds
`reverseBuild` at zero for a shop. The seven `partRight` patterns use the
ordinary mirror choice. The three shop patterns each create a sign 285,
a counter 277 and a side-camera locker 62. The sign resource uses sprite
493, frame zero. The counter's Create selects stock and farewell on the
builder's WELL stream. `ShopInventory` adds 200 to each base price in
area 2, doubles in hard mode, then applies the style and membership
discounts in source order. `shopKeeper` uses the same pose, reaction and
blink events as in the cavern. Its extra Draw sprite 725 is gated to
area 3 in the VM.

The `{` and `}` markers in `partRight` and `partShopR` make `objWall_n`
at x=336 or x=-16, according to the marker's room half. Both publish tile
frame 15. Masks 594 and 595 are 176×48 rectangles with origins (8,40)
and (8,8). The native terrain index covers each rectangle with aligned
occupancy cells while counting it as one wall for instance-contact queries.
Only the wall at the origin contributes the frame-15 artwork. The painter
draws the shop sign as a static decoration from the catacomb art bank.

## Actor integration findings

The next actor is not just another entry in `EnemyCreateProfile`: that table's
nonzero health also admits objects to `GameplayWorld::createGeneratedInstance`.
Adding stats before motion, collisions, presentation and alarms exist would
silently register an incomplete actor. Keep that supported-actor gate intact.

`enmJumpySkull` Create VM explicitly assigns `imgSp=0.175`. Existing supported
actors use twentieth-frame rates, which cannot represent this value.
`advanceEnemyImageFortiethsQ8` now supports 7/40 without floating-point target
work. Its residual unit remains fifths of one Q8 phase unit (256/40=32/5).
The existing twentieth-frame API delegates with twice the rate, preserving
all current stored rates and residuals. Forty updates at 7/40 produce seven
frames exactly. This represents the recovered rational rate, not a claim of
bit-identical historical floating-point accumulation at every boundary.

The presentation tests check 50,000 old/new-equivalent updates and 50,000
fortieth-rate updates, including zero speed, nonzero initial residuals and
rate changes. They pass normally and under address/undefined-behavior
sanitizers. Both natural host routes, upgrades, re-entry and the seed-4 shop
return pass (`/tmp/downwell-fortieth-animation-natural.log`). These are
existing-actor regression checks, not a playable skull verification.
The ordinary Amiga build and its 68000 instruction/64-bit-helper audits also
pass (`/tmp/downwell-fortieth-animation-amiga.log`). No emulator was launched
for this arithmetic-only change, and no new timing measurement is claimed.

Further source inspection identifies important prerequisites: skull Step uses
thin-wall versus solid collision handling, hit stun, viewport-gated movement,
landing re-arming and time-stop alarm compensation; its collision events can
also trigger jumps with a different random range. Skeleton throwing requires
synchronous bone Create before its velocity overrides; the bone Create itself
draws random values. Skeleton also uses alarms 2 and 3, beyond the two direct
alarm fields of the current shared enemy state.

### Skeleton throw orchestration

`SkeletonDecisions` now joins `SkeletonAnimation` with the recovered Step
activation, hit, sprite, facing and throw gates. The owner supplies precise
coordinate comparisons rather than rounding player coordinates into this
component. Initial activity is true, as in Create. A hit activates the actor,
extends Alarm 1, resets the image, emits sound 133 before stopping `imgSp`,
arms Alarm 3 and clears the hit flag. Idle-to-throw entry can subsequently
restore `imgSp=0.3` in that same Step; this order is intentional.

The throw callback runs only above frame 4 with an unset shot latch, before
horizontal velocity can override facing. Above frame 6, nonzero desired speed
stops and arms Alarm 2 once. Time-stop skips these decisions but not the final
hit-stun sprite override. That override is exposed separately so the owner
can preserve motion/death/effect processing before it, rather than moving it
earlier for convenience. Callback capacity failure returns failure without
setting the shot latch. These callbacks still need the live projectile owner.

4,608 scalar decision cases cover sprites, threshold sides, activity, hits,
time-stop, latch state, player comparisons and motion sign. Sanitizers and
animation/throw regressions pass; the combined 68000 compile has no undefined
helper symbols. This is component evidence, not a complete source-runner frame
trace: VM numeric-comparison tolerance at near-equal frame boundaries still
needs checking, along with live allocation, motion, death and collision order.

`SkeletonTiming.h` now owns the four alarm values and the timing writes from
the skeleton's Alarm 0–3 and Step events. Alarm 0 clears `edamaged`; Alarm 1
clears `hitStun`; Alarm 2 resets `image_index` and `eShotDelay` and writes 15
to Alarm 3; Alarm 3 assigns the exact binary64 0.3 to `imgSp`. These bodies
are present in the exported VM assembly, including Alarms 2 and 3.

Step copies `imgSp` to `image_speed` before processing a hit or stopping a
completed throw. Those later writes therefore do not change the current
Step's image speed. A hit adds five to Alarm 1 (including -1 becoming 4),
resets the image index, stops the desired rate and writes 30 to Alarm 3.
Time-stop sets image speed to zero and compensates only positive Alarm 0;
it does not freeze the other alarms. Tests cover 64 combinations and the
throw/restart sequence, including repeated hits and delayed speed changes.

The component does not advance images. Original-runner disassembly now
resolves cross-alarm scheduling: indices are processed globally in ascending
order with immediate dispatch, so Alarm 2's write to Alarm 3 is decremented
in the same phase. `advanceAlarm(index)` exposes this ordering to the future
owner; see `runner-alarms.md` for addresses and remaining instance-order scope.
No skeleton is enabled by this component, and no native frame-time claim is made.

`SkeletonThrow.h` implements `enmSkeleton_Step_0` VM blocks 21–26 as a shared
operation sequence: synchronously create object 269 at `(x,y-10)`, emit sound
134, choose vertical speed from -3/-3.1/-3.2, conditionally choose horizontal
speed from 1/0.8/1.2 times current facing, assign velocity, reverse animation
according to horizontal direction, then latch the shot. Exact alignment with
the player skips the horizontal choice and sets +1 regardless of facing.
The helper exposes velocities as integer tenths so these constants do not
acquire Q8 rounding before a projectile representation is selected.

`make verify-skeleton-throw` compares operation order and all RNG words for
9,216 seeded/alignment/facing combinations, plus allocation failure. Its
Create callback consumes the three explicit bone-Create random-range draws
before either throw choice. The tests pass normally and under ASan/UBSan.
This is a contract test for synchronous creation, not an implementation or
verification of the bone's complete inherited Create or lifecycle. The sound
adapter must preserve `soundPlayOL(134,50,0,1,"enemymove")` at the callback.

This helper is not yet wired into live enemies. Active/image-frame/shot-delay
gating, bone storage and motion/collisions, alarms, hit/death effects and actor
registration remain necessary. No new playable actor, native timing result,
or original-runner playback comparison is claimed by these unit tests.

Live catacomb integration is tracked in [the work queue](open-work.md).
Recovered tables alone do not justify removing the later-area guard or
substituting cavern logic, and do not establish native performance or
Windows visual fidelity.

### Bone projectile numeric/event reference

Manifest object 269 (`bulletEnmBone`, sprite 460) inherits object 90
(`parentShootableThing`). The parent's Create sets health/hit flags and has no
random calls. Bone Create explicitly draws horizontal speed, vertical speed,
then animation speed. `BoneProjectileReference` preserves these double-valued
operations as a host oracle, not a deployed 68000 implementation. Compile this
reference with `-ffp-contract=off`: the initial test exposed host fused
multiply-add differences compared with separate VM instructions.

Step follows VM order: restore animation rate, apply gravity, accumulate
position, round, handle health destruction, then perform strict anchor-based
`scrInView(0,0,0)` culling. Time-stop pauses motion/health cleanup, but not
culling. Wall collision destroys before emitting effect 85 at speed 0.3;
active player collision applies `scrTypicalDamage(1,3,2)` only when not
time-stopped, then emits the effect and destroys even during time-stop.
Callbacks preserve the source's continued execution after instance_destroy;
the eventual instance owner must defer storage retirement appropriately.

`make verify-bone-reference` passes 1,024 full Create RNG-state cases,
102,400 motion/time-stop updates and collision, health, rounding and strict
viewport-boundary cases, normally and under ASan/UBSan with FP contraction
disabled. These tests establish the reference and event contract, not an
independent Windows execution trace. Draw (`drawShade`, `draw_self`), animation
advancement, masks, live collision dispatch and damage/effect implementations
remain external. A target motion representation still needs comparison against
this oracle before enabling bone actors in either playable backend.

### Numeric representation check and throw/Create integration

The skeleton throw tests now invoke the real bone numeric-reference Create,
not a callback that merely burns three RNG words. All 9,216 cases check the
child position, overridden velocities, signed randomized animation rate,
unchanged initial image speed and complete RNG state. Normal and sanitizer
runs pass with floating-point contraction disabled.

Exact integer tenths are **not** an exact substitute for repeated VM double
addition. New regression cases demonstrate differing rounded Y positions:

| Starting Y | Initial vertical speed | Moving updates | VM reference Y | Exact-tenths Y |
| --- | --- | --- | --- | --- |
| 0 | -3 | 5 | -13 | -14 |
| 32 | -3.1 | 10 | 7 | 6 |
| 128 | -3.2 | 25 | 81 | 80 |
| 704 | -3 | 114 | 1017 | 1018 |

Stopped Steps are interleaved in these tests and must not advance either
trajectory. These are numeric counterexamples, not claims that all cases
occur before live wall collision/offscreen retirement. No constant epsilon
or rounding-mode change was introduced to hide them. Native integration
must either preserve the relevant floating-add rounding or establish a
source-backed bounded domain where a cheaper representation produces the
same observable positions. A simple tenths implementation is not yet accepted.

### Integer-only binary64 motion arithmetic

`MotionBinary64` provides the narrow alternative: normal finite binary64
addition and ties-to-even signed pixel rounding, implemented with pairs of
32-bit words. It uses explicit guard/round/sticky bits and preserves cancellation,
signs and rounding carries. It rejects subnormal operands/results, NaN,
infinity and overflow rather than silently approximating them. No multiply,
divide, host double or 64-bit integer operation appears in the implementation.

Integer conversion and post-subtraction normalization use a bounded binary
search for the leading bit, followed by a two-word left shift. Counts of zero,
32 and 64 have separate branches; no C++ shift uses a count equal to or greater
than its operand width. Cancellation normalization moves the existing guarded
significand without discarding any bits, so the subsequent sticky/ties-to-even
rounding is unchanged. The target boundary probes cover all 52 fractional-bit
positions in near-equal subtraction and each input-bit position in integer conversion;
host tests additionally compare 660,000 two-word shifts against a 64-bit oracle.

`make verify-motion-binary64` checks 200,000 mixed-sign/magnitude additions
against host double bits, plus 24,000 bone-trajectory updates (velocity bits,
position bits and rounded pixels), signed zeros, cancellation, halfway cases,
and rejection without mutation. Normal and ASan/UBSan runs pass. A
cross-compile fixture (since removed) built the step at `-O3 -m68000
-msoft-float` to a self-contained 2,398-byte function with no undefined
symbols: no floating-point or 64-bit arithmetic helpers.

This is not yet linked into live projectiles. It still needs native execution
comparison and frame-cost measurement before selecting it for the bone owner;
code-generation success alone does not prove a 20 ms budget. The skeleton's
fixed choice constants can be supplied as reviewed binary64 words; converting
random animation speed and the remaining lifecycle is separate work.

### Native numeric replay and cost

The cross-target replay now additionally executes `MotionBinary64Verification`:
24,000 velocity/position/rounded-pixel updates, whose host checksum is checked
against independently evaluated double trajectories. The A500/68000 run matches
`adb59284` with zero failures; the benchmark final-state checksum also matches
`000505fa`. The four pre-existing gameplay/gem/death/weapon digests still match,
and the 256-byte task-stack guard survives. Integer-coordinate conversion is
also tested against 10,000 host double conversions. Host sanitizer tests pass.

A separate 1,000-update native batch, without per-update hashing, takes 23 PAL
fields: approximately **0.46 ms/update**, with less than 0.02 ms/update endpoint
quantization uncertainty. This measures two binary64 additions and pixel
rounding plus loop/failure bookkeeping, under the verification display/DMA
configuration. It is not the cost of complete bone motion (horizontal updates,
animation, collisions, rendering and owner traversal are not included), nor
a live-game frame-time guarantee. No storage allocation occurs in the loop.

Evidence: `/tmp/downwell-motion-native-replay.log` and
`/tmp/downwell-motion-native-gdb.log`. The emulator had a 180-second deadline,
was stopped afterward and the ordinary executable was restored. Both native
instruction/helper audits pass. Arithmetic is still verification-only, not
yet installed in live projectile state.

### Complete launched-bone motion component

`BoneMotion` now owns both binary64 positions, both velocities and rounded
pixel coordinates using integer-only arithmetic. `launch` accepts the source
skeleton's supported velocity choices as integer tenths, resolves their exact
binary64 constants, and consumes no RNG. The full child Create must still run
before this override. Each Step preserves VM order (gravity, X, Y, pixel
rounding); stopped Steps do nothing. Unsupported initialization or arithmetic
fails without partially updating the motion state.

The host test compares 201,600 two-axis updates across all seven horizontal
choices, three vertical choices, 32 starting positions and interleaved time
stops with `BoneProjectileReference`, checking all position/velocity bits and
rounded pixels. ASan/UBSan pass. The 7,000-update native replay checksum
`2992916f` matches a separately stepped host double oracle, as does benchmark
checksum `c2a61ce4`. Existing replay digests and the task-stack guard still pass.

The isolated full-motion benchmark takes 45 PAL fields per 1,000 updates:
approximately **0.90 ms/bone update**, less than 0.02 ms/update endpoint
quantization uncertainty. It includes three additions, two pixel roundings,
failure checks and state publication; it excludes animation, collisions,
effects, rendering and actor traversal. This cost must be budgeted before
enabling many simultaneous bones; it is not a 50-FPS result.

Evidence: `/tmp/downwell-bone-motion-native.log` and
`/tmp/downwell-bone-motion-native-gdb.log`. The bounded emulator completed,
stopped and restored ordinary startup with clean 68000 audits. The motion
component is ready for ownership integration, but no skeleton or projectile
has been enabled in the playable game. Health/collision event handling,
animation and presentation remain outstanding.

### Integer-only bone event state

`BoneProjectile` now joins verified two-axis motion to post-launch Step and
collision handling. It owns health, active/mask state, animation selection
(instance default, sampled rate or stopped), and a destruction-request latch.
Callbacks retain the original effect/damage order and do not free storage.
In particular, Step still queries view membership after health destruction;
wall contact destroys before its effect, while player contact emits damage
(unless time-stopped), effect, then destruction. An inactive bone ignores
player contact but not wall contact. View membership is supplied by the owner
so fractional camera coordinates are not silently rounded.

`make verify-bone-projectile` compares 6,300 combinations of starting position,
velocity, health, activity and time-stop against the recovered reference,
including half-pixel viewport edges and both collision dispatches. It checks
motion bits, pixel coordinates, animation state, mask, destruction requests
and ordered effects. Normal and ASan/UBSan tests pass. The expanded 68000
compile fixture includes Step and both collisions with no undefined symbols.
This is code-generation evidence, not a new native lifecycle replay.

The component deliberately does not sample or advance animation, allocate
instances, run mask collisions, apply player damage or render effects itself.
Those belong to the forthcoming shared projectile owner/backend integration;
the callbacks must be wired rather than dropped. It is not registered in live
skeleton spawning yet, and no new frame-time claim is made.

### Exact target-side bone Create ranges

`RandomBinary64` now computes the Windows `random` scale operation
`(uint32 / 2^32) * positiveScale` using three 32-bit product limbs and one
ties-to-even rounding. Its partial products are 16x16-bit multiplies; no
64-bit arithmetic or target floating point is required. It is restricted to
finite nonnegative scales with normal results (or zero), not a general
floating-point multiplier. Invalid/unsupported inputs preserve the output.

`BoneProjectile::create` uses it for all three explicit random-range calls,
then applies the lower-bound additions with `MotionBinary64`. Inherited
parent flags and default animation selection are reset, and the sampled rate
is retained without converting to Q8 or decimal tenths. Skeleton overrides
must still occur afterward, without removing the two overwritten draws.

Tests pass 600,000 exact scaled-word cases, 1,024 complete Create values and
full RNG states, 102,400 subsequent two-axis/time-stop updates with unmodified
random velocities, and the existing 6,300 event cases. ASan/UBSan also pass.
The conversion fixture cross-compiles for 68000 without undefined helper
symbols. This change has no native execution/timing claim yet and is not
connected to playable spawning. Animation advancement, shared instance owner,
collision dispatch and presentation remain integration work.
