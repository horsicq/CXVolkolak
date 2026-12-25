#include "app.h"

#include <xxdebugscript/xxdebugscript.h>
#include <xxdebugscript/xxdebugscript_die.h>
#include <xxdebugscript/xxdebugscript_xxdebug.h>
#include <xxdebugscript/xxdebugscript_xxemul.h>
#include <xxfclib/data/xx_pd.h>
#include <xxfclib/die_engine/die_engine.h>
#include <xxfclib/fs/xx_fs.h>
#include <xxfclib/io/xx_io.h>
#include <xxfclib/list/xx_list.h>
#include <xxfclib/memory/xx_memory.h>

#include <stdarg.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#elif defined(__linux__)
#include <unistd.h>
#endif

static void emit(cxvolkolak_report report, void *context, const char *format, ...)
{
    char text[4096];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(text, sizeof(text), format, arguments);
    va_end(arguments);
    report(context, text);
}

/* DIE's custom database: the db_custom folder beside the database folder.
 * A missing folder is not an error (DIE ships it empty). */
static int load_custom_database(DBase *database, const char *database_path, cxvolkolak_report report, void *context)
{
    size_t length = strlen(database_path);
    while (length > 1 && xx_fs_is_separator(database_path[length - 1])) --length;
    char *custom = malloc(length + sizeof("_custom"));
    if (!custom) return 0;
    memcpy(custom, database_path, length);
    memcpy(custom + length, "_custom", sizeof("_custom"));
    int ok = !xx_fs_is_dir(custom) || db_load(database, custom, DB_CUSTOM);
    if (!ok) emit(report, context, "Cannot load the DIE custom database: %s", custom);
    free(custom);
    return ok;
}

/* Set a progress level's text and value; the update notifies a bound observer. */
static void progress_text(xx_pd_struct *progress, int level, uint64_t current, const char *format, ...)
{
    if (!progress || level < 0 || level >= XX_PD_LEVELS) return;
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(progress->records[level].status, sizeof(progress->records[level].status), format, arguments);
    va_end(arguments);
    xx_pd_set_current(progress, level, current);
}

static const char *base_name(const char *path)
{
    const char *base = path;
    for (const char *p = path; *p; ++p)
        if (xx_fs_is_separator(*p)) base = p + 1;
    return base;
}

/* A stopped run removes the output directory it created and reports it. */
static int cancelled(const cxvolkolak_request *request, const char *work, cxvolkolak_report report, void *context)
{
    if (work && xx_fs_is_dir(work)) xx_fs_remove_tree(work);
    emit(report, context, "%s cancelled", request->unpack ? "Unpack" : "Scan");
    return CXVOLKOLAK_STATUS_CANCELLED;
}

typedef struct emulation_progress {
    xx_pd_struct *progress;
    int level;
} emulation_progress;

/* xxdebugscript poll, about every 200 ms on the unpacking thread. */
static int emulation_poll(void *context, uint64_t instructions)
{
    emulation_progress *emulation = context;
    progress_text(emulation->progress, emulation->level, instructions, "Emulating: %.1f M instructions",
                  (double)instructions / 1e6);
    return xx_pd_is_stopped(emulation->progress);
}

/* Guest Win16 filenames are case-insensitive, including on POSIX hosts.
 * Return -1 if the input directory cannot be inspected. */
int cxvolkolak_companion_present(const char *input, const char *name)
{
    if (!input || !*input || !name || !*name) return -1;
    char *directory = xx_fs_path_dir(input);
    xx_list_t entries;
    int found = 0;
    if (!directory) return -1;
    if (!*directory) { xx_mem_free(directory); directory = xx_fs_current_dir(); }
    if (!directory || !xx_list_init(&entries, sizeof(xx_fs_entry_t *), NULL)) {
        xx_mem_free(directory);
        return -1;
    }
    int listed = xx_fs_list_dir(directory, &entries);
    for (size_t i = 0; i < xx_list_count(&entries); ++i) {
        xx_fs_entry_t *entry = NULL;
        if (xx_list_get(&entries, i, &entry) && entry) {
            const unsigned char *a = (const unsigned char *)entry->name;
            const unsigned char *b = (const unsigned char *)name;
            while (*a && *b && tolower(*a) == tolower(*b)) { ++a; ++b; }
            if (!*a && !*b && entry->type == XX_FS_ENTRY_FILE && xx_fs_is_file(entry->path)) found = 1;
            xx_fs_entry_free(entry);
        }
    }
    xx_list_cleanup(&entries);
    xx_mem_free(directory);
    return listed ? found : -1;
}

int cxvolkolak_companion_check(const cxvolkolak_request *request, const char *name, int present,
                               cxvolkolak_report report, void *context)
{
    if (present > 0) return 0;
    char diagnostic[4096];
    if (present == 0) {
        snprintf(diagnostic, sizeof(diagnostic), "Required companion file '%s' was not found alongside '%s'. Provide the matching original setup files.", name, request->input);
    } else {
        snprintf(diagnostic, sizeof(diagnostic), "Cannot inspect the input directory for required companion file '%s'. Ensure the input directory is accessible.", name);
    }
    if (request->companion_error && request->companion_error_capacity)
        snprintf(request->companion_error, request->companion_error_capacity, "%s", diagnostic);
    emit(report, context, "%s", diagnostic);
    return request->unpack ? (present == 0 ? 3 : 1) : 0;
}

static char *asset_root(const char *program, const char *override, const char *name, const char *source)
{
    if (override && *override) return xx_fs_path_native(override);
    char executable[4096];
#ifdef _WIN32
    wchar_t wide[4096];
    DWORD length = GetModuleFileNameW(NULL, wide, 4096);
    if (length && length < 4096 &&
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, executable, sizeof(executable), NULL, NULL))
        program = executable;
#elif defined(__APPLE__)
    uint32_t length = sizeof(executable);
    if (_NSGetExecutablePath(executable, &length) == 0) program = executable;
#elif defined(__linux__)
    ssize_t length = readlink("/proc/self/exe", executable, sizeof(executable) - 1);
    if (length > 0) {
        executable[length] = 0;
        program = executable;
    }
#else
    (void)executable;
#endif
    char *directory = xx_fs_path_dir(program);
    /* A macOS app has two additional directories under its bundle. */
    for (unsigned i = 0; directory && *directory && i < 5; ++i) {
        char *data = xx_fs_path_join(directory, CXVOLKOLAK_DATA_DIR);
        char *path = xx_fs_path_join(data, name);
        xx_mem_free(data);
        if (path && xx_fs_is_dir(path)) {
            xx_mem_free(directory);
            return path;
        }
        xx_mem_free(path);
        char *parent = xx_fs_path_dir(directory);
        xx_mem_free(directory);
        directory = parent;
    }
    xx_mem_free(directory);
    return xx_fs_path_native(source);
}

