#!/usr/bin/env python3
"""Compare worlds 2 and 3 with world 1 from one world-three route census.

`DOWNWELL_ROUTE_CENSUS=1 CENSUS_PARTS=1 tools/verify-world-three-native.sh
world-three` (or `world-three-hard`) on a `FPSCOUNT=1 CENSUS=1 CENSUS_PARTS=1`
build dumps the ring at each world boundary: census-world-one.bin at 2-1
entry, census-world-two.bin at the 3-1 handoff and census-world-three.bin at
the end screen, each with its .log and census-parts-*.bin, in the replay's
`amiga/.run`. Each world's updates come from its own dump, selected by stage.

  python3 tools/amiga-census-parity.py RUN_DIR [--json=FILE]

prints, per world: the gameplay, side-room camera, slowdown and overlay
classes (work mean, median, worst, updates over 20 ms, share within), the
gameplay levels, each loop stage's gameplay mean and its share of the excess
over 20 ms, the level and area handoffs (latency), and the A3 parity checks
against world 1 on the same tape (docs/open-work.md). The stage ring
saturates at 65.4 ms per stage, so a spike's stage reads low.
"""
import argparse
import importlib.util
import json
import statistics
import sys
from pathlib import Path

spec = importlib.util.spec_from_file_location('census', Path(__file__).with_name('amiga-census-report.py'))
census = importlib.util.module_from_spec(spec)
spec.loader.exec_module(census)

WORLDS = (('world-one', 1), ('world-two', 2), ('world-three', 3))
CLASSES = ('gameplay', 'camera jump', 'slowdown', 'overlay')


def load(run):
    worlds = {}
    for name, area in WORLDS:
        ring = run / f'census-{name}.bin'
        if not ring.exists():
            continue
        data = census.load(ring, (run / f'census-{name}.log').read_text())
        parts = run / f'census-parts-{name}.bin'
        if parts.exists():
            census.load_parts(parts, data)
        worlds[area] = dict(records=data['records'],
                            own=[r for r in data['records'] if r['scene'] == 3 and r['area'] == area])
    if 1 not in worlds:
        sys.exit('no census-world-one dump in ' + str(run))
    return worlds


def stats(group):
    work = sorted(r['work_ms'] for r in group)
    worst = max(group, key=lambda r: r['work_ms'])
    return dict(updates=len(work), mean=sum(work) / len(work), median=statistics.median(work),
                worst=worst['work_ms'], worst_frame=worst['frame'],
                over=sum(1 for w in work if w > census.BUDGET_MS),
                within=100.0 * sum(1 for w in work if w <= census.BUDGET_MS) / len(work))


def stage_means(group):
    if not group or 'parts_ms' not in group[0]:
        return None
    means, excess = [], []
    for i in range(len(census.PARTS)):
        means.append(sum(r['parts_ms'][i] for r in group) / len(group))
        total = 0.0
        for r in group:
            parts = sum(r['parts_ms'])
            if r['work_ms'] > census.BUDGET_MS and parts:
                total += (r['work_ms'] - census.BUDGET_MS) * r['parts_ms'][i] / parts
        excess.append(total / 1000)
    return dict(mean=means, excess_s=excess)


