/* Copyright (c) 2026 hors<horsicq@gmail.com>. SPDX-License-Identifier: MIT
 * Where CXVolkolak keeps its interface catalogs. */
#include "translation.h"

#include "app.h"

#include <stdlib.h>
#include <xxfclib/memory/xx_memory.h>

#define CATALOG_PREFIX "cxvolkolak_"

char *cxvolkolak_language_catalog(const char *program, const char *setting)
{
    const char *test = getenv("CXVOLKOLAK_SYSTEM_LANGUAGE");
    char *directory = cxvolkolak_translations_dir(program);
    char *path = xxwidgets_tr_setting_catalog(directory, CATALOG_PREFIX, setting, test && *test ? test : NULL);
    xx_mem_free(directory);
    return path;
}

int cxvolkolak_language_available(const char *program, const char *code)
{
    char *directory = cxvolkolak_translations_dir(program);
    char *path = xxwidgets_tr_catalog(directory, CATALOG_PREFIX, code);
    int available = path != NULL;
    free(path);
    xx_mem_free(directory);
    return available;
}