char *cxvolkolak_translations_dir(const char *program)
{
    char *root = asset_root(program, NULL, "translations", CXVOLKOLAK_SOURCE_TRANSLATIONS);
    if (root && !xx_fs_is_dir(root)) {
        xx_mem_free(root);
        root = NULL;
    }
    return root;
}

const char *cxvolkolak_script_folder(const char *input)
{
    unsigned char h[64] = {0};
    size_t got = 0;
    FILE *file = input ? fopen(input, "rb") : NULL;
    if (!file) return "";
    got = fread(h, 1, sizeof(h), file);
    const char *folder = "";
    uint32_t be = (uint32_t)h[0] << 24 | (uint32_t)h[1] << 16 | (uint32_t)h[2] << 8 | h[3];
    uint32_t le = (uint32_t)h[3] << 24 | (uint32_t)h[2] << 16 | (uint32_t)h[1] << 8 | h[0];
    if (got >= 8 && (be == 0xcafebabeu || be == 0xcafebabfu) && ((uint32_t)h[4] << 24 | (uint32_t)h[5] << 16 | (uint32_t)h[6] << 8 | h[7]) < 64) folder = "MACH";
    else if (got >= 4 && (le == 0xfeedfaceu || le == 0xfeedfacfu || be == 0xfeedfaceu || be == 0xfeedfacfu)) folder = "MACH";
    else if (got >= 4 && memcmp(h, "\177ELF", 4) == 0) folder = "ELF";
    else if (got >= 4 && be == 0x000003f3u) folder = "Amiga";
    else if (got >= 64 && h[0] == 'M' && h[1] == 'Z') {
        uint32_t offset = (uint32_t)h[0x3c] | (uint32_t)h[0x3d] << 8 | (uint32_t)h[0x3e] << 16 | (uint32_t)h[0x3f] << 24;
        unsigned char sig[2] = {0};
        folder = "MSDOS";
        if (offset >= 64 && fseek(file, (long)offset, SEEK_SET) == 0 && fread(sig, 1, 2, file) == 2) {
            if (sig[0] == 'P' && sig[1] == 'E') folder = "PE";
            else if (sig[0] == 'N' && sig[1] == 'E') folder = "NE";
            else if (sig[0] == 'L' && (sig[1] == 'E' || sig[1] == 'X')) folder = "OS2";
        }
    } else {
        size_t length = strlen(input);
        if (length > 4 && (strcmp(input + length - 4, ".com") == 0 || strcmp(input + length - 4, ".COM") == 0)) folder = "COM";
    }
    fclose(file);
    return folder;
}

typedef struct type_list {
    int types[XFT_COUNT];
    int count;
} type_list;

static void collect_type(XFileType type, void *context)
{
    type_list *list = context;
    for (int i = 0; i < list->count; ++i)
        if (list->types[i] == (int)type) return;
    if (list->count < XFT_COUNT) list->types[list->count++] = (int)type;
}

/* cdie's rule: the generic families (PE, ELF, Mach-O, image, .NET) are not
 * offered; their concrete forms (PE32, ELF64, ...) and Archive are. */
static int concrete_type(int type)
{
    return type > XFT_UNKNOWN && type < XFT_COUNT && type != XFT_PE && type != XFT_ELF && type != XFT_MACHO && type != XFT_IMAGE &&
           type != XFT_CLI_ASSEMBLY;
}

/* The order of XBinary::_getFileTypeListFromSet: Binary, the executables,
 * the archives; types it does not rank follow in XFileType order. */
static int type_rank(int type)
{
    static const int order[] = {XFT_BINARY,  XFT_COM,     XFT_MSDOS,     XFT_NE,       XFT_LE,     XFT_LX,     XFT_PE32,     XFT_PE64,
                                XFT_ELF32,   XFT_ELF64,   XFT_MACHO32,   XFT_MACHO64,  XFT_MACHOFAT, XFT_AMIGAHUNK, XFT_ATARIST, XFT_DOS16M,
                                XFT_DOS4G,   XFT_DEX,     XFT_JAVACLASS, XFT_PYC,      XFT_ARCHIVE, XFT_ZIP,    XFT_RAR,      XFT_JAR,
                                XFT_APK,     XFT_IPA,     XFT_NPM,       XFT_CFBF,     XFT_ISO9660};
    for (size_t i = 0; i < sizeof(order) / sizeof(order[0]); ++i)
        if (order[i] == type) return (int)i;
    return (int)(sizeof(order) / sizeof(order[0])) + type;
}

int cxvolkolak_file_types(const char *input, void (*fn)(void *context, int id, const char *name), void *context)
{
    type_list list = {{0}, 0};
    if (!input || !*input || !die_engine_detect_file_types(input, collect_type, &list) || !list.count) return -1;
    int has_apk = 0, shown[XFT_COUNT], count = 0;
    for (int i = 0; i < list.count; ++i)
        if (list.types[i] == XFT_APK) has_apk = 1;
    for (int i = 0; i < list.count; ++i) {
        if (list.types[i] == XFT_JAR && has_apk) continue; /* An APK is listed as ZIP, not JAR. */
        if (concrete_type(list.types[i])) shown[count++] = list.types[i];
    }
    for (int i = 1; i < count; ++i)
        for (int j = i; j > 0 && type_rank(shown[j - 1]) > type_rank(shown[j]); --j) {
            int swap = shown[j];
            shown[j] = shown[j - 1];
            shown[j - 1] = swap;
        }
    for (int i = 0; fn && i < count; ++i) fn(context, shown[i], xft_to_string((XFileType)shown[i]));
    return count;
}

static int same_name(const char *a, const char *b)
{
    while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)) ++a, ++b;
    return !*a && !*b;
}

int cxvolkolak_file_type_id(const char *name)
{
    if (!name) return -1;
    if (same_name(name, "Automatic")) return 0;
    for (int type = XFT_BINARY; type < XFT_COUNT; ++type)
        if (same_name(name, xft_to_string((XFileType)type))) return type;
    return -1;
}

