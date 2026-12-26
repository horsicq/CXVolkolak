#if !defined(_WIN32) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif

#include "ui.h"
#include "about_png.h"
#include "app.h"
#include "scan_view.h"
#include "translation.h"
#include "unpack_summary.h"
#include <xxfclib/data/xx_pd.h>
#include <xxfclib/rt/xx_rt.h>
#include <xxfclib/memory/xx_memory.h>
#include <xxfclib/settings/xx_settings.h>
#include <xxfclib/scan/xx_scan.h>
#include <xxfclib/threads/xx_threads.h>
#include <xxwidgets/xxwidgets_context_options.h>
#include <xxwidgets/xxwidgets_options_pages.h>
#include <xxwidgets/xxwidgets_settings.h>
#include <xxwidgets/xxwidgets_process.h>
#include <xxwidgets/xxwidgets_file_name_bar.h>
#include <xxwidgets/xxwidgets_recent_files.h>
#include <xxwidgets/xxwidgets_combobox.h>
#include <xxwidgets/xxwidgets_scan_panel.h>
#include <xxwidgets/xxwidgets_script_panel.h>
#include <xxwidgets/xxwidgets_side_panel.h>

#include <stdint.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <limits.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

/* Smallest terminal for the TUI: the layout's own minimum is checked again
 * once the window exists (ui->minimum_columns/rows). */
#define MINIMUM_COLUMNS 64
#define MINIMUM_ROWS 24
#define TREE_MAX 1024

enum {
    ACTION_SCAN = 1,
    ACTION_UNPACK,
    ACTION_BROWSE,
    ACTION_BROWSE_OUTPUT,
    ACTION_QUIT,
    ACTION_OPTIONS,
    ACTION_LOG,
    ACTION_REPORT,
    ACTION_ABOUT,
    ACTION_SCRIPT_INFO,
    ACTION_RECENT
};

/* The Recent files list, kept in the settings as Detect It Easy keeps its
 * own: a string list, most recent first. */
#define RECENT_FILES_KEY "RecentFiles"

#define SCRIPTS_MAX 256
/* The embedded About picture (cmake/embed_file.cmake). */
extern const unsigned char cxvolkolak_about_png[];
extern const size_t cxvolkolak_about_png_size;
#define TYPES_MAX 64

typedef struct volkolak_ui {
    xxwidgets_app *app;
    /* The Detect It Easy layout: the File name and Output directory bars, the
     * scan panel (row E: Endianness, Mode, Architecture, Type; the result
     * tree; the scan bar), the right column (Unpack; Options, About, Exit)
     * and a status line. input, output and the buttons are the components'
     * own (borrowed) controls. */
    xxwidgets_widget *window, *input, *output, *status;
    xxwidgets_widget *browse, *browse_output, *unpack, *options, *about, *quit;
    xxwidgets_file_name_bar *file_bar;
    /* Recent files: the bar's own button, the list and the settings store
     * that keeps it between runs. */
    xxwidgets_widget *recent_button;
    xxwidgets_recent_files *recent;
    xx_settings *settings;
    xxwidgets_side_panel *side;
    int minimum_columns, minimum_rows;
    /* DIE's result view. scan, report and log are the panel's own (borrowed)
     * Scan, ">" and Log buttons. */
    xxwidgets_scan_panel *panel;
    xxwidgets_widget *scan, *report_button, *log;
    int ready, running, requested, finished, job_status;
    xxwidgets_backend backend;
    cxvolkolak_request request;
    char input_path[4096], output_path[4096], report[32768];
    char companion_error[4096];
    size_t report_size;
    xx_thread_t *worker;
    xx_mutex_t *mutex;
    xxwidgets_status failure;
    /* Unpack progress: the worker publishes into shared (under mutex) through
     * an xx_pd observer; the modal dialog shows snapshot and sets stop. */
    xx_pd_struct shared, snapshot;
    int stop_requested;
    int jobs_completed;
    /* The last job's result tree, written by the worker and read after the
     * join (no lock needed): parent-first nodes, their DIE categories. */
    size_t tree_count, tree_detections, tree_parent[TREE_MAX];
    char *tree_text[TREE_MAX];
    char tree_category[TREE_MAX][32];
    int tree_hide_unknown, have_facts;
    cxvolkolak_facts facts;
    long long started_ms;
    /* Options > Unpack and Fonts. */
    int debug_emul;
    /* Options > Appearance > Language: "System", "English" or a code; the
     * catalog in use (empty: English) and a catalog that failed to load. */
    char language[32];
    char catalog[1024];
    int catalog_failed;
    char script_options[1024];
    xxwidgets_font_options fonts;
    xxwidgets_shortcut_set shortcuts;
    size_t options_page;
    /* Filled by the workflow when an unpack succeeds (cxvolkolak_request). */
    char result_output[4096], result_script[256], result_detection[256];
    /* Advanced (the right column's checkbox): the script panel replaces the
     * Output directory bar and the scan panel. It lists the scripts in the
     * input format's folder (scripts[], "MACH/x.ds"); DIE's own choice, when
     * a scan named one, is marked and selected first. Unpack then runs the
     * chosen script with the changed settings. */
    xxwidgets_script_panel *script_panel;
    xxwidgets_widget *advanced;
    int advanced_on, scripts_stale;
    char *scripts[SCRIPTS_MAX];
    size_t script_count;
    char scripts_for[4096], detected_script[256], scanned_for[4096];
    char advanced_options[4096], unpack_options[6144];
    /* File type, as in Detect It Easy: the types DIE detects in types_for,
     * generic to specific, with the last (DIE's choice) selected; type_ids[]
     * are XFileType. Listed when the file name changes (types_stale) and
     * before each job; choosing one scans the file again as that type. */
    int type_ids[TYPES_MAX];
    size_t type_count;
    int types_stale;
    char types_for[4096];
#ifdef CXVOLKOLAK_UI_SMOKE
    /* File type: the list after the first scan, the type chosen, the second
     * scan's request.file_type. */
    int smoke_filetype, smoke_request_type, smoke_type_initial, smoke_types_before_scan;
    char smoke_types[512], smoke_type_chosen[64];
    int smoke_action, smoke_state, smoke_polls;
    int smoke_flags_set, smoke_main_polls;
    unsigned int smoke_flags;
    /* About: what the dialog's poll callback saw while it was open. */
    int smoke_about_polls, smoke_about_main_polls, smoke_about_closed;
    xxwidgets_status smoke_about_nested;
    char smoke_about_title[128], smoke_about_program[64], smoke_about_version[32];
    size_t smoke_about_items;
    xxwidgets_about_dialog *smoke_about;
    int smoke_cancel, smoke_cancel_sent, smoke_dialog_polls;
    char smoke_cancel_at[64];
    /* The unpack result dialog: polls seen, its title and Copy text. */
    int smoke_result_polls;
    char smoke_result_title[128], smoke_result_text[4096];
    /* Advanced: what the script panel showed before Unpack. */
    int smoke_advanced;
    char smoke_scripts[2048], smoke_chosen[256], smoke_description[512], smoke_settings[2048], smoke_changed[512], smoke_request_script[256], smoke_defaulted[512];
    const char *smoke_input, *smoke_output, *smoke_report;
    /* A scenario from CXVOLKOLAK_UI_SMOKE_SCENARIOS (private tests): its
     * action name and arguments, and its own state. */
    int smoke_scenario, smoke_argc;
    char **smoke_argv;
    void *smoke_scenario_state;
#endif
} volkolak_ui;

/* Right column item ids. */
enum { SIDE_UNPACK = 1, SIDE_ADVANCED, SIDE_OPTIONS, SIDE_ABOUT, SIDE_EXIT };

/* The scan panel in Detect It Easy's frame mode, with DIE's File type list,
 * without what CXVolkolak has no use for: the engine choice, Signatures,
 * Directory and the tag filters. */
#define PANEL_OPTIONS                                                                                                                       \
    (XXWIDGETS_SCAN_PANEL_ENGINE_ROW | XXWIDGETS_SCAN_PANEL_FIXED_CAPTIONS |                                                                \
     XXWIDGETS_SCAN_PANEL_HIDE_TAG_FILTERS | XXWIDGETS_SCAN_PANEL_HIDE_ENGINE | XXWIDGETS_SCAN_PANEL_HIDE_SIGNATURES |                       \
     XXWIDGETS_SCAN_PANEL_HIDE_DIRECTORY)

typedef struct ui_sizes {
    xxwidgets_metrics m;
    int bar, side, status, min_width, min_height, pref_width;
} ui_sizes;

static xxwidgets_status measure(volkolak_ui *ui, ui_sizes *s)
{
    int panel_width, panel_height, panel_pref, panel_pref_h, side_height, bar_width, status_width, script_width, script_height;
    xxwidgets_status result = xxwidgets_app_get_metrics(ui->app, &s->m);
    if (result == XXWIDGETS_OK) result = xxwidgets_file_name_bar_get_preferred_height(ui->file_bar, &s->bar);
    if (result == XXWIDGETS_OK) result = xxwidgets_file_name_bar_get_minimum_width(ui->file_bar, &bar_width);
    if (result == XXWIDGETS_OK) result = xxwidgets_side_panel_get_preferred_width(ui->side, &s->side);
    if (result == XXWIDGETS_OK) result = xxwidgets_side_panel_get_minimum_height(ui->side, &side_height);
    if (result == XXWIDGETS_OK) result = xxwidgets_scan_panel_get_minimum_size(ui->panel, &panel_width, &panel_height);
    if (result == XXWIDGETS_OK) result = xxwidgets_scan_panel_get_preferred_size(ui->panel, &panel_pref, &panel_pref_h);
    if (result == XXWIDGETS_OK) result = xxwidgets_widget_measure_text(ui->status, TR("Required companion file check failed."), &status_width, &s->status);
    if (result == XXWIDGETS_OK) result = xxwidgets_script_panel_get_minimum_size(ui->script_panel, &script_width, &script_height);
    if (result != XXWIDGETS_OK) return result;
    /* The script panel (Advanced, with its Output directory bar) takes the
     * scan panel's area: size the window for both views. */
    if (panel_width < script_width) panel_width = script_width;
    if (panel_height < script_height) panel_height = script_height;
    int left = panel_width + s->m.spacing + s->side;
    if (left < bar_width) left = bar_width;
    s->min_width = 2 * s->m.margin + left;
    s->min_height = 2 * s->m.margin + s->bar + s->m.spacing + (panel_height > side_height ? panel_height : side_height) + s->m.spacing + s->status;
    s->pref_width = 2 * s->m.margin + panel_pref + s->m.spacing + s->side;
    if (s->pref_width < s->min_width) s->pref_width = s->min_width;
    return XXWIDGETS_OK;
}

static int to_cells(int units, int cell)
{
    return cell > 0 ? (units + cell - 1) / cell : units;
}

/* The window in layout units (xxwidgets_widget_set_frame): on native
 * backends in points or pixels, in the terminal in text cells. */
static xxwidgets_status layout(volkolak_ui *ui)
{
    ui_sizes s;
    xxwidgets_rect bounds;
    if (!ui->ready) return XXWIDGETS_OK;
    xxwidgets_status result = measure(ui, &s);
    if (result == XXWIDGETS_OK) result = xxwidgets_widget_get_frame(ui->window, &bounds);
    if (result != XXWIDGETS_OK) return result;
    int width = bounds.width > s.min_width ? bounds.width : s.min_width;
    int height = bounds.height > s.min_height ? bounds.height : s.min_height;
    int m = s.m.margin, gap = s.m.spacing, inner = width - 2 * m;
    int y = m;
    result = xxwidgets_file_name_bar_set_bounds(ui->file_bar, (xxwidgets_rect){m, y, inner, s.bar});
    y += s.bar + gap;
    int status_y = height - m - s.status;
    int body = status_y - gap - y;
    if (result == XXWIDGETS_OK) result = xxwidgets_scan_panel_set_bounds(ui->panel, (xxwidgets_rect){m, y, inner - gap - s.side, body});
    if (result == XXWIDGETS_OK) result = xxwidgets_script_panel_set_bounds(ui->script_panel, (xxwidgets_rect){m, y, inner - gap - s.side, body});
    if (result == XXWIDGETS_OK) result = xxwidgets_side_panel_set_bounds(ui->side, (xxwidgets_rect){width - m - s.side, y, s.side, body});
    if (result == XXWIDGETS_OK) result = xxwidgets_widget_set_frame(ui->status, (xxwidgets_rect){m, status_y, inner, s.status});
    return result;
}

/* Minimum and starting size from the components' own sizes. */
static xxwidgets_status size_window(volkolak_ui *ui, int resize)
{
    ui_sizes s;
    xxwidgets_status result = measure(ui, &s);
    if (result != XXWIDGETS_OK) return result;
    ui->minimum_columns = to_cells(s.min_width, s.m.cell_width);
    ui->minimum_rows = to_cells(s.min_height, s.m.cell_height);
    result = xxwidgets_window_set_minimum_size(ui->window, ui->minimum_columns, ui->minimum_rows);
    /* A native window opens about 76 characters wide, room for a long path
     * and a result line, with a tree of about 14 lines; the terminal keeps
     * its size. */
    int start_width = 76 * s.m.cell_width;
    if (start_width < s.pref_width) start_width = s.pref_width;
    if (result == XXWIDGETS_OK && resize && !s.m.unit_is_cell)
        result = xxwidgets_widget_set_frame(ui->window, (xxwidgets_rect){0, 0, start_width, s.min_height + 11 * s.m.control_height});
    return result;
}

static void clear_tree(volkolak_ui *ui)
{
    for (size_t i = 0; i < ui->tree_count; ++i) free(ui->tree_text[i]);
    ui->tree_count = ui->tree_detections = 0;
    ui->have_facts = 0;
    memset(&ui->facts, 0, sizeof(ui->facts));
}

/* The tree as text for the ">" report window: one indented line per node. */
static char *tree_report(const volkolak_ui *ui)
{
    size_t size = 1;
    for (size_t i = 0; i < ui->tree_count; ++i) size += strlen(ui->tree_text[i]) + 2 * 16 + 1;
    char *text = malloc(size), *at = text;
    if (!text) return NULL;
    for (size_t i = 0; i < ui->tree_count; ++i) {
        size_t depth = 0;
        for (size_t p = ui->tree_parent[i]; p != SIZE_MAX && depth < 16; p = ui->tree_parent[p]) ++depth;
        for (size_t d = 0; d < depth; ++d) at += sprintf(at, "  ");
        at += sprintf(at, "%s\n", ui->tree_text[i]);
    }
    *at = 0;
    return text;
}

