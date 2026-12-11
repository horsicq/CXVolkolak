#include "app.h"

#include <cdisasm/cdisasm_common.h>
#include <xxbyte/xxbyte_common.h>
#include <xxemul/xxemul.h>
#include <xxfclib/global/xx_global.h>

#include <stdio.h>
#include <string.h>

const char *cxvolkolak_version(void)
{
    return CXVOLKOLAK_VERSION;
}

int cxvolkolak_library_info(char *buffer, size_t capacity)
{
    int written;
    if (!buffer || capacity == 0) return 1;
    buffer[0] = '\0';
    written = snprintf(buffer, capacity,
                       "cdisasm: %s\n"
                       "xxemul: %s\n"
                       "xxbyte: %s\n"
                       "xxdebug and xxdebugscript: emulator adapters\n"
                       "xxfclib: %s (default buffer: %zu bytes)\n",
                       cdisasm_version_string(), xxemul_status_string(XXEMUL_STATUS_OK), xxbyte_version(), XXFCLIB_VERSION_STRING, xx_get_buffer_size());
    buffer[capacity - 1] = '\0';
    return written < 0 || (size_t)written >= capacity;
}

static void print_help(const char *program_name)
{
    printf("CXVolkolak %s\n", cxvolkolak_version());
    printf("Usage: %s [--scan | --unpack] [--debug-emul] [--db PATH] [--scripts DIR] [--file-type TYPE] [--script NAME] [--script-options OPTIONS] [--output-dir DIR] FILE\n", program_name);
    puts("  --unpack     Run the matching script in xxemul (default)");
    puts("  --scan       Identify the file and show the selected script");
    puts("  --debug-emul Run the script through xxdebug's emulator backend");
    puts("  --db         Use a different DIE signature database");
    puts("  --scripts    Use a different script directory");
    puts("  --file-type TYPE Scan as this DIE file type (e.g. MACHO64, Binary; see --list-file-types)");
    puts("  --list-file-types List the file types DIE detects in FILE, as Detect It Easy's File type list (the last is DIE's choice)");
    puts("  --script NAME    Unpack with this script (e.g. MACH/packer_UPX_macos.ds) instead of DIE's choice");
    puts("  --script-options Set semicolon-separated NAME=value options for the matching script");
    puts("  --output-dir Create this directory for unpacked files (default: FILE.unpacked)");
    puts("  --help       Show this help");
    puts("  --version    Show the application version");
    puts("  --libraries  Show linked library information");
    puts("GUI and TUI frontends open their interface when run without options.");
}

static void report_line(void *context, const char *line)
{
    const char *companion_error = context;
    FILE *stream = companion_error && *companion_error && strcmp(line, companion_error) == 0 ? stderr : stdout;
    fprintf(stream, "%s\n", line);
    fflush(stream);
}

static void print_type(void *context, int id, const char *name)
{
    (void)context;
    (void)id;
    puts(name);
}

int cxvolkolak_cli_option(int argc, char **argv, const char *program_name)
{
    if (argc == 1) return -1;
    if (argc == 2 && (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0)) {
        print_help(program_name);
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        printf("CXVolkolak %s\n", cxvolkolak_version());
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--libraries") == 0) {
        char information[1024];
        if (cxvolkolak_library_info(information, sizeof(information)) != 0) {
            fputs("Could not format library information.\n", stderr);
            return 1;
        }
        fputs(information, stdout);
        return 0;
    }
    char companion_error[4096] = {0};
    cxvolkolak_request request = {.program = argv[0], .unpack = 1, .companion_error = companion_error, .companion_error_capacity = sizeof(companion_error)};
    int options = 1, list_types = 0;
    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        if (options && !strcmp(arg, "--")) options = 0;
        else if (options && !strcmp(arg, "--scan")) request.unpack = 0;
        else if (options && !strcmp(arg, "--unpack")) request.unpack = 1;
        else if (options && !strcmp(arg, "--debug-emul")) request.debug_emul = 1;
        else if (options && !strcmp(arg, "--db") && i + 1 < argc) request.database = argv[++i];
        else if (options && !strcmp(arg, "--scripts") && i + 1 < argc) request.scripts = argv[++i];
        else if (options && !strcmp(arg, "--script-options") && i + 1 < argc) request.script_options = argv[++i];
        else if (options && !strcmp(arg, "--script") && i + 1 < argc) request.script = argv[++i];
        else if (options && !strcmp(arg, "--list-file-types")) list_types = 1;
        else if (options && !strcmp(arg, "--file-type") && i + 1 < argc) {
            request.file_type = cxvolkolak_file_type_id(argv[++i]);
            if (request.file_type < 0) {
                fprintf(stderr, "Unknown file type: %s\n", argv[i]);
                return 2;
            }
        }
        else if (options && !strcmp(arg, "--output-dir") && i + 1 < argc) request.output_dir = argv[++i];
        else if (!(options && arg[0] == '-') && !request.input) request.input = arg;
        else {
            fprintf(stderr, "Invalid argument %s. Use %s --help.\n", arg, program_name);
            return 2;
        }
    }
    if (list_types) {
        if (!request.input) {
            fprintf(stderr, "--list-file-types needs a FILE. Use %s --help.\n", program_name);
            return 2;
        }
        if (cxvolkolak_file_types(request.input, print_type, NULL) < 0) {
            fprintf(stderr, "Cannot read %s\n", request.input);
            return 1;
        }
        return 0;
    }
    return cxvolkolak_run(&request, report_line, companion_error);
}
