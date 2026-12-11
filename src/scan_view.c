/* Copyright (c) 2026 hors<horsicq@gmail.com>. SPDX-License-Identifier: MIT
 * DIE's result tree and file information row. The tree is cdie's
 * src/gui/gui_result_tree.c; the row follows the engine-row part of cdie's
 * gui_backend_file_facts. Presentation only: the engine's scan identities
 * and record ordering are kept. */
#include "scan_view.h"

#include <xxfclib/buf/xx_buf.h>
#include <xxfclib/formats/executable/elf/xx_elf.h>
#include <xxfclib/formats/executable/macho/xx_macho.h>
#include <xxfclib/formats/executable/pe/xx_pe.h>
#include <xxfclib/formats/xx_format.h>
#undef fileType
#include <xxfclib/io/xx_io.h>
#include <xxfclib/rt/xx_rt.h>
#include <xxfclib/scan/xx_scan.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const char zip_layout_warning[] = " [ZIP not aligned (overlapping member data)]";

typedef struct result_group {
    const xx_scan_record *record;
    size_t node;
    int emitted;
} result_group;

static int same_group(const xx_scan_record *a, const xx_scan_record *b)
{
    return a->scan_id == b->scan_id && a->parent_id == b->parent_id && a->scan_part == b->scan_part && a->file_type == b->file_type && a->offset == b->offset &&
           a->size == b->size &&
           (a->scan_part != XX_SCAN_PART_ARCHIVE ||
            (a->archive_offset == b->archive_offset && a->archive_size == b->archive_size && a->archive_compressed == b->archive_compressed &&
             !strcmp(a->archive_member ? a->archive_member : "", b->archive_member ? b->archive_member : "")));
}
static int emit_record(const xx_scan_record *record, size_t parent, cxvolkolak_tree_fn callback, void *user)
{
    xx_buf_t text;
    char *type = xx_scan_translate_type(record->type ? record->type : "");
    char *label;
    int ok;
    if (!type) return 0;
    xx_buf_init(&text);
    if (record->is_heuristic) xx_buf_append_str(&text, "(Heur) ");
    else if (record->is_aggressive_heuristic) xx_buf_append_str(&text, "(A-Heur) ");
    xx_buf_append_str(&text, type);
    xx_buf_append_str(&text, ": ");
    xx_buf_append_str(&text, record->name ? record->name : "Unknown");
    if (record->version && record->version[0]) xx_buf_appendf(&text, " (%s)", record->version);
    if (record->info && record->info[0]) xx_buf_appendf(&text, " [%s]", record->info);
    label = xx_buf_detach(&text, NULL);
    ok = label && callback(parent, label, type, user);
    xx_rt_free(label);
    xx_rt_free(type);
    return ok;
}