static xxwidgets_status show_tree(volkolak_ui *ui)
{
    xxwidgets_tree_node nodes[TREE_MAX];
    xxwidgets_tree_color colors[TREE_MAX];
    for (size_t i = 0; i < ui->tree_count; ++i) {
        nodes[i] = (xxwidgets_tree_node){ui->tree_parent[i], ui->tree_text[i], 1};
        colors[i] = xxwidgets_scan_result_color(ui->tree_category[i]);
    }
    char *report = tree_report(ui);
    xxwidgets_status result = xxwidgets_scan_panel_clear(ui->panel);
    if (result == XXWIDGETS_OK && ui->tree_count)
        result = xxwidgets_scan_panel_set_tree(ui->panel, nodes, colors, ui->tree_count, ui->tree_detections, report ? report : "");
    free(report);
    if (result == XXWIDGETS_OK && ui->have_facts)
        result = xxwidgets_scan_panel_set_file_info(ui->panel, ui->facts.endianness, ui->facts.mode, ui->facts.architecture, ui->facts.type);
    if (result == XXWIDGETS_OK) result = xxwidgets_scan_panel_set_elapsed(ui->panel, xx_rt_clock_ms() - ui->started_ms);
    return result;
}

static xxwidgets_status show_report(volkolak_ui *ui)
{
    xxwidgets_status result = show_tree(ui);
    if (result != XXWIDGETS_OK) return result;
    result = xxwidgets_widget_set_enabled(ui->log, ui->report_size != 0);
    if (result != XXWIDGETS_OK) return result;
    const char *status = ui->companion_error[0] ? TR("Required companion file check failed.") :
        ui->job_status == CXVOLKOLAK_STATUS_CANCELLED ? (ui->request.unpack ? TR("Unpack cancelled.") : TR("Scan cancelled.")) :
        ui->job_status ? TR("See the result for details.") :
        ui->request.unpack ? TR("Unpack complete.") : TR("Scan complete.");
    return xxwidgets_widget_set_text(ui->status, status);
}

static void append_report(void *context, const char *line)
{
    volkolak_ui *ui = context;
    size_t remaining = sizeof(ui->report) - ui->report_size;
    int written = snprintf(ui->report + ui->report_size, remaining, "%s\n", line);
    if (written > 0) ui->report_size += (size_t)written < remaining ? (size_t)written : remaining - 1;
}

typedef struct tree_context {
    volkolak_ui *ui;
    size_t base;
    const char *slice;
} tree_context;

/* cxvolkolak_result_tree callback on the worker: append one node. A slice's
 * roots are marked with its architecture. */
static int tree_add(size_t parent, const char *text, const char *category, void *user)
{
    tree_context *tree = user;
    volkolak_ui *ui = tree->ui;
    if (ui->tree_count >= TREE_MAX) return 0;
    size_t length = strlen(text) + (tree->slice ? strlen(tree->slice) + 3 : 0) + 1;
    char *copy = malloc(length);
    if (!copy) return 0;
    if (tree->slice && parent == SIZE_MAX) snprintf(copy, length, "[%s] %s", tree->slice, text);
    else snprintf(copy, length, "%s", text);
    size_t index = ui->tree_count++;
    ui->tree_text[index] = copy;
    ui->tree_parent[index] = parent == SIZE_MAX ? SIZE_MAX : tree->base + parent;
    snprintf(ui->tree_category[index], sizeof(ui->tree_category[index]), "%s", category);
    if (*category) ++ui->tree_detections;
    return 1;
}

/* cxvolkolak_request.scanned, on the worker after each DIE scan. */
static void job_scanned(void *context, const char *slice, const xx_scan_result *result)
{
    volkolak_ui *ui = context;
    tree_context tree = {ui, ui->tree_count, slice};
    if (!slice && !ui->have_facts) ui->have_facts = cxvolkolak_file_facts(ui->input_path, result, &ui->facts);
    (void)cxvolkolak_result_tree(result, ui->tree_hide_unknown, tree_add, &tree);
}

#ifdef CXVOLKOLAK_UI_SMOKE
/* The status of a running emulation, or NULL. Call with the mutex locked. */
static const char *smoke_emulation_status(const volkolak_ui *ui)
{
    for (int level = 0; level < XX_PD_LEVELS; ++level) {
        const xx_pd_record *record = &ui->shared.records[level];
        if (record->is_busy && strncmp(record->status, "Emulating", 9) == 0 && record->current) return record->status;
    }
    return NULL;
}
#endif

/* Runs on the worker after each progress update and on every stop check:
 * publish a snapshot for the dialog and return the dialog's stop request. */
static bool job_observer(const xx_pd_struct *progress, void *context)
{
    volkolak_ui *ui = context;
    xx_mutex_lock(ui->mutex);
    memcpy(ui->shared.records, progress->records, sizeof(ui->shared.records));
#ifdef CXVOLKOLAK_UI_SMOKE
    /* unpack-cancel: a fast emulation would end before the dialog's next
     * update, so hold it (5 s at most) until the dialog has cancelled. */
    for (int wait = 0; wait < 500 && ui->smoke_cancel && !ui->smoke_cancel_sent && smoke_emulation_status(ui); ++wait) {
        xx_mutex_unlock(ui->mutex);
        xx_thread_sleep(10);
        xx_mutex_lock(ui->mutex);
    }
#endif
    int stop = ui->stop_requested;
    xx_mutex_unlock(ui->mutex);
    return stop != 0;
}

static int run_job(void *context)
{
    volkolak_ui *ui = context;
    xx_pd_struct progress = xx_pd_init();
    xx_pd_observer previous = {0};
    if (ui->request.unpack) {
        ui->request.progress = &progress;
        previous = xx_pd_set_observer(&progress, job_observer, ui);
    }
    ui->job_status = cxvolkolak_run(&ui->request, append_report, ui);
    if (ui->request.unpack) {
        (void)xx_pd_set_observer(previous.progress, previous.callback, previous.user_data);
        ui->request.progress = NULL;
    }
    xx_mutex_lock(ui->mutex);
    ui->finished = 1;
    xx_mutex_unlock(ui->mutex);
    return 0;
}

#ifdef CXVOLKOLAK_UI_SMOKE
static void smoke_dialog_update(volkolak_ui *ui);
#endif

/* xxwidgets_process_dialog callback, on the UI thread every ~30 ms. */
static xxwidgets_status dialog_update(void *context, int stop_requested, xx_pd_struct *progress, int *finished)
{
    volkolak_ui *ui = context;
#ifdef CXVOLKOLAK_UI_SMOKE
    smoke_dialog_update(ui);
#endif
    xx_mutex_lock(ui->mutex);
    if (stop_requested) ui->stop_requested = 1;
    memcpy(progress->records, ui->shared.records, sizeof(progress->records));
    *finished = ui->finished;
    xx_mutex_unlock(ui->mutex);
    return XXWIDGETS_OK;
}

/* Unpack with the modal progress dialog. It appears if the job runs longer
 * than 1 s, disables the window, and its Cancel stops the job. */
#ifdef CXVOLKOLAK_UI_SMOKE
static int smoke_result_poll(xxwidgets_widget *window, void *user);
#endif

/* After a successful unpack: what was unpacked, how, and what came out. */
static xxwidgets_status unpack_result_dialog(volkolak_ui *ui)
{
    const char *name = ui->input_path;
    for (const char *p = ui->input_path; *p; ++p)
        if (*p == '/' || *p == '\\') name = p + 1;
    long long before = cxvolkolak_file_size(ui->input_path), after = cxvolkolak_file_size(ui->result_output);
    char size[128] = "", a[32], b[32], heading[512], time_text[32], unpacker[320];
    if (before > 0 && after >= 0) {
        cxvolkolak_size_text(before, a, sizeof(a));
        cxvolkolak_size_text(after, b, sizeof(b));
        /* Unpacked files usually grow: say how many times; else by how much
         * they shrank. */
        if (after >= before) snprintf(size, sizeof(size), TRF("%s \u2192 %s (%.1f\u00d7 larger)"), a, b, (double)after / (double)before);
        else snprintf(size, sizeof(size), TRF("%s \u2192 %s (%.1f%% smaller)"), a, b, ((double)before - (double)after) * 100.0 / (double)before);
    } else if (before > 0) {
        cxvolkolak_size_text(before, a, sizeof(a));
        snprintf(size, sizeof(size), TRF("%s \u2192 a directory"), a);
    }
    cxvolkolak_binary_info info;
    int known = cxvolkolak_binary_info_read(ui->result_output, &info);
    long long elapsed = (long long)(xx_rt_clock_ms() - ui->started_ms);
    snprintf(time_text, sizeof(time_text), TRF("%.1f s"), (double)elapsed / 1000.0);
    snprintf(unpacker, sizeof(unpacker), "%s (%s)", ui->result_script[0] ? ui->result_script : TR("unknown script"),
             ui->request.debug_emul ? TR("xxdebug emulator adapter") : TR("xxemul emulator"));
    snprintf(heading, sizeof(heading), TRF("%s has been unpacked"), name);
    xxwidgets_result_row rows[8];
    size_t count = 0;
    rows[count++] = (xxwidgets_result_row){TR("File"), ui->input_path};
    if (size[0]) rows[count++] = (xxwidgets_result_row){TR("Size"), size};
    if (ui->result_detection[0]) rows[count++] = (xxwidgets_result_row){TR("Detected"), ui->result_detection};
    rows[count++] = (xxwidgets_result_row){TR("Unpacker used"), unpacker};
    if (known && info.format[0]) rows[count++] = (xxwidgets_result_row){TR("Format"), info.format};
    if (known) rows[count++] = (xxwidgets_result_row){TR("Relocs"), info.relocations};
    rows[count++] = (xxwidgets_result_row){TR("Time"), time_text};
    rows[count++] = (xxwidgets_result_row){TR("Output"), ui->result_output};
    char copy[4096];
    size_t used = (size_t)snprintf(copy, sizeof(copy), "%s\n", heading);
    for (size_t i = 0; i < count && used < sizeof(copy); ++i)
        used += (size_t)snprintf(copy + used, sizeof(copy) - used, "%s: %s\n", rows[i].caption, rows[i].value);
    xxwidgets_result_dialog_content content = {TR("Unpack complete"), heading, NULL, rows, count, copy, TR("OK"), NULL, NULL};
#ifdef CXVOLKOLAK_UI_SMOKE
    snprintf(ui->smoke_result_text, sizeof(ui->smoke_result_text), "%s", copy);
    content.poll = smoke_result_poll;
    content.poll_user = ui;
#endif
    return xxwidgets_result_dialog(ui->window, &content);
}

static xxwidgets_status unpack_with_dialog(volkolak_ui *ui)
{
    char title[256];
    const char *name = ui->input_path;
    for (const char *p = ui->input_path; *p; ++p)
        if (*p == '/' || *p == '\\') name = p + 1;
    snprintf(title, sizeof(title), TRF("Unpacking %s"), name);
    ui->snapshot = xx_pd_init();
    xxwidgets_status result = xxwidgets_process_dialog(ui->window, title, &ui->snapshot, dialog_update, ui);
    /* On a UI failure or quit the dialog returns early: stop the job. */
    xx_mutex_lock(ui->mutex);
    if (!ui->finished) ui->stop_requested = 1;
    xx_mutex_unlock(ui->mutex);
    xx_thread_join(ui->worker, NULL);
    ui->worker = NULL;
    ++ui->jobs_completed;
    xxwidgets_status shown = show_report(ui);
    if (result == XXWIDGETS_OK && shown == XXWIDGETS_OK && ui->job_status == CXVOLKOLAK_STATUS_OK && ui->result_output[0]) shown = unpack_result_dialog(ui);
    return result != XXWIDGETS_OK ? result : shown;
}

#ifdef CXVOLKOLAK_UI_SMOKE
static int smoke_about_poll(xxwidgets_widget *window, void *user);
#endif

/* About: xxwidgets' modal About dialog in the Detect It Easy layout (Info and
 * Libraries tabs on native desktops, text in the terminal). */
