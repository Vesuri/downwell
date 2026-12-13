# World 1 as built

What the world 1 slice (release 0.4, 3.12.2026) implements in the normal
Amiga build, and its known approximations. W1 closed on 3.12.2026 and is
not reopened; W2 (sound effects) and W3 (performance, now section 5 of the
[work queue](open-work.md)) followed. Later worlds keep world 1 working:
its routes and gates stay regression checks.

The normal Amiga build: boot, garden, style select,
area-1 generation and scrolling, movement, stomping and shooting, the health,
ammo and gem HUD, damage numbers, six builder-placed enemy families (snake
111, ground turtle 112, frog 113, bat 116, snail 117, crawler 119) plus the
level spawner 78 with its white jelly 115 and red ball 118 (steering motion,
stomp and bullet deaths, eye art) and, in hard mode's channels, the eyefish
114 and the neon red ball 173, box bursts (smoke,
flash, impact, `breakablesDebris` 370, rewards), `Scattered16` 289, `gemChunk`
293, torches 295/296, the steering enemies' splash, smoke and flash,
`GunModule` 109 (battery and heart pickups, `moduleText` 373 and `itemNotif`
374) with the seven `bStatInitLevel1` guns, their shots, muzzles, laser
trails and casings, side rooms with `pTimeStop` (start, ordinary and goal
fields, `fxTimeChange` 211 room speed, time shards 238, frozen enemies,
currency, casings, debris, moving effects and TorchFire, field kills), the
damage chains (`objDeadBody` 263 corpses, blood, death smoke and flash, bullet
impacts and the immune spark, bullet, casing and laser wall hits, jump,
turn and landing dust, the empty-gun smoke and "EMPTY!", and the
`momentDelay` and player-damage `room_speed` changes), the combo and
controller HUD (the combo counter over the player, `comboRewardText` 383, the
`levelNumber` 372 title at first landing or kill, the streak bar with " N"
and its icon, GEM HIGH with the gem-high afterimages, the counting gem total
and the owned-upgrade icons), shops (stock and prices by
area, style and membership, the prompt sign, the merchant's animation and
thankful, confused and goodbye reactions, funded, too-poor and sold-out
purchases, Leave with the farewell, and the merchant's speech), level exit,
upgrade selection, level transitions, death, results and Retry all work, as
do the pause menu (Escape or P) with its confirm, PALETTE, STATS and OPTIONS
screens, all five styles with their rules, unlocks and the results' unlock
notice, hard mode's toggle, builder, prices and titles, the Timer option and
`save.ini` (style, hard mode, palette, timer, records and lifetime gems).
Each level opens with the objEnterDither (73) entry wipe. In 0.4 the 1-3 clear
reached a deliberate end-of-slice screen at CATACOMB-1 without loading area 2;
since C1.1 it leads on to 2-1, and the end screen follows the 2-3 clear.
Known approximations: overlapping `moduleText` records never push each other
down (Collision with `moduleText`), and `moduleText`, `itemNotif`, "EMPTY!" and
the `levelNumber` letters assume top-left text alignment although the HUD
leaves `fa_middle` set; "EMPTY!" reuses the `itemNotif` record for
`fxRisingText`, skips its Collision with `fxRisingText` and is born after the
whole player Step. The spread guns' and aimed shots' art uses the nearest
offline quarter turn without the usual gun's per-angle pixel proof.
`levelNumber` is drawn on the fixed HUD layer: above the world and the hardware sprites,
and hidden while the death flash covers the playfield. The merchant's speech
(`fxRisingText` from `scrRisingTextShop`) uses the same alignment as "EMPTY!"
and rises in Q16 like `itemNotif` rather than binary64. The Shop Step's
BGM gain is produced but silent until WM, and its `shopInView` and
`keeperAngry` flags drive only sounds. The criminal route
cannot happen in the pinned build: only a shop case's `destroyed` flag sets
`global.criminal`, and nothing writes it (`original-behavior-audit.md`).
The pause menus drop the PC-only DISPLAY, LANGUAGE, Quick Start and key
binding screens, and the BGM option is stored but silent until WM. PlayMenu's HARD MODE label is static (no whomp). The save is written at
static moments (results opening, pause close and its actions, style confirm,
slice end and quit), not on every `ini_write_real`; the slice end counts as a
run end for the records. The clear screen shows the style-0 poses for every
style, and the first run after boot keeps the builder checkpoint taken before
style select, patched with the chosen style and hard mode. That first world
is the pinned checkpoint whatever the garden route: in the original the
garden's draws and duration shape it, but the Amiga front end draws no game
RNG, and the host reference keeps the pre-W1.14 walk straight into the well
(`useCaptureGarden`) only as the checkpoints' capture path.
Every world-1 upgrade works in play, each on an `upgrade-<ids>-v<variant>`
route (Makefile `UPGRADE_ROUTES`; [upgrade coverage](upgrade-coverage.md)).
