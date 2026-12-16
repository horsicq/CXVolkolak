/* Copyright (c) 2026 hors<horsicq@gmail.com>. SPDX-License-Identifier: MIT */
#ifndef CXVOLKOLAK_TRANSLATION_H
#define CXVOLKOLAK_TRANSLATION_H

#include <stddef.h>
#include <xxwidgets/xxwidgets.h>

/* Interface translation, as in Detect It Easy: one gettext PO catalog per
 * language (translations/cxvolkolak_<code>.po, from the XTranslation
 * dictionaries) translates CXVolkolak's captions and the xxwidgets controls.
 * The xxwidgets app owns the catalog; load it before creating controls. A
 * language change applies after restarting. Engine output (detections,
 * script messages, paths) stays as it is. */

/* Bind the app whose catalog TR uses; NULL unbinds (before destroying it). */
void cxvolkolak_tr_bind(xxwidgets_app *app);
/* The translation of text, or text itself. */
const char *cxvolkolak_tr(const char *text);
/* The translation of a printf format when it has exactly the same ordered
 * conversions; otherwise (and for %n or positional arguments) the English. */
const char *cxvolkolak_trf(const char *format);
#define TR(text) cxvolkolak_tr(text)
#define TRF(format) cxvolkolak_trf(format)
/* Marks a literal for the catalog; translate it with TR where it is shown. */
#define N_(text) text

/* The interface languages, Detect It Easy's: code ("de", "pt_BR") and the
 * language's own name with the English one ("Deutsch (German)"). */
typedef struct cxvolkolak_language {
    const char *code;
    const char *name;
} cxvolkolak_language;
size_t cxvolkolak_language_count(void);
const cxvolkolak_language *cxvolkolak_language_at(size_t index);
const cxvolkolak_language *cxvolkolak_language_find(const char *code);

/* The Language setting's values besides a code. */
#define CXVOLKOLAK_LANGUAGE_SYSTEM "System"
#define CXVOLKOLAK_LANGUAGE_ENGLISH "English"

/* The catalog for a Language setting: a code, "English" (none), or
 * "System" (or empty): the first of the system's preferred languages that has
 * a catalog, English ending the search. CXVOLKOLAK_SYSTEM_LANGUAGE ("de-DE",
 * or a list such as "fr,de") stands in for the system's languages. Returns
 * the catalog path (xx_mem_free it) or NULL for English. */
char *cxvolkolak_language_catalog(const char *program, const char *setting);
/* 1 when the program has the catalog of code. */
int cxvolkolak_language_available(const char *program, const char *code);

/* Remove "--translation FILE" (or --translation=FILE) from argv, as cdie:
 * the last one wins, "--" ends the options. 1 on success, 0 when the path is
 * missing or empty (argv unchanged). */
int cxvolkolak_translation_arguments(int *argc, char **argv, const char **path);

#endif
