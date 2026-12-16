/* Copyright (c) 2026 hors<horsicq@gmail.com>. SPDX-License-Identifier: MIT
 * Interface translation: the gettext catalog of the xxwidgets app, Detect It
 * Easy's languages, and finding the catalog for the Language setting. */
#include "translation.h"

#include "app.h"

#include <ctype.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <xxfclib/fs/xx_fs.h>
#include <xxfclib/memory/xx_memory.h>
#include <xxwidgets/xxwidgets_translation.h>

#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#endif

static xxwidgets_app *bound_app;

void cxvolkolak_tr_bind(xxwidgets_app *app)
{
    bound_app = app;
}

const char *cxvolkolak_tr(const char *text)
{
    if (!text || !bound_app) return text;
    const char *translated = xxwidgets_app_gettext(bound_app, text);
    return translated ? translated : text;
}

/* The next printf conversion of format from *at ("%-08.3lld"), or 0 at the
 * end; "%%" is skipped. -1 for %n, positional arguments and malformed ones. */
static int next_conversion(const char **at, char *out, size_t capacity)
{
    const char *p = *at;
    for (;;) {
        p = strchr(p, '%');
        if (!p) return 0;
        if (p[1] == '%') {
            p += 2;
            continue;
        }
        break;
    }
    const char *start = p++;
    while (*p && strchr("-+ #0", *p)) ++p;
    while (*p && (isdigit((unsigned char)*p) || *p == '*')) ++p;
    if (*p == '$') return -1;
    if (*p == '.') {
        ++p;
        while (*p && (isdigit((unsigned char)*p) || *p == '*')) ++p;
    }
    while (*p && strchr("hlLqjzt", *p)) ++p;
    if (!*p || !strchr("diouxXeEfFgGaAcspn", *p) || *p == 'n') return -1;
    ++p;
    size_t length = (size_t)(p - start);
    if (length >= capacity) return -1;
    memcpy(out, start, length);
    out[length] = 0;
    *at = p;
    return 1;
}

static int same_conversions(const char *english, const char *translated)
{
    const char *a = english, *b = translated;
    for (;;) {
        char x[32], y[32];
        int ra = next_conversion(&a, x, sizeof(x)), rb = next_conversion(&b, y, sizeof(y));
        if (ra < 0 || rb < 0 || ra != rb) return 0;
        if (!ra) return 1;
        if (strcmp(x, y) != 0) return 0;
    }
}

const char *cxvolkolak_trf(const char *format)
{
    const char *translated = cxvolkolak_tr(format);
    if (translated == format || !translated) return format;
    return same_conversions(format, translated) ? translated : format;
}

/* Detect It Easy's languages (DIE-engine translations/die_<code>.ts). */
static const cxvolkolak_language languages[] = {
    {"ar", "\xd8\xa7\xd9\x84\xd8\xb9\xd8\xb1\xd8\xa8\xd9\x8a\xd8\xa9 (Arabic)"},
    {"bn", "\xe0\xa6\xac\xe0\xa6\xbe\xe0\xa6\x82\xe0\xa6\xb2\xe0\xa6\xbe (Bangla)"},
    {"de", "Deutsch (German)"},
    {"es", "Espa\xc3\xb1ol (Spanish)"},
    {"fa", "\xd9\x81\xd8\xa7\xd8\xb1\xd8\xb3\xdb\x8c (Persian)"},
    {"fr", "Fran\xc3\xa7" "ais (French)"},
    {"he", "\xd7\xa2\xd7\x91\xd7\xa8\xd7\x99\xd7\xaa (Hebrew)"},
    {"hy", "\xd5\x80\xd5\xa1\xd5\xb5\xd5\xa5\xd6\x80\xd5\xa5\xd5\xb6 (Armenian)"},
    {"id", "Bahasa Indonesia (Indonesian)"},
    {"it", "Italiano (Italian)"},
    {"ja", "\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e (Japanese)"},
    {"ko", "\xed\x95\x9c\xea\xb5\xad\xec\x96\xb4 (Korean)"},
    {"pl", "Polski (Polish)"},
    {"pt_BR", "Portugu\xc3\xaas do Brasil (Portuguese, Brazil)"},
    {"pt_PT", "Portugu\xc3\xaas (Portuguese)"},
    {"ru", "\xd0\xa0\xd1\x83\xd1\x81\xd1\x81\xd0\xba\xd0\xb8\xd0\xb9 (Russian)"},
    {"sq", "Shqip (Albanian)"},
    {"sv", "Svenska (Swedish)"},
    {"tr", "T\xc3\xbcrk\xc3\xa7" "e (Turkish)"},
    {"uk", "\xd0\xa3\xd0\xba\xd1\x80\xd0\xb0\xd1\x97\xd0\xbd\xd1\x81\xd1\x8c\xd0\xba\xd0\xb0 (Ukrainian)"},
    {"vi", "Ti\xe1\xba\xbfng Vi\xe1\xbb\x87t (Vietnamese)"},
    {"zh", "\xe7\xae\x80\xe4\xbd\x93\xe4\xb8\xad\xe6\x96\x87 (Chinese)"},
    {"zh_TW", "\xe7\xb9\x81\xe9\xab\x94\xe4\xb8\xad\xe6\x96\x87 (Chinese, Taiwan)"},
};

