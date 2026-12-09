#include "ui.h"
#include "app.h"
#include <xxfclib/threads/xx_threads.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <sys/ioctl.h>
#include <unistd.h>
#endif

#define MINIMUM_COLUMNS 64
#define MINIMUM_ROWS 20

enum {
    ACTION_SCAN = 1,
    ACTION_UNPACK,
    ACTION_BROWSE,
    ACTION_QUIT
};

typedef struct volkolak_ui {
    xxwidgets_app *app;
    xxwidgets_widget *window, *heading, *input, *output_label, *output, *results;
    xxwidgets_widget *browse, *scan, *unpack, *quit, *status, *help;
    int ready, running, requested, finished, job_status;
    xxwidgets_backend backend;
    cxvolkolak_request request;
    char input_path[4096], output_path[4096], report[32768];
    char companion_error[4096];
    size_t report_size;
    xx_thread_t *worker;
    xx_mutex_t *mutex;
    xxwidgets_status failure;
} volkolak_ui;

static xxwidgets_status layout(volkolak_ui *ui)
{
    xxwidgets_rect bounds;
    xxwidgets_status result;
    if (!ui->ready) return XXWIDGETS_OK;
    result = xxwidgets_widget_get_rect(ui->window, &bounds);
    if (result != XXWIDGETS_OK) return result;
    if (bounds.width < MINIMUM_COLUMNS - 2) bounds.width = MINIMUM_COLUMNS - 2;
    if (bounds.height < MINIMUM_ROWS - 2) bounds.height = MINIMUM_ROWS - 2;
#define POSITION(member, x, y, width, height)                                                  \
    do {                                                                                       \
        result = xxwidgets_widget_set_rect(ui->member, (xxwidgets_rect){x, y, width, height}); \
        if (result != XXWIDGETS_OK) return result;                                             \
    } while (0)
    POSITION(heading, 1, 0, bounds.width - 2, 1);
    if (ui->browse) {
        POSITION(input, 1, 1, bounds.width - 14, 1);
        POSITION(browse, bounds.width - 12, 1, 11, 1);
    } else {
        POSITION(input, 1, 1, bounds.width - 2, 1);
    }
    POSITION(output_label, 1, 3, bounds.width - 2, 1);
    POSITION(output, 1, 4, bounds.width - 2, 1);
    POSITION(results, 1, 6, bounds.width - 2, bounds.height - 12);
    POSITION(scan, 1, bounds.height - 5, 12, 1);
    POSITION(unpack, 15, bounds.height - 5, 14, 1);
    POSITION(quit, bounds.width - 13, bounds.height - 5, 12, 1);
    POSITION(status, 1, bounds.height - 3, bounds.width - 2, 1);
    POSITION(help, 1, bounds.height - 1, bounds.width - 2, 1);
#undef POSITION
    return XXWIDGETS_OK;
}

static xxwidgets_status show_report(volkolak_ui *ui)
{
    char *line;
    xxwidgets_status result;
    result = xxwidgets_listbox_clear(ui->results);
    if (result != XXWIDGETS_OK) return result;
    line = ui->report;
    while (*line) {
        char *end = strchr(line, '\n');
        if (end) *end = '\0';
        result = xxwidgets_listbox_add(ui->results, *line ? line : " ");
        if (result != XXWIDGETS_OK) return result;
        if (!end) break;
        line = end + 1;
    }
    if (xxwidgets_listbox_count(ui->results)) {
        result = xxwidgets_widget_set_value(ui->results, 0);
        if (result != XXWIDGETS_OK) return result;
    }
    const char *status = ui->companion_error[0] ? "Required companion file check failed." : ui->job_status ? "See the result for details." :
        ui->request.unpack ? "Unpack complete." : "Scan complete.";
    return xxwidgets_widget_set_text(ui->status, status);
}

static void append_report(void *context, const char *line)
{
    volkolak_ui *ui = context;
    size_t remaining = sizeof(ui->report) - ui->report_size;
    int written = snprintf(ui->report + ui->report_size, remaining, "%s\n", line);
    if (written > 0) ui->report_size += (size_t)written < remaining ? (size_t)written : remaining - 1;
}

static int run_job(void *context)
{
    volkolak_ui *ui = context;
    ui->job_status = cxvolkolak_run(&ui->request, append_report, ui);
    xx_mutex_lock(ui->mutex);
    ui->finished = 1;
    xx_mutex_unlock(ui->mutex);
    return 0;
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
        xxwidgets_status result = show_report(ui);
        if (result != XXWIDGETS_OK || !ui->companion_error[0] || ui->backend != XXWIDGETS_BACKEND_NATIVE) return result;
#ifdef _WIN32
        wchar_t message[4096];
        if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, ui->companion_error, -1, message, 4096)) {
            MessageBoxW(NULL, message, L"CXVolkolak - required companion file check", MB_OK | MB_ICONERROR | MB_TASKMODAL);
            return XXWIDGETS_OK;
        }
