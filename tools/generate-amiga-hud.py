#!/usr/bin/env python3
"""Convert selected recovered art to planar Amiga 2bpp data plus a mask."""

import argparse
import configparser
import hashlib
import json
import math
import os
import struct
import sys
import tempfile
from pathlib import Path

from PIL import Image
# This exporter is also loaded by path by the host pixel-oracle tests.
sys.path.insert(0, str(Path(__file__).resolve().parent))
from amiga_scene_contract import GAME_IDS, CAVERN_IDS, CATACOMB_IDS, AQUIFER_IDS, UPGRADE_PLAYER_IDS, BANK_BUDGETS, VERSION as SCENE_CONTRACT_VERSION, require_budget
from amiga_scene_contract import BLUE_FRAME_OFFSET


MAGIC = b"DWAP"
VERSION = 2
SOURCE_SHA256 = "c07daf5fbe940ae0a19503b5ba5137a56ee492753b1cea34b276a5cf7545fdb8"
HEADER = struct.Struct(">4sHHI8s")
RECORD = struct.Struct(">HHhhHHHHII")

# Exact resources needed by the first native HUD and gameplay milestones.
SELECTIONS = {
    "clear": {
        **{ident: None for ident in sorted(UPGRADE_PLAYER_IDS)},
        # Result Draw uses the current and incoming area border columns.
        **{ident: [7, 13] for ident in (51, 74, 72, 70, 55)},
        # scrUpgrades' resource IDs, frame 0 as drawn by Result Draw, and
        # frame 1, the HUD's owned-upgrade icon (W1.44), for upgrades.
        **{ident: [0, 1] for ident in (524, 528, 512, 520, 518, 521, 522,
            506, 507, 508, 509, 510, 511, 516, 523, 525, 529, 530,
            531, 532, 533, 534, 535)},
        152: [0],
        # W1.48 scrResult's level-up flash sprFxLevelUp, cropped; the scene
        # copies one frame's mask at a time into its Chip bank.
        113: None,
    },
    # Bank separately: gameplay's resident Chip allocation has little headroom.
    # Full-size menu icons are frame 0; the cased world objects use frame 1.
    "shop": {
        143: [0], 147: [0], 149: [0], 150: [0], 151: [0], 152: [0],
        484: None,  # animated shop cursor, plus offline 270-degree variants
        489: [0],  # description panel
        498: [1, 2, 3],  # case-number cursor overlay
    },
    # Separate scene pack: do not make results-only art resident throughout
    # gameplay. All conversion remains host-side, including unlock portraits.
    "results": {
        25: None, 26: None, 28: None, 29: None,
        401: None,  # sprResultStuff
        402: None,  # sprProgress
        403: None,  # sprNumbers
        407: None,  # sprProgPop
        422: None,  # sprPixel
        489: None,  # sprShopDesc
        733: None,  # sprDitherFade
    },
    # W1.10 pause menu and its sub-menus: sprDitherFade bands and
    # sprProgress. The runner and gem of the PALETTE screen are game-bank art.
    "pause": {
        402: None,  # sprProgress
        733: None,  # sprDitherFade
    },
    "hud": {
        378: [2],    # sprHudHpGaugeBar heart-piece dividers
        376: None,   # sprHudCurrency
        408: None,   # sprTabletBorder
        413: None,   # sprSpriteNumber (white/red/black digit banks)
        414: None,   # sprSpriteSlash
        415: None,   # sprPcHudHpGauge
        416: None,   # sprPcHudStammoGauge
        418: None,   # sprPcHudStammoPop
        419: None,   # sprPcHudStammoCharge
        421: None,   # sprPcHudStammoDivide (also first filled row)
    },
    "game": {
        114: None,   # Drowning damage spark.
        722: None,   # Oxygen icon and collectible bubbles.
        725: None, 726: None,  # Player oxygen ring and its refill frames.
        **{ident: None for ident in range(539, 549)},  # Aquifer tanks, coral and pickup.
        # W1.7 scrDrawHud4x3's owned-upgrade icons: global.ug[n][2], frame 1.
        # They live here, not in the HUD bank, which must leave the garden
        # region room for a 31,104-byte cover mask.
        **{ident: [1] for ident in (524, 528, 512, 520, 518, 521, 522,
            506, 507, 508, 509, 510, 511, 516, 523, 525, 529, 530,
            531, 532, 533, 534, 535)},
        0: None,     # sprPlDead
        1: None,     # sprPlayerSpin
        3: None,     # sprPlayerShoot
        12: None,    # sprPlayerLegswing
        15: None,    # sprPlayerBalancing
        27: None,    # sprPlayerRunExg
        31: None,    # sprPlayerIdle
        37: None,    # sprPlayerAir
        20: [0],     # sprPlayerWall: W2.3 wall-kick pose (frame 0 only)
        # W1.10 styleSet's idle, run and air art for styles 1-4.
        25: None, 26: None, 28: None, 29: None,
        32: None, 33: None, 34: None, 35: None,
        38: None, 40: None, 42: None,
        409: None,   # sprHardSkull (style select)
        43: None,    # sprLocked
        44: None,    # sprSelectArrow
        51: None,    # sprTile1
        72: None,    # sprTileAquifer1
        723: None, 724: None,  # Water entry and exit splash.
        734: [0], 735: [0],   # Normal and hard WaterLine.
        74: None,    # sprTileCtest
        76: None,    # sprTileSurface
        84: None,    # sprSmoke: all nine source animation frames
        85: None,    # sprFxSmokeball: six bone-impact frames
        91: None,    # sprDebris: six frames, default/area-four debris
        92: None,    # sprWaterSplash: eight default-Draw consumption-blood frames
        96: None,    # sprFlashBall: source shader light/dark classes
        101: None,   # sprFxBulletHitWall: eight source impact frames
        102: None,   # sprFxExplosionS: corpse expiry, twelve planar frames
        115: None,   # sprDebrisRock: four frames, areas one/three/five
        116: None,   # sprDebrisWood: four frames, area two
        117: [0],    # sprLight: opaque-black shade coverage for effect composition
        127: None,   # sprTouchWide (generated wide trigger presentation)
        133: None,   # sprGemSmall
        134: None,   # sprGemLarge
        111: None,   # sprFxAmmoCharge: GunModule pickup effect
        139: None,   # sprModBtry
        140: None,   # sprModHeart
        141: None,   # sprModText: GunModule gun letters
        143: [1],    # cased battery
        147: [1],    # cased car battery
        149: [1],    # cased curry
        150: [1],    # cased energy drink
        151: [1],    # cased sushi
        152: [1],    # cased rice ball
        153: None,   # sprBat
        154: None,   # sprBatHit
        157: None,   # sprBatHang
        162: None,   # sprBatHangWall
        163: None,   # sprEnmSnake
        164: None,   # sprSnakeAir
        166: None,   # sprFrogIdle
        168: None,   # sprFrogAir
        170: None,   # sprFrogPrepare
        172: None,   # sprFrogDead: initial corpse artwork, planar only
        112: None,   # sprFxImmuneSpark: bullet-immune turtle hit
        94: None,    # sprJumpSmallerFx: landing and turn dust (both halves)
        95: None,    # sprJumpFx: jump dust
        158: None,   # sprBatDead (W1.6 corpses, planar only)
        165: None,   # sprSnakeDead
        179: None,   # sprSnailDead
        281: None,   # sprCrawlerDead
        88: None,    # sprFxPoisonSmoke (Squid ink)
        324: None,  # sprSquid
        325: None,  # sprSquidHit
        326: None,  # sprSquidDead
        335: None,   # sprTurtle
        336: None,   # sprTurtleHit
        337: None,   # sprTurtleDead (also used by the ground turtle)
        **{ident: None for ident in range(338,347)},  # Mohawk, Red Jelly and Jellofish
        173: None,   # sprFrogDamage
        175: None,   # sprEnmJellyHit
        176: None,   # sprEnmWhiteJelly
        177: None,   # sprEnmSnail
        178: None,   # sprEnmSnailHit
        181: None,   # red-ball directional eyes (source IDs retained)
        182: None,
        183: None,
        184: None,
        185: None,
        186: None,   # sprGroundedTurtle
        187: None,   # sprGroundedTurtleFall
        188: None,   # sprGroundedTurtleWalk
        205: None,   # sprEnmSkeletonHit
        206: None,   # sprSkeletonDead (planar; corpse motion is not DMA-owned)
        207: None,   # sprEnmSkeletonThrow
        208: None,   # sprEnmSkeletonIdle
        278: None,   # sprCrawler
        369: None,   # bgNightsky
        457: None,   # sprBulletLeak: bulletCasing
        467: None,   # sprLeakBullet: bulletCasing with Hot Casing (W1.9)
        655: None,   # sprTitleSparkle1: objTitle's garden smoke (W1.35)
        656: None,   # sprTitleSparkle2
        458: None,   # sprBulScatter2 (six-frame gem-high projectile)
        459: None,   # sprBulScatter1 (six-frame usual gunboot projectile)
        460: None,   # sprSkeletonBone
        465: None,   # laser projectile and trail, gem-high
        466: None,   # laser projectile and trail
        472: None,   # spread-gun projectile
        473: None,   # spread-gun projectile, gem-high
        471: None,   # sprBlast: fourteen frames, offline mirrored planar art
        461: None,   # spSplosion1: W1.9 Rocket Jump's bulletBlast, mirrored planar art
        # W1.9 effect-surface art (drawFx, CPU only): bulletExplosion1 and
        # explosionSmall in quarter turns and both facings, and objDrone.
        463: None,   # sprExplosion32RedOutline
        470: None,   # sprExplosion16Outline
        131: None,   # sprDrone
        526: None,   # sprDecoyBalloon (Heart Balloon before its first held Step)
        700: None,   # sprHeartBalloonPull
        701: None,   # sprHeartBalloon
        21: None,    # sprJetL (Safety Jetpack flame)
        22: None,    # sprJetM
        23: None,    # sprJetS
        480: [0],    # sprShopCounter
        481: [0],    # sprShopTable
        482: None,   # registered case: intact, flashing and opened frames
        485: None,   # merchant idle
        486: None,   # merchant thanks
        487: None,   # merchant angry/blink
        493: [0],    # sprShopSign at the catacomb shop entrance
        496: None,   # merchant goodbye
        497: None,   # merchant confused
        # Keeper hat 725 contains blue source pixels; its area-palette
        # contract must be resolved before admission to this four-pen pack.
        707: None,   # interaction sign, offline planar and DMA variants
        550: None,   # sprScattered (generated plants)
        551: None,   # broken scenery, retaining the selected intact frame
        568: None,   # sprDungTorch
        569: None,   # sprGemChunk
        573: None,   # sprSpikeTrap: four bases, four spike heights (C1.2)
        574: None,   # sprSpikeTrapRusty (C1.2)
        575: None,   # sprCatacombThings (C1.2)
        580: None,   # sprCobweb32 (C1.2)
        581: None,   # sprChain: hung and hanging free (C1.2)
        242: None,   # sprJumpySkullIdle (C1.3)
        244: None,   # sprJumpySkullJump (C1.3)
        245: None,   # sprJumpySkullDmg (C1.3)
        119: None,   # sprSuperFlashRed (Wander Skull's first hit)
        192: None,   # sprObake
        194: None,   # sprObakeDmg
        195: None,   # sprObakeDead
        203: None,   # sprObakeAscend
        229: None,   # sprDskullDead
        230: None,   # sprSkullCalm
        231: None,   # sprSkullHit
        232: None,   # sprSkullAngry
        233: None,   # sprDarksoulEyes1
        236: None,   # sprDarksoulEyesAngry
        705: None,   # sprFxWhiteSplash
        570: None,   # sprGemChunkBreak: flashing and opened chunk
        571: None,   # sprChunkSparkle1 (gem chunk Alarm 1)
        572: None,   # sprChunkSparkle2
        118: None,   # sprSuperFlash (opened gem chunk)
        704: None,   # sprFxRedSplash: steering trails/deaths, quarter turns
        711: None,   # sprFxFireRed (TorchFire particles)
        712: None,   # sprFxFireWhite
        83: None,    # sprFxSmallSmoke (doused TorchFire particles)
        601: None,   # gem-high laser muzzle
        602: None,   # sprFxBoingRed (gem-high muzzle)
        603: None,   # sprFxBoingball (usual gunboot muzzle)
        605: None,   # sprFxImpactSplosion: blast impact, three frames
        713: None,   # sprItemNotif: battery/heart notice icon
        631: None,   # sprTree
        634: None,   # sprGrassLay (a shot objGrass)
        635: None,   # sprGrass
        636: None,   # sprGrass2
        637: None,   # sprGrass3
        638: None,   # sprGrass4
        640: None,   # sprBench
        642: None,   # sprWell2
        646: None,   # sprTrees
        654: None,   # sprTitleFade
        729: None,   # infosp
        695: None,   # sprControls
        696: None,   # sprDevolverLogo
        702: None,   # sprRedBall
        703: None,   # sprRedballStun
        289: None,   # sprEyefish (hard mode)
        291: None,   # sprEyefishDead (hard mode corpse, planar only)
        352: None,   # sprNeonRedBall (hard mode)
        733: None,   # sprDitherFade
        # W1.7 combo and streak HUD. The bar's 1-pixel columns (393 frames
        # 1 and 4) are native fills; only its caps are art.
        393: [0, 2],  # sprGemBar end caps
        394: None,   # sprGemBarSr
        395: None,   # sprGemBarSl
        397: None,   # sprGemhighMotion
        400: None,   # sprGemsickMotion (pugLessResist)
        404: None,   # sprComboNumber: digits, "+", gem, battery, heart
        405: [0],    # sprComboReward ("COMBO REWARD!")
        406: None,   # sprComboExc ("COMBO!")
        # W1.10 timerNumber (pause Options > Timer): digits and the colon.
        403: [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11],  # sprNumbers
    },
}

