/* Copyright (c) 2026 hors<horsicq@gmail.com>. SPDX-License-Identifier: MIT */
#ifndef CXVOLKOLAK_TRANSLATION_H
#define CXVOLKOLAK_TRANSLATION_H

#include <xxwidgets/xxwidgets_tr.h>

/* Interface translation, as in Detect It Easy: one gettext PO catalog per
 * language (translations/cxvolkolak_<code>.po, from the XTranslation
 * dictionaries) translates CXVolkolak's captions and the xxwidgets controls.
 * The shared code is xxwidgets_tr.h; bind the app and load its catalog before
 * creating controls. A language change applies after restarting. Engine output
 * (detections, script messages, paths) stays as it is. */
#define TR(text) XXTR(text)
#define TRF(format) XXTRF(format)
/* Marks a literal for the catalog; translate it with TR where it is shown. */
#define N_(text) XXTR_NOOP(text)

/* The catalog for a Language setting (xxwidgets_tr_setting_catalog) in the
 * program's translations folder. CXVOLKOLAK_SYSTEM_LANGUAGE ("de-DE", or a
 * list such as "fr,de") stands in for the system's languages. Returns the
 * path (free it) or NULL for English. */
char *cxvolkolak_language_catalog(const char *program, const char *setting);
/* 1 when the program has the catalog of code. */
int cxvolkolak_language_available(const char *program, const char *code);

#endif
