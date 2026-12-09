#ifndef CXVOLKOLAK_APP_H
#define CXVOLKOLAK_APP_H

#include <stddef.h>

const char *cxvolkolak_version(void);

/* Return 0 on success, 1 for an invalid or too-small buffer. */
int cxvolkolak_library_info(char *buffer, size_t capacity);

/* Return -1 for no options, otherwise print the requested information or
 * an argument error and return the process exit status. */
int cxvolkolak_cli_option(int argc, char **argv, const char *program_name);

typedef void (*cxvolkolak_report)(void *context, const char *line);
typedef struct cxvolkolak_request {
    const char *program, *input, *database, *scripts, *output_dir, *script_options;
    int unpack, debug_emul;
    /* Optional caller-owned buffer for a companion diagnostic. */
    char *companion_error;
    size_t companion_error_capacity;
} cxvolkolak_request;

int cxvolkolak_run(const cxvolkolak_request *request, cxvolkolak_report report, void *context);

/* Return 1 when a same-directory, case-insensitive regular file exists,
 * 0 when absent, and -1 when the directory cannot be inspected. */
int cxvolkolak_companion_present(const char *input, const char *name);

/* Report a companion check result and return the unpack failure status, or 0. */
int cxvolkolak_companion_check(const cxvolkolak_request *request, const char *name, int present,
                               cxvolkolak_report report, void *context);

#endif