# Living player poses (PlayerMotion::spriteId(false)) with afterimages.
AFTERIMAGE_PLAYER_IDS = (1, 3, 12, 15, 20, 27, 31, 37, 25, 26, 28, 29, 32, 33, 34, 35, 38, 40, 42)

TEXT_SELECTIONS = {
    # English DeathMenu labels from language.ini. Uncoloured font masks allow
    # the backend to reproduce black outlines and selected red/white layers.
    "results": {
        65300: "GAME OVER",
        65301: "RETRY",
        65302: "STYLE SELECT",
        65303: "SURFACE",
        65304: "MAXED!",
        65305: "STYLE UNLOCKED",
        65306: "PALETTE UNLOCKED",
        **{65320 + digit: str(digit) for digit in range(10)},
        65330: "/",
        # W1.10 unlockNotice names (styleName1-4 and the shaderAr palette
        # names) composed from top-left glyphs at 64800 + code, as in pause.
        **{64800 + ord(c): c for c in "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"},
    },
    # W1.10: one uncoloured font-2 mask per printable ASCII character at
    # 64800 + code, left-aligned with eight-pixel advances, so the pause
    # menus compose arbitrary text (palette names, records, option values)
    # with the red, white and black-outlined layers of draw_text.
    "pause": {64800 + code: chr(code) for code in range(33, 127)},
    "game": {
        65000: "STYLE SELECT",
        65001: "USUAL STYLE",
        65002: "standard",
        65003: "LOCKED!",
    },
}

# Splash stage 3 is a static 4:3 composition.  Keep its six bounded strings
# as ready-to-blit outlined assets so the 68000 never runs a glyph compositor.
CREDIT_TEXT_SELECTIONS = {
    "game": {
        65200: ("a game by\nOJIRO FUMOTO", "white"),
        65201: ("@MOPPIN_", "red"),
        65202: ("EIRIK SUHRKE", "white"),
        65203: ("@STROTCHY", "red"),
        65204: ("JOONAS TURNER", "white"),
        65205: ("@KISSAKOLME", "red"),
    },
}

# Splash credits are centred on these recovered application-surface X
# coordinates.  Their visible pixels must stay there, but the A500 cache
# composer must start every masked blit on a word boundary: the OCS blitter's
# shifted B channel otherwise carries pixels from the end of one row into the
# beginning of the next.  Transparent left padding moves the record origin by
# the same amount, preserving the visible placement while aligning the blit.
CREDIT_TEXT_ANCHOR_X = {
    65200: 190,
    65201: 190,
    65202: 278,
    65203: 278,
    65204: 102,
    65205: 102,
}

# The recovered streak counter uses font 2 and is drawn over the playfield by
# the fixed HUD layer. IDs 65100..65109 are offline decimal glyphs used by
# native dirty-HUD composition for arbitrary counters. Obsolete whole-number
# strings 10..99 are unnecessary now that counters compose these ten glyphs.
TEXT_SELECTIONS["game"].update({65100 + value: str(value)
                                for value in range(10)})
TEXT_SELECTIONS["game"][65110] = "-"  # Moving damage text uses the same font bank.
# W1.4 moduleText/itemNotif: the gun-name letters of bStatInitLevel1 and the
# notice's "+", single font-2 glyphs at 65120 + (letter - 'A') and 65111.
GUN_TEXT_LETTERS = "ABCEGHILMNOPRSTUY"
TEXT_SELECTIONS["game"][65111] = "+"
TEXT_SELECTIONS["game"][65112] = "!"  # W1.6 fxRisingText "EMPTY!"
TEXT_SELECTIONS["game"].update({65120 + ord(letter) - ord("A"): letter for letter in GUN_TEXT_LETTERS})
# W1.7 levelNumber "CAVERN-n": V is the only letter the gun names lack.
TEXT_SELECTIONS["game"][65120 + ord("V") - ord("A")] = "V"
# W1.8 merchant speech (English shopSold, shopGreet*, shopBye*, shopPoor,
# shopWhat*, and the literal "?"): D, K and W are the letters still missing.
TEXT_SELECTIONS["game"][65113] = "?"
TEXT_SELECTIONS["game"][65114] = "."  # Fractional oxygen values.
TEXT_SELECTIONS["game"].update({65120 + ord(letter) - ord("A"): letter for letter in "DFKQW"})

# The original 320x800 style-transition sprites are almost entirely opaque
# black.  Only the 160x80 gradient edge that crosses the logical playfield
# needs packed opacity; the native renderer pads it into an immutable PF2
# mask with transparent/solid rows before presenting the scene.
DITHER_STRIPS = {
    "game": {
        65004: (129, 80, 0),    # visible centre of sprEnterDither's top edge
        65005: (128, 80, 720),  # visible centre of sprVertDither's bottom edge
    },
}

# sprTitleFade is centred at an eight-pixel destination offset in the wide
# garden cache.  Give that use a host-generated, word-aligned form so the
# 68000 never asks the blitter's shifted B channel to carry a mask between
# rows.  The original resource remains available for the already aligned
# narrow well-entry cache.
MENU_TITLE_ALIGNED_ID = 65400
MENU_TITLE_LEFT_PADDING = 8


# Chip RAM holds only the current scene's art. The "game" profile is split
# into banks after encoding, so every record keeps its ID, pixels and layout:
# - boot: splash publisher/controls/credits art and the dither fade. It is
#   composed into the splash cache once and never needed again.
# - front: garden scenery, title, garden hardware sprites and style select.
#   The menu prepares style select while the garden is shown, so both are
#   resident together. It is loaded again whenever gameplay returns here.
# - game: explicitly admitted gameplay records, currently resident throughout.
# Unknown records fail admission; adding an exporter is not a residency policy.
# Garden scenery keeps only the frames AmigaMenu's seed-2 creates select;
# amiga-menu-test checks every draw-list frame against the front bank.
# W1.16: objGrass sways (image_speed 0.15-0.25 over four frames) and a bullet
# lays it down (sprGrassLay 634): the garden draws it over its composed
# foreground every frame, so all its frames stay live in the bank.
GARDEN_GRASS_IDS = {634, *range(635, 639)}
BOOT_BANK_IDS = {695, 696, 733, *range(65200, 65206)}
FRONT_BANK_FRAMES = {
    369: {0}, 631: {1}, 634: {0}, **{grass: {0, 1, 2, 3} for grass in range(635, 639)},
    640: {0}, 642: {0}, 646: {1}, 729: {0},
}
# W1.10: style select's other styles (run bobs 65504-65507 and their DMA
# icons 65514-65517), names, descriptions, HARD MODE and the skull.
STYLE_RUN_IDS = {27: 65500, 25: 65504, 26: 65505, 28: 65506, 29: 65507}
STYLE_TEXT_IDS = {*range(65021, 65025), *range(65026, 65031)}
FRONT_BANK_IDS = {43, 44, 409, 65401, *range(65000, 65006), *range(65510, 65518),
                  *range(65500, 65508), *STYLE_TEXT_IDS, MENU_TITLE_ALIGNED_ID}
# Copied into front because its scenes read them from the same bank: the
# garden's well-surface tile, the style border tiles, the player run
# frames the verification-only style oracle draws, style select's
# confirmation flash (sprSuperFlash, W1.42) and hard mode's smoke (fxSmoke's
# sprite 84, W1.47).
FRONT_SHARED = lambda ident, frame: (ident, frame) in ((76, 0), (51, 7), (51, 13)) or ident in (27, 84, 118)
# Includes the scalar style oracle as well as the retained renderer. Garden
# title/scenery and its writable hardware sprites retire before this subset.
FRONT_STYLE_IDS = {27, 43, 44, 51, 84, 118, 409, 65401, *STYLE_TEXT_IDS,
                   *range(65000, 65006), *range(65500, 65508), *range(65510, 65518)}
# The uncropped title fade is a host oracle only; targets use the aligned form.
DROPPED_IDS = {654}


def scene_banks(encoded):
    banks = {"game": [], "boot": [], "front": []}
    for item in encoded:
        ident, frame = item[0]["id"], item[1]
        if ident in DROPPED_IDS:
            continue
        if ident in AFTERIMAGE_PLAYER_IDS and frame >= 1024:
            banks["game"].append(item)  # W1.7 afterimages, W1.11 red: gameplay only
            continue
        if ident in BOOT_BANK_IDS:
            banks["boot"].append(item)
        elif ident in FRONT_BANK_FRAMES:
            if frame in FRONT_BANK_FRAMES[ident]:
                banks["front"].append(item)
        elif ident in FRONT_BANK_IDS:
            banks["front"].append(item)
        elif ident in GAME_IDS:
            banks["game"].append(item)
            if FRONT_SHARED(ident, frame):
                banks["front"].append(item)
        else:
            raise ValueError(f'asset {ident} frame {frame} has no scene owner')
    return banks


def require(condition, message):
    if not condition:
        raise ValueError(message)


