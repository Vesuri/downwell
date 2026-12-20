#!/usr/bin/env python3
"""Drive Aquifer route tapes from boot, with read-only GDB witnesses."""

import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import sys

spec = importlib.util.spec_from_file_location(
    'native_route', Path(__file__).with_name('verify-world-one-native.py'))
native = importlib.util.module_from_spec(spec)
spec.loader.exec_module(native)

WORLD = '$w->'
STATE = (
    'run_.stage.area', 'run_.stage.level', 'player_.x_', 'player_.y_', 'health_',
    'run_.oxygen.v', 'player_.inWater_', '(unsigned)$w->enemyRandom_.drawCount_',
    'currencyAccount_.currency', 'run_.upgrades.count', 'run_.gunType',
    'timeStop_.player.stopped', 'run_.levelClearActive', 'death_.active',
)
DETAIL = (
    'water_.present_', 'water_.surface_', 'water_.count_', 'oxygen_.ringSprite',
    'oxygen_.readoutVisible', 'cameraMotion_.sideLocked', 'run_.shops.noControl',
    'run_.upgrades.levels[17]', 'run_.timeFields.count_', 'player_.shots_',
    'run_.upgrades.levels[12]', 'aquifer_.bubbleCount', 'aquifer_.clamCount',
    'aquifer_.inkCount', 'enemyCount_',
)
RECORDS = ('$save->furthestReached', '$save->totalGems', '$save->bestRunGems', '$save->bestCombo')
# DOWNWELL_ROUTE_CENSUS=1 (a CENSUS=1 FPSCOUNT build): read the per-update
# work census at each world boundary, so one route measures all three worlds
# on the same build: at 2-1 entry (world one), at the 3-1 handoff (world two)
# and at the end screen (world three). Each dump needs fewer updates since
# the previous one than the ring holds (16384 covers a world on the tapes).
# The input stops halt the emulated machine, beam included, so they add no
# work to the measured updates.
CENSUS = os.environ.get('DOWNWELL_ROUTE_CENSUS') == '1'
# DOWNWELL_ROUTE_TRACES=N[:F],M[:F],... (a TRACE_FRAMES build): record F
# (default DOWNWELL_ROUTE_TRACE_FIELDS, 4) whole fields of every instruction
# from the input sample of gameplay update N-1 into
# DOWNWELL_ROUTE_TRACE_OUTPUT/trace-<N-1>.bin, for each listed update in
# order. Input samples during a capture are not driven, so a capture is
# taken in place only where the tape holds the same input for the next F+2
# ticks (an update takes at least a field); the route then resumes at the
# game's own tick. Otherwise
# the capture moves to the first later update with such a window (at most
# TRACE_SLIDE updates on) or is skipped. The last listed capture is taken at
# its update whatever the input, and ends the route.
TRACE_FIELDS = int(os.environ.get('DOWNWELL_ROUTE_TRACE_FIELDS', '4'))
TRACES = sorted((int(frame), int(fields or TRACE_FIELDS)) for frame, _, fields in
                (v.partition(':') for v in os.environ.get('DOWNWELL_ROUTE_TRACES', '').split(',') if v))
TRACE_OUTPUT = os.environ.get('DOWNWELL_ROUTE_TRACE_OUTPUT', '')
TRACE_SLIDE = 60


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