static xxwidgets_status about_dialog(volkolak_ui *ui)
{
    static const char license[] =
        "MIT License\n\nCopyright (c) 2026 Hors\n\n"
        "Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated "
        "documentation files (the Software), to deal in the Software without restriction, including without limitation the "
        "rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to "
        "permit persons to whom the Software is furnished to do so, subject to the following conditions:\n\n"
        "The above copyright notice and this permission notice shall be included in all copies or substantial portions of "
        "the Software.\n\n"
        "THE SOFTWARE IS PROVIDED AS IS, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE "
        "WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR "
        "COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR "
        "OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.";
    /* As Detect It Easy's About (XAboutWidget): Follow me, the Info lines
     * (values that are not URLs are copied on click), Social Media. */
    static const char *const social[][2] = {
        {"GitHub", "https://github.com/horsicq"}, {"X", "https://x.com/horsicq"}, {"YouTube", "https://www.youtube.com/@funreverseengineering"}};
    static const char *const info[][3] = {{N_("Bugreports:"), "horsicq@gmail.com", "mailto:horsicq@gmail.com"},
                                          {N_("Website:"), "http://ntinfo.biz", "http://ntinfo.biz"},
                                          {N_("Donate(Paypal):"), "ntinfo.re@gmail.com", "ntinfo.re@gmail.com"},
                                          {N_("Donate(BTC):"), "3DqddVBX9PKqMvNPXZ3gPHBNNRtD9CnmJo", "3DqddVBX9PKqMvNPXZ3gPHBNNRtD9CnmJo"},
                                          {N_("Source code:"), "https://github.com/horsicq/CXVolkolak", "https://github.com/horsicq/CXVolkolak"}};
    static const char *const media[][2] = {{"Telegram", "https://www.t.me/horsicq"}, {"Discord", "https://discord.com/users/641741884095725569"}};
    xxwidgets_about_dialog *about = NULL;
    char line[256], libraries[1024];
    xxwidgets_status result = xxwidgets_about_dialog_create(&about);
#define ABOUT(call)                                \
    do {                                           \
        if (result == XXWIDGETS_OK) result = call; \
    } while (0)
    ABOUT(xxwidgets_about_dialog_set_text(about, XXWIDGETS_ABOUT_TITLE, TR("About CXVolkolak")));
    ABOUT(xxwidgets_about_dialog_set_text(about, XXWIDGETS_ABOUT_CLOSE_LABEL, TR("OK")));
    ABOUT(xxwidgets_about_dialog_set_text(about, XXWIDGETS_ABOUT_PROGRAM_NAME, "CXVolkolak"));
    ABOUT(xxwidgets_about_dialog_set_text(about, XXWIDGETS_ABOUT_VERSION, cxvolkolak_version()));
    ABOUT(xxwidgets_about_dialog_set_text(about, XXWIDGETS_ABOUT_DESCRIPTION,
                                          TR("Unpacker for packed executables: Detect It Easy finds the packer, an xxdebugscript script "
                                             "unpacks it in the xxemul emulator.")));
    ABOUT(xxwidgets_about_dialog_set_text(about, XXWIDGETS_ABOUT_COPYRIGHT, "Copyright (c) 2026 Hors"));
    ABOUT(xxwidgets_about_dialog_set_text(about, XXWIDGETS_ABOUT_WEBSITE, "https://github.com/horsicq/CXVolkolak"));
    ABOUT(xxwidgets_about_dialog_set_text(about, XXWIDGETS_ABOUT_LICENSE, license));
    ABOUT(xxwidgets_about_dialog_set_text(about, XXWIDGETS_ABOUT_BUILD_DATE, __DATE__ " " __TIME__));
    for (size_t i = 0; i < sizeof(social) / sizeof(*social); ++i)
        ABOUT(xxwidgets_about_dialog_add_item(about, XXWIDGETS_ABOUT_ITEM_SOCIAL, social[i][0], NULL, social[i][1]));
    snprintf(line, sizeof(line), "CXVolkolak v%s", cxvolkolak_version());
    ABOUT(xxwidgets_about_dialog_add_item(about, XXWIDGETS_ABOUT_ITEM_INFO, line, NULL, NULL));
    /* __DATE__ is "Mmm dd yyyy": the copyright runs to the build year. */
    snprintf(line, sizeof(line), "Copyright (C) 2026-%s Hors", &__DATE__[7]);
    if (strcmp(&__DATE__[7], "2026") == 0) snprintf(line, sizeof(line), "Copyright (C) 2026 Hors");
    ABOUT(xxwidgets_about_dialog_add_item(about, XXWIDGETS_ABOUT_ITEM_INFO, line, NULL, NULL));
    for (size_t i = 0; i < sizeof(info) / sizeof(*info); ++i)
        ABOUT(xxwidgets_about_dialog_add_item(about, XXWIDGETS_ABOUT_ITEM_INFO, TR(info[i][0]), info[i][1], info[i][2]));
    /* Libraries: "name: detail" lines from the command line's --version. */
    if (result == XXWIDGETS_OK && cxvolkolak_library_info(libraries, sizeof(libraries)) == 0) {
        for (char *at = libraries, *end; result == XXWIDGETS_OK && *at; at = end) {
            end = strchr(at, '\n');
            if (end) *end++ = '\0';
            else end = at + strlen(at);
            char *colon = strchr(at, ':');
            if (!*at) continue;
            if (colon) {
                colon[1] = '\0';
                ABOUT(xxwidgets_about_dialog_add_item(about, XXWIDGETS_ABOUT_ITEM_LIBRARY, at, colon + 2, NULL));
            } else ABOUT(xxwidgets_about_dialog_add_item(about, XXWIDGETS_ABOUT_ITEM_LIBRARY, at, NULL, NULL));
        }
    }
    ABOUT(xxwidgets_about_dialog_add_item(about, XXWIDGETS_ABOUT_ITEM_LIBRARY, "xxwidgets:", TR("native widgets and dialogs"), NULL));
    ABOUT(xxwidgets_about_dialog_add_item(about, XXWIDGETS_ABOUT_ITEM_LIBRARY, "Detect It Easy:", TR("signature database"), NULL));
    for (size_t i = 0; i < sizeof(media) / sizeof(*media); ++i)
        ABOUT(xxwidgets_about_dialog_add_item(about, XXWIDGETS_ABOUT_ITEM_SOCIAL_MEDIA, media[i][0], NULL, media[i][1]));
    /* Detect It Easy's picture; an undecodable one leaves the text layout. */
    if (result == XXWIDGETS_OK) {
        unsigned char *rgba = NULL;
        unsigned int width = 0, height = 0;
        if (cxvolkolak_png_decode_rgba(cxvolkolak_about_png, cxvolkolak_about_png_size, &rgba, &width, &height)) {
            result = xxwidgets_about_dialog_set_image(about, rgba, width, height, (size_t)width * 4);
            xx_rt_free(rgba);
        }
    }
#ifdef CXVOLKOLAK_UI_SMOKE
    ui->smoke_about = about;
    ABOUT(xxwidgets_about_dialog_set_poll(about, smoke_about_poll, ui));
#endif
    ABOUT(xxwidgets_about_dialog_show(about, ui->window));
#undef ABOUT
#ifdef CXVOLKOLAK_UI_SMOKE
    if (result == XXWIDGETS_OK) ui->smoke_about_closed = 1;
    ui->smoke_about = NULL;
#endif
    if (about) (void)xxwidgets_about_dialog_destroy(about);
    return result;
}

/* Options: Detect It Easy's common dialog with its Scan and Fonts pages and
 * CXVolkolak's Unpack page. Scan edits the scan bar's Flags and Database. */
static void save_language(volkolak_ui *ui);
static void recent_save(volkolak_ui *ui);
#define LANGUAGE_KEY "Language"
/* The language before any choice: the system's, as in Detect It Easy. The
 * smoke build starts in English so its checks see the English captions. */
#ifdef CXVOLKOLAK_UI_SMOKE
#define DEFAULT_LANGUAGE XXWIDGETS_TR_ENGLISH
#else
#define DEFAULT_LANGUAGE XXWIDGETS_TR_SYSTEM
#endif

/* The other settings, by the names of their options. */
#define KEY_SCAN_FLAGS "Scan/Flags"
#define KEY_SCAN_DATABASES "Scan/Databases"
#define KEY_DEBUG_EMUL "Unpack/DebugEmulator"
#define KEY_SCRIPT_OPTIONS "Unpack/ScriptOptions"
#define KEY_STAY_ON_TOP "View/StayOnTop"
#define KEY_REMEMBER_SIZE "View/RememberSize"
#define KEY_WINDOW_SIZE "View/WindowSize"
#define KEY_STYLE "View/Style"
#define KEY_REMEMBER_RECENT "View/RememberRecent"
#define KEY_RECENT_LIMIT "View/RecentLimit"
#define KEY_FONTS "Font/"
#define KEY_SHORTCUTS "Shortcuts/"

static const xxwidgets_shortcut_command shortcut_commands[] = {{"scan", N_("Scan"), "Ctrl+R", ACTION_SCAN},
                                                               {"unpack", N_("Unpack"), "Ctrl+U", ACTION_UNPACK},
                                                               {"open", N_("Open executable"), "", ACTION_BROWSE},
                                                               {"recent", N_("Recent files"), "", ACTION_RECENT},
                                                               {"log", N_("Log"), "", ACTION_LOG},
                                                               {"options", N_("Options"), "Ctrl+O", ACTION_OPTIONS},
                                                               {"about", N_("About"), "F1", ACTION_ABOUT},
                                                               {"exit", N_("Exit"), "Ctrl+Q", ACTION_QUIT}};
#define SHORTCUT_COUNT (sizeof(shortcut_commands) / sizeof(*shortcut_commands))
static const char *const style_ids[] = {"system", "light", "dark"};
static const char *const recent_limits[] = {"10", "5", "20"};
#define CHOICES(array) (sizeof(array) / sizeof(*(array)))

/* The index of a stored choice; the first one is the default. */
static int stored_choice(const volkolak_ui *ui, const char *key, const char *const *items, size_t count)
{
    char text[32];
    if (xxwidgets_settings_get_text(ui->settings, key, text, sizeof(text)))
        for (size_t i = 0; i < count; ++i)
            if (!strcmp(text, items[i])) return (int)i;
    return 0;
}

static xxwidgets_status store_choice(volkolak_ui *ui, const char *key, const char *const *items, int choice)
{
    return xxwidgets_settings_set_text(ui->settings, key, choice > 0 ? items[choice] : "");
}

static int stored_bits(const volkolak_ui *ui, const char *key, unsigned int *bits)
{
    char text[32], *end;
    unsigned long value;
    if (!xxwidgets_settings_get_text(ui->settings, key, text, sizeof(text))) return 0;
    value = strtoul(text, &end, 10);
    if (end == text || *end || value > 0xffffffffUL) return 0;
    *bits = (unsigned int)value;
    return 1;
}

static xxwidgets_status store_bits(volkolak_ui *ui, const char *key, unsigned int bits)
{
    char text[32];
    snprintf(text, sizeof(text), "%u", bits);
    return xxwidgets_settings_set_text(ui->settings, key, text);
}

/* The keys, and the tooltips that name them. */
static xxwidgets_status apply_shortcuts(volkolak_ui *ui)
{
    const struct {
        xxwidgets_widget *widget;
        int action;
        const char *text;
    } tips[] = {{ui->scan, ACTION_SCAN, TR("Scan (Ctrl+R)")},
                {ui->unpack, ACTION_UNPACK, TR("Scan and unpack (Ctrl+U)")},
                {ui->options, ACTION_OPTIONS, TR("Options (Ctrl+O)")},
                {ui->about, ACTION_ABOUT, TR("About (F1)")},
                {ui->quit, ACTION_QUIT, TR("Exit (Ctrl+Q)")}};
    xxwidgets_status result = XXWIDGETS_OK;
    char caption[256];
    for (size_t i = 0; result == XXWIDGETS_OK && i < sizeof(tips) / sizeof(*tips); ++i) {
        xxwidgets_shortcut_set_caption(&ui->shortcuts, tips[i].action, tips[i].text, caption, sizeof(caption));
        result = xxwidgets_widget_set_tooltip(tips[i].widget, caption);
    }
    return result == XXWIDGETS_OK ? xxwidgets_shortcut_set_install(&ui->shortcuts, ui->window, NULL, 0) : result;
}

/* Stay on top and the colors, where the system has them. */
static xxwidgets_status apply_window_options(volkolak_ui *ui)
{
    static const xxwidgets_color_scheme schemes[] = {XXWIDGETS_COLORS_SYSTEM, XXWIDGETS_COLORS_LIGHT, XXWIDGETS_COLORS_DARK};
    xxwidgets_status result;
    if (ui->backend == XXWIDGETS_BACKEND_TUI) return XXWIDGETS_OK;
    result = xxwidgets_window_set_topmost(ui->window, xxwidgets_settings_get_bool(ui->settings, KEY_STAY_ON_TOP, 0));
    if (result == XXWIDGETS_OK && xxwidgets_app_color_scheme_available(ui->app))
        result = xxwidgets_app_set_color_scheme(ui->app, schemes[stored_choice(ui, KEY_STYLE, style_ids, CHOICES(style_ids))]);
    return result;
}

static xxwidgets_status apply_fonts(volkolak_ui *ui)
{
    xxwidgets_status result = xxwidgets_app_set_font_options(ui->app, &ui->fonts);
    /* Fonts change the measured sizes: lay out again. */
    if (result == XXWIDGETS_OK) result = size_window(ui, 0);
    if (result == XXWIDGETS_OK) result = layout(ui);
    return result;
}

/* A new limit needs a new list: the newest files stay. */
static xxwidgets_status open_recent(volkolak_ui *ui)
{
    size_t limit = (size_t)atoi(recent_limits[stored_choice(ui, KEY_RECENT_LIMIT, recent_limits, CHOICES(recent_limits))]);
    xxwidgets_recent_files *recent = NULL;
    xxwidgets_status result;
    if (ui->recent && xxwidgets_recent_files_limit(ui->recent) == limit) return XXWIDGETS_OK;
    result = xxwidgets_recent_files_create(limit, &recent);
    if (result != XXWIDGETS_OK) return result;
    for (size_t i = ui->recent ? xxwidgets_recent_files_count(ui->recent) : 0; i-- > 0;) (void)xxwidgets_recent_files_add(recent, xxwidgets_recent_files_get(ui->recent, i));
    xxwidgets_recent_files_destroy(ui->recent);
    ui->recent = recent;
    return XXWIDGETS_OK;
}

static xxwidgets_options_form_field *add_field(xxwidgets_form_page_values *page, xxwidgets_form_field_kind kind, const char *label, int value)
{
    xxwidgets_options_form_field *field = &page->fields[page->count++];
    field->kind = kind;
    field->label = label;
    field->value = value;
    return field;
}

static xxwidgets_options_form_field *add_choice(xxwidgets_form_page_values *page, const char *label, const char *const *items, size_t count, int value)
{
    xxwidgets_options_form_field *field = add_field(page, XXWIDGETS_FORM_COMBOBOX, label, value);
    field->items = items;
    field->item_count = count;
    return field;
}

/* The entry in the context menu of files. The system keeps it: there is no
 * setting. caption receives its text. */
static xxwidgets_context_config context_entry(const char *program, char *caption, size_t size)
{
    snprintf(caption, size, TR(N_("Open with %s")), "CXVolkolak");
    return (xxwidgets_context_config){"CXVolkolak", caption, "*", program, XXWIDGETS_CONTEXT_CURRENT_USER};
}

