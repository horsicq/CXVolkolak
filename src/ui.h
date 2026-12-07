#ifndef CXVOLKOLAK_UI_H
#define CXVOLKOLAK_UI_H

#include <xxwidgets/xxwidgets.h>

int cxvolkolak_ui_run(int argc, char **argv, xxwidgets_backend backend);

#ifdef _WIN32
int cxvolkolak_ui_windows_arguments(int *argc, char ***argv);
void cxvolkolak_ui_free_arguments(int argc, char **argv);
#endif

#endif
