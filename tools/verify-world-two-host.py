#!/usr/bin/env python3
"""Replay the catacomb routes and compare the two host ownership modes."""

import hashlib
import itertools
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
FIXTURES = ROOT / 'tests/data/world-two'
OUTPUT = ROOT / 'tmp/world-two-routes'
PACKS = (
    'generated/downwell-rooms.dwrm',
    'generated/downwell-objects.dwob',
    'generated/downwell-builder-patterns.dwbp',
)
CATACOMBS = 'generated/downwell-area-two-patterns.dwbp'


def check_digest(path, expected):
    if hashlib.sha256(path.read_bytes()).hexdigest() != expected:
        raise ValueError(f'{path}: replay digest changed')


def make_inputs(route, prefix):
    inputs = (ROOT / f'tmp/sound-route-{prefix}.inputs').read_bytes() if prefix else b''
    tape = FIXTURES / f'{route}.tape'
    if tape.exists():
        digits = ''.join(tape.read_text().split())
        if not re.fullmatch('[0-7]+', digits):
            raise ValueError(f'{tape}: expected packed left, right and fire inputs')
        return inputs + bytes(map(int, digits))
    # Exercise the carried upgrades in 2-1 with alternating steering and
    # short fire bursts after the caverns' clear and selection.
    return inputs + bytes(
        (0 if tick < 45 else 1 + tick // 120 % 2) | (4 if tick % 7 < 2 else 0)
        for tick in range(780)
    )


def replay(base, mode, route):
    env = os.environ.copy()
    for flag in ('DOWNWELL_REPLAY_RECORD', 'DOWNWELL_REPLAY_UNOWNED', 'DOWNWELL_SLICE_HARD',
                 'DOWNWELL_REPLAY_SOUND_ROUTE'):
        env.pop(flag, None)
    if mode == 'unowned':
        env.update(DOWNWELL_REPLAY_RECORD='1', DOWNWELL_REPLAY_UNOWNED='1')
    if route['endpoint'][-1]:
        env['DOWNWELL_SLICE_HARD'] = '1'
    if route['endpoint'][:2] == [3, 1]:
        env['DOWNWELL_REPLAY_SOUND_ROUTE'] = base.name
    env.update(DOWNWELL_REPLAY_PROMOTION='1',
               DOWNWELL_REPLAY_DRAWS=f'{base}.{mode}.draws',
               DOWNWELL_REPLAY_SOUNDS=f'{base}.{mode}.sounds')
    log = Path(f'{base}.{mode}.log')
    with log.open('w') as out:
        result = subprocess.run(['build/amiga-world-one-replay-test', *PACKS, base, CATACOMBS],
                                cwd=ROOT, env=env, stdout=out, stderr=subprocess.STDOUT)
    rows = log.read_text().splitlines()
    if result.returncode:
        raise ValueError(f'{log}: ' + '\n'.join(rows[-10:]))
    upgrades = 'CATACOMB UPGRADES' + ''.join(f' {upgrade}:1' for upgrade in route['entry_upgrades'])
    if upgrades not in rows:
        raise ValueError(f'{log}: expected {upgrades}')
    return rows[-1]


def normalize_draw(line):
    # Registry counters and the registered traversal are diagnostics. The
    # draw list, effect-surface producers and shade placements precede them.
    return re.sub(r' T-?\d+| R[-0-9/]+', '', line.split(' |', 1)[0]).rstrip()


def compare_output(base):
    if Path(f'{base}.owned.sounds').read_bytes() != Path(f'{base}.unowned.sounds').read_bytes():
        raise ValueError(f'{base}: sound requests differ between owners')
    with Path(f'{base}.owned.draws').open() as owned, Path(f'{base}.unowned.draws').open() as unowned:
        for left, right in itertools.zip_longest(owned, unowned, fillvalue=''):
            if normalize_draw(left) != normalize_draw(right):
                tick = (left or right).split()[0]
                raise ValueError(f'{base}: draw output differs at tick {tick}')


def main():
    OUTPUT.mkdir(parents=True, exist_ok=True)
    routes = json.loads((FIXTURES / 'routes.json').read_text())
    for name, route in routes.items():
        # Native replays may still be reading the last verified fixtures.
        # Publish whole files only after both host owners pass.
        work = Path(tempfile.mkdtemp(prefix=f'.{name}.', dir=OUTPUT))
        base = work / name
        inputs = Path(f'{base}.inputs')
        inputs.write_bytes(make_inputs(name, route['prefix']))
        check_digest(inputs, route['input_sha256'])
        replay(base, 'unowned', route)
        check_digest(Path(f'{base}.states'), route['states_sha256'])
        endpoint = list(map(int, Path(f'{base}.end').read_text().split()))
        if endpoint != route['endpoint']:
            raise ValueError(f'{base}: endpoint {endpoint} differs from {route["endpoint"]}')
        result = replay(base, 'owned', route)
        compare_output(base)
        for artifact in work.iterdir():
            artifact.replace(OUTPUT / artifact.name)
        work.rmdir()
        print(f'{name}: {result} with identical sounds and draws', flush=True)


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError) as error:
        raise SystemExit(str(error)) from error