static xxwidgets_status options_dialog(volkolak_ui *ui)
{
    enum { PAGE_SCAN, PAGE_UNPACK, PAGE_APPEARANCE, PAGE_SHORTCUTS, PAGE_FONTS, PAGE_COUNT };
    const int native = ui->backend != XXWIDGETS_BACKEND_TUI;
    xxwidgets_scan_options scan;
    xxwidgets_font_options fonts = ui->fonts;
    char script_options[sizeof(ui->script_options)];
    enum { UNPACK_DEBUG_EMUL = 1 };
    xxwidgets_options_form_field unpack[] = {
        {XXWIDGETS_FORM_SECTION, TR("Emulator"), 0, 0, NULL, 0, NULL, NULL, 0},
        {XXWIDGETS_FORM_CHECKBOX, TR("Use the xxdebug emulator adapter (--debug-emul)"), ui->debug_emul, 0, NULL, 0, NULL, NULL, 0},
        {XXWIDGETS_FORM_SECTION, TR("Unpack script"), 0, 0, NULL, 0, NULL, NULL, 0},
        {XXWIDGETS_FORM_EDIT, TR("Script options (NAME=value;NAME=value)"), 0, 0, script_options, sizeof(script_options), "", NULL, 0},
        {XXWIDGETS_FORM_LABEL, TR("Script options override the selected script's defaults."), 0, 0, NULL, 0, NULL, NULL, 0}};
    xxwidgets_form_page_values unpack_values = {unpack, sizeof(unpack) / sizeof(*unpack)};
    /* Only the languages whose catalog the program has are offered. */
    const char *language_items[2 + 64];
    const char *language_codes[2 + 64];
    size_t language_count = 0;
    int language_index = 0;
    const char *const styles[] = {TR(N_("System")), TR(N_("Light")), TR(N_("Dark"))};
    xxwidgets_options_form_field appearance[10], *in_menu = NULL, *language, *style = NULL, *on_top = NULL, *keep_size = NULL, *keep_recent, *limit;
    xxwidgets_form_page_values appearance_values = {appearance, 0};
    xxwidgets_shortcut_edit keys[SHORTCUT_COUNT];
    xxwidgets_shortcuts_page_values key_values = {keys, SHORTCUT_COUNT};
    xxwidgets_options_page pages[PAGE_COUNT];
    int accepted = 0, language_changed, registered = 0, menu_failed;
    char *program = NULL, menu_caption[128];
    xxwidgets_context_config entry;
    xxwidgets_status result, saved = XXWIDGETS_OK;
    language_codes[language_count] = XXWIDGETS_TR_SYSTEM;
    language_items[language_count++] = TR(N_("System"));
    language_codes[language_count] = XXWIDGETS_TR_ENGLISH;
    language_items[language_count++] = "English";
    for (size_t i = 0; i < xxwidgets_tr_language_count() && language_count < sizeof(language_items) / sizeof(*language_items); ++i) {
        const xxwidgets_tr_language *entry = xxwidgets_tr_language_at(i);
        if (!cxvolkolak_language_available(ui->request.program, entry->code)) continue;
        language_codes[language_count] = entry->code;
        language_items[language_count++] = entry->name;
    }
    for (size_t i = 0; i < language_count; ++i)
        if (strcmp(language_codes[i], ui->language) == 0) language_index = (int)i;
    memset(appearance, 0, sizeof(appearance));
    if (native) {
        on_top = add_field(&appearance_values, XXWIDGETS_FORM_CHECKBOX, TR(N_("Stay on top")), xxwidgets_settings_get_bool(ui->settings, KEY_STAY_ON_TOP, 0));
        keep_size = add_field(&appearance_values, XXWIDGETS_FORM_CHECKBOX, TR(N_("Remember the window size")), xxwidgets_settings_get_bool(ui->settings, KEY_REMEMBER_SIZE, 0));
    }
    keep_recent = add_field(&appearance_values, XXWIDGETS_FORM_CHECKBOX, TR(N_("Remember recent files")), xxwidgets_settings_get_bool(ui->settings, KEY_REMEMBER_RECENT, 1));
    keep_recent->default_value = 1;
    limit = add_choice(&appearance_values, TR(N_("Recent files to remember")), recent_limits, CHOICES(recent_limits),
                       stored_choice(ui, KEY_RECENT_LIMIT, recent_limits, CHOICES(recent_limits)));
    if (native && xxwidgets_app_color_scheme_available(ui->app))
        style = add_choice(&appearance_values, TR(N_("Style")), styles, CHOICES(styles), stored_choice(ui, KEY_STYLE, style_ids, CHOICES(style_ids)));
    language = add_choice(&appearance_values, TR(N_("Language")), language_items, language_count, language_index);
    language->default_value = strcmp(DEFAULT_LANGUAGE, XXWIDGETS_TR_ENGLISH) == 0;
    add_field(&appearance_values, XXWIDGETS_FORM_LABEL, TR(N_("Language changes apply after restarting.")), 0);
    /* Only where the system has such a menu. */
    if (native && xxwidgets_context_available()) program = xxwidgets_context_program();
    if (program) {
        entry = context_entry(program, menu_caption, sizeof(menu_caption));
        if (xxwidgets_context_is_registered(&entry, &registered) == XXWIDGETS_OK) {
            in_menu = add_field(&appearance_values, XXWIDGETS_FORM_CHECKBOX, TR(N_("Add to context menu")), registered);
            add_field(&appearance_values, XXWIDGETS_FORM_LABEL, xxwidgets_context_hint(ui->app), 0);
        }
    }
    xxwidgets_shortcut_set_get_edits(&ui->shortcuts, keys);
    memcpy(script_options, ui->script_options, sizeof(script_options));
    result = xxwidgets_scan_panel_get_flags(ui->panel, &scan.flags);
    if (result == XXWIDGETS_OK) result = xxwidgets_scan_panel_get_databases(ui->panel, &scan.databases);
    if (result == XXWIDGETS_OK) result = xxwidgets_options_page_scan(&pages[PAGE_SCAN], TR(N_("Scan")), &scan);
    if (result == XXWIDGETS_OK) result = xxwidgets_options_page_form(&pages[PAGE_UNPACK], TR(N_("Unpack")), &unpack_values);
    if (result == XXWIDGETS_OK) result = xxwidgets_options_page_form(&pages[PAGE_APPEARANCE], TR(N_("Appearance")), &appearance_values);
    if (result == XXWIDGETS_OK) result = xxwidgets_options_page_shortcuts(&pages[PAGE_SHORTCUTS], TR(N_("Shortcuts")), &key_values);
    /* The terminal has its own font. */
    if (result == XXWIDGETS_OK && native) result = xxwidgets_options_page_fonts(&pages[PAGE_FONTS], TR(N_("Fonts")), &fonts);
    if (result == XXWIDGETS_OK) {
        if (native) pages[PAGE_FONTS].height = 23;
        result = xxwidgets_options_pages_dialog(ui->window, TR(N_("Options")), pages, native ? PAGE_COUNT : PAGE_FONTS, &ui->options_page, &accepted);
    }
    if (result == XXWIDGETS_OK && accepted && in_menu && in_menu->value != registered) saved = xxwidgets_context_set_enabled(&entry, in_menu->value);
    menu_failed = saved != XXWIDGETS_OK;
    free(program);
    if (result != XXWIDGETS_OK || !accepted) return result;
    result = xxwidgets_scan_panel_set_flags(ui->panel, scan.flags);
    if (result == XXWIDGETS_OK) result = xxwidgets_scan_panel_set_databases(ui->panel, scan.databases);
    ui->debug_emul = unpack[UNPACK_DEBUG_EMUL].value;
    memcpy(ui->script_options, script_options, sizeof(ui->script_options));
    if (result == XXWIDGETS_OK && native) {
        xxwidgets_font_options previous = ui->fonts;
        ui->fonts = fonts;
        result = apply_fonts(ui);
        if (result != XXWIDGETS_OK) ui->fonts = previous;
    }
    if (xxwidgets_shortcut_set_set_edits(&ui->shortcuts, keys) && result == XXWIDGETS_OK) result = apply_shortcuts(ui);
    if (result != XXWIDGETS_OK) return result;
    /* What cannot be saved still holds for this session. */
#define SAVE(call)                                            \
    do {                                                      \
        xxwidgets_status status = call;                       \
        if (status != XXWIDGETS_OK) saved = status;           \
    } while (0)
    SAVE(store_bits(ui, KEY_SCAN_FLAGS, scan.flags));
    SAVE(store_bits(ui, KEY_SCAN_DATABASES, scan.databases));
    SAVE(xxwidgets_settings_set_bool(ui->settings, KEY_DEBUG_EMUL, ui->debug_emul));
    SAVE(xxwidgets_settings_set_text(ui->settings, KEY_SCRIPT_OPTIONS, ui->script_options));
    if (on_top) SAVE(xxwidgets_settings_set_bool(ui->settings, KEY_STAY_ON_TOP, on_top->value));
    if (keep_size) SAVE(xxwidgets_settings_set_bool(ui->settings, KEY_REMEMBER_SIZE, keep_size->value));
    SAVE(xxwidgets_settings_set_bool(ui->settings, KEY_REMEMBER_RECENT, keep_recent->value));
    SAVE(store_choice(ui, KEY_RECENT_LIMIT, recent_limits, limit->value));
    if (style) SAVE(store_choice(ui, KEY_STYLE, style_ids, style->value));
    if (native) SAVE(xxwidgets_settings_set_fonts(ui->settings, KEY_FONTS, &ui->fonts));
    SAVE(xxwidgets_shortcut_set_save(&ui->shortcuts, ui->settings, KEY_SHORTCUTS));
#undef SAVE
    result = open_recent(ui);
    if (result != XXWIDGETS_OK) return result;
    recent_save(ui);
    result = apply_window_options(ui);
    if (result != XXWIDGETS_OK) return result;
    language_changed = strcmp(language_codes[language->value], ui->language) != 0;
    if (language_changed) {
        snprintf(ui->language, sizeof(ui->language), "%s", language_codes[language->value]);
        save_language(ui);
    }
    if (menu_failed) return xxwidgets_widget_set_text(ui->status, TR(N_("Cannot change the context menu.")));
    return xxwidgets_widget_set_text(ui->status, saved != XXWIDGETS_OK ? TR(N_("Options saved for this session."))
                                                 : language_changed    ? TR(N_("Restart CXVolkolak to use the new language."))
                                                                       : TR(N_("Options saved.")));
}

/* The saved options, once the window and its controls exist. */
static xxwidgets_status load_options(volkolak_ui *ui)
{
    unsigned int bits;
    int width = 0, height = 0;
    xxwidgets_status result = xxwidgets_shortcut_set_load(&ui->shortcuts, shortcut_commands, SHORTCUT_COUNT, ui->settings, KEY_SHORTCUTS);
    ui->debug_emul = xxwidgets_settings_get_bool(ui->settings, KEY_DEBUG_EMUL, 0);
    (void)xxwidgets_settings_get_text(ui->settings, KEY_SCRIPT_OPTIONS, ui->script_options, sizeof(ui->script_options));
    /* Bits of another version are refused: the panel keeps its own. */
    if (stored_bits(ui, KEY_SCAN_FLAGS, &bits)) (void)xxwidgets_scan_panel_set_flags(ui->panel, bits);
    if (stored_bits(ui, KEY_SCAN_DATABASES, &bits)) (void)xxwidgets_scan_panel_set_databases(ui->panel, bits);
    if (result == XXWIDGETS_OK) result = apply_shortcuts(ui);
    if (result != XXWIDGETS_OK || ui->backend == XXWIDGETS_BACKEND_TUI) return result;
    xxwidgets_settings_get_fonts(ui->settings, KEY_FONTS, &ui->fonts);
    if (apply_fonts(ui) != XXWIDGETS_OK) {
        result = xxwidgets_font_options_init(&ui->fonts);
        if (result == XXWIDGETS_OK) result = apply_fonts(ui);
    }
    (void)apply_window_options(ui);
    if (result == XXWIDGETS_OK && xxwidgets_settings_get_bool(ui->settings, KEY_REMEMBER_SIZE, 0) &&
        xxwidgets_settings_get_size(ui->settings, KEY_WINDOW_SIZE, &width, &height)) {
        if (width < ui->minimum_columns) width = ui->minimum_columns;
        if (height < ui->minimum_rows) height = ui->minimum_rows;
        result = xxwidgets_widget_set_rect(ui->window, (xxwidgets_rect){0, 0, width, height});
        if (result == XXWIDGETS_OK) result = layout(ui);
    }
    return result;
}

static void save_window_size(volkolak_ui *ui)
{
    xxwidgets_rect size;
    if (ui->backend == XXWIDGETS_BACKEND_TUI || !ui->settings || !xxwidgets_settings_get_bool(ui->settings, KEY_REMEMBER_SIZE, 0)) return;
    if (xxwidgets_widget_get_rect(ui->window, &size) == XXWIDGETS_OK && size.width >= ui->minimum_columns && size.height >= ui->minimum_rows)
        (void)xxwidgets_settings_set_size(ui->settings, KEY_WINDOW_SIZE, size.width, size.height);
}

/* The settings store: CXVOLKOLAK_SETTINGS names an INI file to use instead
 * of the user's own settings. The smoke build never touches those: without
 * the variable it keeps its settings in memory. */
static xx_settings *open_settings(void)
{
    const char *path = getenv("CXVOLKOLAK_SETTINGS");
    xx_settings *settings;
    if (path && *path) settings = xx_settings_create_ini(path);
    else {
#ifdef CXVOLKOLAK_UI_SMOKE
        settings = xx_settings_create_memory();
#else
        settings = xx_settings_create_native("horsicq", "CXVolkolak");
#endif
    }
    /* A missing store is an empty one. */
    if (settings) (void)xx_settings_load(settings);
    return settings;
}

/* The Language setting: "System" unless chosen. The smoke build starts in
 * English, so its checks of captions do not depend on the machine. */
static void load_language(volkolak_ui *ui)
{
    const xx_settings_value *value = ui->settings ? xx_settings_get(ui->settings, LANGUAGE_KEY) : NULL;
    const char *fallback = DEFAULT_LANGUAGE;
    char stored[32] = "";
    if (value && value->type == XX_SETTINGS_VALUE_STRING && value->data.buffer.data && value->data.buffer.size < sizeof(stored)) {
        memcpy(stored, value->data.buffer.data, value->data.buffer.size);
        stored[value->data.buffer.size] = 0;
    }
    const char *text = stored[0] ? stored : fallback;
    if (strcmp(text, XXWIDGETS_TR_SYSTEM) != 0 && strcmp(text, XXWIDGETS_TR_ENGLISH) != 0 && !xxwidgets_tr_language_find(text)) text = fallback;
    snprintf(ui->language, sizeof(ui->language), "%s", text);
}

static void save_language(volkolak_ui *ui)
{
    xx_settings_value value;
    if (!ui->settings) return;
    memset(&value, 0, sizeof(value));
    value.type = XX_SETTINGS_VALUE_STRING;
    value.data.buffer.data = ui->language;
    value.data.buffer.size = strlen(ui->language);
    if (xx_settings_set(ui->settings, LANGUAGE_KEY, &value) == XXFC_OK) (void)xx_settings_save(ui->settings);
}

/* Load the catalog before any control exists. An explicit catalog
 * (--translation, CXVOLKOLAK_TRANSLATION) that cannot be read is an error;
 * the Language setting's catalog falls back to English with a note. */
static xxwidgets_status open_translation(volkolak_ui *ui, const char *program, const char *explicit_path)
{
    size_t line = 0;
    xxwidgets_status status;
    xxwidgets_tr_bind(ui->app);
    if (explicit_path) {
        status = xxwidgets_app_load_po_file(ui->app, explicit_path, &line);
        if (status != XXWIDGETS_OK) {
            if (line) fprintf(stderr, "%s: cannot load the translation %s (line %zu): %s\n", program, explicit_path, line, xxwidgets_status_string(status));
            else fprintf(stderr, "%s: cannot load the translation %s: %s\n", program, explicit_path, xxwidgets_status_string(status));
            return status;
        }
        snprintf(ui->catalog, sizeof(ui->catalog), "%s", explicit_path);
        return XXWIDGETS_OK;
    }
    char *path = cxvolkolak_language_catalog(ui->request.program, ui->language);
    if (path) {
        if (xxwidgets_app_load_po_file(ui->app, path, &line) == XXWIDGETS_OK) snprintf(ui->catalog, sizeof(ui->catalog), "%s", path);
        else ui->catalog_failed = 1;
        free(path);
    } else if (strcmp(ui->language, XXWIDGETS_TR_SYSTEM) != 0 && strcmp(ui->language, XXWIDGETS_TR_ENGLISH) != 0)
        ui->catalog_failed = 1;
    return XXWIDGETS_OK;
}

/* Recent files is greyed out while its list is empty. */
static void recent_show(volkolak_ui *ui)
{
    if (ui->file_bar) (void)xxwidgets_file_name_bar_set_recent_available(ui->file_bar, xxwidgets_recent_files_count(ui->recent) != 0);
}

static void recent_load(volkolak_ui *ui)
{
    const xx_settings_value *value = ui->settings ? xx_settings_get(ui->settings, RECENT_FILES_KEY) : NULL;
    if (value && value->type == XX_SETTINGS_VALUE_STRING_LIST)
        (void)xxwidgets_recent_files_set_all(ui->recent, value->data.list.items, value->data.list.count);
    recent_show(ui);
}