def pixel_to_pen(pixel):
    red, green, blue, alpha = pixel
    if alpha == 0:
        return 0
    if (red, green, blue) == (255, 255, 255):
        return 1
    if (red, green, blue) == (255, 0, 0):
        return 2
    if (red, green, blue) == (0, 0, 0):
        return 3
    raise ValueError(f"HUD pixel is outside the exact four-pen palette: {pixel}")


def red_splash_canvas(canvas):
    # sprFxRedSplash is authored in (255,1,1), visually the HUD red. Map only
    # that reviewed colour to pen 2; any other colour still fails.
    mapped = canvas.copy()
    for y in range(canvas.height):
        for x in range(canvas.width):
            pixel = canvas.getpixel((x, y))
            if pixel[3] and pixel[:3] == (255, 1, 1):
                mapped.putpixel((x, y), (255, 0, 0, pixel[3]))
    return mapped


def flash_palette_canvas(canvas):
    # Resource-96-only mapping, audited against shaderTemplate. This is not
    # arbitrary grayscale quantization: intermediate shades may map to blue.
    # Preserve opaque dark pixels as pen 3, never transparent pen 0.
    mapped = canvas.copy()
    for y in range(canvas.height):
        for x in range(canvas.width):
            pixel = canvas.getpixel((x, y))
            if pixel[3] == 0:
                continue
            require(pixel in ((254,254,254,255), (7,7,7,255)),
                    "unreviewed flash-ball color")
            mapped.putpixel((x,y), (255,255,255,255) if pixel[0] == 254 else (0,0,0,255))
    return mapped


def planar_overlap(left, right):
    """Largest word-aligned suffix/prefix match, without copying every length."""
    limit = min(len(left), len(right)) & ~1
    if not limit:
        return 0
    at = left.find(right[:2], len(left) - limit)
    while at >= 0:
        size = len(left) - at
        if not (size & 1) and left[at:] == right[:size]:
            return size
        at = left.find(right[:2], at + 1)
    return 0