#endif
        return xxwidgets_text_dialog(ui->window, "Required companion file check", ui->companion_error);
    }
    if (!ui->requested) return XXWIDGETS_OK;
    if (ui->requested == ACTION_BROWSE) {
        char *path = NULL;
        int accepted = 0;
        ui->requested = 0;
        xxwidgets_status result = xxwidgets_file_dialog(ui->window, XXWIDGETS_FILE_DIALOG_OPEN,
                                                       "Open executable", NULL, &path, &accepted);
        if (result == XXWIDGETS_OK && accepted) result = xxwidgets_widget_set_text(ui->input, path);
        free(path);
        return result;
    }
    ui->request.unpack = ui->requested == ACTION_UNPACK;
    ui->requested = 0;
    if (xxwidgets_widget_get_text(ui->input, ui->input_path, sizeof(ui->input_path), NULL) != XXWIDGETS_OK ||
        xxwidgets_widget_get_text(ui->output, ui->output_path, sizeof(ui->output_path), NULL) != XXWIDGETS_OK)
        return xxwidgets_widget_set_text(ui->status, "A path is too long.");
    if (!*ui->input_path) return xxwidgets_widget_set_text(ui->status, "Enter an input file path.");
    ui->request.input = ui->input_path;
    ui->request.output_dir = ui->output_path;
    ui->request.companion_error = ui->companion_error;
    ui->request.companion_error_capacity = sizeof(ui->companion_error);
    ui->companion_error[0] = 0;
    ui->finished = 0;
    ui->report_size = 0;
    ui->report[0] = 0;
    ui->worker = xx_thread_create(run_job, ui);
    return xxwidgets_widget_set_text(ui->status, !ui->worker ? "Unable to start the operation." :
        ui->request.unpack ? "Scanning and unpacking..." : "Scanning...");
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
    if (columns < MINIMUM_COLUMNS || rows < MINIMUM_ROWS) return XXWIDGETS_OK;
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
    if (event->type == XXWIDGETS_EVENT_SHORTCUT && event->widget == ui->window) action = event->value;
    else if (event->type == XXWIDGETS_EVENT_CLICK) {
        if (event->widget == ui->scan) action = ACTION_SCAN;
        else if (event->widget == ui->unpack) action = ACTION_UNPACK;
        else if (event->widget == ui->browse) action = ACTION_BROWSE;
        else if (event->widget == ui->quit) action = ACTION_QUIT;
    }
    if ((action == ACTION_SCAN || action == ACTION_UNPACK || action == ACTION_BROWSE) && !ui->worker) ui->requested = action;
    else if (action == ACTION_QUIT) ui->running = 0;
}

int cxvolkolak_ui_run(int argc, char **argv, xxwidgets_backend backend)
{
    const char *program = backend == XXWIDGETS_BACKEND_TUI ? "CXVolkolakTUI" : "CXVolkolakGUI";
    int parsed = argc == 2 && argv[1][0] != '-' ? -1 : cxvolkolak_cli_option(argc, argv, program);
    int columns = 86, rows = 26;
    int exit_code = 1;
    volkolak_ui ui = {0};
    ui.backend = backend;
    xxwidgets_config config = {backend, event_handler, &ui};
    xxwidgets_status result = XXWIDGETS_OK;
    const xxwidgets_shortcut shortcuts[] = {{"Ctrl+R", ACTION_SCAN}, {"Ctrl+U", ACTION_UNPACK}, {"Ctrl+Q", ACTION_QUIT}};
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
    ui.request.program = argv[0];
    ui.mutex = xx_mutex_create();
    if (!ui.mutex) return 1;
    result = xxwidgets_app_create(&config, &ui.app);
    if (result != XXWIDGETS_OK) goto cleanup;
    result = xxwidgets_widget_create(ui.app, NULL, XXWIDGETS_WINDOW, "CXVolkolak", (xxwidgets_rect){0, 0, columns - 2, rows - 2}, &ui.window);
    if (result != XXWIDGETS_OK) goto cleanup;
    result = xxwidgets_window_set_minimum_size(ui.window, MINIMUM_COLUMNS - 2, MINIMUM_ROWS - 2);
    if (result != XXWIDGETS_OK) goto cleanup;
#define CONTROL(member, kind, text, x, y, width, height)                                                                    \
    do {                                                                                                                    \
        result = xxwidgets_widget_create(ui.app, ui.window, kind, text, (xxwidgets_rect){x, y, width, height}, &ui.member); \
        if (result != XXWIDGETS_OK) goto cleanup;                                                                           \
    } while (0)
    CONTROL(heading, XXWIDGETS_LABEL, "Input file", 1, 0, 60, 1);
    CONTROL(input, XXWIDGETS_EDIT, argc == 2 ? argv[1] : "", 1, 1, 60, 1);
    if (xxwidgets_file_dialog_available(ui.app))
        CONTROL(browse, XXWIDGETS_BUTTON, "Browse", 62, 1, 11, 1);
    CONTROL(output_label, XXWIDGETS_LABEL, "Output directory (optional)", 1, 3, 60, 1);
    CONTROL(output, XXWIDGETS_EDIT, "", 1, 4, 60, 1);
    CONTROL(results, XXWIDGETS_LISTBOX, "Detection results", 1, 6, 60, 7);
    CONTROL(scan, XXWIDGETS_BUTTON, "Scan", 1, 13, 12, 1);
    CONTROL(unpack, XXWIDGETS_BUTTON, "Unpack", 15, 13, 14, 1);
    CONTROL(quit, XXWIDGETS_BUTTON, "Quit", 49, 13, 12, 1);
    CONTROL(status, XXWIDGETS_LABEL, "Ready.", 1, 15, 60, 1);
    CONTROL(help, XXWIDGETS_LABEL, "Ctrl+R: scan | Ctrl+U: unpack | Ctrl+Q: quit", 1, 17, 60, 1);
#undef CONTROL
    ui.ready = 1;
    result = layout(&ui);
    if (result != XXWIDGETS_OK) goto cleanup;
    result = xxwidgets_window_set_shortcuts(ui.window, shortcuts, sizeof(shortcuts) / sizeof(*shortcuts));
    if (result != XXWIDGETS_OK) goto cleanup;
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
    }
    exit_code = 0;
cleanup:
    ui.ready = 0;
    if (ui.worker) xx_thread_join(ui.worker, NULL);
    xx_mutex_destroy(ui.mutex);
    if (ui.window) (void)xxwidgets_widget_destroy(ui.window);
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
