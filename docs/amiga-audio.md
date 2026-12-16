# Amiga sound effects

How the caverns' and catacombs' sound effects play on Paula, including the
source rules the port keeps, the conversion, the mixer and the scene banks.
W2 built it (2026-11-09 to 2026-11-22); music is still deferred (WM in
[open work](open-work.md)).

Scope set by the user on 2026-11-09: world 1's **sound effects** on Paula.
**Music is deferred** (see WM): every song is Ogg Vorbis and will have to be
recomposed for a tracker later. Sounds that are needlessly long may be left
out. Quality is an experiment, with Chip RAM kept in check. User decisions
(2026-11-09):
- **Chip:** spend it generously and get in as many sounds as fit, instead of
  setting a small budget.
- **No streaming:** nothing streams from Fast RAM. A long sound is cut to fit
  Chip, or dropped.
- **Panning:** four hard-panned voices, as Amiga players expect. Some of them
  will later go to music.

The inventory generator `tools/sound-inventory.py` lists each referenced
sound with its size at 8,363 Hz after the −30 dB crop, scenes, callers and
verdict. It takes a closure over room objects, events, scripts and creations,
using the symbols in each area's patterns. `--check` verifies the generated
table. [Sound inventory](sound-inventory.md)
- **What world 1 reaches:**
  - 114 objects reach 181 sounds. 158 of them are kept or cut.
  - The rest are dropped:
    - music (WM);
    - water and oxygen sounds;
    - the wood and metal box breaks of areas 2 and 4 (the catacomb bank
      policy below admits the wood sounds);
    - the PC-only menus;
    - `sfxNull`;
    - six that world-1 code requests but never reaches in the pinned build
      (W2.6, reasons in the inventory): `sndGem` 4 (its item sits in a case
      nothing opens), `sndCaseBreak` 10, `sndCoinbounce1` 14,
      `sfxShopSelect` 107 (Shop menu state 0 never runs while open),
      `sfxGemBoostLow` 159 and the void ambience `amb1` 191.
- **Sizes of the short sounds:**

  | Scene | Short sounds |
  |---|---:|
  | Gameplay | 288 KiB |
  | Shop | 40 KiB |
  | Front end | 33 KiB |
  | Results | 23 KiB |
  | Clear | 11 KiB |
  | Pause | 6 KiB |

  The garden's foliage footsteps and landings (51-54, 69-72) are in the
  front end too.
- **Long sounds, to be cut:**
  - the seven time-field winds 349–355 (5.7–8.4 s each, 411 KiB);
  - `sfxFalling` 186 (an 8 s loop);
  - `sfxTitleAppear` 188 (3.6 s);
  - the jetpack loop 343 (2 s).
- **Original playback rules:**
  - GameMaker runs 32 channels (`audio_channel_num(32)`).
  - `soundPlay` carries a priority and a cut-previous flag.
  - `soundPlayOL` adds a category (footsteps, gunshot, gunwall, merchant,
    enemymove, music, waterEnemy, waterThings, UI, boss) and cuts the
    category's previous sound. Its `enemymove` and `waterEnemy` categories
    skip sounds from offscreen callers.
  - Gain is the asset volume × `global.gameVolume` × `audio_master_gain`.
  - Pitch changes: low ammo +0.8, the death and results progress bars, and
    `objPlayer_n` Alarm 8.
- **Audio state can gate gameplay RNG:**
  - `soundLand` draws its sample (`irandom_range`) only while
    `sfxGunRecharge` 27 is not playing.
  - `goalTimeField`'s Collision and the clear screen's `Result` Step draw a
    wind (`choose` of seven) only while `global.voidWind` is not playing.
  - The port must therefore know when the original sample would still be
    playing, as its source duration in 60 Hz ticks, independent of any
    Amiga cut.
  - The other audio reads (`bgmDuck`, `gunshotStop`, `levelBeginCue`,
    `sfxGemBoostLow`) only affect audio.