int cxvolkolak_result_tree(const xx_scan_result *result, int hide_unknown, cxvolkolak_tree_fn callback, void *user)
{
    result_group *groups;
    size_t group_count = 0, emitted = 0, next_node = 1, i, j;
    int has_overlay = 0, multiple_formats = 0, ok = 0;
    const xx_scan_record *first_input = NULL;
    const char *root_label;
    char flagged_root[128];
    if (!result || result->nCount < 0 || (!result->pRecords && result->nCount) || !callback) return 0;
    groups = xx_rt_calloc((size_t)result->nCount + 1, sizeof(*groups));
    if (!groups) return 0;
    root_label = xx_scan_file_type_name(result->file_type);
    if (result->zip_not_aligned) {
        xx_rt_snprintf(flagged_root, sizeof(flagged_root), "%s%s", root_label, zip_layout_warning);
        root_label = flagged_root;
    }
    if (!callback(SIZE_MAX, root_label, "", user)) goto done;
    for (i = 0; i < (size_t)result->nCount; ++i) {
        const xx_scan_record *record = &result->pRecords[i];
        if (!record->parent_id && record->scan_part == XX_SCAN_PART_INPUT) {
            if (!first_input) first_input = record;
            else if (record->file_type != first_input->file_type) multiple_formats = 1;
        }
        for (j = 0; j < group_count; ++j)
            if (same_group(record, groups[j].record)) break;
        if (j == group_count) {
            groups[group_count++].record = record;
        }
        if (record->parent_id && (record->scan_part == XX_SCAN_PART_OVERLAY || record->scan_part == XX_SCAN_PART_INPUT)) has_overlay = 1;
    }
    while (emitted < group_count) {
        size_t before = emitted;
        for (i = 0; i < group_count; ++i) {
            const xx_scan_record *record = groups[i].record;
            size_t parent = 0;
            int waiting = 0;
            if (groups[i].emitted) continue;
            if (record->parent_id) {
                size_t matches = 0;
                for (j = 0; j < group_count; ++j) {
                    if (groups[j].record->scan_id == record->parent_id) {
                        ++matches;
                        if (!groups[j].emitted) waiting = 1;
                        else parent = groups[j].node;
                    }
                }
                /* Parent-format passes share a scan identity. Their children
                 * belong to the containing input, not an arbitrary pass. */
                if (matches > 1) parent = 0;
            }
            if (waiting) continue;
            groups[i].node = 0;
            if (record->parent_id || record->offset || multiple_formats) {
                xx_buf_t text;
                char *label;
                const char *format = record->file_type == XX_FILE_TYPE_BINARY ? "Binary" : xx_format_file_type_to_string(record->file_type);
                xx_buf_init(&text);
                if (record->scan_part == XX_SCAN_PART_ARCHIVE) {
                    xx_buf_appendf(&text, "Archive member: %s: %s [Packed offset = 0x%llx, Packed size = 0x%llx, %s offset = 0x%llx, Size = 0x%llx]",
                                   record->archive_member ? record->archive_member : "", format, (unsigned long long)record->archive_offset,
                                   (unsigned long long)record->archive_size, record->archive_compressed ? "Member" : "Input", (unsigned long long)record->offset,
                                   (unsigned long long)record->size);
                } else if (!record->parent_id && record->scan_part == XX_SCAN_PART_INPUT) {
                    xx_buf_appendf(&text, "Format: %s", format);
                } else {
                    xx_buf_appendf(&text, "%s: %s [Offset = 0x%08llx,Size = 0x%llx]", record->scan_part == XX_SCAN_PART_RESOURCE ? "Resource" : "Overlay", format,
                                   (unsigned long long)record->offset, (unsigned long long)record->size);
                }
                if (record->zip_not_aligned && record->parent_id) xx_buf_append_str(&text, zip_layout_warning);
                label = xx_buf_detach(&text, NULL);
                if (!label) {
                    ok = 0;
                    goto done;
                }
                ok = callback(parent, label, "", user);
                xx_rt_free(label);
                if (!ok) goto done;
                groups[i].node = next_node++;
            }
            for (j = 0; j < (size_t)result->nCount; ++j) {
                const xx_scan_record *child = &result->pRecords[j];
                if (!same_group(child, record) || (hide_unknown && child->is_unknown)) continue;
                /* A legacy flat overlay summary is replaced by the actual
                 * child scan when the engine supplies one. */
                if (has_overlay && !child->parent_id && child->type && !strcmp(child->type, "Overlay")) continue;
                if (!emit_record(child, groups[i].node, callback, user)) {
                    ok = 0;
                    goto done;
                }
                ++next_node;
            }
            groups[i].emitted = 1;
            ++emitted;
        }
        if (emitted == before) {
            ok = 0;
            goto done;
        }
    }
    ok = 1;
done:
    xx_rt_free(groups);
    return ok;
}

/* ---- File information row (DIE's Endianness, Mode, Architecture, Type) ---- */

/* Bits per address for DIE's Mode field; 0 when the architecture says nothing. */
static int arch_bits(xx_arch_t arch)
{
    switch (arch) {
        case XX_ARCH_X86_64:
        case XX_ARCH_ARM64:
        case XX_ARCH_MIPS64:
        case XX_ARCH_PPC64:
        case XX_ARCH_RISCV64:
        case XX_ARCH_SPARC64: return 64;
        case XX_ARCH_X86:
        case XX_ARCH_ARM:
        case XX_ARCH_MIPS:
        case XX_ARCH_PPC:
        case XX_ARCH_RISCV:
        case XX_ARCH_SPARC:
        case XX_ARCH_M68K:
        case XX_ARCH_SH:
        case XX_ARCH_ARC:
        case XX_ARCH_HPPA: return 32;
        case XX_ARCH_X86_16:
        case XX_ARCH_Z80: return 16;
        case XX_ARCH_AVR: return 8;
        default: return 0;
    }
}

/* The names DIE gives what the parser found. */
static const char *arch_name(xx_arch_t arch)
{
    switch (arch) {
        case XX_ARCH_X86_16: return "8086";
        case XX_ARCH_X86: return "I386";
        case XX_ARCH_X86_64: return "AMD64";
        case XX_ARCH_ARM: return "ARM";
        case XX_ARCH_ARM64: return "ARM64";
        case XX_ARCH_MIPS: return "MIPS";
        case XX_ARCH_MIPS64: return "MIPS64";
        case XX_ARCH_PPC: return "PPC";
        case XX_ARCH_PPC64: return "PPC64";
        case XX_ARCH_RISCV: return "RISCV";
        case XX_ARCH_RISCV64: return "RISCV64";
        case XX_ARCH_SPARC: return "SPARC";
        case XX_ARCH_SPARC64: return "SPARC64";
        case XX_ARCH_M68K: return "68K";
        case XX_ARCH_UNKNOWN: return "";
        default: return xx_arch_to_string(arch);
    }
}

static const char *type_name(xx_format_type_t type)
{
    switch (type) {
        case XX_TYPE_GUI_APPLICATION: return "GUI";
        case XX_TYPE_CONSOLE_APPLICATION: return "Console";
        case XX_TYPE_LIBRARY: return "DLL";
        default: return xx_type_to_string(type);
    }
}

