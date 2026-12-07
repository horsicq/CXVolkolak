#include "ui.h"

int main(int argc, char **argv)
{
#ifdef _WIN32
    int unicode_argc = 0;
    int result;
    char **unicode_argv = NULL;
    (void)argc;
    (void)argv;
    if (!cxvolkolak_ui_windows_arguments(&unicode_argc, &unicode_argv)) return 2;
    result = cxvolkolak_ui_run(unicode_argc, unicode_argv, XXWIDGETS_BACKEND_TUI);
    cxvolkolak_ui_free_arguments(unicode_argc, unicode_argv);
    return result;
#else
    return cxvolkolak_ui_run(argc, argv, XXWIDGETS_BACKEND_TUI);
#endif
}