- **RNG audit:** the compact `GameplayWorld` (the Amiga's shipping path)
  consumes every world-1 sound draw (the inventory's table) except the
  Exploding Knees and decoy-balloon ones, which belong to W1.9.
- **What exists today:**
  - `SoundPlayScript`, `TimeFieldWind`, `BulletWallSound` and the
    `RunSession` hooks drive the registered owners.
  - The compact world, shops, run session, pause menu, clear screen,
    results and front end write `SoundRequests` (W2.3) at every world-1
    call site except the W1.9 upgrades' (see W1.9). W2.6 added the laser's
    wall hit 15, bullets and casings stopping on the shop table (metal
    32/33) and the keeper's invisible wall (rock 34/35, also its footsteps
    and landings), the frog-against-frog bump (`enmFrog` Collision with
    `enmFrog`, after the enemy Steps), and the garden's footsteps and nap-wake
    landing. The floor material for footsteps and landings is approximated
    from three probes under the player; the garden's sample choice uses its
    own stream because the front end has no game RNG.
  - **Conversion (W2.2):** every class at 8,363 Hz with a -24 dB crop; the
    seven winds as 1.5 s swells, `sfxFalling` a 1 s loop, the jetpack a
    0.5 s loop and the title sting 2.5 s, chosen in
    `tools/sfx-bank-policy.json` on the listening page that
    `tools/sfx-bank.py --preview` builds (ffmpeg, for listening only).
    Since WI.4 (2026-11-23) the banks are the converter's
    (`tools/install-data/audio.c`, run by `tools/pack-amiga-sfx.py`): Tremor
    decodes the Ogg effects, our polyphase FIR resamples to the exact Paula
    rate (3,546,895 / 424 Hz; ffmpeg went to a whole 8,365 Hz), and the cuts
    and normalisation are integer, so the host and the Amiga write the same
    bytes. Those samples are the reference.
    Paula's minimum period (124) bounds pitch × rate: at 8,363 Hz the guns'
    1.8 and the progress-bar fill's 2.2 fit.
  - **Routes:** `make test-sound-routes` checks the menus driver and eight
    slice routes against `tests/data/sound-routes`: world one (variant 119),
    the hard-mode death in 1-2, and six coverage variants
    (`SOUND_COVERAGE_ROUTES`; `-tour` adds `DOWNWELL_SLICE_SHOP_TOUR`, a
    climb onto the shop's cases after the visit). Together with the native
    menus route (the pause menu's six) they play all 158 kept sounds but the
    eight W1.9 ones.
  - **The Paula mixer (W2.4)** plays every sound in the normal build (W2.6):
    - `PaulaMixer.h` holds the portable plan and sequencer, and
      `AmigaPaulaAudio` is the hardware driver. It plays the DWSX pack that
      `tools/pack-amiga-sfx.py` makes from the W2.2 bank.
    - `make test-paula-mixer` runs the unit checks and the route replays.
    - `make verify-amiga-paula-mixer` plays every sound and the mixer
      exercises in FS-UAE and compares the recording with the host render.
      It runs in real time, so it needs a quiet host: under load the SDL
      disk capture drops chunks.
    - **Wiring (W2.6):** at the top of every main-loop iteration (after the
      previous one's bank changes) and before a results restart,
      `DownwellAmiga.cpp` drains the front end's ring, then the run's, into
      `AmigaSoundBanks::audio()` and calls `frame()`; a silent mixer returns
      at once. The pause menu's volume option (`masterGain`) is the mixer's
      master gain. It defaults to 1.0 rather than the original's 0.6, so a
      full-scale sound plays at Paula volume 64. The scene collision candidate build's
      goal-field winds go through the run's ring (`AmigaRunSoundAudio`);
      `AmigaWindAudio` remains only in its probe
      (`verify-amiga-wind-audio`).
    - **Native checks:** `tools/verify-world-one-native.py` and
      `tools/verify-menus-native.py` read the mixer's voice table at every
      input sample and require that nothing is missing from the loaded
      banks, that no pack fails and that every sound the host route plays
      starts natively. The host route logs carry the bank set
      (`SoundRequestLog::banks`), and `make test-paula-mixer` replays them
      through those packs.
  - **Scene banks (W2.5):** `AmigaSoundBanks` owns the mixer and four Chip
    packs from `tools/pack-amiga-sfx.py`, each sound in exactly one except
    that front-end sounds the run also plays are in both run and front:
    - `Downwell.sndrun` (410,262 bytes): gameplay, shops and pause, plus
      what they share with clear and results. Resident (slot 0) from
      gameplay entry, after the cavern atlas, until the run leaves for the
      front end, so across Retry, pause, shops, clear and results.
    - `Downwell.sndfront` (62,092): the front end, only while no run bank is
      resident.
    - `Downwell.sndresults` (18,828) and `Downwell.sndclear` (7,108): loaded
      over the run bank (slot 1) while those screens show; the clear bank is
      freed before the next level reloads the atlas.

    A pack loads only if the largest Chip block keeps 16 KiB beyond it, and
    a failed load leaves that bank silent (`gDownwellSoundBankFailures`).
    Measured at 1 MiB in W2.5: 600,104 bytes free in the front end, 45,992
    (largest block 45,944) in gameplay, and 27,160 on the results screen.
    W2.6 since shrank the run pack by 23,964 bytes (dropping the unreachable
    sounds, mostly the void ambience loop) and grew the front pack by 15,264
    (the garden's footsteps and landings and `sfxDissipate` 187).
    `chip_memory_watch.gdb` prints `SOUND_BANKS` at every file load, and
    `verify_scenes.gdb` and `verify_clear.gdb` assert the bank sequence.
- **Memory:** measured on 2026-11-20 with the normal 1 MiB build in level
  1-1 (outside a shop): 476,576 bytes of Chip are free, 476,520 of them in
  one block, so about 465 KiB. Startup leaves 651,136.

## Catacomb sound bank

The resident run bank includes the catacomb effects. Obake uses 127–129,
Gas Chaser and Gas Wander share 130–131, Skeleton uses 132–134, Jumpy Skull
uses 135–141, Wander Skull uses 143–145, wood boxes use 175–178, and spike
traps use 189–190. The relevant VM events never assign a playing voice to
Wander Skull's `myAngryVoice`, so the unused loop 142 is absent.

The catacomb class keeps Paula period 424 and crops quiet tails at −18 dB.
The run pack is 474,926 bytes, including its directory, against the 476,160
byte resident budget enforced by the packer. The existing samples retain
their rates, gains and cuts. The clear and results overlays use the scene
slot over the run bank.

`make test-world-two-sound-bank` checks the two host route summaries and
replays their sound commands through the scene banks. The normal A1200
replays sample the Paula voices through the aquifer handoff and check for
missing sounds, failed loads and sounds that never start. [Catacomb routes](natural-route-verification.md#catacomb-routes)

## Mixer cost

W2.4's mixer costs, from the probe on the A500 (raster lines of about
64 µs):

- **VBlank service:** at most 6 lines.
- **`submit` of a play:** about 2.4 lines on a free channel, or 4.9 when it
  steals. A gain costs about 4.
- **`frame()`:** about 6.6 lines for each channel whose sound changed, at
  most four a frame. A play only claims a channel; the final sound's bank
  entry, period, length and volume are worked out once, at publish.
- **Worst case:** the world-one route's worst tick (17 plays) should cost
  about 110 lines (7 ms) on that update. The mean tick is about 2 requests.
- **Idle:** idle channels cost nothing but Paula DMA, with no per-update
  scans. `frame()` returns at once while no voice plays and nothing is
  published.
- **Memory:** about 500 bytes of any memory for the plan, sequencer and
  mailbox, plus the 8-byte Chip silent word and the bank.
- **Wired (W2.6):** the longest VBlank service on the world-one and
  hard-mode death routes is 8 lines.

## Recording check

`make verify-amiga-paula-mixer` plays every sound and the mixer exercises in
FS-UAE and compares the real-time recording with the host render
(`tools/compare-paula-recording.py`). The capture drops 60 ms buffers, at
times one every 2-3 s even on a lightly loaded host: the comparer reports
differences next to a drop as capture loss and still fails stray sound and
anything away from a drop. When a run excuses sounds, record again until each
has matched once. On 2026-11-22 one run lost 25 buffers and excused sounds
19, 26, 34, 60, 109 and 342; the next lost 2 and matched every sound.
