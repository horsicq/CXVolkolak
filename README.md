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
For example, `PE: UPX (4.22) [NRV]` selects `PE/packer_UPX_win.ds`.
The catalog includes UPX for PE, ELF, COM, and DOS MZ, other Windows and DOS
packer families, and DOS Squeeze It. Other detections are shown as scan results and
return status 3 when unpacking is requested.

`--db` and `--scripts` override the default bundled or source directories.
The default emulator run has a guest instruction limit. `--debug-emul`
uses the xxdebug emulator adapter and its own execution limits for packers.
DOS self-extractors use the direct adapter for guest keyboard input.

## Build and package

For a standalone build, place `cdisasm`, `xxfclib`, `xxbyte`, `xxemul`,
`xxdebug`, `xxdebugscript`, and `Detect-It-Easy` beside the CXVolkolak
checkout. The GUI and TUI also use `xxwidgets`. CMake accepts explicit
checkout paths through the `CXVOLKOLAK_*_SOURCE_DIR` options and
`CXVOLKOLAK_DIE_DB`.

```text
F:\owncloud_build\CXVolkolak\build.bat
```

The thin project keeps build files outside the source checkout. The build
produces `CXVolkolak`, `CXVolkolakGUI`, and `CXVolkolakTUI`. Each frontend
can be enabled or disabled with its `CXVOLKOLAK_BUILD_*` CMake option.

See [packaging](packaging/README.md) for portable builds.