static void row(cxvolkolak_facts *facts, const char *endianness, const char *mode, const char *architecture, const char *type)
{
    snprintf(facts->endianness, sizeof(facts->endianness), "%s", endianness ? endianness : "");
    snprintf(facts->mode, sizeof(facts->mode), "%s", mode ? mode : "");
    snprintf(facts->architecture, sizeof(facts->architecture), "%s", architecture ? architecture : "");
    snprintf(facts->type, sizeof(facts->type), "%s", type ? type : "");
}

static void engine_row(cxvolkolak_facts *facts, xx_endian_t endian, xx_arch_t arch, xx_format_type_t type)
{
    char mode[16] = "";
    int bits = arch_bits(arch);
    if (bits) snprintf(mode, sizeof(mode), "%d-bit", bits);
    row(facts, endian == XX_ENDIAN_LITTLE ? "LE" : endian == XX_ENDIAN_BIG ? "BE" : "", mode, arch_name(arch), type_name(type));
}

/* The parser's memory map, as DIE's engine row reads it. */
static int format_row(cxvolkolak_facts *facts, Abstractformat *format)
{
    if (!xx_format_is_valid(format, NULL) || !xx_format_handle_base_info(format, NULL)) return 0;
    const xx_memory_map *map = xx_format_get_memory_map(format, XX_MEMORY_MAP_MODE_UNKNOWN, NULL);
    if (map) engine_row(facts, map->endian, map->arch, map->format_type);
    else
        engine_row(facts, format->get_endian ? format->get_endian(format) : format->endian, format->get_arch ? format->get_arch(format) : format->arch,
                   format->get_type ? format->get_type(format) : format->format_type);
    return 1;
}

int cxvolkolak_file_facts(const char *path, const xx_scan_result *result, cxvolkolak_facts *facts)
{
    xx_io_device *device;
    xx_file_type_t type;
    int ok = 1;
    if (!facts) return 0;
    memset(facts, 0, sizeof(*facts));
    if (!path || !*path || !(device = xx_io_file_open(path, "rb"))) return 0;
    type = result ? result->file_type : XX_FILE_TYPE_UNKNOWN;
    switch (type) {
        case XX_FILE_TYPE_BINARY: row(facts, "Unknown", "Unknown", "NOEXEC", "Unknown"); break;
        case XX_FILE_TYPE_MSDOS: row(facts, "LE", "16-bit", "8086", "EXE"); break;
        case XX_FILE_TYPE_ARCHIVE:
        case XX_FILE_TYPE_ZIP:
        case XX_FILE_TYPE_RAR: row(facts, "Unknown", "Data", "NOEXEC", "Archive"); break;
        case XX_FILE_TYPE_JAR:
        case XX_FILE_TYPE_APK: row(facts, "Unknown", "Data", "Universal", "Package"); break;
        case XX_FILE_TYPE_PDF: row(facts, "Unknown", "Unknown", "NOEXEC", "Document"); break;
        case XX_FILE_TYPE_MACHOFAT: {
            unsigned char magic[4] = {0};
            const char *endian = "Unknown";
            if (xx_io_read_at(device, 0, magic, sizeof(magic))) {
                if (magic[0] == 0xca && magic[1] == 0xfe && magic[2] == 0xba && (magic[3] == 0xbe || magic[3] == 0xbf)) endian = "BE";
                else if ((magic[0] == 0xbe || magic[0] == 0xbf) && magic[1] == 0xba && magic[2] == 0xfe && magic[3] == 0xca) endian = "LE";
            }
            row(facts, endian, "Unknown", "", "");
            break;
        }
        /* The executable formats CXVolkolak unpacks; their readers are in the
         * DIE engine's link closure (xx_format_create_reader is not). */
        case XX_FILE_TYPE_PE32:
        case XX_FILE_TYPE_PE64: {
            xx_pe pe;
            memset(&pe, 0, sizeof(pe));
            xx_pe_init(&pe, device, 0);
            ok = format_row(facts, &pe.format);
            xx_pe_destroy(&pe);
            break;
        }
        case XX_FILE_TYPE_ELF32:
        case XX_FILE_TYPE_ELF64: {
            xx_elf elf;
            memset(&elf, 0, sizeof(elf));
            xx_elf_init(&elf, device, 0);
            ok = format_row(facts, &elf.format);
            xx_elf_destroy(&elf);
            break;
        }
        case XX_FILE_TYPE_MACHO32:
        case XX_FILE_TYPE_MACHO64: {
            xx_macho macho;
            memset(&macho, 0, sizeof(macho));
            xx_macho_init(&macho, device, 0);
            ok = format_row(facts, &macho.format);
            xx_macho_destroy(&macho);
            break;
        }
        default: ok = 0; break;
    }
    xx_io_close(device);
    if (!ok) memset(facts, 0, sizeof(*facts));
    return ok;
}