static void recent_save(volkolak_ui *ui)
{
    const char *items[XXWIDGETS_RECENT_FILES_MAX_LIMIT];
    size_t count = xxwidgets_recent_files_count(ui->recent);
    recent_show(ui);
    if (!ui->settings) return;
    for (size_t i = 0; i < count; ++i) items[i] = xxwidgets_recent_files_get(ui->recent, i);
    if (count) {
        xx_settings_value value;
        memset(&value, 0, sizeof(value));
        value.type = XX_SETTINGS_VALUE_STRING_LIST;
        value.data.list.items = items;
        value.data.list.count = count;
        if (xx_settings_set(ui->settings, RECENT_FILES_KEY, &value) != XXFC_OK) return;
    } else (void)xx_settings_remove(ui->settings, RECENT_FILES_KEY);
    (void)xx_settings_save(ui->settings);
}

/* An existing file that was opened (Browse) or scanned goes to the top of
 * Recent files, by its full path. A path that names no file is left out. */
static void recent_remember(volkolak_ui *ui, const char *path)
{
    struct stat info;
    if (!ui->recent || !path || !*path || stat(path, &info) != 0) return;
    if (!xxwidgets_settings_get_bool(ui->settings, KEY_REMEMBER_RECENT, 1)) return;
#ifdef _WIN32
    char full[4096];
    if ((info.st_mode & _S_IFMT) != _S_IFREG) return;
    if (!_fullpath(full, path, sizeof(full))) return;
    if (xxwidgets_recent_files_add(ui->recent, full) == XXWIDGETS_OK) recent_save(ui);
#else
    if (!S_ISREG(info.st_mode)) return;
    char *full = realpath(path, NULL);
    if (full && xxwidgets_recent_files_add(ui->recent, full) == XXWIDGETS_OK) recent_save(ui);
    free(full);
#endif
}

/* Another input file: the last file's results (tree, file information,
 * Log) no longer apply, as in Detect It Easy when it opens a file. */
static void forget_results(volkolak_ui *ui)
{
    if (ui->worker || (!ui->tree_count && !ui->report_size)) return;
    clear_tree(ui);
    ui->report_size = 0;
    ui->report[0] = 0;
    (void)xxwidgets_scan_panel_clear(ui->panel);
    (void)xxwidgets_widget_set_enabled(ui->log, 0);
    (void)xxwidgets_widget_set_text(ui->status, TR("Ready."));
}

static void free_scripts(volkolak_ui *ui)
{
    for (size_t i = 0; i < ui->script_count; ++i) free(ui->scripts[i]);
    ui->script_count = 0;
}

static void add_script(void *context, const char *script)
{
    volkolak_ui *ui = context;
    if (ui->script_count < SCRIPTS_MAX && (ui->scripts[ui->script_count] = malloc(strlen(script) + 1)) != NULL)
        strcpy(ui->scripts[ui->script_count++], script);
}

/* DIE's choice from the last job's messages: its last "Script: NAME" line
 * (a universal binary's lines start with "[arch] "). */
static void find_detected_script(volkolak_ui *ui)
{
    ui->detected_script[0] = 0;
    for (const char *line = ui->report; line && *line;) {
        const char *end = strchr(line, '\n'), *at = line;
        if (*at == '[') {
            const char *close = strchr(at, ']');
            if (close && (!end || close < end) && close[1] == ' ') at = close + 2;
        }
        if (strncmp(at, "Script: ", 8) == 0) {
            size_t length = (size_t)((end ? end : at + strlen(at)) - (at + 8));
            if (length < sizeof(ui->detected_script)) {
                memcpy(ui->detected_script, at + 8, length);
                ui->detected_script[length] = 0;
            }
        }
        line = end ? end + 1 : NULL;
    }
}

/* The chosen script's description and settings. */
static xxwidgets_status show_script_info(volkolak_ui *ui)
{
    int chosen = xxwidgets_script_panel_get_script(ui->script_panel);
    char *description = NULL, *options = NULL, error[512] = "";
    if (chosen < 0 || (size_t)chosen >= ui->script_count) return xxwidgets_script_panel_set_script_info(ui->script_panel, NULL, NULL);
    if (!cxvolkolak_describe_script(ui->request.program, ui->request.scripts, ui->scripts[chosen], &description, &options, error, sizeof(error))) {
        char text[700];
        snprintf(text, sizeof(text), TRF("Cannot read the script: %s"), error[0] ? error : TR("unknown error"));
        xxwidgets_status result = xxwidgets_script_panel_set_script_info(ui->script_panel, text, NULL);
        return result == XXWIDGETS_OK ? xxwidgets_widget_set_text(ui->status, text) : result;
    }
    xxwidgets_status result = xxwidgets_script_panel_set_script_info(ui->script_panel, description, options);
    /* A script whose defaults do not parse still runs; it shows no settings. */
    if (result == XXWIDGETS_INVALID_ARGUMENT) result = xxwidgets_widget_set_text(ui->status, TR("The script's default options cannot be shown."));
    free(description);
    free(options);
    return result;
}

/* Lists the scripts for the input's format and selects DIE's choice. */
static xxwidgets_status refresh_scripts(volkolak_ui *ui)
{
    char input[4096] = "";
    ui->scripts_stale = 0;
    (void)xxwidgets_widget_get_text(ui->input, input, sizeof(input), NULL);
    snprintf(ui->scripts_for, sizeof(ui->scripts_for), "%s", input);
    free_scripts(ui);
    const char *folder = cxvolkolak_script_folder(input);
    if (*folder) (void)cxvolkolak_list_scripts(ui->request.program, ui->request.scripts, folder, add_script, ui);
    char *labels[SCRIPTS_MAX];
    size_t selected = 0;
    find_detected_script(ui);
    for (size_t i = 0; i < ui->script_count; ++i) {
        int detected = ui->detected_script[0] && strcmp(ui->scripts[i], ui->detected_script) == 0;
        size_t size = strlen(ui->scripts[i]) + 32;
        labels[i] = malloc(size);
        if (labels[i]) snprintf(labels[i], size, "%s%s", ui->scripts[i], detected ? "  (detected)" : "");
        if (detected) selected = i;
    }
    xxwidgets_status result = XXWIDGETS_OK;
    for (size_t i = 0; i < ui->script_count; ++i)
        if (!labels[i]) result = XXWIDGETS_OUT_OF_MEMORY;
    if (result == XXWIDGETS_OK) result = xxwidgets_script_panel_set_scripts(ui->script_panel, (const char *const *)labels, ui->script_count, selected);
    for (size_t i = 0; i < ui->script_count; ++i) free(labels[i]);
    if (result == XXWIDGETS_OK) result = show_script_info(ui);
    if (result == XXWIDGETS_OK)
        result = xxwidgets_widget_set_text(ui->status, ui->script_count ? TR("Advanced: choose the script and its settings, then Unpack.")
                                                       : *input ? TR("No unpack scripts for this file's format.") : TR("Enter an input file path to list its scripts."));
    return result;
}

/* Advanced on: the script panel, with the Output directory, replaces the
 * scan panel. Off, Unpack writes FILE.unpacked next to the input. */
static xxwidgets_status set_advanced(volkolak_ui *ui, int on)
{
    xxwidgets_status result = xxwidgets_scan_panel_set_visible(ui->panel, !on);
    if (result == XXWIDGETS_OK) result = xxwidgets_script_panel_set_visible(ui->script_panel, on);
    if (result != XXWIDGETS_OK) return result;
    ui->advanced_on = on;
    (void)xxwidgets_side_panel_set_checked(ui->side, SIDE_ADVANCED, on);
    if (on) {
        char input[4096] = "";
        (void)xxwidgets_widget_get_text(ui->input, input, sizeof(input), NULL);
        if (strcmp(input, ui->scripts_for) != 0 || !ui->script_count) ui->scripts_stale = 1;
    }
    return xxwidgets_widget_set_text(ui->status, on ? TR("Advanced: choose the script and its settings, then Unpack.") : TR("Ready."));
}

typedef struct type_fill {
    volkolak_ui *ui;
    const char *labels[TYPES_MAX];
} type_fill;

static void add_type(void *context, int id, const char *name)
{
    type_fill *fill = context;
    if (fill->ui->type_count >= TYPES_MAX) return;
    fill->labels[fill->ui->type_count] = name;
    fill->ui->type_ids[fill->ui->type_count++] = id;
}

static xxwidgets_widget *type_combo(const volkolak_ui *ui)
{
    return xxwidgets_scan_panel_control(ui->panel, XXWIDGETS_SCAN_PANEL_FILE_TYPE);
}

/* Lists DIE's file types for path, as Detect It Easy does when it opens a
 * file (XFormats::setFileTypeComboBox): generic to specific, the last (DIE's
 * choice) selected. The same file keeps the chosen type. A file DIE cannot
 * read leaves the list empty and disabled. */
static xxwidgets_status refresh_types(volkolak_ui *ui, const char *path)
{
    xxwidgets_widget *combo = type_combo(ui);
    if (!combo || (ui->type_count && strcmp(path, ui->types_for) == 0)) return XXWIDGETS_OK;
    type_fill fill = {ui, {0}};
    ui->type_count = 0;
    if (cxvolkolak_file_types(path, add_type, &fill) < 0) ui->type_count = 0;
    xxwidgets_status result = xxwidgets_combobox_set_items(combo, fill.labels, ui->type_count);
    if (result == XXWIDGETS_OK && ui->type_count) result = xxwidgets_widget_set_value(combo, (int)ui->type_count - 1);
    if (result == XXWIDGETS_OK) result = xxwidgets_widget_set_enabled(combo, ui->type_count != 0);
    if (result == XXWIDGETS_OK && ui->type_count) snprintf(ui->types_for, sizeof(ui->types_for), "%s", path);
    else ui->types_for[0] = 0;
    if (result != XXWIDGETS_OK) ui->type_count = 0;
    return result;
}

/* The chosen type's XFileType; 0 (DIE's choice) when nothing is listed. */
static int chosen_type(volkolak_ui *ui)
{
    int index = 0;
    if (!ui->type_count || xxwidgets_widget_get_value(type_combo(ui), &index) != XXWIDGETS_OK || index < 0 || (size_t)index >= ui->type_count) return 0;
    return ui->type_ids[index];
}

static xxwidgets_status update_job(volkolak_ui *ui)
{
    if (ui->worker) {
        xx_mutex_lock(ui->mutex);
        int finished = ui->finished;
        xx_mutex_unlock(ui->mutex);
        if (!finished) return XXWIDGETS_OK;
        xx_thread_join(ui->worker, NULL);
        ui->worker = NULL;
        ++ui->jobs_completed;
        xxwidgets_status result = show_report(ui);
        /* Advanced marks DIE's choice from a scan's messages; an unpack keeps
         * the chosen script and its settings. */
        if (result == XXWIDGETS_OK && ui->advanced_on && !ui->request.unpack) result = refresh_scripts(ui);
        if (result != XXWIDGETS_OK || !ui->companion_error[0] || ui->backend != XXWIDGETS_BACKEND_NATIVE) return result;
#ifdef _WIN32
        wchar_t message[4096];
        if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, ui->companion_error, -1, message, 4096)) {
            MessageBoxW(NULL, message, L"CXVolkolak - required companion file check", MB_OK | MB_ICONERROR | MB_TASKMODAL);
            return XXWIDGETS_OK;
        }
#endif
        return xxwidgets_text_dialog(ui->window, TR("Required companion file check"), ui->companion_error);
    }
    /* File type: list the new file's types, as DIE does when it opens one. */
    if (ui->types_stale) {
        char path[4096] = "";
        ui->types_stale = 0;
        if (xxwidgets_widget_get_text(ui->input, path, sizeof(path), NULL) == XXWIDGETS_OK) {
            xxwidgets_status listed = refresh_types(ui, path);
            if (listed != XXWIDGETS_OK) return listed;
        }
    }
    /* Advanced: list the scripts again once the input path changed, and scan
     * a file not scanned yet in the background so DIE's choice is marked. */
    if (ui->advanced_on && ui->scripts_stale) {
        xxwidgets_status listed = refresh_scripts(ui);
        if (listed != XXWIDGETS_OK) return listed;
        if (!ui->requested && ui->script_count && strcmp(ui->scripts_for, ui->scanned_for) != 0) ui->requested = ACTION_SCAN;
    }
    if (!ui->requested) return XXWIDGETS_OK;
    if (ui->requested == ACTION_OPTIONS) {
        ui->requested = 0;
        return options_dialog(ui);
    }
    if (ui->requested == ACTION_ABOUT) {
        ui->requested = 0;
        return about_dialog(ui);
    }
    if (ui->requested == ACTION_SCRIPT_INFO) {
        ui->requested = 0;
        return show_script_info(ui);
    }

    if (ui->requested == ACTION_LOG || ui->requested == ACTION_REPORT) {
        int log = ui->requested == ACTION_LOG;
        ui->requested = 0;
        return log ? xxwidgets_text_dialog(ui->window, TR("Log"), ui->report) : xxwidgets_scan_panel_show_report(ui->panel);
    }
    if (ui->requested == ACTION_RECENT) {
        char path[4096];
        xxwidgets_recent_files_outcome outcome = XXWIDGETS_RECENT_FILES_CANCELLED;
        ui->requested = 0;
        xxwidgets_status result = xxwidgets_recent_files_dialog(ui->window, ui->recent, path, sizeof(path), &outcome);
        if (result == XXWIDGETS_OK && outcome == XXWIDGETS_RECENT_FILES_CHOSEN) {
            /* As Browse: the file is the new input; Scan or Unpack it next. */
            result = xxwidgets_widget_set_text(ui->input, path);
            ui->scripts_stale = ui->types_stale = 1;
            forget_results(ui);
            recent_save(ui);
        } else if (result == XXWIDGETS_OK && outcome == XXWIDGETS_RECENT_FILES_CLEARED) {
            recent_save(ui);
            result = xxwidgets_widget_set_text(ui->status, TR("Recent files cleared."));
        }
        return result;
    }
    if (ui->requested == ACTION_BROWSE || ui->requested == ACTION_BROWSE_OUTPUT) {
        int output = ui->requested == ACTION_BROWSE_OUTPUT;
        char *path = NULL, current[4096] = "";
        int accepted = 0;
        ui->requested = 0;
        xxwidgets_widget *target = output ? ui->output : ui->input;
        (void)xxwidgets_widget_get_text(target, current, sizeof(current), NULL);
        xxwidgets_status result = xxwidgets_file_dialog(ui->window, output ? XXWIDGETS_FILE_DIALOG_FOLDER : XXWIDGETS_FILE_DIALOG_OPEN,
                                                       output ? TR("Choose the output directory") : TR("Open executable"), current, &path, &accepted);
        if (result == XXWIDGETS_OK && accepted) result = xxwidgets_widget_set_text(target, path);
        if (result == XXWIDGETS_OK && accepted && !output) {
            ui->scripts_stale = ui->types_stale = 1;
            forget_results(ui);
            recent_remember(ui, path);
        }
        free(path);
        return result;
    }
    ui->request.unpack = ui->requested == ACTION_UNPACK;
    ui->requested = 0;
    /* The Output directory is Advanced's; otherwise the default. */
    ui->output_path[0] = 0;
    if (xxwidgets_widget_get_text(ui->input, ui->input_path, sizeof(ui->input_path), NULL) != XXWIDGETS_OK ||
        (ui->advanced_on && xxwidgets_widget_get_text(ui->output, ui->output_path, sizeof(ui->output_path), NULL) != XXWIDGETS_OK))
        return xxwidgets_widget_set_text(ui->status, TR("A path is too long."));
