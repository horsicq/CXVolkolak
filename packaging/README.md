# Packaging

The portable ZIP contains the console, TUI and GUI along with the DIE database
and executable unpacking scripts. Extract the archive and keep `bin` and
`share/CXVolkolak` together.

On Windows, run `Windows\build_portable_windows.cmd x64` from this folder.
Visual Studio 2022 is required. The script accepts an optional second argument
for the build directory.

On macOS or Linux, run `sh build_portable_unix.sh`. Pass a build directory as
the first argument to override the default temporary path. A Linux GUI build
requires the GTK 3 development libraries used by xxwidgets.

Both scripts write packages into the build directory's `release` folder.

## GitHub Actions

The [build workflow](../.github/workflows/build.yml) builds, tests, and packages
Windows x64 on branch pushes and pull requests. A successful build of the
current default-branch commit updates the `Beta` prerelease. The ZIP includes
the console, GUI, TUI, DiE database, and debug scripts.

Update [the dependency commits](ci/dependencies.txt) when publishing a build
with newer library or database changes. CI fetches these revisions into fresh
sibling directories before configuring CMake.
The patches in `ci/patches` carry the five installer/SFX routes, their
signature corrections, and the Fish PE route until the pinned dependencies
include those changes.
