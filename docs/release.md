# Release

The Amiga release ships no game data. The player installs it from their own
Windows Steam copy of Downwell (1.0.5) with `DownwellInstallData`
(`tools/install-data`), which the Installer script runs. The pipeline follows
X-Wing's (`docs/release.md` there) and Wing Commander 2's, on AmigaXDev's
`amigaxdev.release`.

- **Version:**
  - `VERSION` holds `0.5`.
  - The literal version and date 16.12.2026 appear in `release/Install`'s
    `$VER`, in the converter's `$VER` (`tools/install-data/install_config.h`)
    and in the ReadMe's History. The converter reuses `src/core` code, so
    its program changes with most releases even when its output does not. `tools/package_release.py` stamps the
    archive with that DOS date, and `tools/check_release.py` asserts them.
- **Program:** the stripped shipping build (`make -C amiga clean`, then
  `STRIP=1`): no verify, probe, profile or reference code.
- **Package:** `make package-release` builds the program and remakes the
  converter, then `tools/package_release.py` writes
  `build/release/Downwell-<VERSION>.lha` from an explicit allowlist under
  `Downwell Install/` with its drawer icon: `Downwell`, its tool icon template
  `Downwell.inf`, `DownwellInstallData`, `Install`, `Install.info`, `ReadMe`,
  `ReadMe.info`, the converter's three licences, and `Downwell.fields` and
  `Downwell.columns` (our own computation). It refuses any member named like
  an installed data file and any member whose SHA-256 is one of the player's
  files or of a file derived from them.
- **Converter:** before packaging, `tools/check-converter-output.py` runs the
  host converter on `data/` and requires every data file it writes to equal
  the build's own in `amiga/out`. The converter mirrors the Python
  generators' bank tables (`tools/install-data/art_tables.h`, `art.c`), so a
  bank change must reach it too.
- **Audit:** `tools/check_release.py` decodes every member with Lhasa, checks
  the CRCs, the exact member set and identity with the build outputs, the
  HUNK and icon magics, the version strings and the ReadMe's sections, and
  scans every member for any 64-byte block, forward or byte-reversed, of the
  player's files (`tools/check-original-bytes.py`).
- **Installer:** `make test-installer` runs `release/Install` in Installer 43
  on the emulated A1200 with 4 MB Fast, in every mode (fresh, keep, replace,
  incomplete, remove, wrong), and starts the installed game from its icon
  and from a Shell (`tools/test_release_installer.py`; `--archive` takes the
  members from a built archive).
- **Make:**
  - `make release` refuses a tree with uncommitted changes. It runs
    `package-release`, copies the archive to `dist/`, audits it there and
    writes its `.sha256`. It refuses to replace an archive in `dist/`.
  - `make publish` remakes the build outputs at HEAD, requires the archive in
    `dist/` to equal them, audits it and checks the `.sha256`.

## Publishing