def transitions(worlds):
    seen, result = set(), []
    for area, world in worlds.items():
        for t in census.handoffs(world['records']):
            key = (t['from'], t['to'])
            if t['to'].startswith('gameplay') and key not in seen:
                seen.add(key)
                result.append(t)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('run')
    parser.add_argument('--json')
    args = parser.parse_args()
    worlds = load(Path(args.run))
    summary = {}
    print('| world | class | updates | mean ms | median ms | worst ms (frame) | over 20 ms | within % |')
    print('| ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: |')
    for area, world in worlds.items():
        summary[area] = {}
        for name in CLASSES:
            group = [r for r in world['own'] if r['class'] == name]
            if not group:
                continue
            s = summary[area][name] = stats(group)
            print(f'| {area} | {name} | {s["updates"]} | {s["mean"]:.1f} | {s["median"]:.1f} | '
                  f'{s["worst"]:.1f} ({s["worst_frame"]}) | {s["over"]} | {s["within"]:.0f} |')
            if name == 'gameplay':
                for level in (1, 2, 3):
                    rows = [r for r in group if r['level'] == level]
                    if rows:
                        s = summary[area][f'{area}-{level}'] = stats(rows)
                        print(f'| {area} | {area}-{level} | {s["updates"]} | {s["mean"]:.1f} | {s["median"]:.1f} | '
                              f'{s["worst"]:.1f} ({s["worst_frame"]}) | {s["over"]} | {s["within"]:.0f} |')
    stages = {area: stage_means([r for r in w['own'] if r['class'] == 'gameplay']) for area, w in worlds.items()}
    if all(stages.values()):
        areas = list(worlds)
        print('\n| gameplay stage | ' + ' | '.join(f'world {a} mean ms' for a in areas) + ' | '
              + ' | '.join(f'world {a} excess s' for a in areas) + ' |')
        print('| --- |' + ' ---: |' * (2 * len(areas)))
        for i, name in sorted(enumerate(census.PARTS), key=lambda p: -max(stages[a]['mean'][p[0]] for a in areas)):
            print(f'| {name} | ' + ' | '.join(f'{stages[a]["mean"][i]:.2f}' for a in areas) + ' | '
                  + ' | '.join(f'{stages[a]["excess_s"][i]:.1f}' for a in areas) + ' |')
    moves = transitions(worlds)
    print('\n| handoff | latency ms | work ms |')
    print('| --- | ---: | ---: |')
    for t in moves:
        print(f'| {t["from"]} to {t["to"]} | {t["latency_ms"]:.0f} | {t["work_ms"]:.0f} |')
    base = summary[1]
    reentry = max((t['latency_ms'] for t in moves if t['from'].startswith('gameplay 1-')
                   and t['to'].startswith('gameplay 1-')), default=None)
    entry = next((t['latency_ms'] for t in moves if t['to'] == 'gameplay 1-1'), None)
    checks = {}
    print('\n| parity check against world 1 | world 1 | ' + ' | '.join(f'world {a}' for a in worlds if a > 1) + ' |')
    print('| --- | ---: |' + ' ---: |' * (len(worlds) - 1))
    rows = [('gameplay mean ms', lambda s: s['gameplay']['mean'], 'le'),
            ('gameplay median ms', lambda s: s['gameplay']['median'], 'le'),
            ('gameplay within 20 ms %', lambda s: s['gameplay']['within'], 'ge'),
            ('gameplay worst ms', lambda s: s['gameplay']['worst'], 'le'),
            ('side-room camera mean ms', lambda s: s['camera jump']['mean'], 'le')]
    for label, value, sense in rows:
        cells = []
        for area in worlds:
            if area == 1:
                continue
            try:
                mine, theirs = value(summary[area]), value(base)
            except KeyError:
                cells.append('-')
                continue
            ok = mine <= theirs if sense == 'le' else mine >= theirs
            checks.setdefault(area, {})[label] = ok
            cells.append(f'{mine:.1f} {"pass" if ok else "FAIL"}')
        try:
            print(f'| {label} | {value(base):.1f} | ' + ' | '.join(cells) + ' |')
        except KeyError:
            pass
    for area in worlds:
        if area == 1:
            continue
        cells = []
        for t in moves:
            if not t['to'].startswith(f'gameplay {area}-'):
                continue
            limit = entry if t['to'] == f'gameplay {area}-1' else reentry
            if limit is None:
                continue
            ok = t['latency_ms'] <= limit
            checks.setdefault(area, {})[f'{t["from"]} to {t["to"]}'] = ok
            print(f'| {t["from"]} to {t["to"]} (limit {limit:.0f}) | | {t["latency_ms"]:.0f} {"pass" if ok else "FAIL"} |')
    if args.json:
        Path(args.json).write_text(json.dumps(dict(schema='downwell-census-parity/v1', classes=summary,
            stages={a: s for a, s in stages.items() if s}, parts=census.PARTS, handoffs=moves,
            checks=checks), indent=1) + '\n')


if __name__ == '__main__':
    main()
