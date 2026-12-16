# CXVolkolak

CXVolkolak scans a local executable with Detect It Easy, selects a matching
debug script, and runs it in xxemul. A scan can also show the detection and
selected script without launching the guest.

## Run

```text
CXVolkolak --scan packed.exe
CXVolkolak --output-dir recovered packed.exe
CXVolkolak --debug-emul packed.exe
CXVolkolak --script MACH/packer_UPX_macos.ds packed.macho
CXVolkolak --list-file-types packed.macho
CXVolkolak --scan --file-type Binary packed.macho
CXVolkolakGUI
CXVolkolakTUI
```

The GUI and TUI main window follows Detect It Easy's layout:

- a **File name** bar at the top, with a browse button (a file picker in the
  GUI) and, as in Detect It Easy, a **Recent files** button on its left. It
  lists the last 16 files opened or scanned, most recent first, and ends with
  *Clear recent files*; it is greyed out while the list is empty. The list is
  kept in the user's settings (key `RecentFiles`); set `CXVOLKOLAK_SETTINGS`
  to an INI file path to use that file instead;
- the scan result view: Detect It Easy's **File type** list, the Endianness,
  Mode, Architecture and Type boxes, the
  result tree, and under it DIE's Flags and Database selectors, **Log**, **>**,
  the elapsed time and a tall **Scan** button;
- a column on the right with **Unpack** and the **Advanced** checkbox at the
  top and **Options**, **About** and **Exit** at the bottom;
- a status line. The keyboard shortcuts are in the buttons' tooltips: Ctrl+R
  scan, Ctrl+U unpack, Ctrl+O options, F1 about, Ctrl+Q exit.

Enter or browse to the input file, then select **Scan** or **Unpack**.
**Unpack** writes to `FILE.unpacked`; each unpack uses a new directory, and a
failed unpack can leave partial files there.

**Advanced** replaces the result view with the script panel:

- **Output directory**, with a folder picker. It is shown only here; empty
  means `FILE.unpacked`. Its parent must exist.
- **Script**: every script in the folder for the input's format (`MACH`, `PE`,
  `ELF`, `MSDOS`, `NE`, `OS2`, `COM` or `Amiga`). The file is scanned in the
  background, and DIE's choice is marked *(detected)* and selected. Under the
  list is the chosen script's description.
- **Settings**: the chosen script's options (`getDefaultOptions()`), with Name,
  Value and Default columns. Select a row, edit its value under the table as
  written in the script (quotes included for text), and press **Set** or
  Return; a changed setting is marked with `*`. **Default** sets every setting
  back to its default.

**Unpack** then runs the chosen script with the changed settings (after any
Options > Unpack script options). An `OUTFILE` setting also names the output
file, so `OUTFILE="custom.macho"` writes `custom.macho`; for a universal
binary, the rebuilt file is still `unpacked.macho`. The CLI's `--script NAME`
does the same as choosing a script.

After a successful unpack, a modal **Unpack complete** dialog shows:
*NAME has been unpacked*, then File, Size (before → after, and how many times
larger), Detected, Unpacker used (the script and the emulator), Format,
Relocs (for Mach-O: chained fixups, rebase opcodes or local relocations; for
PE: the relocation directory; for ELF: relocation sections), Time and Output.
**Copy** copies these lines; **OK**, Return or Escape closes it.

**File type** works as in Detect It Easy 4.0: as soon as the file name is
set it lists every type DIE detects in the file, from generic to specific
(Binary first, then executables, then archives), with the last, DIE's own
choice, selected (for example Binary, Mach-O64). Choosing one scans the file
again as that type; Unpack also uses it. For a universal binary the choice
applies to the whole file, and each slice is still detected on its own. On
the command line, `--list-file-types` prints the list in the same order and
`--file-type TYPE` scans as TYPE.

Scan results use Detect It Easy's result view: a coloured tree with the file
format at the root and `Type: Name (Version) [Info]` rows under it. For a universal binary, each slice's tree is
marked with its architecture. **>** opens the tree as text, and **Log** shows
the full message log (script output, the output paths and any errors).

**Options** (Ctrl+O) opens the common xxwidgets options dialog with three pages:

- **Scan**: DIE's flags (deep, heuristic, verbose, aggressive, hide unknown,
  format) and the custom database, which loads the `db_custom` folder next to
  the database folder. These are the same settings as the selectors under the
  result view.
- **Unpack**: the xxdebug emulator adapter (`--debug-emul`) and script options.
- **Appearance**: the interface **Language**, as in Detect It Easy: System
  (the default: the first of the system's preferred languages that has a
  catalog, else English), English, or one of Detect It Easy's 23 languages,
  each listed under its own name. A new language applies after a restart.
- **Fonts**: the application fonts.

The language is saved in the settings (key `Language`), with Recent files; the
other options last for the session only.

The interface translations are gettext catalogs in `translations/`
(`cxvolkolak_<code>.po`, installed next to the database). They cover
CXVolkolak's own captions and xxwidgets' (dialogs, the scan panel). To run once
in another language, start the GUI or TUI with `--translation FILE.po` or set
`CXVOLKOLAK_TRANSLATION`; a catalog that cannot be read stops the program with
an error. `python3 translations/update_translations.py --dicts DICTS` collects
the strings into `translations/cxvolkolak.pot` and updates every catalog. It
keeps the translations already there and fills the missing ones from the
[XTranslation](https://github.com/horsicq/XTranslation) dictionaries that
Detect It Easy uses (`DICTS` is their `dicts` folder), only where the printf
conversions match. A string with no translation shows in English.

**About** (F1) opens a modal About dialog laid out as Detect It Easy's: its
picture on the left (`src/images/about.png`, a plain green placeholder for now,
embedded at build time) and three
tabs. **Info** has the Follow me buttons (GitHub, X, YouTube), the name and
version, the copyright, Bugreports, Website, Donate and Source code (links
open; other values are copied), and the build date. **Libraries** lists each
library with its version (`CXVolkolak --version` shows the same). **Social
Media** has Telegram and Discord. On Windows xxwidgets uses its native
Detect It Easy layout; on macOS and Linux it builds the same tabs from
standard controls; the terminal shows the content as a text list.

An unpack that runs longer than a second shows a modal progress dialog. It
shows the overall step (for a universal binary, the slice being unpacked) and
the guest instructions emulated so far, updated about every 200 ms. **Cancel**,
Escape or closing the dialog stops the unpack within about 200 ms, removes the
output directory that run created (for a universal binary, every slice) and
shows *Unpack cancelled.* A cancelled run returns status 4.

The route catalog is in
[`xxdebugscript_die.c`](https://github.com/horsicq/xxdebugscript/blob/master/src/xxdebugscript_die.c).
The ownCloud checkout also has a [local route catalog](../_mylibs/xxdebugscript/src/xxdebugscript_die.c).
For example, `PE: UPX (4.22) [NRV]` selects `PE/packer_UPX_win.ds`.
The catalog includes UPX for PE, ELF, COM, DOS MZ, and macOS ARM64 Mach-O,
other Windows and DOS packer families, and DOS Squeeze It. Other detections are shown as scan results and
return status 3 when unpacking is requested. When a matching script requires
a separate Windows or Win16 emulator, CXVolkolak reports the emulator command
and returns status 3 for the unpack request.

A Mach-O universal (fat) binary is unpacked one slice at a time. Each slice is
written to `FILE.unpacked/ARCH.macho` and scanned and unpacked like a thin file,
with its output in `ARCH.macho.unpacked/`. `FILE.unpacked/unpacked.macho` is
the universal binary rebuilt with the same architecture order and alignment,
with each unpacked slice replacing its packed one; other slices are copied
unchanged. `--scan` lists each slice's detections, prefixed with its
architecture. When no slice has an unpacking route, an unpack request returns
status 3 and leaves no output.

For the identified Win16 Microsoft Internet Explorer Setup and Microsoft Setup
for Windows loaders, CXVolkolak checks for `install.bin` and `_MSSETUP._Q_`,
respectively, beside the selected input. Names are matched case-insensitively.
An absent file, or an input directory that cannot be inspected, is reported on
stderr in the console and in a message box in the GUI; the TUI shows it in the
results. Scan still returns 0, while unpack returns 3 for an absent file and 1
when the directory cannot be inspected. These checks cover only these known
loaders; the presence of the named file does not establish that the package is
complete or that an unpacking script is available.

`--db` and `--scripts` override the default bundled or source directories.
`--script-options` passes semicolon-separated `NAME=value` overrides to the
selected script. For a troglodyte9 file whose original `DYNAMIC_BASE` flag is
known to be clear, pass `--script-options DYNAMIC_BASE=false`.
The default emulator run has a guest instruction limit. `--debug-emul`
uses the xxdebug emulator adapter and its own execution limits for packers.
DOS self-extractors use the direct adapter for guest keyboard input. They run
in the output directory with any argument specified by the route.

## Build and package

Clone the project, prepare the pinned dependencies in `dep/`, and build:

```sh
git clone https://github.com/horsicq/CXVolkolak.git
cd CXVolkolak
bash packaging/ci/checkout-dependencies.sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

On Windows, run the dependency command in Git Bash. On Linux, the GUI needs
GTK 3 development libraries. Use `-DCXVOLKOLAK_BUILD_GUI=OFF` for a build without
the desktop frontend. See [packaging](packaging/README.md) for portable ZIPs.

The ownCloud source tree uses the adjacent `_mylibs` folder. Set
`CXVOLKOLAK_*_SOURCE_DIR` and `CXVOLKOLAK_DIE_DB` to override dependency paths.
For this ownCloud checkout on Windows, `F:\owncloud_build\CXVolkolak\build.bat`
builds outside the source tree. Use `CXVOLKOLAK_BUILD_CONSOLE`,
`CXVOLKOLAK_BUILD_GUI`, and `CXVOLKOLAK_BUILD_TUI` to select the frontends.

## Smoke tests

Configure with `-DBUILD_TESTING=ON` and run `ctest`. `CXVolkolak.MachOUpxUnpack`
(label `smoke`) unpacks the UPX 5.3.1 ARM64 Mach-O fixtures in
`tests/fixtures/macho` (NRV and LZMA, plus a universal binary with packed
arm64 and arm64e slices) with xxemul and with `--debug-emul`. Each rebuilt file,
or each slice of the rebuilt universal binary, must match the executable that
UPX packed byte for byte.
`tests/fixtures/macho/make_fixtures.sh` regenerates the fixtures on an Apple
Silicon Mac with UPX installed. UPX 5.3.1 cannot write a universal binary
(its output is the fat header only), so the script packs each slice and joins
them with `lipo`.

## Private corpus tests

Set `CXVOLKOLAK_PRIVATE_SAMPLES` to the local `xxfclib_samples` directory when
configuring with `BUILD_TESTING=ON`. The optional `CXVOLKOLAK_PRIVATE_WIN32` and
`CXVOLKOLAK_PRIVATE_WIN16` settings point to the console emulators for
installer scripts that need them.

Run `ctest -R CXVolkolak.PrivateCorpus --output-on-failure` to test applications
matched through DiE. The local `volkolak-private-fixtures.json` manifest can
pin a script, an application and exact output hashes.

If the samples directory also contains `volkolak-unpackme-fixtures.json`,
CMake adds `CXVolkolak.PrivateFixtures`. This test replays UnPackMe challenges
and self-made binaries in disposable emulator directories. Its separate
report records the fixture provenance, the DiE route and the unpack result.
Pass `--tier all --audit-only` to `private_tests/private_corpus.py` to list the
remaining fixture gaps across both tiers. The samples and reports stay local.

With `CXVOLKOLAK_PRIVATE_SAMPLES` set, CMake also adds
`CXVolkolak.PrivateGUIMachOUpx` (labels `private`, `gui` and `macho`). It runs
the Mach-O UPX smoke checks through the native window, using the committed
`tests/fixtures/macho` files. It uses `CXVolkolakGUISmoke`, a test-only build of
the GUI with a driver compiled into `src/ui.c` (`CXVOLKOLAK_UI_SMOKE`); the
shipped `CXVolkolakGUI` doesn't include it. For
each case the driver:

- types the input path (and gives the run its own output directory);
- clicks Scan or Unpack (for `advanced`, ticks Advanced first);
- waits for the job, which for Unpack runs inside the progress dialog;
- writes the status label, the detection count, the file information row,
  the result tree, the unpack result dialog's text and the message log to a
  report.

The result dialog closes itself after a few polls in this build.

`private_tests/private_gui_macho_upx.cmake` then checks the report and the unpacked
files: a scan, NRV and LZMA unpacks, the universal binary, a cancel during
emulation (status 4, no output directory left), and a file that isn't
packed. For each unpack it checks the result dialog's title and rows (Size,
Detected, Unpacker used, Format, Relocs, Time, Output). The `advanced` case
checks the script panel: the Mach-O script list with DIE's choice marked, its
description and settings; that **Default** clears a changed setting; and that
`OUTFILE="custom.macho"` set through the edit row and **Set** produces
`custom.macho`, identical to the original. The test opens real windows, so it needs a desktop session; skip it
elsewhere with `ctest -LE gui`, or run only this test with
`ctest -R CXVolkolak.PrivateGUIMachOUpx`. To run one session by hand:

    CXVolkolakGUISmoke scan|unpack|unpack-cancel|about|advanced|filetype INPUT OUTPUT_DIR REPORT [FLAGS]

FLAGS sets DIE's scan flags on the Flags selector before Scan (1 deep, 2
heuristic, 4 verbose, 8 aggressive, 16 hide unknown, 32 format).

Two more private GUI tests use the same driver:

- `CXVolkolak.PrivateGUIAbout` (`private_tests/private_gui_about.cmake`)
  clicks About. While the dialog is open, a poll callback
  (`xxwidgets_about_dialog_set_poll`) records its title, program name,
  version and item count, checks that a second About is refused and that the
  main window's loop doesn't run, then closes it.
- `CXVolkolak.PrivateGUIScanView` (`private_tests/private_gui_scan_view.cmake`)
  checks the scan result widget: every tree node's parent, text and DIE colour
  for its detection type, the detection count, the file information row, the
  elapsed time and the **>** report. Cases: a thin arm64 file with DIE's
  default flags and with no flags, the universal binary (a root per slice),
  and unknown data with and without *Hide unknown*. Two File type cases
  (`CXVolkolakGUISmoke filetype`) check that the path alone fills the list
  (Binary, Mach-O64 or Mach-O FAT) with DIE's choice selected, choose Binary,
  and check that the second scan used it.

More GUI scenarios live in `private_tests/gui_smoke_scenarios.c`. When that
file exists, CMake compiles it into `CXVolkolakGUISmoke`
(`CXVOLKOLAK_UI_SMOKE_SCENARIOS`) and adds a test for each
`private_tests/private_gui_<scenario>.cmake` it finds:
`CXVolkolak.PrivateGUILayout`, `PrivateGUIErrors`, `PrivateGUIKeys`,
`PrivateGUIOptions`, `PrivateGUILog`, `PrivateGUIRecent` and `PrivateGUILanguage`
(the Language setting across restarts, System, `--translation`, and the window's
layout in every catalog). They press the real controls with
xxwidgets' inspection API (`xxwidgets_widget_click`, `xxwidgets_widget_select`,
`xxwidgets_widget_child`) and drive the modal dialogs through
`xxwidgets_app_set_modal_poll`. Without the file the smoke build has only the
actions above. `CXVolkolak.PrivateTranslations` (`private_tests/private_translations.py`)
checks the catalogs: the template matches the sources, every catalog has its
strings once, its Language header and the same printf conversions.

The private build also has `CXVolkolakProgressDemo`
(`private_tests/xxwidgets_progress_demo.c`), a small demo of the xxwidgets
modal progress dialog. It shows the pattern the Unpack button uses: a worker
reports through its own `xx_pd_struct`, an `xx_pd` observer copies each update
into a shared snapshot under a mutex and returns the stop request, and the
dialog shows the snapshot and turns Cancel into that request. **Simulated job**
runs a made-up three-stage job; with a FILE argument, **Unpack file** unpacks
it for real. It isn't installed.

    CXVolkolakProgressDemo [--tui] [--auto] [--cancel-after MS] [FILE]

`--auto` runs the job at once (the unpack when FILE is given) and quits, with
exit status 0, or 4 when cancelled. `--cancel-after` presses the stop after MS
milliseconds. The demo prints the outcome and the measured intervals between
emulator polls.
