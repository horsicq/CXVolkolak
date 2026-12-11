/* Detect It Easy's presentation of a scan, shared by the GUI and TUI:
 * the result tree and the file information row (Endianness, Mode,
 * Architecture, Type). Ported from cdie (src/gui/gui_result_tree.c and the
 * engine-row part of gui_backend_file_facts). */
#ifndef CXVOLKOLAK_SCAN_VIEW_H
#define CXVOLKOLAK_SCAN_VIEW_H

#include <stddef.h>

struct xx_scan_result;

/* One tree node, parent before child. parent is SIZE_MAX for a root, else an
 * index counted from the first node this call emitted (0). category is the
 * detection type ("Packer", "Compiler", ...) for the colour; "" for format
 * nodes. Strings are borrowed for the call. Returns 0 to stop. */
typedef int (*cxvolkolak_tree_fn)(size_t parent, const char *text, const char *category, void *user);

/* Emits the result as DIE shows it: the file type root, then
 * "Type: Name (Version) [Info]" leaves, with (Heur) and (A-Heur) marks and
 * child scans (overlays, resources, archive members) under their parents.
 * hide_unknown drops unknown records. Returns 1 on success. */
int cxvolkolak_result_tree(const struct xx_scan_result *result, int hide_unknown, cxvolkolak_tree_fn callback, void *user);

typedef struct cxvolkolak_facts {
    char endianness[16], mode[16], architecture[32], type[48];
} cxvolkolak_facts;

/* The file information row for path, read as the scan's file type (result
 * gives the type). Reads headers only. Returns 1 when a row was
 * filled; on 0 every field is "". */
int cxvolkolak_file_facts(const char *path, const struct xx_scan_result *result, cxvolkolak_facts *facts);

#endif
