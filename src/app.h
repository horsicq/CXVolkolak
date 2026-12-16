#ifndef CXVOLKOLAK_APP_H
#define CXVOLKOLAK_APP_H

#include <stddef.h>

const char *cxvolkolak_version(void);

/* Return 0 on success, 1 for an invalid or too-small buffer. */
int cxvolkolak_library_info(char *buffer, size_t capacity);

/* Return -1 for no options, otherwise print the requested information or
 * an argument error and return the process exit status. */
int cxvolkolak_cli_option(int argc, char **argv, const char *program_name);

struct xx_pd_struct;
struct xx_scan_result;

/* DIE scan flags for cxvolkolak_request.scan_flags; the same bits as
 * xxwidgets' XXWIDGETS_SCAN_* (Detect It Easy's Options > Scan). */
#define CXVOLKOLAK_SCAN_DEEP (1u << 0)
#define CXVOLKOLAK_SCAN_HEURISTIC (1u << 1)
#define CXVOLKOLAK_SCAN_VERBOSE (1u << 2)
#define CXVOLKOLAK_SCAN_AGGRESSIVE (1u << 3)
#define CXVOLKOLAK_SCAN_HIDE_UNKNOWN (1u << 4)
#define CXVOLKOLAK_SCAN_FORMAT (1u << 5)

/* cxvolkolak_run statuses (also the CLI exit codes). */
#define CXVOLKOLAK_STATUS_OK 0
#define CXVOLKOLAK_STATUS_FAILED 1
#define CXVOLKOLAK_STATUS_BAD_INPUT 2
#define CXVOLKOLAK_STATUS_NO_ROUTE 3 /* nothing to unpack, or another emulator is needed */
#define CXVOLKOLAK_STATUS_CANCELLED 4

typedef void (*cxvolkolak_report)(void *context, const char *line);
typedef struct cxvolkolak_request {
    const char *program, *input, *database, *scripts, *output_dir, *script_options;
    int unpack, debug_emul;
    /* Optional caller-owned buffer for a companion diagnostic. */
    char *companion_error;
    size_t companion_error_capacity;
    /* Optional progress and cancellation (xxfclib/data/xx_pd.h), owned by the
     * thread running cxvolkolak_run. Level 0 holds the overall steps; the DiE
     * scan and the emulation ("Emulating: N M instructions", updated about
     * every 200 ms) use the next levels. Once it is stopped, the run ends with
     * CXVOLKOLAK_STATUS_CANCELLED and removes the output directory it created. */
    struct xx_pd_struct *progress;
    /* Optional DIE scan settings. With use_scan_flags 0 the engine defaults
     * are used, as before. custom_database also loads the db_custom folder
     * beside the database folder (database "…/db" -> "…/db_custom"). */
    int use_scan_flags, custom_database;
    unsigned int scan_flags;
    /* Optional: called on the running thread after each DIE scan, with the
     * universal-binary slice it belongs to (NULL for the input itself). The
     * result is borrowed for the call. */
    void (*scanned)(void *context, const char *slice, const struct xx_scan_result *result);
    void *scanned_context;
    /* Set by the workflow for a universal-binary slice; leave NULL. */
    const char *slice;
    /* Optional caller buffers, filled when an unpack succeeds: the unpacked
     * file (or the directory the script wrote), the script that ran, and the
     * detection that chose it ("Packer: UPX (5.31) [NRV]"). For a universal
     * binary: the rebuilt file, and the last unpacked slice's script and
     * detection. A buffer too small gets a truncated text; NULL skips it. */
    char *result_output, *result_script, *result_detection;
    size_t result_output_capacity, result_script_capacity, result_detection_capacity;
    /* Optional: run this script ("MACH/packer_UPX_macos.ds", relative to the
     * scripts folder) instead of the one DIE's detection selects. The scan
     * still runs. Its output file is the one DIE's route names for the same
     * script, else the script's default OUTFILE option. For a universal
     * binary it applies to each slice. */
    const char *script;
    /* DIE's file type to scan the input as (XFileType; 0 is Automatic, DIE's
     * own choice), as Detect It Easy's File type list does. */
    int file_type;
} cxvolkolak_request;

/* Detect It Easy's File type list for input, as XFormats::setFileTypeComboBox
 * builds it: every concrete type DIE detects, from generic to specific
 * (Binary first, then executables, then archives and other formats); the
 * last is DIE's choice, which DIE selects. ids are XFileType. Returns the
 * count, or -1 when the file cannot be read. */
int cxvolkolak_file_types(const char *input, void (*fn)(void *context, int id, const char *name), void *context);
/* The XFileType named name (case-insensitive, as cxvolkolak_file_types gives
 * it), 0 for "Automatic" (DIE's choice), or -1 for an unknown name. */
int cxvolkolak_file_type_id(const char *name);

/* The scripts folder for input's format: "MACH", "PE", "NE", "MSDOS", "ELF",
 * "Amiga", "OS2" or "COM", read from its header (and a .com name). Returns
 * "" when none fits. */
const char *cxvolkolak_script_folder(const char *input);

/* Every *.ds script in that folder, sorted, as "FOLDER/name.ds": calls fn for
 * each and returns the count, or -1 when the folder cannot be read.
 * program and scripts are as in cxvolkolak_request. */
int cxvolkolak_list_scripts(const char *program, const char *scripts, const char *folder, void (*fn)(void *context, const char *script), void *context);

/* What the script says about itself (xxdebug_script_describe): its
 * description and default options, both malloc'd (free them). 0 with error
 * filled on failure. */
int cxvolkolak_describe_script(const char *program, const char *scripts, const char *script, char **description, char **default_options, char *error,
                               size_t error_capacity);

/* The full path of a script ("MACH/x.ds"); free() it. NULL on failure. */
char *cxvolkolak_script_path(const char *program, const char *scripts, const char *script);
/* The folder of the interface translations (cxvolkolak_<code>.po): the
 * installed share/CXVolkolak/translations beside the program, else the
 * source tree's translations/. The caller frees it with xx_mem_free; NULL
 * when there is no such folder. */
char *cxvolkolak_translations_dir(const char *program);

int cxvolkolak_run(const cxvolkolak_request *request, cxvolkolak_report report, void *context);

/* Return 1 when a same-directory, case-insensitive regular file exists,
 * 0 when absent, and -1 when the directory cannot be inspected. */
int cxvolkolak_companion_present(const char *input, const char *name);

/* Report a companion check result and return the unpack failure status, or 0. */
int cxvolkolak_companion_check(const cxvolkolak_request *request, const char *name, int present,
                               cxvolkolak_report report, void *context);

#endif