#ifdef CXVOLKOLAK_UI_SMOKE
    /* The tests keep each run's output in their own work directory. */
    if (!ui->advanced_on) snprintf(ui->output_path, sizeof(ui->output_path), "%s", ui->smoke_output);
#endif
    if (!*ui->input_path) return xxwidgets_widget_set_text(ui->status, TR("Enter an input file path."));
    recent_remember(ui, ui->input_path);
    if (refresh_types(ui, ui->input_path) != XXWIDGETS_OK) return xxwidgets_widget_set_text(ui->status, TR("Cannot list the file types."));
    ui->request.file_type = chosen_type(ui);
    snprintf(ui->scanned_for, sizeof(ui->scanned_for), "%s", ui->input_path);
    ui->request.input = ui->input_path;
    ui->request.output_dir = ui->output_path;
    ui->request.companion_error = ui->companion_error;
    ui->request.companion_error_capacity = sizeof(ui->companion_error);
    ui->companion_error[0] = 0;
    /* Detect It Easy's flags and database, from the scan bar (Options > Scan
     * edits the same values). */
    unsigned int flags = 0, databases = 0;
    if (xxwidgets_scan_panel_get_flags(ui->panel, &flags) != XXWIDGETS_OK || xxwidgets_scan_panel_get_databases(ui->panel, &databases) != XXWIDGETS_OK)
        return xxwidgets_widget_set_text(ui->status, TR("Cannot read the scan settings."));
    ui->request.use_scan_flags = 1;
    ui->request.scan_flags = flags;
    ui->request.custom_database = (databases & XXWIDGETS_SCAN_DATABASE_CUSTOM) != 0;
    ui->request.debug_emul = ui->debug_emul;
    ui->request.script_options = ui->script_options[0] ? ui->script_options : NULL;
    ui->request.script = NULL;
    if (ui->advanced_on && ui->request.unpack) {
        /* The chosen script, with Options > Unpack's options first and the
         * panel's changed settings after them (later ones win). */
        int chosen = xxwidgets_script_panel_get_script(ui->script_panel);
        if (!ui->script_count) return xxwidgets_widget_set_text(ui->status, TR("No unpack scripts for this file's format."));
        if (chosen < 0 || (size_t)chosen >= ui->script_count) return xxwidgets_widget_set_text(ui->status, TR("Choose a script."));
        ui->request.script = ui->scripts[chosen];
        if (xxwidgets_script_panel_get_options(ui->script_panel, 0, ui->advanced_options, sizeof(ui->advanced_options), NULL) != XXWIDGETS_OK)
            return xxwidgets_widget_set_text(ui->status, TR("The script settings are too long."));
        snprintf(ui->unpack_options, sizeof(ui->unpack_options), "%s%s%s", ui->script_options, ui->script_options[0] && ui->advanced_options[0] ? "; " : "",
                 ui->advanced_options);
        ui->request.script_options = ui->unpack_options[0] ? ui->unpack_options : NULL;
    }
    ui->request.scanned = job_scanned;
    ui->request.scanned_context = ui;
    ui->result_output[0] = ui->result_script[0] = ui->result_detection[0] = 0;
    ui->request.result_output = ui->result_output;
    ui->request.result_output_capacity = sizeof(ui->result_output);
    ui->request.result_script = ui->result_script;
    ui->request.result_script_capacity = sizeof(ui->result_script);
    ui->request.result_detection = ui->result_detection;
    ui->request.result_detection_capacity = sizeof(ui->result_detection);
    ui->tree_hide_unknown = (flags & XXWIDGETS_SCAN_HIDE_UNKNOWN) != 0;
    clear_tree(ui);
    (void)xxwidgets_scan_panel_clear(ui->panel);
    ui->started_ms = xx_rt_clock_ms();
    ui->finished = 0;
    ui->stop_requested = 0;
    ui->shared = xx_pd_init();
    ui->report_size = 0;
    ui->report[0] = 0;
    ui->worker = xx_thread_create(run_job, ui);
    xxwidgets_status result = xxwidgets_widget_set_text(ui->status, !ui->worker ? TR("Unable to start the operation.") :
        ui->request.unpack ? TR("Scanning and unpacking...") : TR("Scanning..."));
    if (result != XXWIDGETS_OK || !ui->worker || !ui->request.unpack) return result;
    return unpack_with_dialog(ui);
}

static int terminal_available(void)
{
#ifdef _WIN32
    DWORD input_mode, output_mode;
    return GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &input_mode) && GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &output_mode);
#else
    const char *term = getenv("TERM");
    return isatty(STDIN_FILENO) && isatty(STDOUT_FILENO) && (!term || strcmp(term, "dumb") != 0);
#endif
}

static void terminal_size(int *columns, int *rows)
{
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) {
        *columns = info.srWindow.Right - info.srWindow.Left + 1;
        *rows = info.srWindow.Bottom - info.srWindow.Top + 1;
    }
#else
    struct winsize size;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col && size.ws_row) {
        *columns = size.ws_col;
        *rows = size.ws_row;
    }
#endif
}

static xxwidgets_status terminal_resize(volkolak_ui *ui)
{
    int columns = 80, rows = 24;
    xxwidgets_rect bounds;
    xxwidgets_status result;
    terminal_size(&columns, &rows);
    /* Preserve the minimum layout until the terminal is enlarged again. */
    if (columns < MINIMUM_COLUMNS || rows < MINIMUM_ROWS || columns - 2 < ui->minimum_columns || rows - 2 < ui->minimum_rows) return XXWIDGETS_OK;
    result = xxwidgets_widget_get_rect(ui->window, &bounds);
    if (result != XXWIDGETS_OK) return result;
    if (bounds.width == columns - 2 && bounds.height == rows - 2) return XXWIDGETS_OK;
    result = xxwidgets_widget_set_rect(ui->window, (xxwidgets_rect){0, 0, columns - 2, rows - 2});
    return result == XXWIDGETS_OK ? layout(ui) : result;
}

static void event_handler(xxwidgets_app *app, const xxwidgets_event *event, void *user)
{
    volkolak_ui *ui = user;
    int action = 0;
    (void)app;
    if (event->type == XXWIDGETS_EVENT_CLOSE && event->widget == ui->window) {
        ui->running = 0;
        return;
    }
    if (event->type == XXWIDGETS_EVENT_RESIZE && event->widget == ui->window) {
        xxwidgets_status result = layout(ui);
        if (result != XXWIDGETS_OK) {
            ui->failure = result;
            ui->running = 0;
        }
        return;
    }
    if (!ui->ready) return;
    if (event->widget == ui->advanced && event->type == XXWIDGETS_EVENT_CHANGE) {
        if (ui->worker) {
            (void)xxwidgets_side_panel_set_checked(ui->side, SIDE_ADVANCED, ui->advanced_on);
            return;
        }
        xxwidgets_status result = set_advanced(ui, event->value != 0);
        if (result != XXWIDGETS_OK) {
            ui->failure = result;
            ui->running = 0;
        }
        return;
    }
    /* A dropped file is the new input, as with Browse; Scan or Unpack it next. */
    if (event->type == XXWIDGETS_EVENT_DROP_FILES && event->widget == ui->window) {
        if (ui->worker || !event->path_count || xxwidgets_widget_set_text(ui->input, event->paths[0]) != XXWIDGETS_OK) return;
        ui->scripts_stale = ui->types_stale = 1;
        forget_results(ui);
        recent_remember(ui, event->paths[0]);
        return;
    }
    if (event->widget == ui->input && event->type == XXWIDGETS_EVENT_CHANGE) {
        ui->scripts_stale = 1;
        ui->types_stale = 1;
        forget_results(ui);
    }
    /* Choosing a file type scans the file again as that type, as in DIE. */
    if (event->type == XXWIDGETS_EVENT_SELECT && event->widget == type_combo(ui) && ui->type_count) {
        ui->types_stale = 0;
        if (!ui->worker) ui->requested = ACTION_SCAN;
        return;
    }
    xxwidgets_script_panel_action script_action = XXWIDGETS_SCRIPT_PANEL_ACTION_NONE;
    if (ui->script_panel && xxwidgets_script_panel_handle_event(ui->script_panel, event, &script_action)) {
        if (ui->worker) return;
        if (script_action == XXWIDGETS_SCRIPT_PANEL_ACTION_SCRIPT) ui->requested = ACTION_SCRIPT_INFO;
        else if (script_action == XXWIDGETS_SCRIPT_PANEL_ACTION_BROWSE) ui->requested = ACTION_BROWSE_OUTPUT;
        else if (script_action == XXWIDGETS_SCRIPT_PANEL_ACTION_INVALID) (void)xxwidgets_widget_set_text(ui->status, TR("Enter a value, as in the Default column."));
        else if (script_action == XXWIDGETS_SCRIPT_PANEL_ACTION_CHANGED) (void)xxwidgets_widget_set_text(ui->status, TR("Setting changed."));
        return;
    }
    if (event->type == XXWIDGETS_EVENT_SHORTCUT && event->widget == ui->window) {
        /* A key does no more than its button. */
        xxwidgets_widget *button = event->value == ACTION_LOG      ? ui->log
                                   : event->value == ACTION_RECENT ? ui->recent_button
                                   : event->value == ACTION_BROWSE ? ui->browse
                                                                   : NULL;
        if (!button || xxwidgets_widget_is_enabled(button)) action = event->value;
    }
    else if (event->type == XXWIDGETS_EVENT_CLICK) {
        if (event->widget == ui->scan) action = ACTION_SCAN;
        else if (event->widget == ui->unpack) action = ACTION_UNPACK;
        else if (event->widget == ui->browse) action = ACTION_BROWSE;
        else if (event->widget == ui->recent_button) action = ACTION_RECENT;
        else if (event->widget == ui->browse_output) action = ACTION_BROWSE_OUTPUT;
        else if (event->widget == ui->options) action = ACTION_OPTIONS;
        else if (event->widget == ui->about) action = ACTION_ABOUT;
        else if (event->widget == ui->log) action = ACTION_LOG;
        else if (event->widget == ui->report_button) action = ACTION_REPORT;
        else if (event->widget == ui->quit) action = ACTION_QUIT;
    }
    if (action && action != ACTION_QUIT && !ui->worker) ui->requested = action;
    else if (action == ACTION_QUIT) ui->running = 0;
}

#ifdef CXVOLKOLAK_UI_SMOKE
/* Test-only driver, built into CXVolkolakGUISmoke and never into the shipped
 * frontends. It fills the real edit fields, clicks the real Scan or Unpack
 * button through the event handler, waits for the job (Unpack runs inside the
 * modal progress dialog), reads the status label and results list back from
 * the widgets, writes them to a report file and clicks Quit. The
 * unpack-cancel action presses the dialog's stop once emulation reports
 * progress, as the Cancel button does. */
#define SMOKE_SETTLE_POLLS 4
#define SMOKE_TIMEOUT_POLLS 12000 /* 10 minutes of 50 ms polls */

static void smoke_click(volkolak_ui *ui, xxwidgets_widget *widget)
{
    xxwidgets_event event = {0};
    event.type = XXWIDGETS_EVENT_CLICK;
    event.widget = widget;
    event_handler(ui->app, &event, ui);
}