static int compare_names(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

int cxvolkolak_list_scripts(const char *program, const char *scripts, const char *folder, void (*fn)(void *context, const char *script), void *context)
{
    if (!folder || !*folder || strchr(folder, '/') || strchr(folder, '\\') || strstr(folder, "..")) return -1;
    char *root = asset_root(program, scripts, "debugscripts", CXVOLKOLAK_SOURCE_SCRIPTS);
    char *directory = root ? xx_fs_path_join(root, folder) : NULL;
    xx_list_t list;
    int count = -1;
    if (directory && xx_list_init(&list, sizeof(char *), NULL)) {
        if (xx_fs_find_files(directory, &list, false)) {
            size_t n = xx_list_count(&list), kept = 0;
            char **names = n ? calloc(n, sizeof(char *)) : NULL;
            for (size_t i = 0; i < n; ++i) {
                char *path = *(char **)xx_list_at(&list, i);
                const char *name = path;
                for (const char *p = path; *p; ++p)
                    if (*p == '/' || *p == '\\') name = p + 1;
                size_t length = strlen(name);
                if (names && length > 3 && strcmp(name + length - 3, ".ds") == 0) {
                    size_t size = strlen(folder) + length + 2;
                    if ((names[kept] = malloc(size)) != NULL) snprintf(names[kept++], size, "%s/%s", folder, name);
                }
                xx_mem_free(path);
            }
            if (kept) qsort(names, kept, sizeof(char *), compare_names);
            for (size_t i = 0; i < kept; ++i) {
                if (fn) fn(context, names[i]);
                free(names[i]);
            }
            free(names);
            count = (int)kept;
        }
        xx_list_cleanup(&list);
    }
    xx_mem_free(directory);
    xx_mem_free(root);
    return count;
}

char *cxvolkolak_script_path(const char *program, const char *scripts, const char *script)
{
    if (!script || !*script || strstr(script, "..")) return NULL;
    char *root = asset_root(program, scripts, "debugscripts", CXVOLKOLAK_SOURCE_SCRIPTS);
    char *path = root ? xx_fs_path_join(root, script) : NULL;
    char *copy = NULL;
    if (path && (copy = malloc(strlen(path) + 1)) != NULL) strcpy(copy, path);
    xx_mem_free(path);
    xx_mem_free(root);
    return copy;
}

int cxvolkolak_describe_script(const char *program, const char *scripts, const char *script, char **description, char **default_options, char *error,
                               size_t error_capacity)
{
    xxdebug_script_info info;
    char *path = cxvolkolak_script_path(program, scripts, script);
    *description = *default_options = NULL;
    if (!path) {
        if (error && error_capacity) snprintf(error, error_capacity, "invalid script name");
        return 0;
    }
    int ok = xxdebug_script_describe(path, &info, error, error_capacity);
    free(path);
    if (!ok) return 0;
    *description = info.description;
    *default_options = info.default_options;
    info.description = info.default_options = NULL;
    xxdebug_script_info_free(&info);
    return 1;
}

/* The last NAME=value in an options string ('OUTFILE="x.bin"; N=1'),
 * unquoted and malloc'd, or NULL. Quoted values may hold ';'. */
static char *option_text(const char *options, const char *name)
{
    char *result = NULL;
    size_t length = strlen(name);
    for (const char *p = options; p && *p;) {
        while (*p == ' ' || *p == '\t' || *p == ';') ++p;
        const char *key = p;
        while (*p && *p != '=' && *p != ';') ++p;
        const char *key_end = p;
        while (key_end > key && (key_end[-1] == ' ' || key_end[-1] == '\t')) --key_end;
        if (*p != '=') continue;
        ++p;
        while (*p == ' ' || *p == '\t') ++p;
        char quote = *p == '"' || *p == '\'' ? *p++ : 0;
        const char *value = p;
        while (*p && (quote ? *p != quote : *p != ';')) p += quote && *p == '\\' && p[1] ? 2 : 1;
        const char *end = p;
        if (!quote)
            while (end > value && (end[-1] == ' ' || end[-1] == '\t')) --end;
        if (quote && *p) ++p;
        if ((size_t)(key_end - key) == length && strncmp(key, name, length) == 0) {
            free(result);
            if ((result = malloc((size_t)(end - value) + 1)) != NULL) {
                size_t n = 0;
                for (const char *c = value; c < end; ++c) result[n++] = quote && *c == '\\' && c + 1 < end ? *++c : *c;
                result[n] = 0;
            }
        }
    }
    return result;
}

/* A file name the work directory can hold: no path, not "." or "..". */
static int plain_file_name(const char *name)
{
    return name && *name && !strchr(name, '/') && !strchr(name, '\\') && strcmp(name, ".") != 0 && strcmp(name, "..") != 0;
}

/* The script's default OUTFILE option ('OUTFILE="unpacked.macho"; ...'),
 * malloc'd, or NULL. */
static char *script_outfile(const cxvolkolak_request *request, const char *script)
{
    char *path = cxvolkolak_script_path(request->program, request->scripts, script), *result = NULL;
    xxdebug_script_info info;
    if (path && xxdebug_script_describe(path, &info, NULL, 0)) {
        result = option_text(info.default_options, "OUTFILE");
        xxdebug_script_info_free(&info);
    }
    free(path);
    return result;
}

static xxdebugscript_format guest_format(XFileType type, const unsigned char *header)
{
    switch (type) {
    case XFT_COM: return XXDEBUGSCRIPT_FORMAT_COM;
    case XFT_MSDOS: return XXDEBUGSCRIPT_FORMAT_MZ;
    case XFT_PE32: return XXDEBUGSCRIPT_FORMAT_PE32;
    case XFT_PE64: return XXDEBUGSCRIPT_FORMAT_PE64;
    case XFT_ELF32: return XXDEBUGSCRIPT_FORMAT_ELF32;
    case XFT_ELF64: return XXDEBUGSCRIPT_FORMAT_ELF64;
    case XFT_ELF: return header[4] == 2 ? XXDEBUGSCRIPT_FORMAT_ELF64 : XXDEBUGSCRIPT_FORMAT_ELF32;
    case XFT_AMIGAHUNK: return XXDEBUGSCRIPT_FORMAT_AMIGA_HUNK;
    case XFT_LX: return XXDEBUGSCRIPT_FORMAT_LX;
    default: return XXDEBUGSCRIPT_FORMAT_AUTO;
    }
}

static xxdebugscript_die_variant elf_variant(const char *input, const unsigned char *header)
{
    if (memcmp(header, "\177ELF", 4) != 0) return XXDEBUGSCRIPT_DIE_DEFAULT;
    if (header[7] == 9) return XXDEBUGSCRIPT_DIE_FREEBSD;
    /* ET_DYN also covers PIE. Use the shared script for named libraries. */
    const char *base = input;
    for (const char *p = input; *p; ++p)
        if (xx_fs_is_separator(*p)) base = p + 1;
    const char *suffix = strstr(base, ".so");
    if (suffix && (suffix[3] == 0 || suffix[3] == '.') &&
        ((header[5] == 1 && header[16] == 3 && header[17] == 0) ||
         (header[5] == 2 && header[16] == 0 && header[17] == 3)))
        return XXDEBUGSCRIPT_DIE_ELF_SHARED;
    return XXDEBUGSCRIPT_DIE_DEFAULT;
}

static char *append_output_option(char *p, const char *prefix, const char *path)
{
    if (!path) return p;
    size_t length = strlen(prefix);
    memcpy(p, prefix, length);
    p += length;
    for (; *path; ++path) {
        if (*path == '\\' || *path == '"') *p++ = '\\';
        *p++ = *path;
    }
    *p++ = '"';
    *p++ = ';';
    return p;
}

static char *script_options(const char *defaults, const char *overrides, const char *file, const char *directory)
{
    size_t n_defaults = defaults ? strlen(defaults) : 0u;
    size_t n_overrides = overrides ? strlen(overrides) : 0u;
    size_t n_file = file ? strlen(file) : 0u;
    size_t n_directory = directory ? strlen(directory) : 0u;
    if (n_file > 32000u || n_directory > 32000u || n_overrides > 1048576u || n_defaults > 1048576u) return NULL;
    char *options = malloc(n_defaults + n_overrides + (n_file + n_directory) * 2u + 32u);
    if (!options) return NULL;
    char *p = options;
    if (n_defaults) {
        memcpy(p, defaults, n_defaults);
        p += n_defaults;
        *p++ = ';';
    }
    if (n_overrides) {
        memcpy(p, overrides, n_overrides);
        p += n_overrides;
        *p++ = ';';
    }
    p = append_output_option(p, "OUTFILE=\"", file);
    p = append_output_option(p, "OUTDIR=\"", directory);
    *p = '\0';
    return options;
}

static int copy_input(const char *source, const char *destination)
{
    xx_io_device *in = xx_io_file_open(source, "rb");
    if (!in) return 0;
    xx_io_device *out = xx_io_file_open(destination, "wb");
    unsigned char buffer[32768];
    ssize_t count = -1;
    if (out) {
        while ((count = xx_io_read(in, buffer, sizeof(buffer))) > 0)
            if (xx_io_write(out, buffer, (size_t)count) != count) break;
        if (xx_io_close(out) != 0) count = -1;
    }
    xx_io_close(in);
    return count == 0;
}

/* Resolve the requested output directory, or FILE.unpacked, to an absolute path. */
static char *output_root(const cxvolkolak_request *request)
{
    char *work = NULL;
    char *cwd = xx_fs_current_dir();
    const char *requested = request->output_dir;
    char *default_dir = NULL;
    if (!requested || !*requested) {
        size_t length = strlen(request->input);
        default_dir = malloc(length + sizeof(".unpacked"));
        if (default_dir) {
            memcpy(default_dir, request->input, length);
            memcpy(default_dir + length, ".unpacked", sizeof(".unpacked"));
        }
        requested = default_dir;
    }
    if (requested) {
        if (xx_fs_is_separator(requested[0]) || (requested[0] && requested[1] == ':'))
            work = xx_fs_path_native(requested);
        else
            work = xx_fs_path_join(cwd, requested);
    }
    free(default_dir);
    xx_mem_free(cwd);
    return work;
}

/* Create this run's new output directory. Each unpack needs a directory that
 * doesn't exist yet, so earlier results are never mixed in or overwritten.
 * On failure, say why and return NULL: the caller then doesn't list a
 * directory it didn't create. */
static char *make_output_root(const cxvolkolak_request *request, cxvolkolak_report report, void *context)
{
    char *work = output_root(request);
    if (!work) {
        emit(report, context, "Cannot create a new output directory: the path is unavailable");
        return NULL;
    }
    if (xx_fs_make_dir(work)) return work;
    if (xx_fs_is_dir(work)) {
        emit(report, context, "Cannot create a new output directory: %s already exists", work);
        emit(report, context, "Choose another output directory, or move or delete the existing one");
    } else if (xx_fs_exists(work)) {
        emit(report, context, "Cannot create a new output directory: %s already exists and is not a directory", work);
        emit(report, context, "Choose another output directory");
    } else {
        emit(report, context, "Cannot create a new output directory: %s", work);
        emit(report, context, "Check that its parent directory exists and can be written to");
    }
    xx_mem_free(work);
    return NULL;
}

static int unpack(const cxvolkolak_request *request, const xxdebugscript_die_route *route,
                  xxdebugscript_format format, char *unpacked, size_t unpacked_capacity,
                  cxvolkolak_report report, void *context)
{
    int status = 1;
    const char *error = NULL;
    char *work = NULL, *destination = NULL, *options = NULL, *carrier = NULL, *script_directory = NULL;
    xxdebug_script *runner = NULL;
    xxdebug *debugger = NULL;
    emulation_progress emulation = {NULL, -1};
    char *scripts = asset_root(request->program, request->scripts, "debugscripts", CXVOLKOLAK_SOURCE_SCRIPTS);
    char *script = xx_fs_path_join(scripts, route->script);
    if (!script || !xx_fs_is_file(script)) {
        emit(report, context, "Cannot find script %s", route->script);
        goto done;
    }
    if (route->runner == XXDEBUGSCRIPT_DIE_WINDOWS_UI) {
        emit(report, context, "Run with CXWindowsEmulator --ui-script \"%s\"", script);
        status = 3;
        goto done;
    }
    if (route->runner == XXDEBUGSCRIPT_DIE_WINDOWS_SCRIPT || route->runner == XXDEBUGSCRIPT_DIE_WIN16_SCRIPT) {
        const char *emulator = route->runner == XXDEBUGSCRIPT_DIE_WIN16_SCRIPT ? "CXWindows16Emulator" : "CXWindowsEmulator";
        if (route->options)
            emit(report, context, "Run with %s --script \"%s\" --script-options \"%s\"", emulator, script, route->options);
        else
            emit(report, context, "Run with %s --script \"%s\"%s%s", emulator, script,
                 route->argument ? " and pass " : "", route->argument ? route->argument : "");
        status = 3;
        goto done;
    }
    if (route->runner == XXDEBUGSCRIPT_DIE_DOS_SCRIPT) {
        if (route->options)
            emit(report, context, "Run with CXMSDOSEmulator --script \"%s\" --script-options \"%s\"", script, route->options);
        else
            emit(report, context, "Run with CXMSDOSEmulator --script \"%s\" and a working directory containing the existing SWAG files", script);
        status = 3;
        goto done;
    }

    if (xx_pd_is_stopped(request->progress)) {
        status = cancelled(request, NULL, report, context);
        goto done;
    }
    work = make_output_root(request, report, context);
    if (!work) goto done;

    const char *target = request->input;
    const char *output_option = NULL;
    const char *args[2] = {target, NULL};
    int argc = 1;
    if (route->runner == XXDEBUGSCRIPT_DIE_DOS_SFX || route->runner == XXDEBUGSCRIPT_DIE_DOS_FILE) {
        carrier = xx_fs_path_join(work, "INPUT.EXE");
        if (!carrier || !copy_input(target, carrier)) {
            emit(report, context, "Cannot stage the DOS input file");
            goto done;
        }
        target = carrier;
        args[0] = carrier;
        if (route->argument) args[argc++] = route->argument;
    }
    if (route->runner != XXDEBUGSCRIPT_DIE_DOS_SFX) {
        if (route->output_directory) {
            script_directory = xx_fs_path_join(work, route->output_directory);
            if (!script_directory) {
                emit(report, context, "Cannot prepare the script output directory");
                goto done;
            }
        }
        if (route->output_name) destination = xx_fs_path_join(work, route->output_name);
        if ((route->output_name && !destination) || (!destination && !script_directory)) {
            emit(report, context, "Cannot prepare the script output path");
            goto done;
        }
        output_option = destination;
        if (destination && script_directory) {
            size_t prefix = strlen(route->output_directory);
            if (strncmp(route->output_name, route->output_directory, prefix) == 0 &&
                xx_fs_is_separator(route->output_name[prefix]))
                output_option = route->output_name + prefix + 1u;
        }
    }
    options = script_options(route->options, request->script_options, output_option, script_directory);
    if (!options) {
        emit(report, context, "Cannot prepare the script options");
        goto done;
    }

    if (request->debug_emul && route->runner != XXDEBUGSCRIPT_DIE_DOS_SFX) {
        if (xxdebug_create(xxdebug_backend_emul(), NULL, &debugger) == XXDEBUG_OK)
            runner = xxdebug_script_new(debugger, target);
    } else {
        runner = xxdebug_script_new_emul_limited(target, UINT64_C(1000000000));
    }
    if (!runner) {
        emit(report, context, "Cannot initialize xxdebugscript with xxemul");
        goto done;
    }
    xxdebug_script_set_launch(runner, format, XXDEBUGSCRIPT_LAUNCH_CAPTURE_OUTPUT, argc, args, work);
    if (request->progress) {
        emulation.progress = request->progress;
        emulation.level = xx_pd_enter_level(request->progress, 0, "Emulating");
        /* The --debug-emul (xxdebug) target cannot poll yet: no cancel there. */
        (void)xxdebug_script_set_poll(runner, emulation_poll, &emulation);
    }
    if (!xxdebug_script_set_options(runner, options, &error) ||
        !xxdebug_script_run_file(runner, script, &error)) {
        if ((error && strcmp(error, XXDEBUGSCRIPT_CANCELLED) == 0) || xx_pd_is_stopped(request->progress)) {
            status = cancelled(request, work, report, context);
            goto done;
        }
        emit(report, context, "Unpack failed: %s", error ? error : "script error");
        goto done;
    }
    /* The poll runs every 200 ms: a stop asked for after the last one counts too. */
    if (xx_pd_is_stopped(request->progress)) {
        status = cancelled(request, work, report, context);
        goto done;
    }
    if ((destination && !xx_fs_is_file(destination)) ||
        (!destination && script_directory && !xx_fs_is_dir(script_directory)) ||
        (!destination && !script_directory && xxdebug_script_exit_code(runner) != 0)) {
        emit(report, context, "The script finished without a successful unpack");
        goto done;
    }
    emit(report, context, "Unpacked to %s", destination ? destination : script_directory ? script_directory : work);
    if (unpacked && unpacked_capacity && destination) snprintf(unpacked, unpacked_capacity, "%s", destination);
    if (request->result_output && request->result_output_capacity)
        snprintf(request->result_output, request->result_output_capacity, "%s", destination ? destination : script_directory ? script_directory : work);
    status = 0;
done:
    if (emulation.level >= 0) xx_pd_leave_level(emulation.progress, emulation.level);
    if (runner) xxdebug_script_free(runner);
    if (debugger) xxdebug_destroy(debugger);
    if (carrier) xx_fs_remove_tree(carrier);
    if (status && work && xx_fs_is_dir(work)) emit(report, context, "Output directory: %s", work);
    free(options);
    xx_mem_free(carrier);
    xx_mem_free(destination);
    xx_mem_free(script_directory);
    xx_mem_free(work);
    xx_mem_free(script);
    xx_mem_free(scripts);
    return status;
}

/* One Mach-O universal (fat) slice. */
typedef struct fat_slice {
    uint32_t cputype, cpusubtype, align;
    uint64_t offset, size;
    char label[32];
} fat_slice;

#define FAT_MAX_SLICES 64u

static uint32_t fat_u32(const unsigned char *p, int little)
{
    return little ? (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24
                  : (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | (uint32_t)p[3];
}

static uint64_t fat_u64(const unsigned char *p, int little)
{
    return little ? (uint64_t)fat_u32(p + 4, 1) << 32 | fat_u32(p, 1)
                  : (uint64_t)fat_u32(p, 0) << 32 | fat_u32(p + 4, 0);
}

static void fat_put32(unsigned char *p, uint32_t v, int little)
{
    for (int i = 0; i < 4; ++i) p[little ? i : 3 - i] = (unsigned char)(v >> (8 * i));
}

static void fat_put64(unsigned char *p, uint64_t v, int little)
{
    fat_put32(p + (little ? 4 : 0), (uint32_t)(v >> 32), little);
    fat_put32(p + (little ? 0 : 4), (uint32_t)v, little);
}

static void fat_arch_name(uint32_t cputype, uint32_t cpusubtype, char *name, size_t capacity)
{
    uint32_t sub = cpusubtype & 0x00ffffffu;
    const char *text = NULL;
    switch (cputype) {
    case 7: text = "i386"; break;
    case 0x01000007u: text = sub == 8 ? "x86_64h" : "x86_64"; break;
    case 12: text = sub == 9 ? "armv7" : sub == 11 ? "armv7s" : sub == 12 ? "armv7k" : "arm"; break;
    case 0x0100000cu: text = sub == 2 ? "arm64e" : "arm64"; break;
    case 0x0200000cu: text = "arm64_32"; break;
    case 18: text = "ppc"; break;
    case 0x01000012u: text = "ppc64"; break;
    default: break;
    }
    if (text) snprintf(name, capacity, "%s", text);
    else snprintf(name, capacity, "cpu%u_%u", (unsigned)cputype, (unsigned)sub);
}

/* Parse the fat header. Return the slice count, 0 when the header is not a
 * valid universal binary, and report the table width and byte order. */
static uint32_t fat_parse(xx_io_device *file, fat_slice *slices, int *wide, int *little)
{
    unsigned char header[8];
    int64_t total = xx_io_size(file);
    if (total < 8 || !xx_io_read_at(file, 0, header, sizeof(header))) return 0;
    uint32_t magic = fat_u32(header, 0);
    *little = magic == 0xbebafecau || magic == 0xbfbafecau;
    *wide = magic == 0xcafebabfu || magic == 0xbfbafecau;
    if (magic != 0xcafebabeu && magic != 0xcafebabfu && !*little) return 0;
    uint32_t count = fat_u32(header + 4, *little);
    if (!count || count > FAT_MAX_SLICES) return 0;
    size_t entry = *wide ? 32u : 20u;
    uint64_t table_end = 8u + (uint64_t)count * entry;
    for (uint32_t i = 0; i < count; ++i) {
        unsigned char e[32];
        if (!xx_io_read_at(file, (int64_t)(8u + i * entry), e, entry)) return 0;
        fat_slice *s = &slices[i];
        s->cputype = fat_u32(e, *little);
        s->cpusubtype = fat_u32(e + 4, *little);
        if (*wide) {
            s->offset = fat_u64(e + 8, *little);
            s->size = fat_u64(e + 16, *little);
            s->align = fat_u32(e + 24, *little);
        } else {
            s->offset = fat_u32(e + 8, *little);
            s->size = fat_u32(e + 12, *little);
            s->align = fat_u32(e + 16, *little);
        }
        if (s->offset < table_end || !s->size || s->offset > (uint64_t)total ||
            s->size > (uint64_t)total - s->offset || s->align > 30)
            return 0;
        char name[24];
        fat_arch_name(s->cputype, s->cpusubtype, name, sizeof(name));
        int duplicate = 0;
        for (uint32_t j = 0; j < i; ++j)
            if (slices[j].cputype == s->cputype && (slices[j].cpusubtype & 0x00ffffffu) == (s->cpusubtype & 0x00ffffffu))
                duplicate = 1;
        if (duplicate) snprintf(s->label, sizeof(s->label), "%s_%u", name, (unsigned)i + 1u);
        else snprintf(s->label, sizeof(s->label), "%s", name);
    }
    return count;
}

static int copy_range(xx_io_device *in, uint64_t offset, uint64_t size, xx_io_device *out)
{
    unsigned char buffer[65536];
    while (size) {
        size_t chunk = size < sizeof(buffer) ? (size_t)size : sizeof(buffer);
        if (!xx_io_read_at(in, (int64_t)offset, buffer, chunk) || xx_io_write(out, buffer, chunk) != (ssize_t)chunk)
            return 0;
        offset += chunk;
        size -= chunk;
    }
    return 1;
}

static int write_zeros(xx_io_device *out, uint64_t count)
{
    static const unsigned char zeros[4096];
    while (count) {
        size_t chunk = count < sizeof(zeros) ? (size_t)count : sizeof(zeros);
        if (xx_io_write(out, zeros, chunk) != (ssize_t)chunk) return 0;
        count -= chunk;
    }
    return 1;
}

static int64_t file_size(const char *path)
{
    xx_io_device *file = xx_io_file_open(path, "rb");
    if (!file) return -1;
    int64_t size = xx_io_size(file);
    xx_io_close(file);
    return size;
}

/* Rebuild the universal binary with the same table layout, order and
 * alignment. sources[i] names the replacement slice, or NULL to keep it. */
static int fat_rebuild(xx_io_device *input, const fat_slice *slices, uint32_t count, int wide, int little,
                       char *const *sources, const char *destination)
{
    uint64_t offsets[FAT_MAX_SLICES], sizes[FAT_MAX_SLICES];
    size_t entry = wide ? 32u : 20u;
    uint64_t position = 8u + (uint64_t)count * entry;
    for (uint32_t i = 0; i < count; ++i) {
        int64_t size = sources[i] ? file_size(sources[i]) : (int64_t)slices[i].size;
        if (size <= 0) return 0;
        uint64_t alignment = UINT64_C(1) << slices[i].align;
        position = (position + alignment - 1u) & ~(alignment - 1u);
        offsets[i] = position;
        sizes[i] = (uint64_t)size;
        position += sizes[i];
        if (!wide && position > UINT32_MAX) return 0;
    }
    xx_io_device *out = xx_io_file_open(destination, "wb");
    if (!out) return 0;
    unsigned char header[8];
    fat_put32(header, wide ? 0xcafebabfu : 0xcafebabeu, little);
    fat_put32(header + 4, count, little);
    int ok = xx_io_write(out, header, sizeof(header)) == (ssize_t)sizeof(header);
    for (uint32_t i = 0; ok && i < count; ++i) {
        unsigned char e[32] = {0};
        fat_put32(e, slices[i].cputype, little);
        fat_put32(e + 4, slices[i].cpusubtype, little);
        if (wide) {
            fat_put64(e + 8, offsets[i], little);
            fat_put64(e + 16, sizes[i], little);
            fat_put32(e + 24, slices[i].align, little);
            /* Keep the reserved field as it was in the input. */
            unsigned char reserved[4];
            if (xx_io_read_at(input, (int64_t)(8u + i * entry + 28u), reserved, 4)) memcpy(e + 28, reserved, 4);
        } else {
            fat_put32(e + 8, (uint32_t)offsets[i], little);
            fat_put32(e + 12, (uint32_t)sizes[i], little);
            fat_put32(e + 16, slices[i].align, little);
        }
        ok = xx_io_write(out, e, entry) == (ssize_t)entry;
    }
    uint64_t written = 8u + (uint64_t)count * entry;
    for (uint32_t i = 0; ok && i < count; ++i) {
        ok = write_zeros(out, offsets[i] - written);
        if (ok && sources[i]) {
            xx_io_device *slice = xx_io_file_open(sources[i], "rb");
            ok = slice && copy_range(slice, 0, sizes[i], out);
            if (slice) xx_io_close(slice);
        } else if (ok) {
            ok = copy_range(input, slices[i].offset, slices[i].size, out);
        }
        written = offsets[i] + sizes[i];
    }
    if (xx_io_close(out) != 0) ok = 0;
    return ok;
}

/* Prefix each report line with the slice's architecture. */
typedef struct slice_context {
    cxvolkolak_report report;
    void *context;
    const char *label;
} slice_context;

static void slice_report(void *context, const char *line)
{
    slice_context *slice = context;
    char text[4200];
    snprintf(text, sizeof(text), "[%s] %s", slice->label, line);
    slice->report(slice->context, text);
}

static int run_input(const cxvolkolak_request *request, DBase *database, xx_io_device *device, int allow_fat,
                     int overall, char *unpacked, size_t unpacked_capacity, cxvolkolak_report report, void *context);

/* overall: the progress level for the steps (-1 for none): the table, one
 * step per slice, then the rebuild. */
static int run_fat(const cxvolkolak_request *request, DBase *database, int overall, cxvolkolak_report report, void *context)
{
    fat_slice slices[FAT_MAX_SLICES];
    char *sources[FAT_MAX_SLICES] = {0};
    int wide = 0, little = 0, status = 1, unpacked_count = 0, failed = 0;
    char *work = NULL, *destination = NULL;
    xx_io_device *input = xx_io_file_open(request->input, "rb");
    uint32_t count = input ? fat_parse(input, slices, &wide, &little) : 0;
    if (!count) {
        emit(report, context, "Cannot read the universal binary's architecture table");
        goto done;
    }
    emit(report, context, "Universal binary: %u architecture%s", (unsigned)count, count == 1 ? "" : "s");
    if (request->progress && overall >= 0) request->progress->records[overall].total = (uint64_t)count + 2u;
    progress_text(request->progress, overall, 1, "Universal binary: %u slices", (unsigned)count);
    if (request->unpack) {
        work = make_output_root(request, report, context);
        if (!work) goto done;
    }
    for (uint32_t i = 0; i < count; ++i) {
        const fat_slice *s = &slices[i];
        slice_context prefixed = {report, context, s->label};
        if (xx_pd_is_stopped(request->progress)) {
            status = cancelled(request, work, report, context);
            goto done;
        }
        progress_text(request->progress, overall, 1u + i, "Slice %s (%u of %u)", s->label, (unsigned)i + 1u, (unsigned)count);
        emit(report, context, "Slice %u/%u: %s (offset %llu, size %llu)", (unsigned)i + 1u, (unsigned)count, s->label,
             (unsigned long long)s->offset, (unsigned long long)s->size);
        if (!request->unpack) {
            xx_io_device *sub = xx_io_sub_open_ro(input, (int64_t)s->offset, (int64_t)s->size);
            if (!sub) {
                emit(report, context, "Cannot read slice %s", s->label);
                failed = 1;
                continue;
            }
            cxvolkolak_request slice_request = *request;
            slice_request.slice = s->label;
            int scan_status = run_input(&slice_request, database, sub, 0, -1, NULL, 0, slice_report, &prefixed);
            xx_io_close(sub);
            if (scan_status == CXVOLKOLAK_STATUS_CANCELLED) {
                status = cancelled(request, work, report, context);
                goto done;
            }
            continue;
        }
        char name[48];
        snprintf(name, sizeof(name), "%s.macho", s->label);
        char *slice_path = xx_fs_path_join(work, name);
        xx_io_device *out = slice_path ? xx_io_file_open(slice_path, "wb") : NULL;
        int written = out && copy_range(input, s->offset, s->size, out);
        if (out && xx_io_close(out) != 0) written = 0;
        if (!written) {
            emit(report, context, "Cannot write slice %s", s->label);
            xx_mem_free(slice_path);
            failed = 1;
            break;
        }
        cxvolkolak_request slice_request = *request;
        slice_request.slice = s->label;
        slice_request.file_type = 0; /* The file type chosen applies to the universal binary; DIE detects each slice. */
        slice_request.input = slice_path;
        slice_request.output_dir = NULL;
        char result[4096] = "";
        int slice_status = run_input(&slice_request, database, NULL, 0, -1, result, sizeof(result), slice_report, &prefixed);
        if (slice_status == CXVOLKOLAK_STATUS_CANCELLED) {
            xx_mem_free(slice_path);
            status = cancelled(request, work, report, context);
            goto done;
        }
        if (slice_status == 0 && result[0]) {
            size_t length = strlen(result) + 1u;
            sources[i] = xx_mem_alloc(length);
            if (sources[i]) memcpy(sources[i], result, length);
            else failed = 1;
            ++unpacked_count;
        } else if (slice_status == 0) {
            emit(report, context, "Slice %s was unpacked to a directory; the rebuilt binary keeps it packed", s->label);
        } else if (slice_status == 3) {
            emit(report, context, "Slice %s is kept unchanged", s->label);
        } else {
            emit(report, context, "Slice %s could not be unpacked", s->label);
            failed = 1;
        }
        xx_mem_free(slice_path);
    }
    if (!request->unpack) {
        status = failed;
        goto done;
    }
    if (failed) goto done;
    if (!unpacked_count) {
        emit(report, context, "No slice of the universal binary needed unpacking");
        /* Only extracted slices are there; leave no output, like a thin file. */
        xx_fs_remove_tree(work);
        status = 3;
        goto done;
    }
    if (xx_pd_is_stopped(request->progress)) {
        status = cancelled(request, work, report, context);
        goto done;
    }
    progress_text(request->progress, overall, (uint64_t)count + 1u, "Rebuilding the universal binary");
    destination = xx_fs_path_join(work, "unpacked.macho");
    if (!destination || !fat_rebuild(input, slices, count, wide, little, sources, destination)) {
        emit(report, context, "Cannot rebuild the universal binary");
        goto done;
    }
    emit(report, context, "Rebuilt universal binary with %d unpacked slice%s", unpacked_count, unpacked_count == 1 ? "" : "s");
    emit(report, context, "Unpacked to %s", destination);
    if (request->result_output && request->result_output_capacity) snprintf(request->result_output, request->result_output_capacity, "%s", destination);
    progress_text(request->progress, overall, (uint64_t)count + 2u, "Done");
    status = 0;
done:
    if (status && work && xx_fs_is_dir(work)) emit(report, context, "Output directory: %s", work);
    for (uint32_t i = 0; i < FAT_MAX_SLICES; ++i) xx_mem_free(sources[i]);
    if (input) xx_io_close(input);
    xx_mem_free(destination);
    xx_mem_free(work);
    return status;
}

/* Scan request->input (or device, for an in-place slice) and run the
 * matching script. device is only used for scans, never for unpacking. */
static int run_input(const cxvolkolak_request *request, DBase *database, xx_io_device *device, int allow_fat,
                     int overall, char *unpacked, size_t unpacked_capacity, cxvolkolak_report report, void *context)
{
    xx_scan_options options;
    xx_scan_result result = {0};
    xxdebugscript_die_route chosen = {0};
    char *chosen_outfile = NULL;
    xx_scan_options_init(&options);
    options.use_custom_database = request->custom_database != 0;
    if (request->use_scan_flags) {
        options.deep_scan = (request->scan_flags & CXVOLKOLAK_SCAN_DEEP) != 0;
        options.heuristic_scan = (request->scan_flags & CXVOLKOLAK_SCAN_HEURISTIC) != 0;
        options.verbose = (request->scan_flags & CXVOLKOLAK_SCAN_VERBOSE) != 0;
        options.aggressive_scan = (request->scan_flags & CXVOLKOLAK_SCAN_AGGRESSIVE) != 0;
        options.hide_unknown = (request->scan_flags & CXVOLKOLAK_SCAN_HIDE_UNKNOWN) != 0;
        options.format_result = (request->scan_flags & CXVOLKOLAK_SCAN_FORMAT) != 0;
    }
    int status = 1;
    if (xx_pd_is_stopped(request->progress)) {
        status = cancelled(request, NULL, report, context);
        goto done;
    }
    /* XFT_UNKNOWN keeps automatic detection; the progress object lets the
     * scan report its levels and stop early. A slice is scanned in place,
     * where DiE takes no progress object: check before and after instead. */
    int scanned = device ? die_engine_scan_device(device, database, &options, &result)
                         : die_engine_scan_file_type_pd(request->input, database, &options,
                                                        request->file_type > XFT_UNKNOWN && request->file_type < XFT_COUNT ? (XFileType)request->file_type : XFT_UNKNOWN,
                                                        &result, request->progress);
    if (xx_pd_is_stopped(request->progress)) {
        status = cancelled(request, NULL, report, context);
        goto done;
    }
    if (!scanned) {
        emit(report, context, "DIE could not scan %s", request->input);
        goto done;
    }
    if (request->scanned) request->scanned(request->scanned_context, request->slice, &result);
    XFileType type = die_engine_result_file_type(&result);
    const char *format = xft_to_string(type);
    emit(report, context, "%s", format);
    unsigned char header[18] = {0};
    if (device) {
        (void)xx_io_read_at(device, 0, header, sizeof(header));
    } else {
        xx_io_device *file = xx_io_file_open(request->input, "rb");
        if (file) {
            (void)xx_io_read_at(file, 0, header, sizeof(header));
            xx_io_close(file);
        }
    }
    xxdebugscript_die_variant variant = elf_variant(request->input, header);
    const xxdebugscript_die_route *route = NULL;
    const xx_scan_record *route_hit = NULL;
    const char *required_companion = NULL;
    int ambiguous = 0;
    for (int i = 0; i < result.nCount; ++i) {
        const xx_scan_record *hit = &result.pRecords[i];
        if (!hit->name || !hit->type || hit->is_unknown) continue;
        const char *version = hit->version && *hit->version ? hit->version : NULL;
        const char *info = hit->info && *hit->info ? hit->info : NULL;
        emit(report, context, "%s: %s%s%s%s%s%s%s", hit->type, hit->name,
             version ? " (" : "", version ? version : "", version ? ")" : "",
             info ? " [" : "", info ? info : "", info ? "]" : "");
        if (hit->parent_id || hit->scan_part != XX_SCAN_PART_INPUT || hit->offset ||
            hit->is_heuristic || hit->is_aggressive_heuristic) continue;
        if (type == XFT_NE && strcmp(hit->type, "installer") == 0) {
            if (strcmp(hit->name, "Microsoft Internet Explorer Setup") == 0) required_companion = "install.bin";
            else if (strcmp(hit->name, "Microsoft Setup for Windows") == 0) required_companion = "_MSSETUP._Q_";
        }
        const xxdebugscript_die_route *candidate =
            xxdebugscript_die_lookup_result(format, hit->type, hit->name, version, info, variant);
        if (!candidate) continue;
        if (route && candidate->priority != route->priority) {
            if (candidate->priority > route->priority) {
                route = candidate;
                route_hit = hit;
                ambiguous = 0;
            }
        } else if (route && !candidate->output_name && !candidate->output_directory &&
                   (route->output_name || route->output_directory)) {
            route = candidate;
            route_hit = hit;
            ambiguous = 0;
        } else if (route && !route->output_name && !route->output_directory &&
                   (candidate->output_name || candidate->output_directory)) {
            continue;
        } else if (route && strcmp(route->script, candidate->script) != 0 &&
                   (!!(route->output_name || route->output_directory) ==
                    !!(candidate->output_name || candidate->output_directory))) {
            ambiguous = 1;
        } else if (!route) {
            route = candidate;
            route_hit = hit;
        }
    }
    /* A chosen script replaces DIE's choice; a universal binary still splits
     * into slices first, and each slice uses it. */
    if (request->script && *request->script && !(allow_fat && type == XFT_MACHOFAT)) {
        if (route && strcmp(route->script, request->script) == 0) chosen = *route;
        else {
            chosen.script = request->script;
            chosen_outfile = script_outfile(request, request->script);
            chosen.output_name = chosen_outfile;
        }
        route = &chosen;
        ambiguous = 0;
        emit(report, context, "Chosen script: %s", request->script);
    }
    /* An OUTFILE among the script options names the output file too, for a
     * route that writes one file into the work directory. */
    if (route && route->output_name && !route->output_directory && request->script_options) {
        char *outfile = option_text(request->script_options, "OUTFILE");
        if (plain_file_name(outfile)) {
            if (route != &chosen) chosen = *route;
            free(chosen_outfile);
            chosen_outfile = outfile;
            outfile = NULL;
            chosen.output_name = chosen_outfile;
            route = &chosen;
        }
        free(outfile);
    }
    if (allow_fat && type == XFT_MACHOFAT && (!route || (request->script && *request->script)) && !ambiguous) {
        status = run_fat(request, database, overall, report, context);
        goto done;
    }
    if (required_companion) {
        int present = cxvolkolak_companion_present(request->input, required_companion);
        int companion_status = cxvolkolak_companion_check(request, required_companion, present, report, context);
        if (companion_status) { status = companion_status; goto done; }
    }
    if (ambiguous) {
        emit(report, context, "DIE matched more than one unpacking script");
        status = request->unpack ? 3 : 0;
    } else if (!route) {
        emit(report, context, "No automatic unpacking script is registered for this detection");
        status = request->unpack ? 3 : 0;
    } else {
        emit(report, context, "Script: %s", route->script);
        if (request->unpack) {
            progress_text(request->progress, overall, 1, "Unpacking %s", base_name(request->input));
            status = unpack(request, route, guest_format(type, header), unpacked, unpacked_capacity, report, context);
            if (status == CXVOLKOLAK_STATUS_OK) {
                progress_text(request->progress, overall, 2, "Done");
                if (request->result_script && request->result_script_capacity)
                    snprintf(request->result_script, request->result_script_capacity, "%s", route->script);
                if (request->result_detection && request->result_detection_capacity && route_hit) {
                    const char *version = route_hit->version && *route_hit->version ? route_hit->version : NULL;
                    const char *info = route_hit->info && *route_hit->info ? route_hit->info : NULL;
                    char type_name[64];
                    /* "packer" -> "Packer", as the result tree shows it. */
                    snprintf(type_name, sizeof(type_name), "%s", route_hit->type);
                    if (type_name[0] >= 'a' && type_name[0] <= 'z') type_name[0] = (char)(type_name[0] - 'a' + 'A');
                    snprintf(request->result_detection, request->result_detection_capacity, "%s: %s%s%s%s%s%s%s", type_name, route_hit->name,
                             version ? " (" : "", version ? version : "", version ? ")" : "", info ? " [" : "", info ? info : "", info ? "]" : "");
                }
            }
        } else {
            status = 0;
        }
    }
done:
    free(chosen_outfile);
    xx_scan_result_free(&result);
    xx_scan_options_free(&options);
    return status;
}

int cxvolkolak_run(const cxvolkolak_request *request, cxvolkolak_report report, void *context)
{
    if (request->companion_error && request->companion_error_capacity) request->companion_error[0] = '\0';
    if (!request->input || !xx_fs_is_file(request->input)) {
        emit(report, context, "Select a readable input file");
        return 2;
    }
    char *database_path = asset_root(request->program, request->database, "db", CXVOLKOLAK_SOURCE_DB);
    DBase database = {0};
    int status = 1;
    if (!database_path || !db_load(&database, database_path, DB_MAIN)) {
        emit(report, context, "Cannot load the DIE database: %s", database_path ? database_path : "(unavailable)");
    } else if (request->custom_database && !load_custom_database(&database, database_path, report, context)) {
        status = 1;
    } else {
        db_sort(&database);
        /* Overall steps for a thin file: scan, unpack; run_fat resets them. */
        char text[64];
        snprintf(text, sizeof(text), "Scanning %s", base_name(request->input));
        int overall = xx_pd_enter_level(request->progress, 2, text);
        status = run_input(request, &database, NULL, 1, overall, NULL, 0, report, context);
        if (overall >= 0) xx_pd_leave_level(request->progress, overall);
    }
    db_free(&database);
    xx_mem_free(database_path);
    return status;
}
