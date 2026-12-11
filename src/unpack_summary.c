/* Header readers for the unpack result dialog (see unpack_summary.h). They
 * read a few fixed fields with stdio and never trust a count further than the
 * file allows. */
#include "unpack_summary.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct reader {
    FILE *file;
    long long size;
} reader;

static int read_at(reader *r, long long offset, void *buffer, size_t bytes)
{
    if (offset < 0 || offset > r->size || (long long)bytes > r->size - offset) return 0;
    if (fseek(r->file, (long)offset, SEEK_SET) != 0) return 0;
    return fread(buffer, 1, bytes, r->file) == bytes;
}

static uint16_t u16(const unsigned char *p, int big)
{
    return big ? (uint16_t)(p[0] << 8 | p[1]) : (uint16_t)(p[1] << 8 | p[0]);
}

static uint32_t u32(const unsigned char *p, int big)
{
    return big ? (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]
               : (uint32_t)p[3] << 24 | (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0];
}

static uint64_t u64(const unsigned char *p, int big)
{
    return big ? (uint64_t)u32(p, 1) << 32 | u32(p + 4, 1) : (uint64_t)u32(p + 4, 0) << 32 | u32(p, 0);
}

static const char *macho_cpu(uint32_t cpu, uint32_t subtype)
{
    switch (cpu) {
    case 7: return "x86";
    case 0x01000007: return "x86-64";
    case 12: return "ARM";
    case 0x0100000c: return (subtype & 0xff) == 2 ? "ARM64e" : "ARM64";
    case 0x0200000c: return "ARM64_32";
    case 18: return "PowerPC";
    case 0x01000012: return "PowerPC64";
    default: return "unknown CPU";
    }
}

static const char *macho_slice_name(uint32_t cpu, uint32_t subtype)
{
    switch (cpu) {
    case 7: return "i386";
    case 0x01000007: return "x86_64";
    case 12: return "arm";
    case 0x0100000c: return (subtype & 0xff) == 2 ? "arm64e" : "arm64";
    case 0x0200000c: return "arm64_32";
    case 18: return "ppc";
    case 0x01000012: return "ppc64";
    default: return "unknown";
    }
}

/* One thin Mach-O at base. */
static int macho_read(reader *r, long long base, cxvolkolak_binary_info *info)
{
    unsigned char h[32], lc[80];
    if (!read_at(r, base, h, sizeof(h))) return 0;
    uint32_t magic = u32(h, 0);
    int big, wide;
    if (magic == 0xfeedfaceu || magic == 0xfeedfacfu) big = 0;
    else if (magic == 0xcefaedfeu || magic == 0xcffaedfeu) big = 1;
    else return 0;
    wide = magic == 0xfeedfacfu || magic == 0xcffaedfeu;
    uint32_t cpu = u32(h + 4, big), subtype = u32(h + 8, big), filetype = u32(h + 12, big), ncmds = u32(h + 16, big), flags = u32(h + 24, big);
    static const char *const types[] = {"object", "object", "executable", "fixed VM library", "core", "preload", "dylib", "dylinker", "bundle"};
    snprintf(info->format, sizeof(info->format), "Mach-O %s %s %s%s", wide ? "64-bit" : "32-bit", macho_cpu(cpu, subtype),
             filetype < sizeof(types) / sizeof(*types) ? types[filetype] : "file", flags & 0x200000u ? ", PIE" : "");
    long long offset = base + (wide ? 32 : 28);
    int chained = 0, rebase = 0, local = 0;
    for (uint32_t i = 0; i < ncmds && i < 4096; ++i) {
        if (!read_at(r, offset, lc, 8)) break;
        uint32_t cmd = u32(lc, big), size = u32(lc + 4, big);
        if (size < 8) break;
        if (cmd == 0x80000034u) chained = 1;
        else if ((cmd == 0x22u || cmd == 0x80000022u) && size >= 16 && read_at(r, offset, lc, 16) && u32(lc + 12, big)) rebase = 1;
        else if (cmd == 0x0bu && size >= 80 && read_at(r, offset, lc, 80) && u32(lc + 76, big)) local = 1;
        offset += size;
    }
    if (chained) snprintf(info->relocations, sizeof(info->relocations), "Yes (chained fixups)");
    else if (rebase) snprintf(info->relocations, sizeof(info->relocations), "Yes (rebase opcodes)");
    else if (local) snprintf(info->relocations, sizeof(info->relocations), "Yes (local relocations)");
    else snprintf(info->relocations, sizeof(info->relocations), "No");
    return 1;
}

