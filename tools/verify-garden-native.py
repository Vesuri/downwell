#!/usr/bin/env python3
"""GDB driver for verify_startup.sh: W1.16's garden gun on the normal binary.

    GDB=../tools/verify-garden-native.py READY_MARKER=DOWNWELL_GARDEN_READY \\
        bash verify_startup.sh

Joystick events only; GDB reads state at every input sample and never writes
target memory. Route: skip the splash, wake the sleeper, step off the bench,
jump and fire every other sample until the charge is spent ("EMPTY!"), land
(the recharge), then walk right and jump the rim into the well, through
EnterSequence to style select, where Escape leaves the game. The mixer's
voices are read at every sample: the gun (18), a bullet into the foliage
floor (29), the emptying shot (26) and the recharge (27) must start
natively. Screenshots land in captures/garden-<name>.<ext>.
"""
import os
from pathlib import Path
import re
import signal
import subprocess
import sys
import time

sys.path.insert(0, os.environ['AMIGA_PYLIB'])
from amigaxdev.gdbserve import Gdb, profile, screenshot_from_trace
from amigaxdev.input import Input

KEY_ESCAPE = 0x45


class Debugger(Gdb):
    def cmd(self, command, timeout=30):
        out = super().cmd(command, timeout)
        return re.sub(r'warning: \(Internal error: pc [^\n]*\)\n?', '', out)

    def __init__(self, port, elf):
        self.sent = '@@GARDEN@@'
        self.buf = b''
        self.running = False
        self.p = subprocess.Popen(['m68k-amiga-elf-gdb', '-q', '-nx', elf],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, bufsize=0)
        for command in ('set pagination off', 'set confirm off', 'set height 0',
                        'set width 0', 'set remotetimeout 30'):
            self.cmd(command)
        self.cmd(f'target remote 127.0.0.1:{port}', timeout=60)


