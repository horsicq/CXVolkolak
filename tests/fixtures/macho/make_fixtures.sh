#!/bin/sh
# Regenerate the UPX Mach-O smoke-test fixtures on an Apple Silicon Mac.
# Needs clang, lipo and UPX 5.x (brew install upx). The fixtures are committed so
# that the test does not depend on either tool.
set -eu
cd "$(dirname "$0")"
clang -O1 -arch arm64 -o hello_arm64 hello_macho.c
for method in nrv lzma; do
    rm -f "hello_arm64_upx_$method"
    flag=""
    [ "$method" = lzma ] && flag="--lzma"
    upx -qq -9 $flag --force-macos -o "hello_arm64_upx_$method" hello_arm64
done
# Universal binary: packed arm64 + packed arm64e. UPX 5.x writes a broken fat
# file (header only) when asked to pack one, so pack the slices separately.
clang -O1 -arch arm64e -o hello_arm64e hello_macho.c
rm -f hello_arm64e_upx_nrv hello_fat_upx_nrv
upx -qq -9 --force-macos -o hello_arm64e_upx_nrv hello_arm64e
lipo -create hello_arm64_upx_nrv hello_arm64e_upx_nrv -output hello_fat_upx_nrv
rm -f hello_arm64e_upx_nrv
upx --version | head -n 1
