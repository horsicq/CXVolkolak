/* What the unpack result dialog says about a file, read from its headers
 * alone: the format line and whether it keeps relocations. */
#ifndef CXVOLKOLAK_UNPACK_SUMMARY_H
#define CXVOLKOLAK_UNPACK_SUMMARY_H

#include <stddef.h>

typedef struct cxvolkolak_binary_info {
    /* "Mach-O 64-bit ARM64 executable, PIE", "PE32+ x86-64 executable",
     * "ELF 64-bit x86-64 shared object", "Mach-O universal: arm64, arm64e";
     * "" when the format is not one of these. */
    char format[128];
    /* "Yes (chained fixups)", "Yes (base relocations)", "Yes (3 REL/RELA
     * sections)", "No", "No (stripped)", "Unknown"; for a universal binary
     * one answer when every slice agrees, else "arm64: …; x86_64: …". */
    char relocations[160];
} cxvolkolak_binary_info;

/* Fills info for path. Returns 1 when the format was recognised. */
int cxvolkolak_binary_info_read(const char *path, cxvolkolak_binary_info *info);

/* "512 bytes", else one decimal in KiB, MiB or GiB: "65.7 KiB". */
void cxvolkolak_size_text(long long bytes, char *text, size_t capacity);

/* The size of a regular file in bytes, or -1. */
long long cxvolkolak_file_size(const char *path);

#endif
