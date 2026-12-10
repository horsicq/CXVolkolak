# CXVolkolak

CXVolkolak scans a local executable with Detect It Easy, selects a matching
debug script, and runs it in xxemul. A scan can also show the detection and
selected script without launching the guest.

## Run

```text
CXVolkolak --scan packed.exe
CXVolkolak --output-dir recovered packed.exe
CXVolkolak --debug-emul packed.exe
CXVolkolakGUI
CXVolkolakTUI
```

In the GUI or TUI, enter the input file path, optionally choose a new output
directory, then select **Scan** or **Unpack**. The GUI also has a file picker.
The output directory defaults to `FILE.unpacked`. Its parent must exist, and
each unpack uses a new directory. A failed unpack can leave partial files there.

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
Pass `--tier all --audit-only` to `tests/private_corpus.py` to list the
remaining fixture gaps across both tiers. The samples and reports stay local.