class Replay:
    def __init__(self, debugger, controls, base, route):
        self.gdb = debugger
        self.controls = controls
        self.route = route
        self.tape = base.with_suffix('.inputs').read_bytes()
        witness = base.with_suffix('.aquifer').read_bytes()
        require(hashlib.sha256(self.tape).hexdigest() == route['input_sha256'], 'wrong input tape')
        require(hashlib.sha256(witness).hexdigest() == route['aquifer_sha256'], 'wrong Aquifer witnesses')
        self.witness = {tick: row for tick, *row in
                        (list(map(int, line.split())) for line in witness.splitlines())}
        self.prefix = [list(map(int, line.split()[1:])) for line in
                       base.with_suffix('.states').read_text().splitlines()]
        self.entry = route['entry_tick']
        require(len(self.prefix) == self.entry and
                list(self.witness) == list(range(self.entry, len(self.tape))), 'incomplete route witnesses')
        self.focus = set()
        for first, last in route['focus']:
            self.focus.update(range(first, last + 1))
        old = self.witness[self.entry]
        for tick, row in self.witness.items():
            # Area admissions, water contact, bubble refills, hits and clears.
            if row[1] != old[1] or row[6] != old[6] or row[5] > old[5] + 65536 or row[4] < old[4] or row[12] != old[12]:
                self.focus.update(range(tick - 3, tick + 5))
            old = row
        self.focus.update(range(self.entry, self.entry + 10))
        self.focus.update(range(len(self.tape) - 16, len(self.tape)))
        self.last_input = -1
        self.scene = -1
        self.scene_frame = 0
        self.stage = (0, 0)
        self.stage_tick = 0
        self.admissions = {}
        self.titles = set()
        self.checked = set()
        self.clears = set()
        self.prefix_count = 0
        self.entry_inventory = None
        self.retry = False
        self.census = []
        self.traced = False

    def command(self, command):
        reply = self.gdb.cmd(command, timeout=60)
        reply = '\n'.join(line for line in reply.splitlines() if not line.startswith('warning:'))
        require(not re.search(r'No symbol|not defined|no member|Cannot|Error|error:|syntax error', reply),
                f'{command}\n{reply}')
        return reply

    def read(self, *fields):
        expressions = [field if field.startswith(('$', '(')) or field.startswith('gDownwell')
                       else WORLD + field for field in fields]
        command = 'printf "DATA' + ' %ld' * len(fields) + '\\n",' + ','.join(expressions)
        for _ in range(3):
            reply = self.command(command)
            match = re.search(r'^DATA ([\d -]+)$', reply, re.M)
            if match:
                values = list(map(int, match[1].split()))
                if len(values) == len(fields):
                    return values
        raise RuntimeError(f'{command}\n{reply}')

    def input(self, packed):
        for flag, button in ((1, 'LEFT'), (2, 'RIGHT'), (4, 'FIRE_BUTTON')):
            if self.last_input < 0 or (self.last_input ^ packed) & flag:
                self.controls.button('JOY2_' + button, int(bool(packed & flag)))
        self.last_input = packed

    def banks(self):
        return self.read('gDownwellBuilderPatternBytes', 'gDownwellGameArtResidentBytes',
                         'gDownwellGamePlaneResidentBytes', 'gDownwellBuilderPatternLoads',
                         'gDownwellGameArtLoads', 'gDownwellGamePlaneLoads',
                         'gDownwellBuilderPatternReleases', '$audio->slots_[0].bank', '$audio->slots_[1].bank')

    def dump_census(self, world):
        if not CENSUS or world in self.census:
            return
        self.census.append(world)
        lines = [self.command('source census_dump.gdb').strip(), self.command(
            'printf "CENSUS fields gameplay frames=%lu fields=%lu\\n", '
            'gDownwellProfileFrames[3],gDownwellProfileFields[3]').strip()]
        run = Path('.run')
        (run / 'census.bin').rename(run / f'census-{world}.bin')
        if os.environ.get('CENSUS_PARTS') == '1':
            self.command(f'dump binary memory .run/census-parts-{world}.bin '
                         '&gDownwellCensusParts[0] &gDownwellCensusParts[gDownwellCensusCapacity]')
        (run / f'census-{world}.log').write_text('\n'.join(lines) + '\n')
        print(f'CENSUS {world}', *lines, sep='\n', flush=True)

    def trace(self, tick, packed):
        # Returns True when the route should end after this sample.
        if not TRACES:
            return False
        update = self.read('gDownwellProfileFrames[3]+1')[0]
        target, fields = TRACES[0][0] - 1, TRACES[0][1]
        if update < target:
            return False
        last = len(TRACES) == 1
        held = all(t >= len(self.tape) or self.tape[t] == packed
                   for t in range(tick + 1, tick + 3 + fields))
        if not held and not last:
            if update < target + TRACE_SLIDE:
                return False
            print(f'TRACE skipped wanted={target}: no held input by frame {update}', flush=True)
            TRACES.pop(0)
            return False
        TRACES.pop(0)
        out = Path(TRACE_OUTPUT) / f'trace-{update}.bin'
        out.parent.mkdir(parents=True, exist_ok=True)
        print(f'TRACE start frame={update} tick={tick} wanted={target} held={packed} '
              f'{"in place" if held else "input differs"}', flush=True)
        self.command('disable breakpoints')
        native.profile(self.gdb, fields, out.resolve())
        print(self.command('printf "TRACE end start=%lu frames_completed=%lu tick=%ld\\n", '
                           f'{update}, gDownwellProfileFrames[3], $w->tick_').strip(), flush=True)
        if last or not held:
            return True
        self.command('enable breakpoints')
        return False

    def bank_sizes(self, *names):
        return [Path(f'out/Downwell.{name}').stat().st_size for name in names]

    def screenshot(self, name):
        trace = Path('.run') / f'{name}.bin'
        self.command('disable breakpoints')
        native.profile(self.gdb, 2, trace)
        _, image = native.screenshot_from_trace(trace)
        extension = 'png' if image.startswith(b'\x89PNG') else 'jpg'
        (trace.parent / f'{name}.{extension}').write_bytes(image)
        trace.unlink()

    def inventory(self):
        return self.command('print /x $w->run_.upgrades.levels').partition('=')[2].strip()

    def check_handoff(self):
        values = self.read('run_.stage.area', 'run_.stage.level', 'tick_', 'health_', STATE[7],
                           'currencyAccount_.currency', 'run_.upgrades.count', 'run_.hardMode')
        require(values == [3, 1, *self.route['handoff']], f'wrong 3-1 handoff {values}')
        self.entry_inventory = self.inventory()
        require(bool(self.entry_inventory), 'missing carried inventory')
        print('HANDOFF', values, flush=True)

    def check_aquifer(self, tick, level, pending):
        wanted = self.witness[tick]
        if tick in self.checked or pending or [3, level] != wanted[:2]:
            return
        if tick not in self.focus and tick % 8 and level in self.admissions:
            return
        # An input sample can see the new stage before its room has built.
        # The entry wipe is born with the generated room, at the same tick.
        if level not in self.admissions and self.read('compactEntryLive_') == [0]:
            return
        actual = self.read(*STATE)
        # The clear shares its first simulation tick with the last gameplay
        # Draw. Check the state when Result Create has run.
        if wanted[12] and not actual[12]:
            return
        require(actual == wanted[:len(STATE)], f'tick {tick}: native {actual}, host {wanted[:len(STATE)]}')
        self.checked.add(tick)
        if tick in self.focus:
            detail = self.read(*DETAIL)
            wanted_detail = wanted[len(STATE):len(STATE) + len(DETAIL)]
            require(detail == wanted_detail, f'tick {tick}: native detail {detail}, host {wanted_detail}')
        if level not in self.admissions:
            banks = self.banks()
            expected_sizes = self.bank_sizes('aquiferpatterns', 'aquifer', 'aquiferplanes')
            require(banks[:3] == expected_sizes and banks[7:] == [1, 0],
                    f'wrong banks at 3-{level}: {banks}')
            if self.admissions:
                require(banks == self.admissions[1], f'Aquifer banks reloaded at 3-{level}: {banks}')
            elif self.entry_inventory is not None:
                require(self.inventory() == self.entry_inventory, '3-1 changed the carried upgrades')
            self.admissions[level] = banks
            print('ARRIVAL', tick, actual, banks, flush=True)
        if tick in self.route.get('clear_ticks', []):
            require(wanted[12] and not actual[6] and self.read('water_.present_', 'oxygen_.readoutVisible') == [0, 0],
                    f'tick {tick}: clear did not retire water and oxygen')
            banks = self.banks()
            admission = self.admissions[level]
            expected_art = admission[1:3] if level < 3 else [0, 0]
            require(banks == [admission[0], *expected_art, *admission[3:7], 1, 4],
                    f'wrong banks during 3-{level} clear: {banks}')
            self.clears.add(tick)
            print('CLEAR', tick, actual, banks, flush=True)

    def check_title(self, level):
        # levelBeginCue waits for a landing outside time-stop. The carried
        # upgrades and recorded steering can put that well into the room.
        if level in self.titles:
            return
        live, length, shown = self.read('compactTitle_.live', 'compactTitle_.length', 'compactTitle_.shown')
        if not live or length < 9 or shown != length:
            return
        title = 'AQUIFER-' + ('H' if self.route['hard'] else '') + str(level)
        result = self.command('printf "TITLE %s\\n", $w->compactTitle_.text+1')
        require('TITLE ' + title in result.splitlines(), f'wrong title at 3-{level}: {result}')
        self.titles.add(level)
        print(result, flush=True)

    def check_end(self, limbo=False):
        values = self.read('run_.stage.area', 'run_.stage.level', 'tick_', 'health_', STATE[7],
                           'currencyAccount_.currency', 'run_.upgrades.count', 'run_.hardMode')
        expected = self.route['endpoint']
        if limbo:
            # The Run save and slice-end display now own this state.
            values[5], = self.read('currencyAccount_.gameGem')
            expected = expected.copy()
            expected[5] = self.route['records'][1]
        require(values == expected, f'wrong endpoint {values}, expected {expected}')

    def limbo(self):
        self.command('disable breakpoints')
        self.controls.fields(32)
        self.check_end(limbo=True)
        empty = self.read('enemyCount_', 'run_.inWater', 'player_.inWater_', 'oxygen_.readoutVisible',
                          'water_.present_', 'nativeTerrainInstances_->runs_.population_', 'gDownwellSceneAdmissionFailure')
        banks = self.banks()
        require(empty == [0] * len(empty), f'live Aquifer state at Limbo: {empty}')
        require(banks[:3] == [0, 0, 0] and banks[3:6] == self.admissions[1][3:6] and
                banks[6:] == [self.admissions[1][6] + 1, 0, 0], f'wrong Limbo banks {banks}')
        require(self.read(*RECORDS) == self.route['records'], 'wrong Limbo save records')
        self.dump_census('world-three')
        self.screenshot('limbo')
        print('LIMBO', self.route['endpoint'], banks, self.route['records'], flush=True)

    def results_input(self):
        active, wipe, over, locked, cursor, notice = self.read(
            'run_.results.active', 'run_.exitDither.active', 'run_.results.menu.sequenceOver',
            'run_.results.menu.inputDisabled', 'run_.results.menu.cursor', 'run_.results.menu.goalNotice')
        if active and not wipe and notice >= 3 and not over:
            return 4 if self.last_input == 0 else 0
        if active and not wipe and over and not locked:
            require(cursor == 0 and self.read(*RECORDS) == self.route['records'], 'wrong Retry menu or saved records')
            require(self.banks()[7:] == [1, 3], 'wrong Results audio residency')
            if self.last_input:
                return 0
            print('RESULTS', self.read('tick_', *RECORDS), flush=True)
            self.retry = True
            return 4
        return 0

    def check_retry(self):
        state = self.read('run_.stage.area', 'run_.stage.level', 'run_.upgrades.count', 'run_.oxygen.v',
                          'player_.inWater_', 'run_.inWater', 'currencyAccount_.currency', 'run_.gunType',
                          'health_', 'run_.hardMode')
        banks = self.banks()
        require(state == [1, 1, 0, 6553600, 0, 0, 0, 0, 4, 0], f'unclean Retry: {state}')
        require(banks[:3] == self.bank_sizes('patterns', 'cavern', 'cavernplanes') and banks[7:] == [1, 0],
                f'wrong cavern banks on Retry: {banks}')
        require(self.read(*RECORDS) == self.route['records'], 'Retry changed saved records')
        self.screenshot('retry')
        print('RETRY', state, banks, flush=True)

    def drive(self):
        for name, kind, stem in (
            ('w', 'GameplayWorld', '_ZL18portRuntimeStorage'),
            ('scene', 'AmigaSceneRuntime', '_ZZL11runDownwellvE12sceneStorage'),
            ('audio', 'downwell::AmigaSoundBanks', '_ZZL11runDownwellvE16soundBankStorage'),
            ('save', 'downwell::SaveFile', '_ZL9saveState'),
        ):
            self.command(f"set ${name}=({kind}*)&'{native.storageSymbol(stem)}'")
        self.command("break *'AmigaInput::sample'")
        self.command('break downwellWorldTwoComplete')
        self.command('break downwellGameplayFailed')
        if os.environ.get('DOWNWELL_ROUTE_TERRAIN_ORACLE') == '1':
            self.command('break downwellTerrainBatchMismatch')
        outcome = self.route['outcome']
        for _ in range(len(self.tape) * 2 + 2500):
            stop = self.command('continue')
            if 'downwellGameplayFailed' in stop or 'downwellTerrainBatchMismatch' in stop:
                raise RuntimeError(stop + '\n' + self.command('bt'))
            if 'downwellWorldTwoComplete' in stop:
                self.check_handoff()
                self.dump_census('world-two')
                continue
            require('AmigaInput::sample' in stop, f'unexpected native stop: {stop}')
            for _ in range(3):
                # A corrupted debugger reply can still decode as numbers.
                sample = self.read(
                    '$scene->scene_', 'tick_', 'run_.stage.area', 'run_.stage.level', 'health_',
                    'generationSucceeded_', '$w->run_.levelResultRequested&&!$w->run_.levelClearActive',
                    '(int)(($scene->menuX_+128)>>8)')
                scene, tick, area, level, hp, generated, pending, garden = sample
                if 0 <= scene <= 3 and 0 <= tick < 1 << 20 and 0 <= area <= 4 and 0 <= level <= 4:
                    break
                print('Retrying implausible sample', sample, flush=True)
            else:
                raise RuntimeError(f'implausible input sample {sample}')
            if self.scene != scene:
                self.scene, self.scene_frame = scene, 0
            self.scene_frame += 1
            if scene == 0:
                packed = 4 if self.scene_frame % 60 == 0 else 0
            elif scene == 1:
                packed = ((2 if garden < 300 else 0) | (4 if 240 <= garden < 300 else 0)) if self.scene_frame > 40 else 0
            elif scene == 2:
                packed = 4 if self.scene_frame == 120 else 0
            else:
                if self.stage != (area, level):
                    self.stage, self.stage_tick = (area, level), tick
                if area == 2:
                    self.dump_census('world-one')
                require(generated, f'generation failed at {area}-{level} tick {tick}')
                if self.retry and area == 1 and tick >= 46:
                    self.check_retry()
                    break
                if self.retry:
                    packed = 0
                elif area < 3 and tick < self.entry:
                    require(hp > 0, f'prefix death at tick {tick}')
                    if TRACES:
                        self.input(self.tape[tick])
                        if self.trace(tick, self.tape[tick]):
                            self.traced = True
                            break
                    if tick and tick % 64 == 0 and not pending and tick != self.stage_tick:
                        witness = [level] + self.read('player_.x_', 'player_.y_', 'health_', STATE[7],
                                                     'currencyAccount_.currency', 'run_.shops.noControl', 'shopSpeechLive_')
                        require(witness == self.prefix[tick], f'prefix differs at {tick}: {witness}')
                        self.prefix_count += 1
                    packed = self.tape[tick]
                elif area == 3 and tick < len(self.tape):
                    if not TRACES:
                        self.check_aquifer(tick, level, pending)
                        self.check_title(level)
                    packed = self.tape[tick]
                    if TRACES:
                        self.input(packed)
                        if self.trace(tick, packed):
                            self.traced = True
                            break
                        continue
                    if outcome == 'limbo' and tick == len(self.tape) - 1:
                        self.input(packed)
                        self.limbo()
                        break
                elif tick == len(self.tape) and outcome == 'sample':
                    self.check_end()
                    self.screenshot('aquifer')
                    break
                elif area == 3 and outcome == 'retry' and tick >= len(self.tape):
                    if tick == len(self.tape):
                        self.check_end()
                        require(self.read('run_.oxygen.v', 'death_.active') == [0, 1], 'expected drowning')
                    packed = self.results_input()
                else:
                    raise RuntimeError(f'unexpected route state at tick {tick}: {area}-{level}, HP {hp}')
            self.input(packed)
        else:
            raise RuntimeError('route exhausted its sample bound')
        if self.traced:
            print('TRACED', flush=True)
            return
        require(self.clears == set(self.route.get('clear_ticks', [])), f'missing clear checks: {self.clears}')
        require(set(self.admissions) == ({1, 2, 3} if outcome == 'limbo' else {1}), 'missing Aquifer admissions')
        require(not self.entry or self.entry_inventory, 'missing Catacomb handoff')
        require(self.titles == set(self.admissions), f'missing Aquifer titles: {self.titles}')
        require(not CENSUS or outcome != 'limbo' or len(self.census) == 3, f'missing census dumps: {self.census}')
        for first, last in self.route['focus']:
            require(all(tick in self.checked for tick in range(first, last + 1)),
                    f'incomplete focused sample window {first}–{last}')
        if os.environ.get('DOWNWELL_ROUTE_BOB_ORACLE') == '1':
            checks, failures = self.read('gDownwellGameplayBobChecks', 'gDownwellGameplayBobFailures')
            print(f'BOB ORACLE {checks} checks, {failures} mismatched bytes', flush=True)
            if os.environ.get('DOWNWELL_ROUTE_TERRAIN_ORACLE') == '1':
                batches, = self.read('gDownwellTerrainBatchChecks')
                print(f'TERRAIN ORACLE {batches} batches', flush=True)
                require(batches > 0, 'terrain batch oracle did not run')
            require(checks > 0 and failures == 0, 'BOB pixel oracle mismatch')
        print(f'MATCHED {self.prefix_count} prefix and {len(self.checked)} Aquifer witnesses '
              f'({len(self.checked & self.focus)} dense)', flush=True)


def main():
    script = Path(sys.argv[sys.argv.index('-x') + 1]).read_text()
    port = int(re.search(r'target remote 127\.0\.0\.1:(\d+)', script)[1])
    base = Path(os.environ['DOWNWELL_ROUTE_TAPE'])
    manifest = Path(__file__).resolve().parents[1] / 'tests/data/world-three/routes.json'
    route = json.loads(manifest.read_text())[base.name]
    debugger = native.Debugger(port, sys.argv[-1])
    try:
        debugger.cmd('set may-write-memory off')
        debugger.cmd('set breakpoint always-inserted on')
        debugger.cmd('set print frame-arguments none')
        with native.Input(debugger) as controls:
            Replay(debugger, controls, base, route).drive()
        print('DOWNWELL_WORLD_THREE_READY', flush=True)
        Path('.run/gdb-ready.marker').touch()
    finally:
        debugger.p.terminate()
        try:
            debugger.p.wait(timeout=5)
        except TimeoutError:
            debugger.p.kill()
            debugger.p.wait()


if __name__ == '__main__':
    main()
