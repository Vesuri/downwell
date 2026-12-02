#!/usr/bin/env python3
"""The installer's converter must write exactly the data the game was built for.

DownwellInstallData (tools/install-data) mirrors the Python generators' bank
tables in C. Run the host converter on data/ and require every file it writes
that the Amiga build also has under amiga/out to be byte-identical, and every
Downwell.* bank of the build to be among them. A generator change that misses
the converter (0.2: W1.31's 111 page, W1.35's 655/656) then stops the release
here instead of at the installed game's start.
"""
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CONVERTER = ROOT / 'build/install-data/DownwellInstallData'
BUILD = ROOT / 'amiga/out'
# Build products, the archive's own data (Downwell.fields, .columns) and the
# tables the converter does not write yet (test_release_installer's PENDING).
NOT_CONVERTED = {'Downwell.exe', 'Downwell.elf', 'Downwell.map', 'Downwell.s', 'Downwell.defines',
                 'Downwell.hunk-options', 'Downwell.fields', 'Downwell.columns', 'Downwell.tables'}


def main():
    with tempfile.TemporaryDirectory(prefix='converter-output-', dir=ROOT / 'tmp') as tmp:
        r = subprocess.run([str(CONVERTER), str(ROOT / 'data'), tmp], capture_output=True, text=True)
        if r.returncode:
            sys.exit('FAIL: the host converter failed:\n' + r.stdout[-2000:] + r.stderr[-2000:])
        written = {p.name: p for p in Path(tmp).iterdir()}
        compared, bad = 0, []
        for name, path in sorted(written.items()):
            built = BUILD / name
            if not built.exists():
                continue
            compared += 1
            if path.read_bytes() != built.read_bytes():
                bad.append(f'{name}: converter {path.stat().st_size} bytes, build {built.stat().st_size}')
        missing = sorted(p.name for p in BUILD.glob('Downwell.*')
                         if p.name not in written and p.name not in NOT_CONVERTED)
        if bad or missing:
            sys.exit('FAIL: the converter does not write the build\'s data:\n  '
                     + '\n  '.join(bad + [f'{n}: not written' for n in missing]))
        print(f'PASS: the converter writes the build\'s {compared} data files byte for byte')


if __name__ == '__main__':
    main()