def main():
    script = Path(sys.argv[sys.argv.index('-x') + 1]).read_text()
    port = int(re.search(r'target remote 127\.0\.0\.1:(\d+)', script)[1])
    g = Debugger(port, sys.argv[-1])

    def checked(command):
        out = g.cmd(command, timeout=60)
        out = '\n'.join(line for line in out.splitlines() if not line.startswith('warning:'))
        if any(word in out for word in ('No symbol', 'not defined', 'Cannot', 'Error', 'error:')):
            raise RuntimeError(command + '\n' + out)
        return out

    def shot(name):
        capture = Path(f'../tmp/garden-{name}.bin')
        profile(g, 2, capture)
        kind, image = screenshot_from_trace(capture)
        extension = 'png' if image.startswith(b'\x89PNG') else 'jpg' if image.startswith(b'\xff\xd8') else None
        if extension is None: raise RuntimeError(f'unknown screenshot encoding {kind}')
        destination = Path(f'../captures/garden-{name}.{extension}')
        destination.parent.mkdir(exist_ok=True)
        destination.write_bytes(image)
        capture.unlink()
        print('SHOT', destination, flush=True)

    checked("set $s=(AmigaSceneRuntime*)&'runDownwell()::sceneStorage'")
    checked("break *'AmigaInput::sample'")
    checked('break downwellGameplayFailed')
    voiceFormat = 'printf "VOICES' + ' %d %d %u' * 4 + '\\n"' + ''.join(
        f',$sb->audio_.plan_.voices_[{c}].active,$sb->audio_.plan_.voices_[{c}].asset,$sb->audio_.plan_.voices_[{c}].serial'
        for c in range(4))
    seen, started = set(), {}

    def sampleVoices():
        checked("set $sb=(downwell::AmigaSoundBanks*)&'_ZZL11runDownwellvE16soundBankStorage.lto_priv.0'")
        out = checked(voiceFormat)
        m = re.search(r'VOICES ([\d -]+)', out)
        if not m: raise RuntimeError('voice table: ' + out)
        v = list(map(int, m[1].split()))
        for c in range(4):
            active, asset, serial = v[3 * c:3 * c + 3]
            if active and serial not in seen:
                seen.add(serial); started[asset] = started.get(asset, 0) + 1

    controls = Input(g).__enter__()
    held = {'JOY2_LEFT': False, 'JOY2_RIGHT': False, 'JOY2_FIRE_BUTTON': False}

    def joystick(left=False, right=False, fire=False):
        for event, value in (('JOY2_LEFT', left), ('JOY2_RIGHT', right), ('JOY2_FIRE_BUTTON', fire)):
            if held[event] != value:
                controls.button(event, value); held[event] = value

    stage, sceneFrame, oldScene, airborne = 'boot', 0, -1, 0
    def probes(label):
        # PROBES=1 builds: the worst garden frame so far, its phases, then each phase's total.
        print(checked('printf "GARDEN ' + label + ' WORST frame %u ticks %u\\n",gDownwellProfileWorstFrame[1],'
                      'gDownwellProfileFrameMax[1]').strip(), flush=True)
        count = int(re.search(r'= (\d+)', checked('print (int)profilePhaseCount'))[1])
        for first in range(0, count, 16):
            phases = range(first, min(count, first + 16))
            print(checked('printf "GARDEN PHASES ' + ' %u:%u/%u' * len(phases) + '\\n"' + ''.join(
                f',{i},gDownwellProfileWorstTicks[1][{i}],gDownwellProfileTicks[1][{i}]' for i in phases)).strip(), flush=True)
    shownStage = None
    deadline = time.monotonic() + int(os.environ.get('DOWNWELL_ROUTE_SECONDS', '600'))
    shots = set()

    def once(name):
        if name not in shots:
            shots.add(name); shot(name)
    try:
        for frame in range(30000):
            if time.monotonic() > deadline: raise TimeoutError('bounded garden route')
            try:
                stop = checked('continue')
            except (EOFError, OSError, TimeoutError):
                if stage == 'quitting': break
                g.p.send_signal(signal.SIGINT); time.sleep(2)
                print('HANG', stage, g.cmd('bt 12', timeout=30), flush=True)
                raise
            if stage == 'quitting' and 'AmigaInput::sample' not in stop: break
            if 'downwellGameplayFailed' in stop:
                raise RuntimeError(checked('printf "GAMEPLAY FAIL line=%u\\n", line'))
            if 'AmigaInput::sample' not in stop: raise RuntimeError('unexpected native stop: ' + stop)
            state = checked('printf "STATE %d %d %d %d %d %d %d\\n", $s->scene_,'
                            '(int)(($s->menuX_+128)>>8),(int)(($s->menuY_+128)>>8),$s->menuNapping_,'
                            '$s->menuGrounded_,$s->menuEnterActive_,'
                            '$s->garden_ ? $s->garden_->player_.ammo_ : -1')
            m = re.search(r'STATE (-?\d+) (-?\d+) (-?\d+) (-?\d+) (-?\d+) (-?\d+) (-?\d+)', state)
            if not m: raise RuntimeError(state)
            scene, x, y, napping, grounded, entering, ammo = map(int, m.groups())
            sampleVoices()
            if scene != oldScene: oldScene, sceneFrame = scene, 0
            sceneFrame += 1
            if frame % 50 == 0: print(state.strip(), stage, flush=True)
            if (os.environ.get('GARDEN_FPS') or os.environ.get('GARDEN_PROBES')) and stage != shownStage:
                shownStage = stage
                print('STAGE', stage, checked('printf "at garden frame %u\\n",gDownwellProfileFrames[1]').strip(), flush=True)
                if stage == 'walk' and os.environ.get('GARDEN_PROBES'): probes('ACTIVE')
                if stage == 'falling' and os.environ.get('GARDEN_ACTORS'):
                    # The garden frame's draw list (sprite/frame@x,y) in the miss window.
                    g.cmd("set $l=(AmigaGameplayDrawList*)&'_ZZL11runDownwellvE9actorList.lto_priv.0'", timeout=30)
                    print('ACTORS', checked('printf "%u\\n",$l->count').strip(), checked(
                        'printf "' + ' %u/%u@%d,%d' * 24 + '\\n"' + ''.join(
                            f',$l->actors[{i}].sprite,$l->actors[{i}].frame,$l->actors[{i}].x,$l->actors[{i}].y'
                            for i in range(24))).strip(), flush=True)
            if scene == 0:
                joystick(fire=sceneFrame % 60 == 0); continue
            if scene == 1:
                if stage == 'boot':
                    joystick()
                    if sceneFrame == 45: once('nap')
                    if sceneFrame == 50: joystick(fire=True); stage = 'waking'
                    continue
                if stage == 'waking':
                    joystick()
                    if not napping and sceneFrame > 60: stage = 'step'
                    continue
                if stage == 'step':   # off the bench, onto the grass
                    joystick(right=x < 170)
                    if x >= 170 and grounded: joystick(); stage = 'jump'; airborne = 0
                    continue
                if stage == 'jump':
                    joystick(fire=True); stage = 'shooting'; continue
                if stage == 'shooting':
                    airborne += 1
                    joystick(fire=airborne % 2 == 0)
                    if ammo == 5: once('gun')
                    if ammo == 0:
                        joystick(); once('empty'); stage = 'falling'
                    if grounded and airborne > 4: joystick(); stage = 'falling'
                    continue
                if stage == 'falling':
                    joystick()
                    if grounded:
                        stage = 'landed'; airborne = 0
                    continue
                if stage == 'landed':
                    joystick(); airborne += 1
                    if airborne == 3: once('recharge')
                    if airborne == 10: stage = 'walk'
                    continue
                if stage == 'walk':  # src/core/GardenGround.h gardenRouteInput
                    joystick(right=x < 300, fire=240 <= x < 300)
                    if entering:
                        stage = 'entry'; airborne = 0
                    continue
                if stage == 'entry':
                    joystick(); airborne += 1
                    if airborne == 20: once('entry')
                    continue
            if scene == 2:
                joystick()
                if sceneFrame == 90:
                    once('style')
                    if os.environ.get('GARDEN_FPS'):
                        # FPSCOUNT=1 builds: the garden's (scene 1) frames, fields and worst gap.
                        print(checked('printf "GARDEN FPS frames %u fields %u maxgap %u at %u\\n",'
                                      'gDownwellProfileFrames[1],gDownwellProfileFields[1],'
                                      'gDownwellProfileMaxGap[1],gDownwellProfileMaxGapFrame[1]').strip(), flush=True)
                        # The target scene's (1) frames over one field, first 32.
                        print(checked('printf "GARDEN MISSES %u:' + ' %u/%u' * 32 + '\\n",gDownwellProfileMissCount' +
                                      ''.join(f',gDownwellProfileMissFrame[{i}],gDownwellProfileMissFields[{i}]' for i in range(32))).strip(), flush=True)
                    if os.environ.get('GARDEN_PROBES'):
                        probes('ALL')
                    controls.key(KEY_ESCAPE, True); stage = 'quitting'
                continue
            if scene == 3: raise RuntimeError('the route reached gameplay')
    finally:
        if stage != 'quitting': controls.release_all()
        if stage != 'quitting':
            g.p.terminate()
    if stage != 'quitting': raise RuntimeError('the route did not reach style select: ' + stage)
    print('SOUND started natively:', ' '.join(f'{a}x{n}' for a, n in sorted(started.items())), flush=True)
    wanted = {18: 'the gun', 29: 'a bullet into the foliage', 26: 'the emptying shot', 27: 'the recharge'}
    missing = [f'{a} ({what})' for a, what in wanted.items() if a not in started]
    if missing: raise RuntimeError('garden sounds never started natively: ' + ', '.join(missing))
    print('DOWNWELL_GARDEN_READY', flush=True)
    Path('.run/gdb-ready.marker').touch()
    g.p.terminate()
    try: g.p.wait(timeout=5)
    except subprocess.TimeoutExpired: g.p.kill(); g.p.wait()


if __name__ == '__main__':
    main()