size_t cxvolkolak_language_count(void)
{
    return sizeof(languages) / sizeof(*languages);
}

const cxvolkolak_language *cxvolkolak_language_at(size_t index)
{
    return index < cxvolkolak_language_count() ? &languages[index] : NULL;
}

const cxvolkolak_language *cxvolkolak_language_find(const char *code)
{
    for (size_t i = 0; code && i < cxvolkolak_language_count(); ++i)
        if (strcmp(languages[i].code, code) == 0) return &languages[i];
    return NULL;
}

static char *catalog_path(const char *program, const char *code)
{
    if (!cxvolkolak_language_find(code)) return NULL;
    char *directory = cxvolkolak_translations_dir(program);
    if (!directory) return NULL;
    char name[64];
    snprintf(name, sizeof(name), "cxvolkolak_%s.po", code);
    char *path = xx_fs_path_join(directory, name);
    xx_mem_free(directory);
    if (path && !xx_fs_is_file(path)) {
        xx_mem_free(path);
        path = NULL;
    }
    return path;
}

int cxvolkolak_language_available(const char *program, const char *code)
{
    char *path = catalog_path(program, code);
    xx_mem_free(path);
    return path != NULL;
}

/* One preferred language tag ("de-DE", "pt_BR.UTF-8", "zh-Hant-TW"): its
 * catalog, *english = 1 for English (the search ends), else NULL. */
static char *tag_catalog(const char *program, const char *tag, int *english)
{
    char code[32] = "", region[16] = "", script[16] = "";
    size_t n = 0;
    while (*tag && isalpha((unsigned char)*tag) && n + 1 < sizeof(code)) code[n++] = (char)tolower((unsigned char)*tag++);
    code[n] = 0;
    while (*tag == '-' || *tag == '_') {
        char part[16];
        size_t m = 0;
        ++tag;
        while (*tag && isalnum((unsigned char)*tag) && m + 1 < sizeof(part)) part[m++] = *tag++;
        part[m] = 0;
        if (m == 4) snprintf(script, sizeof(script), "%s", part);
        else if (m == 2 || m == 3) {
            for (size_t i = 0; i < m; ++i) part[i] = (char)toupper((unsigned char)part[i]);
            if (!region[0]) snprintf(region, sizeof(region), "%s", part);
        }
    }
    if (!code[0] || strcmp(code, "c") == 0 || strcmp(code, "posix") == 0) return NULL;
    if (strcmp(code, "en") == 0) {
        *english = 1;
        return NULL;
    }
    char full[48];
    if (strcmp(code, "zh") == 0) {
        /* Traditional Chinese: the Hant script or Taiwan, Hong Kong, Macao. */
        int traditional = strcmp(script, "Hant") == 0 || strcmp(region, "TW") == 0 || strcmp(region, "HK") == 0 || strcmp(region, "MO") == 0;
        char *path = catalog_path(program, traditional ? "zh_TW" : "zh");
        if (path) return path;
    }
    if (region[0]) {
        snprintf(full, sizeof(full), "%s_%s", code, region);
        char *path = catalog_path(program, full);
        if (path) return path;
    }
    if (strcmp(code, "pt") == 0) {
        char *path = catalog_path(program, strcmp(region, "BR") == 0 ? "pt_BR" : "pt_PT");
        if (path) return path;
    }
    return catalog_path(program, code);
}