static int fat_read(reader *r, cxvolkolak_binary_info *info)
{
    unsigned char h[8], a[32];
    if (!read_at(r, 0, h, 8)) return 0;
    uint32_t magic = u32(h, 1), count = u32(h + 4, 1);
    int wide = magic == 0xcafebabfu;
    /* A Java class file has the same magic and a large version number. */
    if ((magic != 0xcafebabeu && !wide) || !count || count > 64) return 0;
    char names[256] = "", answers[64][96];
    int same = 1;
    for (uint32_t i = 0; i < count; ++i) {
        if (!read_at(r, 8 + (long long)i * (wide ? 32 : 20), a, wide ? 32 : 20)) return 0;
        uint32_t cpu = u32(a, 1), subtype = u32(a + 4, 1);
        long long offset = wide ? (long long)u64(a + 8, 1) : u32(a + 8, 1);
        cxvolkolak_binary_info slice = {{0}, {0}};
        if (!macho_read(r, offset, &slice)) snprintf(slice.relocations, sizeof(slice.relocations), "Unknown");
        const char *name = macho_slice_name(cpu, subtype);
        size_t used = strlen(names);
        snprintf(names + used, sizeof(names) - used, "%s%s", i ? ", " : "", name);
        snprintf(answers[i], sizeof(answers[i]), "%s: %s", name, slice.relocations);
        if (i && strcmp(strchr(answers[i], ':'), strchr(answers[0], ':'))) same = 0;
    }
    snprintf(info->format, sizeof(info->format), "Mach-O universal: %s", names);
    if (same) snprintf(info->relocations, sizeof(info->relocations), "%s%s", strchr(answers[0], ':') + 2, count > 1 ? ", every slice" : "");
    else {
        info->relocations[0] = 0;
        for (uint32_t i = 0; i < count; ++i) {
            size_t used = strlen(info->relocations);
            snprintf(info->relocations + used, sizeof(info->relocations) - used, "%s%s", i ? "; " : "", answers[i]);
        }
    }
    return 1;
}

static int pe_read(reader *r, cxvolkolak_binary_info *info)
{
    unsigned char mz[64], pe[24], opt[2], dir[8];
    if (!read_at(r, 0, mz, sizeof(mz)) || mz[0] != 'M' || mz[1] != 'Z') return 0;
    long long header = u32(mz + 0x3c, 0);
    if (!read_at(r, header, pe, sizeof(pe)) || memcmp(pe, "PE\0\0", 4)) {
        snprintf(info->format, sizeof(info->format), "MS-DOS executable");
        snprintf(info->relocations, sizeof(info->relocations), u16(mz + 6, 0) ? "Yes (%u segment relocations)" : "No", u16(mz + 6, 0));
        return 1;
    }
    uint16_t machine = u16(pe + 4, 0), characteristics = u16(pe + 22, 0);
    if (!read_at(r, header + 24, opt, 2)) return 0;
    int plus = u16(opt, 0) == 0x20b;
    const char *cpu = machine == 0x14c ? "x86" : machine == 0x8664 ? "x86-64" : machine == 0xaa64 ? "ARM64" : machine == 0x1c0 || machine == 0x1c4 ? "ARM" : "other CPU";
    snprintf(info->format, sizeof(info->format), "%s %s %s", plus ? "PE32+" : "PE32", cpu, characteristics & 0x2000 ? "DLL" : "executable");
    long long count_at = header + 24 + (plus ? 108 : 92), dirs = header + 24 + (plus ? 112 : 96);
    unsigned char n[4];
    if (characteristics & 0x0001) snprintf(info->relocations, sizeof(info->relocations), "No (stripped)");
    else if (read_at(r, count_at, n, 4) && u32(n, 0) > 5 && read_at(r, dirs + 5 * 8, dir, 8) && u32(dir + 4, 0))
        snprintf(info->relocations, sizeof(info->relocations), "Yes (base relocations, %u bytes)", u32(dir + 4, 0));
    else snprintf(info->relocations, sizeof(info->relocations), "No");
    return 1;
}