static xxwidgets_status smoke_finish(volkolak_ui *ui, const char *outcome)
{
    char status[1024] = "", input[4096] = "", output[4096] = "";
    xxwidgets_status result = xxwidgets_widget_get_text(ui->status, status, sizeof(status), NULL);
    if (result == XXWIDGETS_OK) result = xxwidgets_widget_get_text(ui->input, input, sizeof(input), NULL);
    if (result == XXWIDGETS_OK) result = xxwidgets_widget_get_text(ui->output, output, sizeof(output), NULL);
    if (result != XXWIDGETS_OK) return result;
    FILE *file = fopen(ui->smoke_report, "wb");
    if (!file) return XXWIDGETS_PLATFORM_ERROR;
    /* The result view, read back from the scan panel. */
    char info[4][64] = {{0}};
    static const xxwidgets_scan_panel_control_id info_ids[4] = {XXWIDGETS_SCAN_PANEL_ENDIANNESS, XXWIDGETS_SCAN_PANEL_MODE,
                                                                XXWIDGETS_SCAN_PANEL_ARCHITECTURE, XXWIDGETS_SCAN_PANEL_TYPE};
    for (int i = 0; i < 4; ++i)
        (void)xxwidgets_widget_get_text(xxwidgets_scan_panel_control(ui->panel, info_ids[i]), info[i], sizeof(info[i]), NULL);
    size_t tree_size = 0;
    char *tree = NULL;
    if (xxwidgets_scan_panel_get_report(ui->panel, NULL, 0, &tree_size) == XXWIDGETS_OK && (tree = malloc(tree_size)) != NULL &&
        xxwidgets_scan_panel_get_report(ui->panel, tree, tree_size, NULL) != XXWIDGETS_OK)
        tree[0] = 0;
    fprintf(file, "outcome=%s\nbackend=%s\naction=%s\ninput=%s\noutput=%s\nstatus=%s\njob_status=%d\nrows=%zu\n"
                  "dialog_polls=%d\ncancel_at=%s\nendianness=%s\nmode=%s\narchitecture=%s\ntype=%s\n",
            outcome, xxwidgets_app_backend_name(ui->app),
            ui->smoke_cancel ? "unpack-cancel" : ui->smoke_advanced ? "advanced" : ui->smoke_filetype ? "filetype" : ui->smoke_action == ACTION_UNPACK ? "unpack" : ui->smoke_action == ACTION_ABOUT ? "about" : "scan",
            input, output, status, ui->job_status, xxwidgets_scan_panel_count(ui->panel),
            ui->smoke_dialog_polls, ui->smoke_cancel_at, info[0], info[1], info[2], info[3]);
    char elapsed[64] = "";
    (void)xxwidgets_widget_get_text(xxwidgets_scan_panel_control(ui->panel, XXWIDGETS_SCAN_PANEL_ELAPSED), elapsed, sizeof(elapsed), NULL);
    unsigned int flags = 0;
    (void)xxwidgets_scan_panel_get_flags(ui->panel, &flags);
    fprintf(file, "flags=%u\nelapsed=%s\n", flags, elapsed);
    fprintf(file, "result_polls=%d\nresult_title=%s\n--- result ---\n%s--- end result ---\n", ui->smoke_result_polls, ui->smoke_result_title, ui->smoke_result_text);
    fprintf(file, "defaulted=%s\n", ui->smoke_defaulted);
    fprintf(file, "types_before_scan=%d\nfile_types=%s\nfile_type_initial=%d\nfile_type_chosen=%s\nfile_type_selected=%d\nrequest_file_type=%d\njobs=%d\n",
            ui->smoke_types_before_scan, ui->smoke_types, ui->smoke_type_initial, ui->smoke_type_chosen, chosen_type(ui), ui->smoke_request_type,
            ui->jobs_completed);
    fprintf(file, "advanced=%d\nscripts=%s\nchosen=%s\ndescription=%s\nchanged=%s\nrequest_script=%s\n--- settings ---\n%s--- end settings ---\n",
            ui->advanced_on, ui->smoke_scripts, ui->smoke_chosen, ui->smoke_description, ui->smoke_changed, ui->smoke_request_script, ui->smoke_settings);
    fprintf(file, "about_closed=%d\nabout_polls=%d\nabout_main_polls=%d\nabout_nested=%s\nabout_title=%s\n"
                  "about_program=%s\nabout_version=%s\nabout_items=%zu\nversion=%s\n",
            ui->smoke_about_closed, ui->smoke_about_polls, ui->smoke_about_main_polls,
            ui->smoke_about_polls ? xxwidgets_status_string(ui->smoke_about_nested) : "", ui->smoke_about_title,
            ui->smoke_about_program, ui->smoke_about_version, ui->smoke_about_items, cxvolkolak_version());
    /* Every node of the panel's tree widget: its parent, whether its colour is
     * DIE's for the detection type, its foreground and its text. */
    xxwidgets_widget *results = xxwidgets_scan_panel_control(ui->panel, XXWIDGETS_SCAN_PANEL_RESULTS);
    size_t nodes = results ? xxwidgets_treeview_count(results) : 0;
    fprintf(file, "nodes=%zu\ntree_count=%zu\n", nodes, ui->tree_count);
    fputs("--- nodes ---\n", file);
    for (size_t i = 0; i < nodes; ++i) {
        xxwidgets_tree_node node = {0};
        if (xxwidgets_treeview_get_node(results, i, &node) != XXWIDGETS_OK) break;
        xxwidgets_tree_color shown = xxwidgets_treeview_node_color(results, i);
        xxwidgets_tree_color wanted = i < ui->tree_count ? xxwidgets_scan_result_color(ui->tree_category[i]) : (xxwidgets_tree_color){0, 0, 0, 0};
        int color_ok = memcmp(&shown, &wanted, sizeof(shown)) == 0;
        char parent[32] = "root";
        if (node.parent != SIZE_MAX) snprintf(parent, sizeof(parent), "%zu", node.parent);
        fprintf(file, "%zu parent=%s color=%s fg=%08x type=%s text=%s\n", i, parent, color_ok ? "ok" : "bad", (unsigned)shown.foreground,
                i < ui->tree_count && ui->tree_category[i][0] ? ui->tree_category[i] : "-", node.text ? node.text : "");
    }
    fprintf(file, "--- tree ---\n%s", tree ? tree : "");
    free(tree);
    fputs("--- results ---\n", file);
    fwrite(ui->report, 1, ui->report_size, file);
    if (fclose(file) != 0) return XXWIDGETS_PLATFORM_ERROR;
    smoke_click(ui, ui->quit);
    return XXWIDGETS_OK;
}

/* More scenarios, from the private tests (CMakeLists.txt): the file defines
 * smoke_scenario_known (the action names it runs) and smoke_scenario_step
 * (one step per main-loop poll; it writes its own report and quits). */
#ifdef CXVOLKOLAK_UI_SMOKE_SCENARIOS
#include CXVOLKOLAK_UI_SMOKE_SCENARIOS
#else
static int smoke_scenario_known(const char *action)
{
    (void)action;
    return 0;
}

static xxwidgets_status smoke_scenario_step(volkolak_ui *ui)
{
    (void)ui;
    return XXWIDGETS_OK;
}
#endif

static xxwidgets_status smoke_step(volkolak_ui *ui)
{
    xxwidgets_status result;
    ++ui->smoke_main_polls;
    if (ui->smoke_scenario) return smoke_scenario_step(ui);
    if (++ui->smoke_polls > SMOKE_TIMEOUT_POLLS) return smoke_finish(ui, "timeout");
    switch (ui->smoke_state) {
    case 0: /* Let the window appear before touching it. */
        if (ui->smoke_polls < SMOKE_SETTLE_POLLS) return XXWIDGETS_OK;
        result = xxwidgets_widget_set_text(ui->input, ui->smoke_input);
        if (result == XXWIDGETS_OK) result = xxwidgets_widget_set_text(ui->output, ui->smoke_output);
        if (result != XXWIDGETS_OK) return result;
        if (ui->smoke_filetype) {
            /* As a typed path does: the list fills before any scan. */
            xxwidgets_event change = {0};
            change.type = XXWIDGETS_EVENT_CHANGE;
            change.widget = ui->input;
            event_handler(ui->app, &change, ui);
            ui->smoke_state = 21;
            return XXWIDGETS_OK;
        }
        /* FLAGS: DIE's scan flags, set on the scan bar's Flags selector. */
        if (result == XXWIDGETS_OK && ui->smoke_flags_set) result = xxwidgets_scan_panel_set_flags(ui->panel, ui->smoke_flags);
        if (result != XXWIDGETS_OK) return result;
        if (ui->smoke_advanced) {
            /* Tick Advanced as the checkbox does; the script list fills on the
             * next update. */
            xxwidgets_event event = {0};
            event.type = XXWIDGETS_EVENT_CHANGE;
            event.widget = ui->advanced;
            event.value = 1;
            event_handler(ui->app, &event, ui);
            ui->smoke_state = 10;
            return XXWIDGETS_OK;
        }
        smoke_click(ui, ui->smoke_action == ACTION_UNPACK ? ui->unpack : ui->smoke_action == ACTION_ABOUT ? ui->about : ui->scan);
        ui->smoke_state = 1;
        return XXWIDGETS_OK;
    case 10: { /* Advanced: record the panel, change OUTFILE through its edit row and Set, then Unpack. */
        if (ui->scripts_stale || ui->requested || ui->worker || !ui->jobs_completed) return XXWIDGETS_OK;
        size_t used = 0;
        for (size_t i = 0; i < ui->script_count && used + 2 < sizeof(ui->smoke_scripts); ++i)
            used += (size_t)snprintf(ui->smoke_scripts + used, sizeof(ui->smoke_scripts) - used, "%s%s", i ? "," : "", ui->scripts[i]);
        xxwidgets_widget *combo = xxwidgets_script_panel_control(ui->script_panel, XXWIDGETS_SCRIPT_PANEL_SCRIPT);
        int chosen = xxwidgets_script_panel_get_script(ui->script_panel);
        const xx_meta_string *record = NULL;
        if (chosen >= 0 && xxwidgets_combobox_get_record(combo, (size_t)chosen, &record) == XXWIDGETS_OK && record && record->meta_string) {
            size_t n = 0;
            for (; n < record->meta_string->length && n + 1 < sizeof(ui->smoke_chosen); ++n) ui->smoke_chosen[n] = (char)record->meta_string->data[n];
            ui->smoke_chosen[n] = 0;
        }
        (void)xxwidgets_widget_get_text(xxwidgets_script_panel_control(ui->script_panel, XXWIDGETS_SCRIPT_PANEL_DESCRIPTION), ui->smoke_description,
                                        sizeof(ui->smoke_description), NULL);
        xxwidgets_widget *table = xxwidgets_script_panel_control(ui->script_panel, XXWIDGETS_SCRIPT_PANEL_SETTINGS);
        used = 0;
        for (size_t row = 0; row < xxwidgets_table_row_count(table) && used + 2 < sizeof(ui->smoke_settings); ++row)
            used += (size_t)snprintf(ui->smoke_settings + used, sizeof(ui->smoke_settings) - used, "%s|%s|%s\n", xxwidgets_table_cell(table, row, 0),
                                     xxwidgets_table_cell(table, row, 1), xxwidgets_table_cell(table, row, 2));
        /* Select the OUTFILE row as a click does, type a value, press Set. */
        for (size_t row = 0; row < xxwidgets_table_row_count(table); ++row) {
            if (strcmp(xxwidgets_table_cell(table, row, 0), "OUTFILE") != 0) continue;
            xxwidgets_event select = {0};
            select.type = XXWIDGETS_EVENT_SELECT;
            select.widget = table;
            select.value = (int)row;
            event_handler(ui->app, &select, ui);
        }
        /* MAX_HEADER_WRITES is changed, then Default puts every setting back. */
        result = xxwidgets_script_panel_set_option(ui->script_panel, "MAX_HEADER_WRITES", "0x20000");
        if (result != XXWIDGETS_OK) return result;
        smoke_click(ui, xxwidgets_script_panel_control(ui->script_panel, XXWIDGETS_SCRIPT_PANEL_DEFAULT));
        snprintf(ui->smoke_defaulted, sizeof(ui->smoke_defaulted), "#");
        (void)xxwidgets_script_panel_get_options(ui->script_panel, 0, ui->smoke_defaulted + 1, sizeof(ui->smoke_defaulted) - 1, NULL);
        for (size_t row = 0; row < xxwidgets_table_row_count(table); ++row) {
            if (strcmp(xxwidgets_table_cell(table, row, 0), "OUTFILE") != 0) continue;
            xxwidgets_event select = {0};
            select.type = XXWIDGETS_EVENT_SELECT;
            select.widget = table;
            select.value = (int)row;
            event_handler(ui->app, &select, ui);
        }
        result = xxwidgets_widget_set_text(xxwidgets_script_panel_control(ui->script_panel, XXWIDGETS_SCRIPT_PANEL_VALUE), "\"custom.macho\"");
        if (result != XXWIDGETS_OK) return result;
        smoke_click(ui, xxwidgets_script_panel_control(ui->script_panel, XXWIDGETS_SCRIPT_PANEL_SET));
        (void)xxwidgets_script_panel_get_options(ui->script_panel, 0, ui->smoke_changed, sizeof(ui->smoke_changed), NULL);
        smoke_click(ui, ui->unpack);
        ui->smoke_state = 11;
        return XXWIDGETS_OK;
    }
    case 11: /* The click is handled by update_job: remember the script it used. */
        if (ui->requested) return XXWIDGETS_OK;
        snprintf(ui->smoke_request_script, sizeof(ui->smoke_request_script), "%s", ui->request.script ? ui->request.script : "");
        ui->smoke_state = 1;
        return XXWIDGETS_OK;
    case 1:
        /* About runs its modal dialog inside update_job and returns closed. */
        if (ui->smoke_action == ACTION_ABOUT) {
            if (ui->requested) return XXWIDGETS_OK;
            ui->smoke_state = 2;
            return smoke_finish(ui, ui->smoke_about_closed ? "done" : "not-shown");
        } /* Unpack returns from update_job after the dialog; Scan joins on a later poll. */
        if (ui->requested || ui->worker || !ui->jobs_completed) {
            if (!ui->requested && !ui->worker) return smoke_finish(ui, "not-started");
            return XXWIDGETS_OK;
        }
        if (ui->smoke_filetype && ui->jobs_completed == 1) {
            /* File type: record the list, choose Binary as the list does
             * (its SELECT rescans), and finish after that scan. */
            xxwidgets_widget *combo = type_combo(ui);
            size_t used = 0;
            int binary = -1;
            for (size_t i = 0; i < ui->type_count && used + 2 < sizeof(ui->smoke_types); ++i) {
                const xx_meta_string *record = NULL;
                char label[64] = "";
                if (xxwidgets_combobox_get_record(combo, i, &record) == XXWIDGETS_OK && record && record->meta_string) {
                    size_t n = 0;
                    for (; n < record->meta_string->length && n + 1 < sizeof(label); ++n) label[n] = (char)record->meta_string->data[n];
                    label[n] = 0;
                }
                if (strcmp(label, "Binary") == 0) binary = (int)i;
                used += (size_t)snprintf(ui->smoke_types + used, sizeof(ui->smoke_types) - used, "%s%s", i ? "," : "", label);
            }
            if (binary < 0) return smoke_finish(ui, "no-binary-type");
            ui->smoke_type_initial = chosen_type(ui);
            snprintf(ui->smoke_type_chosen, sizeof(ui->smoke_type_chosen), "Binary");
            xxwidgets_status set = xxwidgets_widget_set_value(combo, binary);
            if (set != XXWIDGETS_OK) return set;
            xxwidgets_event select = {0};
            select.type = XXWIDGETS_EVENT_SELECT;
            select.widget = combo;
            select.value = binary;
            event_handler(ui->app, &select, ui);
            ui->smoke_state = 20;
            return XXWIDGETS_OK;
        }
        ui->smoke_state = 2;
        return smoke_finish(ui, "done");
    case 21: /* File type: the list has filled from the path alone; now Scan. */
        if (ui->types_stale) return XXWIDGETS_OK;
        ui->smoke_types_before_scan = (int)ui->type_count;
        smoke_click(ui, ui->scan);
        ui->smoke_state = 1;
        return XXWIDGETS_OK;
    case 20: /* The rescan has started: remember its file type. */
        if (ui->requested) return XXWIDGETS_OK;
        ui->smoke_request_type = ui->request.file_type;
        ui->smoke_state = 1;
        return XXWIDGETS_OK;
    default:
        return XXWIDGETS_OK;
    }
}

/* The About dialog's poll, while it is open: record its title and content,
 * that the main loop is blocked (no main polls) and that a second show is
 * refused, then close it after a few polls as its OK button does. */
/* The result dialog closes itself after a few polls, as About does. */
#define SMOKE_RESULT_POLLS 5
static int smoke_result_poll(xxwidgets_widget *window, void *user)
{
    volkolak_ui *ui = user;
    if (++ui->smoke_result_polls == 1) (void)xxwidgets_widget_get_text(window, ui->smoke_result_title, sizeof(ui->smoke_result_title), NULL);
    return ui->smoke_result_polls >= SMOKE_RESULT_POLLS;
}