/* The system's preferred languages as a list separated by commas or colons. */
static void system_languages(char *out, size_t capacity)
{
    const char *test = getenv("CXVOLKOLAK_SYSTEM_LANGUAGE");
    out[0] = 0;
    if (test && *test) {
        snprintf(out, capacity, "%s", test);
        return;
    }
#ifdef _WIN32
    ULONG count = 0, size = 0;
    if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, NULL, &size) && size) {
        wchar_t *wide = calloc(size, sizeof(wchar_t));
        if (wide && GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, wide, &size)) {
            size_t used = 0;
            for (const wchar_t *p = wide; *p && used + 1 < capacity; p += wcslen(p) + 1) {
                int written = WideCharToMultiByte(CP_UTF8, 0, p, -1, out + used, (int)(capacity - used - 1), NULL, NULL);
                if (written <= 0) break;
                used += (size_t)written - 1;
                out[used++] = ',';
            }
            out[used ? used - 1 : 0] = 0;
        }
        free(wide);
    }
#elif defined(__APPLE__)
    CFArrayRef list = CFLocaleCopyPreferredLanguages();
    if (list) {
        size_t used = 0;
        for (CFIndex i = 0; i < CFArrayGetCount(list) && used + 1 < capacity; ++i) {
            CFStringRef tag = (CFStringRef)CFArrayGetValueAtIndex(list, i);
            char one[64];
            if (!CFStringGetCString(tag, one, sizeof(one), kCFStringEncodingUTF8)) continue;
            used += (size_t)snprintf(out + used, capacity - used, "%s%s", used ? "," : "", one);
        }
        CFRelease(list);
    }
#else
    const char *names[] = {"LANGUAGE", "LC_ALL", "LC_MESSAGES", "LANG"};
    for (size_t i = 0; i < sizeof(names) / sizeof(*names); ++i) {
        const char *value = getenv(names[i]);
        if (value && *value) {
            snprintf(out, capacity, "%s", value);
            return;
        }
    }
#endif
}

char *cxvolkolak_language_catalog(const char *program, const char *setting)
{
    if (setting && *setting && strcmp(setting, CXVOLKOLAK_LANGUAGE_SYSTEM) != 0) {
        if (strcmp(setting, CXVOLKOLAK_LANGUAGE_ENGLISH) == 0) return NULL;
        return catalog_path(program, setting);
    }
    char list[512];
    system_languages(list, sizeof(list));
    for (char *tag = strtok(list, ",:"); tag; tag = strtok(NULL, ",:")) {
        while (*tag == ' ') ++tag;
        int english = 0;
        char *path = tag_catalog(program, tag, &english);
        if (path || english) return path;
    }
    return NULL;
}

int cxvolkolak_translation_arguments(int *argc, char **argv, const char **path)
{
    const char *found = NULL;
    int count = *argc, i;
    for (i = 1; i < count; ++i) {
        if (strcmp(argv[i], "--") == 0) break;
        if (strcmp(argv[i], "--translation") == 0) {
            if (i + 1 >= count || !argv[i + 1][0]) return 0;
            found = argv[++i];
        } else if (strncmp(argv[i], "--translation=", 14) == 0) {
            if (!argv[i][14]) return 0;
            found = argv[i] + 14;
        }
    }
    if (!found) return 1;
    int kept = 1;
    for (i = 1; i < count; ++i) {
        if (strcmp(argv[i], "--") == 0) {
            while (i < count) argv[kept++] = argv[i++];
            break;
        }
        if (strcmp(argv[i], "--translation") == 0) {
            ++i;
            continue;
        }
        if (strncmp(argv[i], "--translation=", 14) == 0) continue;
        argv[kept++] = argv[i];
    }
    argv[kept] = NULL;
    *argc = kept;
    *path = found;
    return 1;
}