def planar_payload_order(streams):
    """Deterministic offline overlap ordering; no target decompression needed."""
    unique = sorted(set(streams), key=lambda data: (-len(data), data))
    standalone, contained = [], []
    for data in unique:
        for previous in standalone:
            at = previous.find(data)
            while at >= 0 and at % 2:
                at = previous.find(data, at + 1)
            if at >= 0:
                contained.append(data)
                break
        else:
            standalone.append(data)
    originals = standalone[:]
    payload = bytearray()
    ordered = []
    while standalone:
        best_overlap, best_index = -1, 0
        for index, data in enumerate(standalone):
            overlap = planar_overlap(payload, data)
            # Stable ties favor larger streams, then lexical byte order.
            if overlap > best_overlap:
                best_overlap, best_index = overlap, index
        data = standalone.pop(best_index)
        payload.extend(data[best_overlap:])
        ordered.append(data)
    # A single growing tail can consume a useful successor too early. Select
    # disjoint overlap paths globally; each stream has at most one predecessor
    # and successor, and union/find rejects cycles. Stable source ranks break
    # ties, independently of input iteration order.
    count = len(originals)
    parent = list(range(count))
    before, after = [-1] * count, [-1] * count
    def root(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i
    edges = []
    for i, left in enumerate(originals):
        for j, right in enumerate(originals):
            if i != j:
                overlap = planar_overlap(left, right)
                if overlap:
                    edges.append((-overlap, i, j))
    for _, i, j in sorted(edges):
        if after[i] == -1 and before[j] == -1 and root(i) != root(j):
            after[i], before[j] = j, i
            parent[root(j)] = root(i)
    paths = []
    for i in range(count):
        if before[i] == -1:
            while i != -1:
                paths.append(originals[i])
                i = after[i]
    def packed_size(order):
        data, blocks = bytearray(), {}
        for stream in order + contained:
            intern_planar(stream, data, blocks)
        return len(data)
    # Path selection is a heuristic, not a minimum-superstring claim. Retain
    # the earlier tail ordering whenever its actual packed result is smaller.
    if packed_size(paths) < packed_size(ordered):
        ordered = paths
    return {data: index for index, data in enumerate(ordered + contained)}


def intern_planar(data, payload, blocks):
    """Share only word-aligned immutable regions, never writable DMA records."""
    if data in blocks:
        return blocks[data]
    # A stream can also span the join between two earlier immutable streams.
    at = payload.find(data)
    while at >= 0:
        if at % 2 == 0:
            blocks[data] = at
            return at
        at = payload.find(data, at + 1)
    # All calls precede writable DMA payloads. Reuse a matching tail while
    # keeping each asset's complete planar/mask stream contiguous.
    overlap = planar_overlap(payload, data)
    offset = len(payload) - overlap
    payload.extend(data[overlap:])
    blocks[data] = offset
    return offset


def frame_canvas(sprite, frame, items, pages):
    item = items[frame["texturePageItemId"]]
    source = pages[item["texturePageId"]].crop((
        item["sourceX"], item["sourceY"],
        item["sourceX"] + item["sourceWidth"],
        item["sourceY"] + item["sourceHeight"],
    ))
    if source.size != (item["targetWidth"], item["targetHeight"]):
        source = source.resize((item["targetWidth"], item["targetHeight"]),
                               Image.Resampling.NEAREST)
    canvas = Image.new("RGBA", (sprite["width"], sprite["height"]), (0, 0, 0, 0))
    canvas.alpha_composite(source, (item["targetX"], item["targetY"]))
    return canvas


def encode_planar(pens, width, height):
    dma_width = (width + 15) & ~15
    plane_bytes = dma_width // 8
    plane_size = plane_bytes * height
    output = bytearray(plane_size * 3)
    for y in range(height):
        row = y * plane_bytes
        for x in range(width):
            pen = pens[y * width + x]
            mask = 0x80 >> (x & 7)
            if pen & 1:
                output[row + x // 8] |= mask
            if pen & 2:
                output[plane_size + row + x // 8] |= mask
            if pen:
                output[plane_size * 2 + row + x // 8] |= mask
    return dma_width, bytes(output)


def shop_texts(language_path):
    ini = configparser.ConfigParser(interpolation=None)
    ini.read_string(language_path.read_text(encoding="utf-8-sig"))
    english = ini["english"]
    keys = {65410: "shopExit", 65412: "shopPurchased", 65413: "menuBack"}
    keys.update({65420 + i: f"ugName{100 + i}" for i in range(6)})
    keys.update({65430 + i: f"ugDesc{100 + i}" for i in range(6)})
    # langString replaces '*': GameMaker draw_text interprets '#' as newline.
    result = {ident: english[key].replace("*", "\n").replace("#", "\n")
              for ident, key in keys.items()}
    result[65411] = "BUY"  # literal in scrShopAssignText, not a language key
    # Compose dynamic prices from these original-font masks, never host fonts.
    result.update({65440 + i: str(i) for i in range(10)})
    result[65450] = "G"
    return result


def style_texts(language_path):
    # PlayMenu: styleName/styleDesc (scrDrawBorderTextBlack, centred lines)
    # and menuHardMode, English. '*' is langString's newline.
    ini = configparser.ConfigParser(interpolation=None)
    ini.read_string((language_path or Path(__file__).resolve().parents[1] / "data/language.ini").read_text(encoding="utf-8-sig"))
    english = ini["english"]
    # Style 0 keeps USUAL STYLE/standard at 65001/65002.
    texts = {65020 + i: english[f"styleName{i}"] for i in range(1, 5)}
    texts.update({65025 + i: english[f"styleDesc{i}"].replace("*", "\n") for i in range(1, 5)})
    texts[65030] = english["menuHardMode"]
    return texts


def clear_texts(language_path):
    ini = configparser.ConfigParser(interpolation=None)
    ini.read_string(language_path.read_text(encoding="utf-8-sig"))
    english = ini["english"]
    keys = {64000: "transitionCleared", 64001: "transitionChoose"}
    for upgrade in (*range(23), 100):
        keys[64100 + upgrade] = f"ugName{upgrade}"
        keys[64300 + upgrade] = f"ugDesc{upgrade}"
    # langString uses a single space for absent keys (some cap-zero upgrades).
    texts = {ident: english.get(key, " ").replace("*", "\n").replace("#", "\n")
             for ident, key in keys.items()}
    for area in range(1, 5):
        for level in range(1, 4):
            texts[64500 + (area - 1) * 3 + level - 1] = f"{area}-{level}\n{texts[64000]}"
    # Source upgrade caps are at most one; Result Draw appends owned+1.
    for upgrade in range(23):
        texts[64600 + upgrade] = texts[64100 + upgrade] + " 2"
    # Destination preview at the Aquifer slice boundary.
    texts[64700] = english["area4"].strip() + "-1"
    texts[64701] = "WORLD 3 COMPLETE\nEND OF SLICE\n\nESC TO QUIT"
    return texts


def render_text(manifest, pages, text, centered=False):
    font = manifest["resources"]["fonts"][2]
    item = manifest["resources"]["texturePageItems"][font["texturePageItemId"]]
    atlas = pages[item["texturePageId"]]
    glyphs = {glyph["character"]: glyph for glyph in font["glyphs"]}
    lines = text.split("\n")
    widths = [sum(glyphs[ord(character)]["shift"] for character in line)
              for line in lines]
    width = max(widths)
    height = 10 + 12 * (len(lines) - 1)
    canvas = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    for line_index, line in enumerate(lines):
        draw_x = (width - widths[line_index]) // 2 if centered else 0
        for character in line:
            glyph = glyphs[ord(character)]
            source = atlas.crop((
                item["sourceX"] + glyph["sourceX"],
                item["sourceY"] + glyph["sourceY"],
                item["sourceX"] + glyph["sourceX"] + glyph["sourceWidth"],
                item["sourceY"] + glyph["sourceY"] + glyph["sourceHeight"],
            ))
            canvas.alpha_composite(
                source, (draw_x + glyph["offset"], line_index * 12))
            draw_x += glyph["shift"]
    return canvas


def render_bordered_text(manifest, pages, text, color, centered=False):
    glyphs = render_text(manifest, pages, text, centered=centered)
    alpha = glyphs.getchannel("A")
    canvas = Image.new("RGBA", (glyphs.width + 2, glyphs.height + 2),
                       (0, 0, 0, 0))
    outline = Image.new("RGBA", glyphs.size, (0, 0, 0, 255))
    outline.putalpha(alpha)
    for position in ((0, 1), (2, 1), (1, 0), (1, 2)):
        canvas.alpha_composite(outline, position)
    foreground = Image.new(
        "RGBA", glyphs.size,
        (255, 0, 0, 255) if color == "red" else (255, 255, 255, 255))
    foreground.putalpha(alpha)
    canvas.alpha_composite(foreground, (1, 1))
    return canvas


def render_dither_strip(sprite, frame, items, pages, source_x, source_y):
    # Encode opacity, not RGB: these sprites have opaque black cover pixels
    # and white pixels with alpha=1 (effectively transparent holes).
    # The packed white bits feed an opaque-black Amiga PF2 palette entry.
    canvas = frame_canvas(sprite, frame, items, pages).crop(
        (source_x, source_y, source_x + 160, source_y + 80))
    pixels = []
    for red, green, blue, alpha in canvas.get_flattened_data():
        pixels.append((255, 255, 255, 255)
                      if alpha >= 128
                      else (0, 0, 0, 0))
    output = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    output.putdata(pixels)
    return output


def decode_planar(data, width, height, dma_width):
    plane_bytes = dma_width // 8
    plane_size = plane_bytes * height
    pens = []
    for y in range(height):
        row = y * plane_bytes
        for x in range(width):
            mask = 0x80 >> (x & 7)
            pen = int(bool(data[row + x // 8] & mask))
            pen |= int(bool(data[plane_size + row + x // 8] & mask)) << 1
            require(bool(data[plane_size * 2 + row + x // 8] & mask) ==
                    (pen != 0), "generated mask does not match color planes")
            pens.append(pen)
    return pens


def verify_projectile_spread_pixels(canvas, origin_x, origin_y):
    """Conservative nearest-pixel inverse-map proof over 267..273 degrees.

    Bound each source coordinate independently using endpoints and every
    stationary point of a*cos(angle)+b*sin(angle). Every pixel in the Cartesian
    product of those ranges must have the quarter-turn's RGBA. This deliberately
    includes impossible coordinate pairs, so passing cannot hide a transition.
    Epsilon widens bounds rather than excluding floating-point boundary ties.
    This checks pixel-centre nearest sampling, not Windows GPU raster rules.
    """
    low, high = math.radians(267), math.radians(273)

    def bounds(a, b, origin):
        candidates = [low, high]
        stationary = math.atan2(b, a)
        for period in range(-3, 4):
            angle = stationary + period * math.pi
            if low <= angle <= high:
                candidates.append(angle)
        values = [origin + a * math.cos(t) + b * math.sin(t) for t in candidates]
        return range(math.floor(min(values) - 1e-10), math.floor(max(values) + 1e-10) + 1)

    def pen(x, y):
        pixel = canvas.getpixel((x, y)) if 0 <= x < canvas.width and 0 <= y < canvas.height else (0, 0, 0, 0)
        return pixel if pixel[3] else (0, 0, 0, 0)

    # Cover the whole rotated canvas, including potential pixels outside its
    # original bounds. Source canvases are square and centrally anchored.
    require(canvas.width == canvas.height and origin_x * 2 == canvas.width and
            origin_y * 2 == canvas.height, "spread proof requires a centred square projectile")
    radius = math.ceil(math.hypot(canvas.width, canvas.height) / 2) + 1
    for y in range(origin_y - radius, origin_y + radius):
        for x in range(origin_x - radius, origin_x + radius):
            dx, dy = x + 0.5 - origin_x, y + 0.5 - origin_y
            expected = pen(math.floor(origin_x + dy), math.floor(origin_y - dx))
            for sx in bounds(dx, -dy, origin_x):
                for sy in bounds(dy, dx, origin_y):
                    require(pen(sx, sy) == expected,
                            "projectile spread changes pixels: add offline angle variants")


def three_quarter_canvas(canvas, origin_x, origin_y):
    # W1.31: a nearest-sampled draw at scale 0.75 about the origin. The
    # origins (32, 56) scale to whole pixels, so the quad's corners are whole
    # and destination pixel centre i + 0.5 samples texel floor((4i + 2) / 3).
    # Like the integer HUD rectangles, this is the backend's sampling policy,
    # not a measured Windows GPU result.
    require(origin_x % 4 == 0 and origin_y % 4 == 0 and canvas.width % 4 == 0
            and canvas.height % 4 == 0, "0.75-scale art needs whole-pixel corners")
    width, height = canvas.width * 3 // 4, canvas.height * 3 // 4
    scaled = Image.new("RGBA", (width, height))
    for y in range(height):
        for x in range(width):
            scaled.putpixel((x, y), canvas.getpixel(((4 * x + 2) // 3, (4 * y + 2) // 3)))
    return scaled


def build_pack(manifest, extracted, profile, language_path=None):
    return pack_records(build_records(manifest, extracted, profile, language_path))


def build_records(manifest, extracted, profile, language_path=None):
    require(manifest["schemaVersion"] == 3, "unexpected extraction schema")
    require(manifest["source"]["sha256"] == SOURCE_SHA256,
            "manifest does not describe the pinned Steam build")
    resources = manifest["resources"]
    sprites = resources["sprites"]
    items = resources["texturePageItems"]
    pages = [Image.open(extracted / "TexturePages" / f"{index}.png").convert("RGBA")
             for index in range(manifest["counts"]["embeddedTextures"])]

    encoded = []
    for sprite_id in SELECTIONS[profile]:
        source_sprite = sprites[sprite_id]
        require(source_sprite["id"] == sprite_id, "sprite IDs are not stable")
        selected_frames = SELECTIONS[profile][sprite_id]
        for frame_index, frame in enumerate(source_sprite["frames"]):
            if selected_frames is not None and frame_index not in selected_frames:
                continue
            sprite = source_sprite
            canvas = frame_canvas(sprite, frame, items, pages)
            if profile == "game" and sprite_id in (88, 119, 324, 325, 326):
                if sprite_id == 88:
                    require(canvas.size == (24, 24) and (sprite["originX"], sprite["originY"]) == (12, 12),
                            "unexpected squid ink geometry")
                    variants = []
                    for radius in range(2, 13):
                        size = 2 * radius
                        # Nearest sampling at destination pixel centres.
                        scale = Image.new("RGBA", (size, size))
                        samples = [(2*i + 1) * 12 // size for i in range(size)]
                        scale.putdata([canvas.getpixel((x, y)) for y in samples for x in samples])
                        variants.append(((radius-2)*8, scale, radius, radius))
                else:
                    ox, oy = sprite["originX"], sprite["originY"]
                    variants = [] if sprite_id == 119 else [(0, canvas, ox, oy)]
                    if sprite_id in (324, 325):
                        variants.append((256, canvas.transpose(Image.Transpose.FLIP_TOP_BOTTOM), ox, canvas.height-oy))
                    if sprite_id == 119:
                        variants.append((256, canvas.transpose(Image.Transpose.ROTATE_90), oy, canvas.width-ox))
                for page, variant, ox, oy in variants:
                    left, top, right, bottom = variant.getbbox() or (ox, oy, ox+1, oy+1)
                    image = variant.crop((left, top, right, bottom))
                    metadata = dict(sprite, width=image.width, height=image.height, originX=ox-left, originY=oy-top)
                    stride, planar = encode_planar([pixel_to_pen(p) for p in image.get_flattened_data()],
                                                   image.width, image.height)
                    encoded.append((metadata, page+frame_index, stride, planar))
                if sprite_id != 119:
                    continue
            if profile == "game" and (sprite_id in (114, 722, 725, 726) or 338 <= sprite_id <= 346):
                # The first two spark frames cover the well with opaque black.
                # Draw that backing as a rectangle instead of banking its pixels.
                if sprite_id == 114 and frame_index < 2:
                    canvas.putdata([(r, g, b, a if (r or g or b) else 0)
                                    for r, g, b, a in canvas.get_flattened_data()])
                left, top, right, bottom = canvas.getbbox() or (0, 0, 1, 1)
                canvas = canvas.crop((left, top, right, bottom))
                sprite = dict(source_sprite, width=canvas.width, height=canvas.height,
                              originX=source_sprite["originX"] - left,
                              originY=source_sprite["originY"] - top)
            if sprite_id in (72, 345, 539, 541, 543, 545, 548, 722, 723, 725, 734):
                pixels = list(canvas.get_flattened_data())
                blue = [int(a != 0 and (r, g, b) == (0, 126, 255)) for r, g, b, a in pixels]
                if profile == "game" and any(blue):
                    stride, mask = encode_planar(blue, canvas.width, canvas.height)
                    encoded.append((sprite, BLUE_FRAME_OFFSET + frame_index, stride, mask))
                # Keep red as the base pen, including in two-plane Result art.
                canvas.putdata([(255, 0, 0, a) if bit else (r, g, b, a)
                                for bit, (r, g, b, a) in zip(blue, pixels)])
            if profile == "clear" and sprite_id in (51, 74, 72, 70, 55):
                # The two inclusive Result Draw border loops repeat every
                # 16 pixels. Preserve overlap painter order for the 32px area
                # art. Runtime takes n*16 rows, then the original tile's tail:
                # cropping a longer repeated strip alone would include the
                # next (not source-visible) tile over that terminal tail.
                require(frame_index in (7, 13) and canvas.height in (16, 32),
                        "unexpected selection border geometry")
                # Eight-row publication blocks plus one leading period fit
                # every selected bank beside the resident mask and HUD.
                # Later blocks start at row 16, preserving overlapping art.
                repeated = Image.new("RGBA", (canvas.width, 9 * 16 + canvas.height - 16))
                for row in range(9):
                    repeated.alpha_composite(canvas, (0, row * 16))
                pens = [pixel_to_pen(pixel) for pixel in repeated.get_flattened_data()]
                dma_width, planar = encode_planar(pens, repeated.width, repeated.height)
                encoded.append((dict(sprite, height=repeated.height), 256 + frame_index, dma_width, planar))
            if profile == "game" and sprite_id == 96:
                canvas = flash_palette_canvas(canvas)
            if profile == "game" and sprite_id == 704:
                canvas = red_splash_canvas(canvas)
            if profile == "game" and 338 <= sprite_id <= 346:
                # Jelly uses pages 0/1 for its Y facing. Mohawk uses page 2
                # for shaderHit, which sets RGB to white on opaque pixels.
                variants = [(0, canvas, sprite["originY"])]
                if sprite_id in (343, 344):
                    variants.append((256, canvas.transpose(Image.Transpose.FLIP_TOP_BOTTOM),
                                     canvas.height - sprite["originY"]))
                if sprite_id <= 342:
                    flash = canvas.copy()
                    flash.putdata([(255, 255, 255, a) if a >= 128 else (r, g, b, a)
                                   for r, g, b, a in canvas.get_flattened_data()])
                    variants.append((512, flash, sprite["originY"]))
                for page, variant, oy in variants:
                    for flip in ((False,) if sprite_id == 345 else (False, True)):
                        frame = variant.transpose(Image.Transpose.FLIP_LEFT_RIGHT) if flip else variant
                        ox = canvas.width - sprite["originX"] if flip else sprite["originX"]
                        metadata = dict(sprite,id=sprite_id+62000*flip,originX=ox,originY=oy)
                        stride, planar = encode_planar([pixel_to_pen(p) for p in frame.get_flattened_data()],
                                                       frame.width, frame.height)
                        encoded.append((metadata,page+frame_index,stride,planar))
                continue
            if profile == "game" and sprite_id == 705:
                # The white variant's authored RGB is (254, 255, 255).
                canvas.putdata([(255, 255, 255, a) if (r, g, b) == (254, 255, 255) else (r, g, b, a)
                                for r, g, b, a in canvas.get_flattened_data()])
            if profile == "game" and sprite_id in (84, 85, 96, 101, 153, 154, 157, 162, 163, 164,
                    166, 168, 170, 173, 175, 176, 177, 178, 181, 182, 183, 184, 185, 186, 187, 188, 205, 207, 208, 278, 702, 703, 289, 352,
                    458, 459, 460, 461, 463, 470, 471, 485, 486, 487, 496, 497, 602, 603, 605,
                    83, 118, 571, 572, 704, 711, 712, 472, 473, 601, 111, 457, 467, 112, 94, 95, 655, 656,
                    242, 244, 245, 192, 194, 195, 203, 229, 230, 231, 232, 233, 236, 705) or \
                    (profile == "clear" and sprite_id == 113):
                # Prepare snail Y flips and crawler quarter turns on the host.
                # Crop transparent padding to keep variants Chip-RAM cheap.
                snail = sprite_id in (177, 178)
                gun_spread = sprite_id in (458, 459, 602, 603)
                if gun_spread:
                    require(not sprite["smooth"], "spread proof requires nearest-sampled source artwork")
                    verify_projectile_spread_pixels(canvas, sprite["originX"], sprite["originY"])
                # W1.4 guns: bulletRanged and the muzzle face 270 +/- aim
                # (at most 25 degrees), so only the 270 page is reachable.
                # Unlike 458/459 these keep nearest-turn art without a
                # per-angle pixel proof (docs/open-work.md W3/WR note).
                w14_turned = sprite_id in (472, 473, 601)
                # W1.9: Gunpowder Blocks' bulletDrone flies at exactly 90
                # degrees, and its 605 hit splash takes the shot's angle.
                # W1.31: page 4 (1024 + frame) is sprFxAmmoCharge at
                # scrRecharge's image_xscale/yscale 0.75.
                turns = (0, 4) if sprite_id == 111 else (3,) if sprite_id == 601 else (0, 1, 3) if sprite_id in (459, 605) else (0, 3) if gun_spread or w14_turned else range(2 if snail else 4 if sprite_id in (278, 463, 470, 704, 705) else 1)
                for turn in turns:
                    if turn == 0:
                        variant = canvas
                    elif turn == 4:
                        variant = three_quarter_canvas(canvas, sprite["originX"], sprite["originY"])
                    elif snail:
                        variant = canvas.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
                    else:
                        variant = canvas.transpose((Image.Transpose.ROTATE_90,
                            Image.Transpose.ROTATE_180, Image.Transpose.ROTATE_270)[turn - 1])
                    ox, oy = sprite["originX"], sprite["originY"]
                    if turn == 4:
                        ox, oy = ox * 3 // 4, oy * 3 // 4
                    elif snail:
                        if turn: oy = canvas.height - oy
                    elif sprite_id == 605 and turn == 3:
                        # This non-square source rotates clockwise around its
                        # authored anchor; do not reuse width for both axes.
                        ox, oy = canvas.height - oy, ox
                    else:
                        for _ in range(turn):
                            ox, oy = oy, canvas.width - ox
                    bounds = variant.getbbox()
                    if bounds is None and sprite_id in (83, 94, 95, 112, 113, 118, 571, 572, 704, 705, 711, 712, 472, 473, 601, 111):
                        # Fading room effects end on blank frames: keep a
                        # one-pixel transparent frame at the anchor.
                        bounds = (ox, oy, ox + 1, oy + 1)
                    require(bounds is not None, "empty oriented actor frame")
                    if gun_spread or w14_turned or sprite_id in (111, 83, 84, 85, 101, 118, 181, 182, 183, 184, 185, 571, 572, 702, 703, 352, 704, 705, 711, 712):
                        # Projectile art and smoke's final single-pixel frame
                        # can sit beyond their origin. Keep that anchor inside
                        # the DMA frame when cropping, without moving pixels.
                        bounds = (min(bounds[0], ox), min(bounds[1], oy),
                                  max(bounds[2], ox + 1), max(bounds[3], oy + 1))
                    original = variant
                    variant = variant.crop(bounds)
                    for y in range(original.height):
                        for x in range(original.width):
                            restored = variant.getpixel((x - bounds[0], y - bounds[1])) \
                                if bounds[0] <= x < bounds[2] and bounds[1] <= y < bounds[3] \
                                else (0, 0, 0, 0)
                            require(pixel_to_pen(restored) == pixel_to_pen(original.getpixel((x, y))),
                                    "actor crop changes source pixels at their original anchor")
                    ox -= bounds[0]
                    oy -= bounds[1]
                    if variant.width < 16:
                        padded = Image.new("RGBA", (16, variant.height))
                        padded.paste(variant, (0, 0))
                        variant = padded
                    # shopKeeper never changes image_xscale. Keep only the
                    # used planar facing; DMA variants remain independently
                    # generated below and checked against the pixel oracle.
                    # fxSmoke also leaves image_xscale at its default +1.
                    # Room effects (sparkles, flash, splash, fire, small
                    # smoke) never set image_xscale either.
                    facings = (False,) if gun_spread or w14_turned or sprite_id in (111, 112, 113, 95, 457, 467, 83, 84, 85, 101, 118, 485, 486, 487, 496, 497, 571, 572,
                                                                       605, 704, 705, 711, 712, 655, 656) else (False, True)
                    for flip_x in facings:
                        image = variant.transpose(Image.Transpose.FLIP_LEFT_RIGHT) if flip_x else variant
                        pixels = [pixel_to_pen(pixel) for pixel in image.get_flattened_data()]
                        stride, data = encode_planar(pixels, image.width, image.height)
                        require(decode_planar(data, image.width, image.height, stride) == pixels,
                                "oriented actor planar round trip failed")
                        metadata = dict(sprite, id=62000 + sprite_id if flip_x else sprite_id,
                                        width=image.width, height=image.height,
                                        originX=image.width - ox if flip_x else ox, originY=oy)
                        encoded.append((metadata, turn * 256 + frame_index, stride, data))
                continue
            pens = [pixel_to_pen(pixel) for pixel in canvas.get_flattened_data()]
            dma_width, planar = encode_planar(pens, sprite["width"], sprite["height"])
            require(decode_planar(planar, sprite["width"], sprite["height"], dma_width) == pens,
                    f"planar round trip failed for sprite {sprite_id}:{frame_index}")
            encoded.append((sprite, frame_index, dma_width, planar))
            if profile == "shop" and sprite_id == 484:
                # Leave draws at 270 degrees. As with crawler
                # art, encode quarter turns in the high byte of the frame ID.
                rotated = canvas.transpose(Image.Transpose.ROTATE_270)
                pixels = [pixel_to_pen(pixel) for pixel in rotated.get_flattened_data()]
                stride, data = encode_planar(pixels, rotated.width, rotated.height)
                require(decode_planar(data, rotated.width, rotated.height, stride) == pixels,
                        "quarter-turn planar round trip failed")
                metadata = dict(sprite, width=rotated.width, height=rotated.height,
                                originX=canvas.height - sprite["originY"],
                                originY=sprite["originX"])
                encoded.append((metadata, 768 + frame_index, stride, data))
            if (profile == "hud" and sprite_id == 408) or (profile == "game" and sprite_id in (127, 139, 550, 551, 568, 569, 575, 580,
                    0, 1, 3, 12, 15, 20, 27, 31, 37, 25, 26, 28, 29, 32, 33, 34, 35, 38, 40, 42,
                    153, 154, 163, 164, 166, 168, 170, 172, 173, 177, 186, 187, 188, 206, 278,
                    158, 165, 179, 281, 335, 336, 337, 291, 242, 244, 245)):
                mirrored = canvas.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
                pixels = [pixel_to_pen(pixel) for pixel in mirrored.get_flattened_data()]
                stride, data = encode_planar(pixels, mirrored.width, mirrored.height)
                metadata = dict(sprite, id=62000 + sprite_id,
                                originX=sprite["width"] - sprite["originX"])
                require(decode_planar(data, mirrored.width, mirrored.height, stride) == pixels,
                        "mirrored planar round trip failed")
                if profile == "hud" and sprite_id == 408:
                    # Expose the already-transparent DMA padding, retaining
                    # the source anchor. A partial logical last word otherwise
                    # forces Bitmap's per-row edge repair for this tall border.
                    padded = decode_planar(data, stride, mirrored.height, stride)
                    require(all(padded[y * stride + x] == 0
                                for y in range(mirrored.height)
                                for x in range(mirrored.width, stride)),
                            "HUD border DMA padding must be transparent")
                    metadata["width"] = stride
                encoded.append((metadata, frame_index, stride, data))
            if profile == "game" and sprite_id in AFTERIMAGE_PLAYER_IDS:
                # W1.7 playerDraw gem-high afterimages (shaderAfterImage1):
                # white texels become red on odd room columns, all else is
                # transparent. Frame 1024 + 512 * mirrored + 256 * q keeps
                # canvas columns of parity q, cropped to the remaining pixels
                # with the same anchor; every variant is drawn unflipped.
                for flipped in (False, True):
                    source = canvas.transpose(Image.Transpose.FLIP_LEFT_RIGHT) if flipped else canvas
                    origin_x = sprite["width"] - sprite["originX"] if flipped else sprite["originX"]
                    for parity in (0, 1):
                        striped = Image.new("RGBA", source.size, (0, 0, 0, 0))
                        for y in range(source.height):
                            for x in range(parity, source.width, 2):
                                if pixel_to_pen(source.getpixel((x, y))) == 1:
                                    striped.putpixel((x, y), (255, 0, 0, 255))
                        bounds = striped.getbbox()
                        if bounds is None:
                            bounds = (0, 0, 1, 1)
                        left = bounds[0] - (bounds[0] - parity) % 2  # keep column parity
                        bounds = (left, bounds[1], bounds[2], bounds[3])
                        cropped = striped.crop(bounds)
                        pens = [pixel_to_pen(pixel) for pixel in cropped.get_flattened_data()]
                        cropped_width, cropped_data = encode_planar(pens, cropped.width, cropped.height)
                        require(decode_planar(cropped_data, cropped.width, cropped.height,
                                              cropped_width) == pens, "afterimage round trip failed")
                        variant = dict(sprite, id=sprite_id,
                                       width=cropped.width, height=cropped.height,
                                       originX=origin_x - bounds[0],
                                       originY=sprite["originY"] - bounds[1])
                        encoded.append((variant, 1024 + 512 * flipped + 256 * parity + frame_index,
                                        cropped_width, cropped_data))
                    # W1.11 playerDraw's low-health flicker (shaderPlayerRed):
                    # white and red texels become red, black is transparent.
                    # Frame 2048 + 256 * mirrored, cropped with the same anchor.
                    red = Image.new("RGBA", source.size, (0, 0, 0, 0))
                    for y in range(source.height):
                        for x in range(source.width):
                            if pixel_to_pen(source.getpixel((x, y))) in (1, 2):
                                red.putpixel((x, y), (255, 0, 0, 255))
                    bounds = red.getbbox() or (0, 0, 1, 1)
                    cropped = red.crop(bounds)
                    pens = [pixel_to_pen(pixel) for pixel in cropped.get_flattened_data()]
                    cropped_width, cropped_data = encode_planar(pens, cropped.width, cropped.height)
                    require(decode_planar(cropped_data, cropped.width, cropped.height,
                                          cropped_width) == pens, "low-health red round trip failed")
                    variant = dict(sprite, id=sprite_id, width=cropped.width, height=cropped.height,
                                   originX=origin_x - bounds[0], originY=sprite["originY"] - bounds[1])
                    encoded.append((variant, 2048 + 256 * flipped + frame_index,
                                    cropped_width, cropped_data))
            if profile == "game" and sprite_id in (27, 43, 44, 25, 26, 28, 29):
                # Style bobs contain large transparent margins. Trim offline
                # while retaining exactly the same world-space anchor.
                bounds = canvas.getbbox()
                require(bounds is not None, "empty style bob")
                cropped = canvas.crop(bounds)
                pens = [pixel_to_pen(pixel) for pixel in cropped.get_flattened_data()]
                cropped_width, cropped_data = encode_planar(pens, cropped.width, cropped.height)
                cropped_sprite = dict(sprite, id={**STYLE_RUN_IDS, 43: 65501, 44: 65502}[sprite_id],
                                      width=cropped.width, height=cropped.height,
                                      originX=sprite["originX"] - bounds[0],
                                      originY=sprite["originY"] - bounds[1])
                encoded.append((cropped_sprite, frame_index, cropped_width, cropped_data))
            if profile == "game" and sprite_id == 44:
                mirrored = canvas.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
                mirrored_pens = [pixel_to_pen(pixel) for pixel in mirrored.get_flattened_data()]
                mirrored_width, mirrored_data = encode_planar(
                    mirrored_pens, mirrored.width, mirrored.height)
                mirrored_sprite = dict(sprite, id=65401,
                                       originX=sprite["width"] - sprite["originX"])
                encoded.append((mirrored_sprite, frame_index, mirrored_width, mirrored_data))
                bounds = mirrored.getbbox()
                cropped = mirrored.crop(bounds)
                pens = [pixel_to_pen(pixel) for pixel in cropped.get_flattened_data()]
                cropped_width, cropped_data = encode_planar(pens, cropped.width, cropped.height)
                cropped_sprite = dict(mirrored_sprite, id=65503,
                                      width=cropped.width, height=cropped.height,
                                      originX=mirrored_sprite["originX"] - bounds[0],
                                      originY=mirrored_sprite["originY"] - bounds[1])
                encoded.append((cropped_sprite, frame_index, cropped_width, cropped_data))
            if profile == "game" and sprite_id == 654:
                aligned = Image.new(
                    "RGBA", (sprite["width"] + MENU_TITLE_LEFT_PADDING,
                             sprite["height"]), (0, 0, 0, 0))
                aligned.alpha_composite(canvas, (MENU_TITLE_LEFT_PADDING, 0))
                aligned_pens = [pixel_to_pen(pixel)
                                for pixel in aligned.get_flattened_data()]
                aligned_dma_width, aligned_planar = encode_planar(
                    aligned_pens, aligned.width, aligned.height)
                aligned_sprite = {
                    "id": MENU_TITLE_ALIGNED_ID,
                    "originX": sprite["originX"] + MENU_TITLE_LEFT_PADDING,
                    "originY": sprite["originY"],
                    "width": aligned.width,
                    "height": aligned.height,
                }
                require(decode_planar(
                    aligned_planar, aligned.width, aligned.height,
                    aligned_dma_width) == aligned_pens,
                    f"aligned title round trip failed for frame {frame_index}")
                encoded.append((aligned_sprite, frame_index,
                                aligned_dma_width, aligned_planar))

    if profile == "hud":
        digits = {frame: (sprite, decode_planar(data, sprite["width"], sprite["height"], stride))
                  for sprite, frame, stride, data in encoded if sprite["id"] == 413}
        offsets = ((-1, 0), (0, -1), (1, 0), (0, 1), (-1, 1), (0, 0),
                   (1, 1), (0, 2), (0, 0), (1, -1), (2, 0), (1, 1), (0, 1), (1, 0))
        for digit in range(10):
            pens = [0] * (32 * 24)
            layers = [(digit + (20 if i < 12 else 10), x, y)
                      for i, (x, y) in enumerate(offsets)] + [(digit, 0, 0)]
            for frame, dx, dy in layers:
                source, pixels = digits[frame]
                for y in range(source["height"]):
                    for x in range(source["width"]):
                        pen = pixels[y * source["width"] + x]
                        px, py = 8 + dx + x - source["originX"], 8 + dy + y - source["originY"]
                        if pen:
                            require(0 <= px < 32 and 0 <= py < 24, "ammo digit bounds")
                            pens[py * 32 + px] = pen
            occupied = [(x, y) for y in range(24) for x in range(32) if pens[y * 32 + x]]
            left = min(x for x, y in occupied)
            top = min(y for x, y in occupied)
            width = max(x for x, y in occupied) + 1 - left
            height = max(y for x, y in occupied) + 1 - top
            cropped = [pens[y * 32 + x] for y in range(top, top + height)
                       for x in range(left, left + width)]
            stride, data = encode_planar(cropped, width, height)
            require(decode_planar(data, width, height, stride) == cropped,
                    "cropped ammo digit round trip")
            encoded.append((dict(id=65010, width=width, height=height, originX=8-left, originY=8-top),
                            digit, stride, data))

        # drawSpriteHP: three black shadow copies, then the foreground.
        # Keep each glyph's anchor so the recovered multi-digit layout is unchanged.
        health_sources = {(sprite["id"], frame):
                          (sprite, decode_planar(data, sprite["width"], sprite["height"], stride))
                          for sprite, frame, stride, data in encoded if sprite["id"] in (413, 414)}
        for glyph in range(11):
            sprite_id, foreground, shadow = (413, glyph, glyph+20) if glyph < 10 else (414, 0, 2)
            layers = [(shadow, 1, 0), (shadow, 1, 1), (shadow, 0, 1), (foreground, 0, 0)]
            pixels = {}
            for frame, dx, dy in layers:
                source, pens = health_sources[sprite_id, frame]
                for y in range(source["height"]):
                    for x in range(source["width"]):
                        pen = pens[y*source["width"]+x]
                        if pen:
                            pixels[x-source["originX"]+dx, y-source["originY"]+dy] = pen
            left = min(x for x, y in pixels)
            top = min(y for x, y in pixels)
            width = max(x for x, y in pixels)+1-left
            height = max(y for x, y in pixels)+1-top
            pens = [pixels.get((x, y), 0) for y in range(top, top+height)
                    for x in range(left, left+width)]
            stride, data = encode_planar(pens, width, height)
            require(decode_planar(data, width, height, stride) == pens, "health glyph round trip")
            encoded.append((dict(id=65011, width=width, height=height, originX=-left, originY=-top),
                            glyph, stride, data))

    style_text = {}
    if profile == "game":
        glyphs = {glyph["character"]: glyph
                  for glyph in manifest["resources"]["fonts"][2]["glyphs"]}
        require(all(glyphs[ord(digit)]["shift"] == 8 and not glyphs[ord(digit)]["kernings"]
                    for digit in "-0123456789+" + GUN_TEXT_LETTERS),
                "native numeric text requires eight-pixel advances without kerning")
    texts = (shop_texts(language_path) if profile == "shop" else
             clear_texts(language_path) if profile == "clear" else
             {**TEXT_SELECTIONS["game"], **style_texts(language_path)} if profile == "game" else
             TEXT_SELECTIONS.get(profile, {}))
    for text_id, text in texts.items():
        canvas = render_text(manifest, pages, text,
                             centered=profile in ("shop", "clear") or 65025 <= text_id < 65030)
        if text_id in (65000, 65001, 65003, *range(65021, 65025), 65030):
            # Same two draws as Game::renderStyleSelect: red at y+1,
            # followed by white at y. Keep the original anchor unchanged.
            foreground = canvas
            shadow = Image.new("RGBA", foreground.size, (255, 0, 0, 255))
            shadow.putalpha(foreground.getchannel("A"))
            canvas = Image.new("RGBA", (foreground.width, foreground.height + 1))
            canvas.alpha_composite(shadow, (0, 1))
            canvas.alpha_composite(foreground, (0, 0))
        style_text[text_id] = canvas
        pens = [pixel_to_pen(pixel) for pixel in canvas.get_flattened_data()]
        dma_width, planar = encode_planar(pens, canvas.width, canvas.height)
        sprite = {
            "id": text_id,
            "originX": 0 if profile == "pause" or 64800 <= text_id < 64928 else canvas.width // 2,
            "originY": canvas.height // 2 if profile == "shop" else 0,
            "width": canvas.width,
            "height": canvas.height,
        }
        encoded.append((sprite, 0, dma_width, planar))

        if profile == "clear" and (text_id == 64001 or 64500 <= text_id < 64512):
            # Result's six red passes visit every integer diagonal offset
            # before the final white pass. Repeated positions are overwritten.
            # Frame 0 is the zero-shadow case; frames 2..7 encode offsets1..6.
            red = Image.new("RGBA", canvas.size, (255, 0, 0, 255))
            red.putalpha(canvas.getchannel("A"))
            for offset in range(1, 7):
                composed = Image.new("RGBA", (canvas.width + offset, canvas.height + offset))
                for shadow in range(offset):
                    composed.alpha_composite(red, (offset - shadow, offset - shadow))
                composed.alpha_composite(canvas, (0, 0))
                pens = [pixel_to_pen(pixel) for pixel in composed.get_flattened_data()]
                dma_width, planar = encode_planar(pens, composed.width, composed.height)
                heading = dict(sprite, width=composed.width, height=composed.height,
                               originX=sprite["originX"] + offset, originY=offset)
                encoded.append((heading, offset + 1, dma_width, planar))

        if profile == "clear" and text_id not in (64000, 64001, 64700, 64701) and not 64500 <= text_id < 64512:
            # Preserve frame 0 as the five-pass oracle. Frame 1 is the exact
            # four black neighbours followed by white foreground, host-baked.
            bordered = render_bordered_text(manifest, pages, text, "white", centered=True)
            pens = [pixel_to_pen(pixel) for pixel in bordered.get_flattened_data()]
            dma_width, planar = encode_planar(pens, bordered.width, bordered.height)
            outlined = dict(sprite, width=bordered.width, height=bordered.height,
                            originX=sprite["originX"] + 1, originY=1)
            encoded.append((outlined, 1, dma_width, planar))

    for text_id, (text, color) in CREDIT_TEXT_SELECTIONS.get(profile, {}).items():
        canvas = render_bordered_text(manifest, pages, text, color)
        origin_x = canvas.width // 2
        left = CREDIT_TEXT_ANCHOR_X[text_id] - origin_x
        left_padding = left & 15
        if left_padding:
            aligned = Image.new(
                "RGBA", (canvas.width + left_padding, canvas.height),
                (0, 0, 0, 0))
            aligned.alpha_composite(canvas, (left_padding, 0))
            canvas = aligned
            origin_x += left_padding
        pens = [pixel_to_pen(pixel) for pixel in canvas.get_flattened_data()]
        dma_width, planar = encode_planar(pens, canvas.width, canvas.height)
        sprite = {
            "id": text_id,
            "originX": origin_x,
            "originY": 1,
            "width": canvas.width,
            "height": canvas.height,
        }
        encoded.append((sprite, 0, dma_width, planar))

    for strip_id, (source_id, source_x, source_y) in \
            DITHER_STRIPS.get(profile, {}).items():
        source_sprite = sprites[source_id]
        canvas = render_dither_strip(
            source_sprite, source_sprite["frames"][0], items, pages,
            source_x, source_y)
        pens = [pixel_to_pen(pixel) for pixel in canvas.get_flattened_data()]
        dma_width, planar = encode_planar(pens, canvas.width, canvas.height)
        sprite = {
            "id": strip_id,
            "originX": 0,
            "originY": 0,
            "width": canvas.width,
            "height": canvas.height,
        }
        encoded.append((sprite, 0, dma_width, planar))

    if profile == "game":
        # objDitherAbove draws at its world depth, unlike the PF2 transition
        # covers. Retain the full horizontal edge, including side-room motion.
        sprite = sprites[128]
        canvas = frame_canvas(sprite, sprite["frames"][0], items, pages)
        require(canvas.size == (320, 800) and sprite["originX"] == 160 and
                sprite["originY"] == 720, "authored dither geometry changed")
        require(all(p[3] >= 128 and pixel_to_pen(p) == 3
                    for p in canvas.crop((0, 0, 320, 720)).get_flattened_data()),
                "authored dither upper rectangle is not opaque black")
        edge = canvas.crop((0, 720, 320, 800))
        pens = [3 if p[3] >= 128 else 0 for p in edge.get_flattened_data()]
        require(all(p[3] < 128 or pixel_to_pen(p) == 3 for p in edge.get_flattened_data()),
                "authored dither edge contains nonblack opaque pixels")
        dma_width, planar = encode_planar(pens, 320, 80)
        encoded.append((dict(id=65006, originX=160, originY=0, width=320, height=80),
                        0, dma_width, planar))

    # Gameplay and upgrade player DMA words share the identical offline encoder.
    if profile in ("game", "clear"):
        hardware = []
        actors = (0, 1, 3, 12, 15, 20, 27, 31, 37, 25, 26, 28, 29, 32, 33, 34, 35, 38, 40, 42, 84, 85, 96, 101, 133, 134, 153, 154, 157, 162, 163, 164,
                  166, 168, 170, 173, 175, 176, 177, 178, 181, 182, 183, 184, 185, 186, 187, 188, 205, 207, 208, 278, 458, 459, 460, 702, 703,
                  289, 352, 485, 486, 487, 496, 497, 602, 603, 707, 242, 244, 245)
        if profile == "clear":
            actors = UPGRADE_PLAYER_IDS
        for sprite, frame_index, dma_width, planar in encoded:
            if sprite["id"] not in actors or frame_index >= 1024:
                continue  # afterimage pages are planar BOBs only
            width, height = sprite["width"], sprite["height"]
            require(width <= 64 and height <= 64 and
                    0 <= sprite["originX"] <= width and 0 <= sprite["originY"] <= height,
                    "gameplay actor exceeds conservative visibility bounds")
            stride = dma_width // 8
            def pixel(x, y, plane):
                return 0 <= x < width and bool(
                    planar[plane * stride * height + y * stride + x // 8]
                    & (0x80 >> (x & 7)))
            opaque = [x for x in range(width) if any(
                pixel(x, y, 0) or pixel(x, y, 1) for y in range(height))]
            left, right = (min(opaque), max(opaque)) if opaque else (0, 0)
            parts = (right - left + 16) // 16
            require(parts <= 4 and height <= 32, "gameplay sprite exceeds DMA slot")
            for flip in ((0,) if sprite["id"] == 84 else (0, 1)):
                lo, hi = (width - 1 - right, width - 1 - left) if flip else (left, right)
                for part in range(parts):
                    crop = (max(0, min(width - 16, lo - (16 - (hi - lo + 1)) // 2))
                            if parts == 1 else lo + part * 16)
                    stream = bytearray()
                    for y in range(height):
                        for plane in (0, 1):
                            bits = sum(int(pixel(width - 1 - crop - x if flip else crop + x,
                                                 y, plane)) << (15 - x) for x in range(16))
                            stream.extend(struct.pack(">H", bits))
                    metadata = dict(sprite, id=63000 + sprite["id"], width=16,
                                    originX=(width - sprite["originX"] if flip
                                             else sprite["originX"]) - crop,
                                    hardware=True, hardwareParts=parts)
                    hardware.append((metadata, frame_index * 8 + flip * 4 + part,
                                     16, bytes(stream)))
        encoded.extend(hardware)
        if profile == "clear":
            # Selection needs only the prepared DMA streams, not player BOBs.
            encoded = [r for r in encoded if r[0]["id"] not in UPGRADE_PLAYER_IDS]

    # Style carousel: independently writable headers for each lock and both
    # presentation slots. The art is already cropped; retain its exact anchor.
    if profile == "game":
        hardware = []
        for sprite, frame_index, dma_width, planar in encoded:
            ident = sprite["id"]
            if ident not in range(65500, 65508):
                continue
            width, height = sprite["width"], sprite["height"]
            require(width <= 16 and height <= 32, "style icon exceeds one DMA channel")
            stride = dma_width // 8
            plane_size = stride * height
            stream = bytearray(4)
            for y in range(height):
                for plane in (0, 1):
                    bits = 0
                    for x in range(width):
                        bits |= int(bool(planar[plane * plane_size + y * stride + x // 8]
                                         & (0x80 >> (x & 7)))) << (15 - x)
                    stream.extend(struct.pack(">H", bits))
            stream.extend(bytes(4))
            stream.extend(bytes(136 - len(stream)))
            # Four locked styles can be visible together and must not share
            # a position header. Payload interning excludes hardware records.
            for copy in range(4 if ident == 65501 else 1):
                metadata = dict(sprite, id=ident + 10, width=16, hardware=True)
                hardware.append((metadata, copy if ident == 65501 else frame_index,
                                 16, bytes(stream) * 2))
        encoded.extend(hardware)

    return encoded


def front_live(sprite):
    # Static garden art has already been copied to the scrolling canvases.
    # Retain every other record, including oracle/style and writable DMA art.
    return (sprite["id"] not in FRONT_BANK_FRAMES or sprite["id"] in GARDEN_GRASS_IDS) and sprite["id"] != 76


def front_lifetime(sprite):
    return 0 if sprite["id"] in FRONT_STYLE_IDS else 1 if front_live(sprite) else 2


def pack_records(encoded, live_prefix=False):
    # Keep the on-disk directory ordered so the 68000 renderer can locate a
    # frame with a short binary search instead of repeatedly walking records
    # in Chip RAM.
    encoded = sorted(encoded, key=lambda item: (item[0]["id"], item[1]))

    payload_offset = HEADER.size + RECORD.size * len(encoded)
    records = []
    payload = bytearray()
    prior_payload = bytearray()
    current_group = 0
    offsets = {}
    immutable_payloads = {}
    def lifetime(item):
        return front_lifetime(item[0]) if live_prefix else 0
    planar_orders = {group: planar_payload_order(
        item[3] for item in encoded if not item[0].get("hardware") and
        lifetime(item) == group)
        for group in range(3 if live_prefix else 1)}
    # Gameplay DMA words are copied into channel slots, not read by DMA here.
    # Keep them at the end so the target can leave this tail in Fast RAM.
    for sprite, frame_index, dma_width, planar in sorted(
            encoded, key=lambda item: (
                lifetime(item),
                2 if item[0].get("hardwareParts") else 1 if item[0].get("hardware") else 0,
                0 if item[0].get("hardware") else
                planar_orders[lifetime(item)][item[3]])):
        group = front_lifetime(sprite) if live_prefix else 0
        if group != current_group:
            # No sharing across lifetime boundaries: the next group may be
            # overwritten while an earlier group is still a live DMA source.
            prior_payload.extend(payload)
            payload_offset += len(payload)
            payload = bytearray()
            immutable_payloads = {}
            current_group = group
        # Planar art/masks are immutable. Identical frames and symmetric
        # variants can share bytes without changing any resource/frame ID.
        # Garden DMA records contain writable position headers: never alias
        # those, or one animation buffer could modify the displayed sprite.
        if sprite.get("hardware"):
            offset = payload_offset + len(payload)
            payload.extend(planar)
        else:
            offset = payload_offset + intern_planar(planar, payload, immutable_payloads)
        offsets[(sprite["id"], frame_index)] = offset
    for sprite, frame_index, dma_width, planar in encoded:
        records.append(RECORD.pack(
            sprite["id"], frame_index, sprite["originX"], sprite["originY"],
            sprite["width"], sprite["height"], dma_width,
            (4 | (sprite.get("hardwareParts", 0) << 8)) if sprite.get("hardware") else 3,
            offsets[(sprite["id"], frame_index)], len(planar)))

    source_prefix = bytes.fromhex(SOURCE_SHA256)[:8]
    return b"".join((
        HEADER.pack(MAGIC, VERSION, HEADER.size, len(encoded), source_prefix),
        b"".join(records), bytes(prior_payload), bytes(payload)))


def build_exit_mask(pack, stride=48, left=110):
    """Gameplay-stride exit cover: solid / original edge / transparent.

    Position the 160-pixel shaft at x=110 in a 384-pixel DMA row offline.
    284+80+284 rows permit every visible wipe position by pointer alone.
    """
    count = HEADER.unpack_from(pack)[3]
    records = [RECORD.unpack_from(pack, HEADER.size + i * RECORD.size)
               for i in range(count)]
    record = next(r for r in records if r[0] == 65005 and r[1] == 0)
    _, _, _, _, width, height, dma_width, _, offset, length = record
    require(width == 160 and height == 80 and dma_width == 160 and length >= 1600,
            "unexpected exit-edge planar layout")
    require(stride > 0 and left >= 0 and left + 160 <= stride * 8,
            "exit mask shaft exceeds its DMA row")
    rows = 648
    output = bytearray(stride * rows)
    for y in range(364):
        for x in range(160):
            covered = y < 284 or bool(pack[offset + (y - 284) * 20 + x // 8]
                                      & (0x80 >> (x & 7)))
            if covered:
                px = left + x
                output[y * stride + px // 8] |= 0x80 >> (px & 7)
    return bytes(output)


def build_entry_mask(pack):
    """Pointer-scrolled entry cover: transparent / original edge / solid.

    Source sprite 129 has origin y=400. For screen y >= -116 its finite
    bottom never intersects a 284-row display. Earlier positions need a
    different representation; AmigaEntryMask rejects them rather than making
    the source's solid tail infinite. No runtime conversion is required.
    """
    count = HEADER.unpack_from(pack)[3]
    record = next(RECORD.unpack_from(pack, HEADER.size + i * RECORD.size)
                  for i in range(count)
                  if RECORD.unpack_from(pack, HEADER.size + i * RECORD.size)[:2] == (65004, 0))
    _, _, _, _, width, height, dma_width, _, offset, length = record
    require(width == 160 and height == 80 and dma_width == 160 and length >= 1600,
            "unexpected entry-edge planar layout")
    output = bytearray(48 * 648)
    for y in range(284, 648):
        for x in range(160):
            covered = y >= 364 or bool(pack[offset + (y - 284) * 20 + x // 8]
                                       & (0x80 >> (x & 7)))
            if covered:
                px = 110 + x
                output[y * 48 + px // 8] |= 0x80 >> (px & 7)
    return bytes(output)


def atomic_write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    descriptor, temporary = tempfile.mkstemp(prefix=path.name + ".", dir=path.parent)
    try:
        with os.fdopen(descriptor, "wb") as output:
            output.write(data)
        os.replace(temporary, path)
        os.chmod(path, 0o644)
    except BaseException:
        os.unlink(temporary)
        raise


def main():
    root = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser()
    parser.add_argument("--extracted", type=Path,
                        default=root / "extracted/utmt-0.9.2.0")
    parser.add_argument("--profile", choices=SELECTIONS, default="hud")
    parser.add_argument("--output", type=Path)
    parser.add_argument("--language", type=Path, default=root / "data/language.ini")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()

    manifest = json.loads((args.extracted / "manifest.json").read_text(encoding="utf-8"))
    if args.output is None:
        args.output = root / f"generated/amiga-{args.profile}.dwap"
    def emit(profile, path, data):
        if profile in BANK_BUDGETS:
            require_budget(profile, len(data))
        digest = hashlib.sha256(data).hexdigest()
        if args.check:
            require(path.is_file(), f"missing Amiga asset pack: {path}")
            require(path.read_bytes() == data, "Amiga asset pack is not reproducible")
            print(f"Amiga {profile} pack verified: {len(data)} bytes sha256 {digest}")
        else:
            atomic_write(path, data)
            print(f"Amiga {profile} pack written: {len(data)} bytes sha256 {digest}")
        packing_path = path.with_suffix(".packing.json")
        packing_provenance = json.dumps({
            "schemaVersion": 1, "generator": "generate-amiga-hud.py/planar-layout-v2",
            "extractor": manifest["extractor"], "sourceSha256": SOURCE_SHA256,
            "profile": profile, "packSha256": digest,
            **({"worldDitherEdge": {"version": 1, "assetId": 65006,
                 "sourceSpriteId": 128, "sourceFrame": 0, "sourceRectangle": [0, 720, 320, 80],
                 "opaquePen": 3, "alphaThreshold": 128}}
               if profile == "game" else {}),
            "languageSha256": hashlib.sha256(args.language.read_bytes()).hexdigest(),
            "layout": "word-aligned-tail-or-disjoint-paths-with-joined-containment",
            **({"sceneBanks": "game-boot-front-v3-style-prefix"} if profile in ("game", "boot", "front") else {}),
            **({"sceneAdmission": SCENE_CONTRACT_VERSION,
                "sceneAdmissionSha256": hashlib.sha256(
                    Path(__file__).with_name("amiga_scene_contract.py").read_bytes()).hexdigest(),
                "bankBudgetBytes": BANK_BUDGETS[profile]}
               if profile in ("game", "boot", "front", "cavern", "catacomb", "aquifer") else {}),
        }, indent=2).encode() + b"\n"
        if args.check:
            require(packing_path.read_bytes() == packing_provenance, "packing provenance differs")
        else:
            atomic_write(packing_path, packing_provenance)
        return digest

    if args.profile == "game":
        banks = scene_banks(build_records(manifest, args.extracted, args.profile, args.language))
        data = pack_records(banks["game"])
        cavern = pack_records([r for r in banks["game"] if r[0]["id"] in CAVERN_IDS])
        emit("cavern", args.output.with_name("amiga-cavern.dwap"), cavern)
        catacomb = pack_records([r for r in banks["game"] if r[0]["id"] in CATACOMB_IDS
                                 and (r[0]["id"] != 119 or r[1] < 256)])
        emit("catacomb", args.output.with_name("amiga-catacomb.dwap"), catacomb)
        aquifer = pack_records([r for r in banks["game"] if r[0]["id"] in AQUIFER_IDS
                                and (r[0]["id"] != 119 or r[1] >= 256)])
        emit("aquifer", args.output.with_name("amiga-aquifer.dwap"), aquifer)
        front = pack_records(banks["front"], live_prefix=True)
        live_end = max(r[8] + r[9] for r in
            (RECORD.unpack_from(front, HEADER.size + i * RECORD.size)
             for i in range(len(banks["front"]))) if front_live({"id": r[0]}))
        style_end = max(r[8] + r[9] for r in
            (RECORD.unpack_from(front, HEADER.size + i * RECORD.size)
             for i in range(len(banks["front"]))) if r[0] in FRONT_STYLE_IDS)
        emit("boot", args.output.with_name("amiga-boot.dwap"), pack_records(banks["boot"]))
        digest = emit("front", args.output.with_name("amiga-front.dwap"), front)
        emit("game", args.output, data)
        # The target sizes its one shared scene-bank allocation before any
        # file is read, then checks each load against these exact lengths.
        sizes = (b"// Generated by generate-amiga-hud.py/scene-banks-v1; do not edit.\n"
                 b"#pragma once\n"
                 + f"#define DOWNWELL_BOOT_BANK_BYTES {len(pack_records(banks['boot']))}UL\n"
                   f"#define DOWNWELL_GAME_BANK_BYTES {len(data)}UL\n"
                   f"#define DOWNWELL_CAVERN_BANK_BYTES {len(cavern)}UL\n"
                   f"#define DOWNWELL_CAVERN_BANK_BUDGET {BANK_BUDGETS['cavern']}UL\n"
                   f"#define DOWNWELL_CATACOMB_BANK_BYTES {len(catacomb)}UL\n"
                   f"#define DOWNWELL_CATACOMB_BANK_BUDGET {BANK_BUDGETS['catacomb']}UL\n"
                   f"#define DOWNWELL_AQUIFER_BANK_BYTES {len(aquifer)}UL\n"
                   f"#define DOWNWELL_AQUIFER_BANK_BUDGET {BANK_BUDGETS['aquifer']}UL\n"
                   f"#define DOWNWELL_GAME_BANK_BUDGET {BANK_BUDGETS['game']}UL\n"
                   f"#define DOWNWELL_FRONT_BANK_BYTES {len(front)}UL\n"
                   f"#define DOWNWELL_FRONT_LIVE_BYTES {live_end}UL\n"
                   f"#define DOWNWELL_FRONT_STYLE_BYTES {style_end}UL\n".encode())
        sizes_path = args.output.with_name("amiga-scene-banks.h")
        if args.check:
            require(sizes_path.read_bytes() == sizes, "scene bank sizes differ")
        else:
            atomic_write(sizes_path, sizes)
    else:
        data = build_pack(manifest, args.extracted, args.profile, args.language)
        digest = emit(args.profile, args.output, data)
    if args.profile == "game":
        # The transition edges live in the front bank; their masks follow it.
        data = front
        entry_mask = build_entry_mask(data)
        entry_path = args.output.with_suffix(".entry-mask")
        entry_manifest = args.output.with_suffix(".entry-mask.json")
        entry_provenance = json.dumps({
            "schemaVersion": 1, "generator": "generate-amiga-hud.py/entry-mask-v1",
            "extractor": manifest["extractor"], "sourceSha256": SOURCE_SHA256,
            "packSha256": digest, "sourceSpriteId": 129, "sourceFrame": 0,
            "derivedStripId": 65004, "width": 384, "height": 648,
            "playfieldX": 110, "playfieldWidth": 160, "bytesPerRow": 48,
            "minimumScreenY": -116, "sourceOriginY": 400,
            "maskSha256": hashlib.sha256(entry_mask).hexdigest(),
        }, sort_keys=True, indent=2).encode("utf-8") + b"\n"
        if args.check:
            require(entry_path.read_bytes() == entry_mask, "entry mask is not reproducible")
            require(entry_manifest.read_bytes() == entry_provenance, "entry mask provenance differs")
        else:
            atomic_write(entry_path, entry_mask)
            atomic_write(entry_manifest, entry_provenance)
        mask = build_exit_mask(data)
        mask_path = args.output.with_suffix(".exit-mask")
        provenance_path = args.output.with_suffix(".exit-mask.json")
        provenance = json.dumps({
            "schemaVersion": 1, "generator": "generate-amiga-hud.py/exit-mask-v1",
            "extractor": manifest["extractor"], "sourceSha256": SOURCE_SHA256,
            "packSha256": digest, "sourceSpriteId": 128, "sourceFrame": 0,
            "derivedStripId": 65005, "width": 384, "height": 648,
            "playfieldX": 110, "playfieldWidth": 160, "bytesPerRow": 48,
            "maskSha256": hashlib.sha256(mask).hexdigest(),
        }, sort_keys=True, indent=2).encode("utf-8") + b"\n"
        if args.check:
            require(mask_path.read_bytes() == mask, "exit mask is not reproducible")
            require(provenance_path.read_bytes() == provenance, "exit mask provenance differs")
        else:
            atomic_write(mask_path, mask)
            atomic_write(provenance_path, provenance)
        # Same recovered cover, in the narrow style/upgrade playfield layout.
        # Keep the gameplay export unchanged; never shift/repack it on 68000.
        selection_mask = build_exit_mask(data, stride=22, left=0)
        selection_path = args.output.with_suffix(".selection-mask")
        selection_provenance = json.dumps({
            "schemaVersion": 1, "generator": "generate-amiga-hud.py/selection-mask-v1",
            "extractor": manifest["extractor"], "sourceSha256": SOURCE_SHA256,
            "packSha256": digest, "sourceSpriteId": 128, "sourceFrame": 0,
            "derivedStripId": 65005, "width": 176, "height": 648,
            "playfieldX": 0, "playfieldWidth": 160, "bytesPerRow": 22,
            "maskSha256": hashlib.sha256(selection_mask).hexdigest(),
        }, sort_keys=True, indent=2).encode("utf-8") + b"\n"
        selection_manifest = args.output.with_suffix(".selection-mask.json")
        if args.check:
            require(selection_path.read_bytes() == selection_mask, "selection mask is not reproducible")
            require(selection_manifest.read_bytes() == selection_provenance, "selection mask provenance differs")
        else:
            atomic_write(selection_path, selection_mask)
            atomic_write(selection_manifest, selection_provenance)
    if args.profile == "hud":
        provenance = json.dumps({
            "schemaVersion": 1, "generator": "generate-amiga-hud.py/hud-v4",
            "extractor": manifest["extractor"], "sourceSha256": SOURCE_SHA256,
            "packSha256": digest, "derivedAmmoDigitId": 65010, "derivedHealthGlyphId": 65011,
            "transparentDmaExtentSpriteId": 62408,
        }, sort_keys=True, indent=2).encode("utf-8") + b"\n"
        provenance_path = args.output.with_suffix(".manifest.json")
        if args.check:
            require(provenance_path.read_bytes() == provenance, "HUD provenance differs")
        else:
            atomic_write(provenance_path, provenance)
    if args.profile in ("shop", "clear"):
        labels = shop_texts(args.language) if args.profile == "shop" else clear_texts(args.language)
        provenance = json.dumps({
            "schemaVersion": 1, "generator": f"generate-amiga-hud.py/{args.profile}-v{5 if args.profile == 'clear' else 1}",
            "extractor": manifest["extractor"], "sourceSha256": SOURCE_SHA256,
            "languageSha256": hashlib.sha256(args.language.read_bytes()).hexdigest(),
            "packSha256": digest, "language": "english",
            "textAssetIds": sorted(labels),
            **({"playerDmaSourceIds": sorted(UPGRADE_PLAYER_IDS),
                "outlinedTextFrame": 1, "diagonalHeadingFrames": [0, 2, 3, 4, 5, 6, 7],
                "borderStripFrames": [263, 269], "borderStripPeriod": 16,
                "borderStripBlockRows": 128, "borderStripRepetitions": 9}
               if args.profile == "clear" else {}),
        }, sort_keys=True, indent=2).encode("utf-8") + b"\n"
        provenance_path = args.output.with_suffix(".manifest.json")
        if args.check:
            require(provenance_path.read_bytes() == provenance, "shop provenance differs")
        else:
            atomic_write(provenance_path, provenance)
        # Host renderer consumes the same extracted labels without duplicating
        # localized strings in hand-authored source. Keep this ignored too.
        label_function = "shopMenuLabel" if args.profile == "shop" else "levelClearLabel"
        header = (f"// Generated by {args.profile}-v1; provenance: " + provenance_path.name + "\n"
                  "#pragma once\nnamespace downwell {\n"
                  f"inline const char* {label_function}(unsigned id) {{ switch (id) {{\n")
        for ident, label in sorted(labels.items()):
            header += f"case {ident}: return {json.dumps(label, ensure_ascii=True)};\n"
        header += "default: return \"\"; } }\n}\n"
        header = header.encode("utf-8")
        header_path = args.output.with_suffix(".text.h")
        if args.check:
            require(header_path.read_bytes() == header, "shop host labels differ")
        else:
            atomic_write(header_path, header)


if __name__ == "__main__":
    main()
