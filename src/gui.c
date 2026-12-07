#include "ui.h"

#ifdef _WIN32
#include <windows.h>

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command, int show)
{
    int argc = 0;
    int result;
    char **argv = NULL;
    (void)instance;
    (void)previous;
    (void)command;
    (void)show;
    if (!cxvolkolak_ui_windows_arguments(&argc, &argv)) return 2;
    result = cxvolkolak_ui_run(argc, argv, XXWIDGETS_BACKEND_NATIVE);
    cxvolkolak_ui_free_arguments(argc, argv);
    return result;
}
#else
int main(int argc, char **argv)
{
    return cxvolkolak_ui_run(argc, argv, XXWIDGETS_BACKEND_NATIVE);
}
#endif