static int elf_read(reader *r, cxvolkolak_binary_info *info)
{
    unsigned char e[64], s[64];
    if (!read_at(r, 0, e, 52) || memcmp(e, "\177ELF", 4)) return 0;
    int wide = e[4] == 2, big = e[5] == 2;
    if (wide && !read_at(r, 0, e, 64)) return 0;
    uint16_t type = u16(e + 16, big), machine = u16(e + 18, big);
    long long shoff = wide ? (long long)u64(e + 40, big) : u32(e + 32, big);
    uint16_t shentsize = u16(e + (wide ? 58 : 46), big), shnum = u16(e + (wide ? 60 : 48), big);
    const char *cpu = machine == 3 ? "x86" : machine == 62 ? "x86-64" : machine == 40 ? "ARM" : machine == 183 ? "ARM64" : machine == 8 ? "MIPS" : machine == 243 ? "RISC-V" : "other CPU";
    const char *kind = type == 1 ? "relocatable" : type == 2 ? "executable" : type == 3 ? "shared object" : type == 4 ? "core" : "file";
    snprintf(info->format, sizeof(info->format), "ELF %s %s %s", wide ? "64-bit" : "32-bit", cpu, kind);
    if (!shoff || !shnum || shentsize < (wide ? 64 : 40)) {
        snprintf(info->relocations, sizeof(info->relocations), "Unknown (no section headers)");
        return 1;
    }
    unsigned count = 0;
    for (uint16_t i = 0; i < shnum; ++i) {
        if (!read_at(r, shoff + (long long)i * shentsize, s, 8)) break;
        uint32_t sh_type = u32(s + 4, big);
        if (sh_type == 4 || sh_type == 9 || sh_type == 19) ++count;
    }
    if (count) snprintf(info->relocations, sizeof(info->relocations), "Yes (%u relocation section%s)", count, count == 1 ? "" : "s");
    else snprintf(info->relocations, sizeof(info->relocations), "No");
    return 1;
}

int cxvolkolak_binary_info_read(const char *path, cxvolkolak_binary_info *info)
{
    reader r = {0};
    int found = 0;
    if (!info) return 0;
    info->format[0] = 0;
    snprintf(info->relocations, sizeof(info->relocations), "Unknown");
    if (!path || !(r.file = fopen(path, "rb"))) return 0;
    if (fseek(r.file, 0, SEEK_END) == 0) r.size = ftell(r.file);
    found = fat_read(&r, info) || macho_read(&r, 0, info) || pe_read(&r, info) || elf_read(&r, info);
    if (!found) {
        info->format[0] = 0;
        snprintf(info->relocations, sizeof(info->relocations), "Unknown");
    }
    fclose(r.file);
    return found;
}

void cxvolkolak_size_text(long long bytes, char *text, size_t capacity)
{
    static const char *const units[] = {"KiB", "MiB", "GiB"};
    if (!text || !capacity) return;
    if (bytes < 1024) {
        snprintf(text, capacity, "%lld bytes", bytes);
        return;
    }
    double value = (double)bytes / 1024.0;
    size_t unit = 0;
    while (value >= 1024.0 && unit < 2) {
        value /= 1024.0;
        ++unit;
    }
    snprintf(text, capacity, "%.1f %s", value, units[unit]);
}

long long cxvolkolak_file_size(const char *path)
{
    FILE *file = path ? fopen(path, "rb") : NULL;
    long long size = -1;
    if (!file) return -1;
    if (fseek(file, 0, SEEK_END) == 0) size = ftell(file);
    fclose(file);
    return size;
}