#define SMOKE_ABOUT_POLLS 5
static int smoke_about_poll(xxwidgets_widget *window, void *user)
{
    volkolak_ui *ui = user;
    if (++ui->smoke_about_polls == 1) {
        ui->smoke_about_main_polls = ui->smoke_main_polls;
        (void)xxwidgets_widget_get_text(window, ui->smoke_about_title, sizeof(ui->smoke_about_title), NULL);
        (void)xxwidgets_about_dialog_get_text(ui->smoke_about, XXWIDGETS_ABOUT_PROGRAM_NAME, ui->smoke_about_program, sizeof(ui->smoke_about_program), NULL);
        (void)xxwidgets_about_dialog_get_text(ui->smoke_about, XXWIDGETS_ABOUT_VERSION, ui->smoke_about_version, sizeof(ui->smoke_about_version), NULL);
        ui->smoke_about_items = xxwidgets_about_dialog_item_count(ui->smoke_about);
        ui->smoke_about_nested = xxwidgets_about_dialog_show(ui->smoke_about, ui->window);
        return 0;
    }
    if (ui->smoke_about_polls < SMOKE_ABOUT_POLLS) return 0;
    /* Main polls since the dialog opened: none while it is modal. */
    ui->smoke_about_main_polls = ui->smoke_main_polls - ui->smoke_about_main_polls;
    return 1;
}

/* Inside the modal dialog's update (UI thread): count polls and, for
 * unpack-cancel, stop once the emulator has reported progress. */
static void smoke_dialog_update(volkolak_ui *ui)
{
    ++ui->smoke_dialog_polls;
    if (!ui->smoke_cancel || ui->smoke_cancel_sent) return;
    xx_mutex_lock(ui->mutex);
    const char *status = smoke_emulation_status(ui);
    if (status) {
        snprintf(ui->smoke_cancel_at, sizeof(ui->smoke_cancel_at), "%s", status);
        ui->stop_requested = 1;
        ui->smoke_cancel_sent = 1;
    }
    xx_mutex_unlock(ui->mutex);
}
#endif

int cxvolkolak_ui_run(int argc, char **argv, xxwidgets_backend backend)
{
    const char *program = backend == XXWIDGETS_BACKEND_TUI ? "CXVolkolakTUI" : "CXVolkolakGUI";
    /* --translation FILE (or CXVOLKOLAK_TRANSLATION) picks a catalog for this
     * run, ahead of the Language setting, as cdie's --translation. */
    const char *translation = NULL;
    if (!xxwidgets_tr_arguments(&argc, argv, &translation)) {
        fprintf(stderr, "%s: --translation needs a catalog path\n", program);
        return 2;
    }
    if (!translation) {
        const char *variable = getenv("CXVOLKOLAK_TRANSLATION");
        if (variable && *variable) translation = variable;
    }
#ifdef CXVOLKOLAK_UI_SMOKE
    int scenario = argc >= 2 && smoke_scenario_known(argv[1]);
    if (!scenario &&
        ((argc != 5 && argc != 6) || (strcmp(argv[1], "scan") != 0 && strcmp(argv[1], "unpack") != 0 && strcmp(argv[1], "unpack-cancel") != 0 &&
                                      strcmp(argv[1], "about") != 0 && strcmp(argv[1], "advanced") != 0 && strcmp(argv[1], "filetype") != 0))) {
        fprintf(stderr, "Usage: %s scan|unpack|unpack-cancel|about|advanced|filetype INPUT OUTPUT_DIR REPORT [FLAGS]\n", argv[0]);
        return 2;
    }
    int parsed = -1;
#else
    int parsed = argc == 2 && argv[1][0] != '-' ? -1 : cxvolkolak_cli_option(argc, argv, program);
#endif
    int columns = 86, rows = 34;
    int exit_code = 1;
    volkolak_ui ui = {0};
    ui.backend = backend;
    xxwidgets_config config = {backend, event_handler, &ui};
    xxwidgets_status result = XXWIDGETS_OK;
    if (parsed >= 0) return parsed;
    if (backend == XXWIDGETS_BACKEND_TUI) {
        if (!terminal_available()) {
            fprintf(stderr,
                    "CXVolkolakTUI requires interactive terminal input and output.\n"
                    "Run it in a terminal, or use CXVolkolak --scan FILE for console output.\n");
            return 1;
        }
        columns = 80;
        rows = 24;
        terminal_size(&columns, &rows);
        if (columns < MINIMUM_COLUMNS || rows < MINIMUM_ROWS) {
            fprintf(stderr, "CXVolkolakTUI requires at least %d columns by %d rows.\n", MINIMUM_COLUMNS, MINIMUM_ROWS);
            return 1;
        }
    }
    ui.running = 1;
    ui.types_stale = 1;
    ui.request.program = argv[0];
#ifdef CXVOLKOLAK_UI_SMOKE
    ui.smoke_scenario = scenario;
    ui.smoke_argc = argc;
    ui.smoke_argv = argv;
    ui.smoke_cancel = strcmp(argv[1], "unpack-cancel") == 0;
    ui.smoke_advanced = strcmp(argv[1], "advanced") == 0;
    ui.smoke_filetype = strcmp(argv[1], "filetype") == 0;
    ui.smoke_action = strcmp(argv[1], "scan") == 0 || ui.smoke_filetype ? ACTION_SCAN : strcmp(argv[1], "about") == 0 ? ACTION_ABOUT : ACTION_UNPACK;
    ui.smoke_flags_set = argc == 6;
    ui.smoke_flags = argc == 6 ? (unsigned int)strtoul(argv[5], NULL, 0) : 0;
    ui.smoke_input = argc > 2 ? argv[2] : "";
    ui.smoke_output = argc > 3 ? argv[3] : "";
    ui.smoke_report = argc > 4 ? argv[4] : "";
#endif
    ui.mutex = xx_mutex_create();
    if (!ui.mutex) return 1;
    result = xxwidgets_app_create(&config, &ui.app);
    if (result != XXWIDGETS_OK) goto cleanup;
    /* The settings and the language come first: every caption is created in
     * the chosen language. */
    ui.settings = open_settings();
    load_language(&ui);
    result = open_translation(&ui, program, translation);
    if (result != XXWIDGETS_OK) goto cleanup;
    result = xxwidgets_widget_create(ui.app, NULL, XXWIDGETS_WINDOW, "CXVolkolak", (xxwidgets_rect){0, 0, columns - 2, rows - 2}, &ui.window);
    if (result != XXWIDGETS_OK) goto cleanup;
    /* Screen (Tab) order: File name, the scan panel, the right column, the
     * script panel (Advanced), the status line. */
    result = xxwidgets_file_name_bar_create(ui.window, 0, &ui.file_bar);
    if (result != XXWIDGETS_OK) goto cleanup;
    ui.input = xxwidgets_file_name_bar_control(ui.file_bar, XXWIDGETS_FILE_NAME_BAR_PATH);
    ui.browse = xxwidgets_file_name_bar_control(ui.file_bar, XXWIDGETS_FILE_NAME_BAR_BROWSE);
    ui.recent_button = xxwidgets_file_name_bar_control(ui.file_bar, XXWIDGETS_FILE_NAME_BAR_RECENT);
    result = open_recent(&ui);
    if (result != XXWIDGETS_OK) goto cleanup;
    recent_load(&ui);
    if (argc == 2) result = xxwidgets_widget_set_text(ui.input, argv[1]);
    /* Without a native chooser (the terminal) Browse does nothing. */
    if (result == XXWIDGETS_OK && !xxwidgets_file_dialog_available(ui.app)) result = xxwidgets_widget_set_enabled(ui.browse, 0);
    if (result == XXWIDGETS_OK) result = xxwidgets_scan_panel_create(ui.window, (xxwidgets_rect){1, 6, 60, 14}, &ui.panel);
    if (result == XXWIDGETS_OK) result = xxwidgets_scan_panel_set_options(ui.panel, PANEL_OPTIONS);
    if (result != XXWIDGETS_OK) goto cleanup;
    ui.scan = xxwidgets_scan_panel_control(ui.panel, XXWIDGETS_SCAN_PANEL_SCAN);
    ui.report_button = xxwidgets_scan_panel_control(ui.panel, XXWIDGETS_SCAN_PANEL_REPORT);
    ui.log = xxwidgets_scan_panel_control(ui.panel, XXWIDGETS_SCAN_PANEL_LOG);
    result = xxwidgets_widget_set_enabled(ui.log, 0);
    /* The list's box is captioned File type; choosing a type scans again. */
    if (result == XXWIDGETS_OK)
        result = xxwidgets_widget_set_text(xxwidgets_scan_panel_control(ui.panel, XXWIDGETS_SCAN_PANEL_FILE_TYPE_LABEL), TR("File type"));
    if (result == XXWIDGETS_OK)
        result = xxwidgets_widget_set_tooltip(xxwidgets_scan_panel_control(ui.panel, XXWIDGETS_SCAN_PANEL_FILE_TYPE),
                                              TR("Scan as this file type (Automatic: DIE's choice)"));
    if (result != XXWIDGETS_OK) goto cleanup;
    {
        const xxwidgets_side_panel_item side[] = {{SIDE_UNPACK, XXWIDGETS_BUTTON, TR("Unpack"), XXWIDGETS_ICON_EXTRACT, 0},
                                                         {SIDE_ADVANCED, XXWIDGETS_CHECKBOX, TR("Advanced"), XXWIDGETS_ICON_NONE, 0},
                                                         {SIDE_OPTIONS, XXWIDGETS_BUTTON, TR("Options"), XXWIDGETS_ICON_OPTION, 1},
                                                         {SIDE_ABOUT, XXWIDGETS_BUTTON, TR("About"), XXWIDGETS_ICON_INFO, 1},
                                                         {SIDE_EXIT, XXWIDGETS_BUTTON, TR("Exit"), XXWIDGETS_ICON_EXIT, 1}};
        result = xxwidgets_side_panel_create(ui.window, side, sizeof(side) / sizeof(*side), &ui.side);
    }
    if (result != XXWIDGETS_OK) goto cleanup;
    ui.unpack = xxwidgets_side_panel_control(ui.side, SIDE_UNPACK);
    ui.options = xxwidgets_side_panel_control(ui.side, SIDE_OPTIONS);
    ui.about = xxwidgets_side_panel_control(ui.side, SIDE_ABOUT);
    ui.quit = xxwidgets_side_panel_control(ui.side, SIDE_EXIT);
    ui.advanced = xxwidgets_side_panel_control(ui.side, SIDE_ADVANCED);
    result = xxwidgets_script_panel_create(ui.window, &ui.script_panel);
    if (result == XXWIDGETS_OK) result = xxwidgets_script_panel_set_visible(ui.script_panel, 0);
    if (result != XXWIDGETS_OK) goto cleanup;
    ui.output = xxwidgets_script_panel_control(ui.script_panel, XXWIDGETS_SCRIPT_PANEL_OUTPUT_PATH);
    ui.browse_output = xxwidgets_script_panel_control(ui.script_panel, XXWIDGETS_SCRIPT_PANEL_OUTPUT_BROWSE);
    if (!xxwidgets_file_dialog_available(ui.app)) result = xxwidgets_widget_set_enabled(ui.browse_output, 0);
    if (result == XXWIDGETS_OK) result = xxwidgets_widget_set_tooltip(ui.advanced, TR("Choose the unpack script and its settings"));
    if (result != XXWIDGETS_OK) goto cleanup;
    result = xxwidgets_widget_create(ui.app, ui.window, XXWIDGETS_LABEL, TR("Ready."), (xxwidgets_rect){1, 23, 60, 1}, &ui.status);
    if (result == XXWIDGETS_OK && ui.catalog_failed)
        result = xxwidgets_widget_set_text(ui.status, "The translation for the chosen language cannot be loaded; using English.");
    if (result == XXWIDGETS_OK) result = size_window(&ui, 1);
    if (result != XXWIDGETS_OK) goto cleanup;
    result = xxwidgets_font_options_init(&ui.fonts);
    if (result == XXWIDGETS_OK) result = xxwidgets_app_get_font_options(ui.app, &ui.fonts);
    if (result != XXWIDGETS_OK) goto cleanup;
    ui.ready = 1;
    result = layout(&ui);
    if (result != XXWIDGETS_OK) goto cleanup;
    /* The shortcuts are in the tooltips. */
    result = load_options(&ui);
    if (result != XXWIDGETS_OK) goto cleanup;
    if (backend != XXWIDGETS_BACKEND_TUI) (void)xxwidgets_window_set_accept_file_drops(ui.window, 1);
    result = xxwidgets_widget_focus(ui.input);
    if (result != XXWIDGETS_OK) goto cleanup;
    while (ui.running) {
        if (backend == XXWIDGETS_BACKEND_TUI) {
            result = terminal_resize(&ui);
            if (result != XXWIDGETS_OK) goto cleanup;
        }
        result = xxwidgets_app_poll(ui.app, 50);
        if (result != XXWIDGETS_OK) goto cleanup;
        if (ui.failure != XXWIDGETS_OK) {
            result = ui.failure;
            goto cleanup;
        }
        if (ui.running) {
            result = update_job(&ui);
            if (result != XXWIDGETS_OK) goto cleanup;
        }
#ifdef CXVOLKOLAK_UI_SMOKE
        if (ui.running) {
            result = smoke_step(&ui);
            if (result != XXWIDGETS_OK) goto cleanup;
        }
#endif
    }
    exit_code = 0;
    save_window_size(&ui);
cleanup:
    ui.ready = 0;
    if (ui.worker) xx_thread_join(ui.worker, NULL);
    xx_mutex_destroy(ui.mutex);
    clear_tree(&ui);
    free_scripts(&ui);
    if (ui.script_panel) (void)xxwidgets_script_panel_destroy(ui.script_panel);
    if (ui.side) (void)xxwidgets_side_panel_destroy(ui.side);
    if (ui.panel) (void)xxwidgets_scan_panel_destroy(ui.panel);
    if (ui.file_bar) (void)xxwidgets_file_name_bar_destroy(ui.file_bar);
    xxwidgets_recent_files_destroy(ui.recent);
    if (ui.settings) xx_settings_destroy(ui.settings);
    if (ui.window) (void)xxwidgets_widget_destroy(ui.window);
    xxwidgets_tr_bind(NULL);
    if (ui.app) (void)xxwidgets_app_destroy(ui.app);
    if (result != XXWIDGETS_OK) fprintf(stderr, "%s: %s\n", program, xxwidgets_status_string(result));
    return exit_code;
}

#ifdef _WIN32
int cxvolkolak_ui_windows_arguments(int *argc, char ***argv)
{
    int count = 0;
    wchar_t **wide = CommandLineToArgvW(GetCommandLineW(), &count);
    char **values;
    if (!wide) return 0;
    values = calloc((size_t)count + 1, sizeof(*values));
    if (!values) {
        LocalFree(wide);
        return 0;
    }
    for (int i = 0; i < count; ++i) {
        int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide[i], -1, NULL, 0, NULL, NULL);
        if (!size || !(values[i] = malloc((size_t)size)) || !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide[i], -1, values[i], size, NULL, NULL)) {
            cxvolkolak_ui_free_arguments(count, values);
            LocalFree(wide);
            return 0;
        }
    }
    LocalFree(wide);
    *argc = count;
    *argv = values;
    return 1;
}

void cxvolkolak_ui_free_arguments(int argc, char **argv)
{
    if (!argv) return;
    for (int i = 0; i < argc; ++i) free(argv[i]);
    free(argv);
}
#endif