`make publish` runs `tools/publish_release.py` (from X-Wing's).

- **Dry run:** without `PUBLISH=1` it prints the tag, title, files and notes.
- **Publishing:** with `PUBLISH=1` it also checks the GitHub account (Vesuri)
  and that HEAD is on `main` on GitHub. It pushes a lightweight tag, the
  version, on HEAD, and creates the GitHub release
  `Downwell <version> (dd.mm.yyyy)`, marked latest.
- **Notes:** the scope of the slice, followed by the version's ReadMe history items.
- **Assets:** it uploads the archive and its `.sha256`, then downloads the
  archive again to compare.

## 0.1

The world 1 slice, levels 1-1 to 1-3 with sound effects and no music, partly
optimized for the A1200 with 4 MB Fast. Its purpose is to announce the
project. Gate: `make release` (package and audit) and `make test-installer`
(every mode, both starts) on this build.

Built by `make release` from `7c086dbc` on 26.11.2026. It replaced the first
0.1 archive, built from `2d285dff` (709,639 bytes, SHA-256 `c08cc30d…5a07cdb2`),
whose ReadMe still gave AGA and an older speed note; the program and the
converter are unchanged. `make test-installer` passed every mode and both
starts on the first archive:

| Artifact | SHA-256 |
|---|---|
| `Downwell-0.1.lha`, 709,645 bytes | `958d57e7eac6cc052ff90384cf19204b9e3bce2bb0d5883a822aed4b3dbf0a35` |
| `Downwell` (exe) | `f3743aa5ed5ba6d8e3b598e03273d1ec6e73ebdf2b5d7cef415328336284685a` |
| `DownwellInstallData` | `a5b48787f8b781a5cb59ad7f20f6b939579574974d01144bcd1221776d79d9dd` |

## 0.2

World 1 feature complete on the Amiga (docs/open-work.md W1), still with
sound effects and no music. Gate: `make release` (now with the converter's
output check) and `make test-installer` (every mode, both starts; no file
supplied from the build).

Built by `make release` from `2cd8b31b` on 02.12.2026. Two archives were
built before it and never published: the installed game refused to start,
because the converter had missed the 0.2 bank changes and, since W3.20,
never wrote `Downwell.tables`. The installer test had hidden the second by
starting the installed game with the build's tables.

| Artifact | SHA-256 |
|---|---|
| `Downwell-0.2.lha`, 670,559 bytes | `fecf28d7095be895897c710db1ca72b9004edadd1ccfe90ff1f226b13bcc087d` |
| `Downwell` (exe) | `066459fed89d463c68debffea4e2cacddfcb7d1ca7a1301fe3c7735c504e662c` |
| `DownwellInstallData` | `e7cedb4ce8fd30aa5b933c3f3c0d945a2696724de6ae5dd0aa445552b303ee1b` |

## 0.3

World 1 with the fixes reported after 0.2: the faster pause menu, the HUD
and garden fade-ins without flicker, the HUD kept through the well jump and
style select, and a faster side-room exit (W1.37–W1.41). The converted data
is 0.2's; the converter's program changed (it links `src/core`), so its
`$VER` moved to 0.3. Gate: `make release` and `make test-installer` (every
mode, both starts).

Built by `make release` from `5c985d95` on 02.12.2026. A first 0.3 archive
(SHA-256 `635a6d3c…edfbc77bb6`), built from `e7cd8c77`, was never published:
its converter still said 0.2.

| Artifact | SHA-256 |
|---|---|
| `Downwell-0.3.lha`, 675,247 bytes | `05f2f265e323a51b0b45b136eb1cdcd7243645312e2316c736573a395bff0237` |
| `Downwell` (exe) | `16cbe631d6e6321c29947882665dde3fa3a7e7457d580009daea7aff7005601b` |
| `DownwellInstallData` | `ccdf84784e7279ba655eabcd2304a8eeeb98ffda5fb5c5f17a04d12589d9449f` |

## 0.4

The complete world 1 slice: every world 1 feature (W1 closed 3.12.2026),
the W3 performance work (faster level handoffs, laser, Laser Sight,
gem-high bar, effects and ammo gauge), the HUD kept through the clear and
upgrade screens, and the last W1 effects. The converter no longer reads
`Downwell.exe` (no STRG section, 21 table sections), so the converted
data changed: updating from 0.3 needs Replace. Gate: `make release` and
`make test-installer` on the archive (`--archive`, every mode, both
starts).

Built by `make release` from `69bcaae2` on 04.12.2026, dated 03.12.2026.
A first 0.4 archive (SHA-256 `e5770a9c…86dcc9d`), built from `34b885c2`,
was never published: its ReadMe still called the release an early alpha.

| Artifact | SHA-256 |
|---|---|
| `Downwell-0.4.lha`, 686,496 bytes | `a49e18a124bf1717be235720c5bc0da793715f9378b131d21a26fb74a474d55c` |
| `Downwell` (exe) | `b5d1c8b8efec01c59a4d033802d313de374b019b5be916554918ebd2e9094387` |
| `DownwellInstallData` | `34e0f495f25bcf30ee261c182478be3946e4c8c53dcbe524f139792d76bf971a` |

## 0.5

The Caverns and Catacombs vertical slice (1-1 through 2-3) ends at the
Aquifer screen after the final upgrade. Both normal and hard routes
reached that screen on the emulated PAL A1200 with 4 MB Fast RAM. The
packaged executable matches the stripped C3 shipping build. The 25
converted files include the new Catacombs banks and expanded sound bank.
Upgrading from 0.4 regenerates them and preserves `save.ini`.

Built on 16.12.2026 with the release helper from AmigaXDev `9b37105`.

| Artifact | SHA-256 |
|---|---|
| `Downwell-0.5.lha`, 721,310 bytes | `0b8bb2e120175ae030ac13251d91aa4aebe160272e9d63c0f4871d36f13f1221` |
| `Downwell` (exe) | `6771102bac54f044b8b3d3aaa32542f2d28329b2b852dfe490aa9b13129e6380` |
| `DownwellInstallData` | `4e187e5a0e699829b0fced9b588097eb328ecde61f3705b67a7db612b9c03e59` |
